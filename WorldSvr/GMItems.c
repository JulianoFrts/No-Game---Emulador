#include "GMItems.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "DatabaseConnection.h"
#include "GMCharacter.h"
#include "GMCommands.h"
#include "Server.h"
#include <RuntimeLib/Inventory.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define GM_ITEM_MAX_WORDS 6
#define GM_ITEM_MAX_LOOSE 50 /* itens que nao empilham criados de uma vez */
#define GM_ITEM_MAX_REFINE 20
#define GM_ITEM_MAX_EXTREME 10
#define GM_ITEM_MAX_DIVINE 15
#define GM_PANEL_MAX_PER_SECOND 10

static const Char kGMItemUsage[] =
    "Uso: !item add <id> [qtd] [jogador] | ver <slot> | edit <slot> <campo> <valor> | del <slot>";

static Bool GMItemParseNumber(const Char* Text, UInt64 Max, UInt64* Value) {
    if (!Text || Text[0] < '0' || Text[0] > '9') return false;
    char* End = NULL;
    errno = 0;
    Bool Hex = Text[0] == '0' && (Text[1] == 'x' || Text[1] == 'X');
    unsigned long long Parsed = strtoull(Text, &End, Hex ? 16 : 10);
    if (errno || !End || *End || Parsed > Max) return false;
    *Value = (UInt64)Parsed;
    return true;
}

static Bool GMItemIsEquipment(RTItemDataRef Data) {
    switch (Data->ItemType) {
    case RUNTIME_ITEM_TYPE_FORCE_CONTROLLER:
    case RUNTIME_ITEM_TYPE_WEAPON_ONE_HAND:
    case RUNTIME_ITEM_TYPE_WEAPON_TWO_HAND:
    case RUNTIME_ITEM_TYPE_SUIT:
    case RUNTIME_ITEM_TYPE_GLOVES:
    case RUNTIME_ITEM_TYPE_BOOTS:
    case RUNTIME_ITEM_TYPE_HELMED1:
    case RUNTIME_ITEM_TYPE_HELMED2:
    case RUNTIME_ITEM_TYPE_HEADGEAR3:
    case RUNTIME_ITEM_TYPE_CHAKRAM:
    case RUNTIME_ITEM_TYPE_VEHICLE_BIKE:
        return true;
    default:
        return false;
    }
}

static Int32 GMItemSlotLimit(Void) {
    Int32 Limit = (Int32)(ServerOptionsGet()->InventoryPages * RUNTIME_INVENTORY_PAGE_SIZE);
    return Limit > 0 && Limit <= RUNTIME_INVENTORY_TOTAL_SIZE ? Limit : RUNTIME_INVENTORY_PAGE_SIZE * 2;
}

/* Registro gravado antes da mudanca. Before/After NULL = item que nao existia / deixou de existir. */
static Bool GMItemLog(
    ClientContextRef GM,
    ClientContextRef Target,
    const Char* Action,
    Int32 Quantity,
    const struct _RTItemSlot* Before,
    const struct _RTItemSlot* After
) {
    const struct _RTItemSlot* Item = After ? After : Before;
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "GM_ITEM %s: gm_account=%d gm_character=%d target=%d slot=%d quantity=%d item=%llu->%llu options=%llu->%llu",
        Action, GM->Account.AccountID, GM->CharacterDatabaseID, Target->CharacterDatabaseID, (Int32)Item->SlotIndex, Quantity,
        Before ? (unsigned long long)Before->Item.Serial : 0ULL, After ? (unsigned long long)After->Item.Serial : 0ULL,
        Before ? (unsigned long long)Before->ItemOptions : 0ULL, After ? (unsigned long long)After->ItemOptions : 0ULL);
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = ServerOptionsConnectDatabase("cabal-gm-items");
    if (!DB || PQstatus(DB) != CONNECTION_OK) return false;
    Char Account[16], Character[16], TargetID[16], Slot[16], Count[16];
    Char ItemBefore[24], ItemAfter[24], OptionsBefore[24], OptionsAfter[24];
    snprintf(Account, sizeof(Account), "%d", GM->Account.AccountID);
    snprintf(Character, sizeof(Character), "%d", GM->CharacterDatabaseID);
    snprintf(TargetID, sizeof(TargetID), "%d", Target->CharacterDatabaseID);
    snprintf(Slot, sizeof(Slot), "%d", (Int32)Item->SlotIndex);
    snprintf(Count, sizeof(Count), "%d", Quantity);
    snprintf(ItemBefore, sizeof(ItemBefore), "%llu", Before ? (unsigned long long)Before->Item.Serial : 0ULL);
    snprintf(OptionsBefore, sizeof(OptionsBefore), "%llu", Before ? (unsigned long long)Before->ItemOptions : 0ULL);
    snprintf(ItemAfter, sizeof(ItemAfter), "%llu", After ? (unsigned long long)After->Item.Serial : 0ULL);
    snprintf(OptionsAfter, sizeof(OptionsAfter), "%llu", After ? (unsigned long long)After->ItemOptions : 0ULL);
    const char* Values[] = { Account, Character, TargetID, Action, Slot, Count,
        Before ? ItemBefore : NULL, Before ? OptionsBefore : NULL, After ? ItemAfter : NULL, After ? OptionsAfter : NULL };
    PGresult* Result = PQexecParams(DB,
        "INSERT INTO gm_item_log (gm_account_id, gm_character_id, target_character_id, action, slot, quantity, "
        "item_before, options_before, item_after, options_after) VALUES ($1::int, $2::int, $3::int, $4::text, $5::int, $6::int, "
        "$7::numeric, $8::numeric, $9::numeric, $10::numeric)",
        10, NULL, Values, NULL, NULL, 0);
    Bool Saved = PQresultStatus(Result) == PGRES_COMMAND_OK;
    if (!Saved) LogMessageFormat(LOG_LEVEL_ERROR, "GM_ITEM log failed (migration 0098 required): %s", PQerrorMessage(DB));
    PQclear(Result);
    return Saved;
#else
    return true;
#endif
}

static Void GMItemMarkChanged(RTCharacterRef Character) {
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
}

/* S2C 414: o cliente recria o item no slot com os valores novos, mesmo que ja houvesse um la (receptor 0x1408FAAC0) */
static Void GMItemSendSlots(ServerContextRef Server, ClientContextRef Target, RTCharacterRef Character, const UInt16* Slots, Int32 Count) {
    S2C_DATA_NFY_CREATE_ITEM* Notification = PacketInit(S2C_DATA_NFY_CREATE_ITEM);
    Notification->Command = S2C_NFY_CREATE_ITEM;
    Notification->ItemType = 0;
    Notification->ItemCount = 0;
    for (Int32 Index = 0; Index < Count; Index++) {
        RTItemSlotRef Slot = RTInventoryGetSlot(Server->Runtime, &Character->InventoryInfo, Slots[Index]);
        if (!Slot) continue;
        S2C_NFY_CREATE_ITEM_SLOT* Item = PacketAppendStruct(S2C_NFY_CREATE_ITEM_SLOT);
        Item->ItemID = Slot->Item.Serial;
        Item->ItemOptions = Slot->ItemOptions;
        Item->InventorySlotIndex = Slot->SlotIndex;
        Item->ItemDuration = Slot->ItemDuration.Serial;
        Notification->ItemCount++;
    }
    if (Notification->ItemCount > 0) SocketSend(Server->ClientSocket, Target->Connection, Notification);
}

/* Refino, extremo e divino do serial dentro do limite; NULL = certo */
static const Char* GMItemCheckLevels(RTItemDataRef Data, UInt64 Serial) {
    RTItem Item = { 0 };
    Item.Serial = Serial;
    if (Item.UpgradeLevel > GM_ITEM_MAX_REFINE || Item.ExtremeLevel > GM_ITEM_MAX_EXTREME) return "Refino vai ate 20 e extremo ate 10.";
    if ((Item.UpgradeLevel || Item.ExtremeLevel || Item.DivineLevel) && !GMItemIsEquipment(Data)) {
        return "Refino, extremo e divino so valem para equipamento.";
    }
    return NULL;
}

static Void GMItemAdd(
    ServerContextRef Server,
    ClientContextRef GM,
    ClientContextRef Target,
    RTCharacterRef Character,
    UInt64 Serial,
    UInt64 Quantity,
    UInt64 ItemOptions /* so para item que nao empilha */
) {
    Char Text[200];
    /* O numero e o serial do item: indice mais as marcas da loja e das capturas (33560468 = 33556372 + vinculo de conta), o refino e,
       acima dos 32 bits, extremo e divino (o painel do jogo manda tudo junto). Niveis so em equipamento e ate o limite. */
    UInt32 ItemID = (UInt32)Serial & (UInt32)RUNTIME_ITEM_MASK_INDEX;
    RTItemDataRef Data = (Serial >> 40) == 0 ? RTRuntimeGetItemDataByIndex(Server->Runtime, (Int32)ItemID) : NULL;
    if (!Data) {
        snprintf(Text, sizeof(Text), "Item %llu nao existe.", (unsigned long long)Serial);
        return GMSendErrorNotice(Server, GM, Text);
    }
    const Char* Refusal = GMItemCheckLevels(Data, Serial);
    if (Refusal) return GMSendErrorNotice(Server, GM, Refusal);

    Bool Stackable = Data->MaxStackSize > 1 && RTItemClientMaxStackSize(Data) > 1;
    UInt64 Limit = Stackable ? MIN(RTItemStackCountLimit(Data), (UInt64)RTItemClientMaxStackSize(Data)) : GM_ITEM_MAX_LOOSE;
    if (Quantity < 1 || Quantity > Limit) {
        snprintf(Text, sizeof(Text), "Quantidade invalida para este item: use de 1 a %llu.", (unsigned long long)Limit);
        return GMSendErrorNotice(Server, GM, Text);
    }

    Int32 Units = Stackable ? 1 : (Int32)Quantity;
    Int32 SlotLimit = GMItemSlotLimit();
    UInt16 Slots[GM_ITEM_MAX_LOOSE];
    Int32 Found = 0;
    for (Int32 SlotIndex = 0; SlotIndex < SlotLimit && Found < Units; SlotIndex++) {
        if (RTInventoryIsSlotEmpty(Server->Runtime, &Character->InventoryInfo, SlotIndex)) Slots[Found++] = (UInt16)SlotIndex;
    }
    if (Found < Units) {
        snprintf(Text, sizeof(Text), "Inventario sem espaco: precisa de %d slot(s) livre(s) e ha %d.", Units, Found);
        return GMSendErrorNotice(Server, GM, Text);
    }

    struct _RTItemSlot NewSlot = { 0 };
    NewSlot.Item.Serial = Serial;
    NewSlot.ItemOptions = Stackable ? RTItemNormalizeOptions(Data, RTItemWithStackCount(Data->ItemType, 0, Quantity)) : ItemOptions;
    NewSlot.ItemDuration.Serial = RTItemDurationWord(31, 0);
    NewSlot.SlotIndex = Slots[0];
    if (!GMItemLog(GM, Target, "add", (Int32)Quantity, NULL, &NewSlot)) {
        return GMSendErrorNotice(Server, GM, "Nao foi possivel gravar o registro. Nada foi criado.");
    }

    Int32 Created = 0;
    for (Int32 Index = 0; Index < Units; Index++) {
        struct _RTItemSlot Slot = NewSlot;
        Slot.SlotIndex = Slots[Index];
        if (!RTInventorySetSlot(Server->Runtime, &Character->InventoryInfo, &Slot)) break;
        Created++;
    }
    if (Created > 0) {
        GMItemMarkChanged(Character);
        GMItemSendSlots(Server, Target, Character, Slots, Created);
    }
    snprintf(Text, sizeof(Text), "Item %u x%llu criado para %s no slot %d.", ItemID,
        (unsigned long long)(Stackable ? (Created ? Quantity : 0) : (UInt64)Created), Target->CharacterName, (Int32)Slots[0] + 1);
    GMSendNotice(Server, GM, Text);
}

static Void GMItemShow(ServerContextRef Server, ClientContextRef GM, ClientContextRef Target, const struct _RTItemSlot* Slot, RTItemDataRef Data) {
    Char Text[230];
    snprintf(Text, sizeof(Text), "%s slot %d: item %u tipo %d, qtd %llu, refino %u, extremo %u, divino %u, opcoes 0x%llX, vinculo %s",
        Target->CharacterName, (Int32)Slot->SlotIndex + 1, Slot->Item.ID & (UInt32)RUNTIME_ITEM_MASK_INDEX, Data->ItemType,
        (unsigned long long)(Data->MaxStackSize > 1 ? RTItemGetStackCount(Data->ItemType, Slot->ItemOptions) : 1),
        (UInt32)Slot->Item.UpgradeLevel, (UInt32)Slot->Item.ExtremeLevel, (UInt32)Slot->Item.DivineLevel,
        (unsigned long long)Slot->ItemOptions,
        Slot->Item.IsCharacterBinding ? "personagem" : Slot->Item.IsAccountBinding ? "conta" : "nenhum");
    GMSendNotice(Server, GM, Text);
}

/* Muda um campo da copia; devolve a mensagem de erro ou NULL */
static const Char* GMItemApplyField(RTItemDataRef Data, struct _RTItemSlot* Slot, const Char* Field, const Char* ValueText) {
    UInt64 Value = 0;
    if (strcasecmp(Field, "vinculo") == 0) {
        Bool Account = strcasecmp(ValueText, "conta") == 0, Personal = strcasecmp(ValueText, "personagem") == 0;
        if (!Account && !Personal && strcasecmp(ValueText, "nenhum") != 0) return "Vinculo: use nenhum, conta ou personagem.";
        Slot->Item.IsAccountBinding = Account;
        Slot->Item.IsCharacterBinding = Personal;
        Slot->Item.IsTradableBinding = 0;
        return NULL;
    }
    if (strcasecmp(Field, "opcoes") == 0) {
        if (!GMItemParseNumber(ValueText, UINT64_MAX, &Value)) return "Opcoes: use um numero ou 0x em hexadecimal.";
        if (Data->MaxStackSize > 1) return "Este item empilha: use o campo qtd.";
        Slot->ItemOptions = Value;
        return NULL;
    }
    if (strcasecmp(Field, "qtd") == 0) {
        if (Data->MaxStackSize <= 1 || !RTItemOptionsAreStackCount(Data, Slot->ItemOptions)) return "Este item nao tem quantidade.";
        if (!GMItemParseNumber(ValueText, RTItemStackCountLimit(Data), &Value) || Value < 1) return "Quantidade fora do limite deste item.";
        Slot->ItemOptions = RTItemWithStackCount(Data->ItemType, Slot->ItemOptions, Value);
        return NULL;
    }

    Bool Refine = strcasecmp(Field, "refino") == 0, Extreme = strcasecmp(Field, "extremo") == 0, Divine = strcasecmp(Field, "divino") == 0;
    if (!Refine && !Extreme && !Divine) return "Campo invalido: use qtd, refino, extremo, divino, opcoes ou vinculo.";
    if (!GMItemIsEquipment(Data)) return "Este campo so vale para equipamento.";
    if (!GMItemParseNumber(ValueText, Refine ? GM_ITEM_MAX_REFINE : Extreme ? GM_ITEM_MAX_EXTREME : GM_ITEM_MAX_DIVINE, &Value)) {
        return Refine ? "Refino: use de 0 a 20." : Extreme ? "Extremo: use de 0 a 10." : "Divino: use de 0 a 15.";
    }
    if (Refine) Slot->Item.UpgradeLevel = Value;
    else if (Extreme) Slot->Item.ExtremeLevel = Value;
    else Slot->Item.DivineLevel = Value;
    return NULL;
}

/* Troca serial, quantidade e opcoes juntos; o item continua sendo o mesmo e as marcas que o painel nao edita ficam como estavam */
static const Char* GMItemApplyAll(RTItemDataRef Data, struct _RTItemSlot* Slot, const Char* SerialText, const Char* QuantityText, const Char* OptionsText) {
    UInt64 Serial = 0, Quantity = 0, ItemOptions = 0;
    if (!GMItemParseNumber(SerialText, UINT64_MAX, &Serial) || !GMItemParseNumber(QuantityText, UINT32_MAX, &Quantity) ||
        !GMItemParseNumber(OptionsText, UINT64_MAX, &ItemOptions)) return kGMItemUsage;
    if (((UInt32)Serial & (UInt32)RUNTIME_ITEM_MASK_INDEX) != (Slot->Item.ID & (UInt32)RUNTIME_ITEM_MASK_INDEX)) {
        return "O item desse slot mudou. Carregue de novo.";
    }
    const Char* Refusal = GMItemCheckLevels(Data, Serial);
    if (Refusal) return Refusal;

    RTItem New = { 0 };
    New.Serial = Serial;
    if (GMItemIsEquipment(Data)) {
        Slot->Item.UpgradeLevel = New.UpgradeLevel;
        Slot->Item.ExtremeLevel = New.ExtremeLevel;
        Slot->Item.DivineLevel = New.DivineLevel;
    }
    Slot->Item.IsAccountBinding = New.IsAccountBinding;
    Slot->Item.IsCharacterBinding = New.IsCharacterBinding;
    if (Data->MaxStackSize <= 1) {
        Slot->ItemOptions = ItemOptions;
    } else if (RTItemOptionsAreStackCount(Data, Slot->ItemOptions)) {
        if (Quantity < 1 || Quantity > RTItemStackCountLimit(Data)) return "Quantidade fora do limite deste item.";
        Slot->ItemOptions = RTItemWithStackCount(Data->ItemType, Slot->ItemOptions, Quantity);
    }
    return NULL;
}

static Void GMItemCommand(ServerContextRef Server, ClientContextRef GM, const Char* Args, UInt16 ArgsLength) {
    if (!Server || !GM || !Args) return;
    RTCharacterRef GMCharacter = RTRuntimeGetCharacter(Server->Runtime, GM->CharacterEntity);
    if (!GMCharacter || !RTCharacterIsGM(GMCharacter)) return;

    Char Buffer[160] = { 0 };
    if (ArgsLength >= sizeof(Buffer)) return GMSendErrorNotice(Server, GM, kGMItemUsage);
    memcpy(Buffer, Args, ArgsLength);
    Char* Words[GM_ITEM_MAX_WORDS] = { 0 };
    Int32 Count = 0;
    char* Cursor = NULL;
    for (Char* Word = strtok_r(Buffer, " \t", &Cursor); Word; Word = strtok_r(NULL, " \t", &Cursor)) {
        if (Count >= GM_ITEM_MAX_WORDS) return GMSendErrorNotice(Server, GM, kGMItemUsage);
        Words[Count++] = Word;
    }
    if (Count < 2) return GMSendErrorNotice(Server, GM, kGMItemUsage);

    Bool Add = strcasecmp(Words[0], "add") == 0, Edit = strcasecmp(Words[0], "edit") == 0;
    Bool Show = strcasecmp(Words[0], "ver") == 0, Delete = strcasecmp(Words[0], "del") == 0;
    /* Do painel: new <serial> <qtd> <opcoes> e set <slot> <serial> <qtd> <opcoes>, com tudo de uma vez */
    Bool New = strcasecmp(Words[0], "new") == 0, Set = strcasecmp(Words[0], "set") == 0;
    /* Palavras antes do nome do jogador */
    Int32 Fixed = Add ? 3 : (Edit || New) ? 4 : Set ? 5 : 2;
    if ((!Add && !Edit && !Show && !Delete && !New && !Set) || ((Edit || New || Set) && Count < Fixed) || Count > Fixed + 1) {
        return GMSendErrorNotice(Server, GM, kGMItemUsage);
    }

    ClientContextRef Target = GM;
    if (Count > Fixed) {
        Target = GMFindLocalClientByName(Server, Words[Fixed]);
        if (!Target) return GMSendErrorNotice(Server, GM, "Jogador nao encontrado online neste canal.");
    }
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Target->CharacterEntity);
    if (!Character) return GMSendErrorNotice(Server, GM, "Jogador indisponivel.");

    UInt64 Number = 0;
    if (Add || New) {
        UInt64 Quantity = 1, ItemOptions = 0;
        if (New && !GMItemParseNumber(Words[3], UINT64_MAX, &ItemOptions)) return GMSendErrorNotice(Server, GM, kGMItemUsage);
        if (!GMItemParseNumber(Words[1], UINT64_MAX, &Number) || Number == 0 ||
            (Count > 2 && !GMItemParseNumber(Words[2], UINT32_MAX, &Quantity))) return GMSendErrorNotice(Server, GM, kGMItemUsage);
        return GMItemAdd(Server, GM, Target, Character, Number, Quantity, ItemOptions);
    }

    if (!GMItemParseNumber(Words[1], RUNTIME_INVENTORY_TOTAL_SIZE, &Number) || Number == 0) {
        return GMSendErrorNotice(Server, GM, "Slot invalido: conte a partir de 1 (a aba 2 comeca no 65).");
    }
    UInt16 SlotIndex = (UInt16)(Number - 1);
    RTItemSlotRef Slot = RTInventoryGetSlot(Server->Runtime, &Character->InventoryInfo, SlotIndex);
    RTItemDataRef Data = Slot ? RTRuntimeGetItemDataByIndex(Server->Runtime, (Int32)Slot->Item.ID) : NULL;
    if (!Slot || !Data) return GMSendErrorNotice(Server, GM, "Nao ha item nesse slot.");
    if (Show) return GMItemShow(Server, GM, Target, Slot, Data);

    const struct _RTItemSlot Before = *Slot;
    if (Delete) {
        if (!GMItemLog(GM, Target, "del", 1, &Before, NULL)) {
            return GMSendErrorNotice(Server, GM, "Nao foi possivel gravar o registro. Nada foi apagado.");
        }
        if (!RTInventoryClearSlot(Server->Runtime, &Character->InventoryInfo, SlotIndex)) return;
        GMItemMarkChanged(Character);
        Char Text[200];
        snprintf(Text, sizeof(Text), "Item %u apagado do slot %d de %s. Ele some da tela quando o jogador entrar de novo.",
            Before.Item.ID & (UInt32)RUNTIME_ITEM_MASK_INDEX, (Int32)SlotIndex + 1, Target->CharacterName);
        return GMSendNotice(Server, GM, Text);
    }

    struct _RTItemSlot After = Before;
    const Char* Error = Set ? GMItemApplyAll(Data, &After, Words[2], Words[3], Words[4]) : GMItemApplyField(Data, &After, Words[2], Words[3]);
    if (Error) return GMSendErrorNotice(Server, GM, Error);
    if (!GMItemLog(GM, Target, "edit", 1, &Before, &After)) {
        return GMSendErrorNotice(Server, GM, "Nao foi possivel gravar o registro. Nada foi mudado.");
    }
    *Slot = After;
    GMItemMarkChanged(Character);
    GMItemSendSlots(Server, Target, Character, &SlotIndex, 1);
    GMItemShow(Server, GM, Target, &After, Data);
}

_Static_assert(sizeof(C2S_DATA_GM_PANEL) == 34, "C2S 4003 must be 34 bytes");
_Static_assert(sizeof(S2C_DATA_GM_PANEL) == 376, "S2C 4003 must be 376 bytes");
_Static_assert(sizeof(S2C_DATA_GM_PANEL_CHARACTER) == 313, "S2C 4004 must be 313 bytes");
_Static_assert(sizeof(S2C_DATA_GM_PANEL_CRAFT) == 1355, "S2C 4005 must be 1355 bytes");

/* As opcoes prontas do item Artesao/Mestre, para o painel mostrar pelo nome */
static Void GMPanelSendCraft(SocketRef Socket, SocketConnectionRef Connection, RTRuntimeRef Runtime, UInt32 ItemID, RTItemDataRef Data) {
    RTDataMasterCraftRef Craft = Runtime->Context ? RTRuntimeDataMasterCraftGet(Runtime->Context, Data->CraftGrade) : NULL;
    S2C_DATA_GM_PANEL_CRAFT* Table = PacketInit(S2C_DATA_GM_PANEL_CRAFT);
    const Int32 Capacity = (Int32)(sizeof(Table->Options) / sizeof(Table->Options[0]));
    const Int32 ForceCapacity = (Int32)(sizeof(Table->Options[0].Codes) / sizeof(Table->Options[0].Codes[0]));
    Table->Command = S2C_GM_PANEL_CRAFT;
    Table->ItemID = ItemID;
    for (Int32 Index = 0; Craft && Index < Craft->MasterCraftOptionCount && Table->Count < Capacity; Index++) {
        RTDataMasterCraftOptionRef Option = &Craft->MasterCraftOptionList[Index];
        if (Option->OptionID < 1 || Option->OptionID > 127) continue;
        S2C_GM_PANEL_CRAFT_OPTION* Entry = &Table->Options[Table->Count++];
        Entry->ID = (UInt8)Option->OptionID;
        Entry->Color = (UInt8)Option->ColorType;
        for (Int32 Force = 0; Force < Option->MasterCraftForceCount && Force < ForceCapacity; Force++) {
            Entry->Codes[Force] = (UInt16)Option->MasterCraftForceList[Force].Code;
            Entry->Values[Force] = (Int16)Option->MasterCraftForceList[Force].Value;
        }
    }
    SocketSend(Socket, Connection, Table);
}

/* Avisa o painel de quais comandos estao ligados: quando ele pergunta e depois de cada comando */
static Void GMPanelSendState(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    if (!Server || !Client || !Client->Connection || !Client->GMPanelReady || !Character || !RTCharacterIsGM(Character)) return;
    S2C_DATA_GM_PANEL* State = PacketInit(S2C_DATA_GM_PANEL);
    State->Command = S2C_GM_PANEL;
    State->Action = GM_PANEL_ACTION_STATE;
    State->GMFlags = Character->GMFlags;
    State->SpeedMultiplier = Client->GMSpeedMultiplier;
    SocketSend(Server->ClientSocket, Client->Connection, State);
}

/* Consulta da janela do GM: nao muda nada, so descreve o item e as opcoes que ele aceita */
CLIENT_PROCEDURE_BINDING(GM_PANEL) {
    if (!Client || !Character || !RTCharacterIsGM(Character) || Packet->Signature.Length != sizeof(*Packet)) return;
    if (!GMRateAllow(&Client->GMPanelRateStart, &Client->GMPanelRateCount, GM_PANEL_MAX_PER_SECOND)) return;
    Client->GMPanelReady = true;

    UInt32 ItemID = Packet->ItemID & (UInt32)RUNTIME_ITEM_MASK_INDEX;
    RTItemSlotRef Slot = NULL;
    if (Packet->Action == GM_PANEL_ACTION_SLOT) {
        Char Name[sizeof(Packet->Player)];
        memcpy(Name, Packet->Player, sizeof(Name));
        Name[sizeof(Name) - 1] = '\0';
        ClientContextRef Target = Name[0] ? GMFindLocalClientByName(Server, Name) : Client;
        RTCharacterRef Owner = Target ? RTRuntimeGetCharacter(Runtime, Target->CharacterEntity) : NULL;
        if (Owner && Packet->SlotIndex < RUNTIME_INVENTORY_TOTAL_SIZE) Slot = RTInventoryGetSlot(Runtime, &Owner->InventoryInfo, Packet->SlotIndex);
        ItemID = Slot ? Slot->Item.ID & (UInt32)RUNTIME_ITEM_MASK_INDEX : 0;
    } else if (Packet->Action == GM_PANEL_ACTION_CHARACTER) {
        Char Name[sizeof(Packet->Player)];
        memcpy(Name, Packet->Player, sizeof(Name));
        Name[sizeof(Name) - 1] = '\0';
        return GMCharacterSendInfo(Server, Client, Name[0] ? GMFindLocalClientByName(Server, Name) : Client);
    } else if (Packet->Action == GM_PANEL_ACTION_STATE) {
        return GMPanelSendState(Server, Client, Character);
    } else if (Packet->Action != GM_PANEL_ACTION_ITEM) {
        return;
    }

    RTItemDataRef Data = ItemID ? RTRuntimeGetItemDataByIndex(Runtime, (Int32)ItemID) : NULL;
    /* Antes da resposta do item: o painel monta as opcoes ao receber a 4003 */
    if (Data && Data->CraftGrade > 0) GMPanelSendCraft(Socket, Connection, Runtime, ItemID, Data);
    S2C_DATA_GM_PANEL* Response = PacketInit(S2C_DATA_GM_PANEL);
    Response->Command = S2C_GM_PANEL;
    Response->Action = Packet->Action;
    Response->SlotIndex = Packet->SlotIndex;
    Response->ItemID = ItemID;
    Response->Found = Data != NULL;
    Response->GMFlags = Character->GMFlags;
    Response->SpeedMultiplier = Client->GMSpeedMultiplier;
    if (Data) {
        Bool Stackable = Data->MaxStackSize > 1 && RTItemClientMaxStackSize(Data) > 1;
        Response->StackLimit = Stackable ? (UInt32)MIN(RTItemStackCountLimit(Data), (UInt64)RTItemClientMaxStackSize(Data)) : 1;
        Response->HasLevels = GMItemIsEquipment(Data);
        Response->Quantity = 1;
        if (Slot) {
            Response->Serial = Slot->Item.Serial;
            Response->ItemOptions = Slot->ItemOptions;
            if (Stackable && RTItemOptionsAreStackCount(Data, Slot->ItemOptions)) {
                Response->Quantity = (UInt32)MAX(1, RTItemGetStackCount(Data->ItemType, Slot->ItemOptions));
            }
        }
        Int32 Positions = Stackable ? 0 : RTItemOptionPositions(Data->ItemID, Data->ItemType, Data->Grade);
        /* Artesao/Mestre: a opcao pronta e, em arma e armadura comuns, os 3 slots */
        Response->Positions = (UInt8)(Data->CraftGrade > 0 && Positions > 0 ? (Positions == 1 ? 4 : 1) : Positions);
        Response->Kind = Positions == 0 ? GM_PANEL_KIND_NONE : Data->CraftGrade > 0 ? GM_PANEL_KIND_CRAFT :
            Positions == 1 ? GM_PANEL_KIND_EQUIPMENT : GM_PANEL_KIND_OPTIONS;
        for (Int32 Index = 1; Positions > 0 && Index <= 15; Index++) {
            S2C_GM_PANEL_OPTION* Option = &Response->Options[Index - 1];
            Int32 SlotValues[3], LevelValues[7];
            Option->Code = (UInt16)RTItemOptionCatalog(Data->ItemID, Data->ItemType, Data->Grade, Index, SlotValues, LevelValues);
            for (Int32 Value = 0; Value < 3; Value++) Option->SlotValues[Value] = (Int16)SlotValues[Value];
            for (Int32 Value = 0; Value < 7; Value++) Option->LevelValues[Value] = (Int16)LevelValues[Value];
        }
    }
    SocketSend(Socket, Connection, Response);
}

Void GMItemsRegister(ServerContextRef Server) {
    if (!Server) return;
    Server->OnGMItemCommand = GMItemCommand;
    Server->OnGMPanelState = GMPanelSendState;
}
