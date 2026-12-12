#include "RequestCraft.h"
#include "ClientProtocol.h"
#include "DatabaseConnection.h"
#include "Server.h"
#include "RuntimeLib/BlessingBeadProfile.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Receitas: cabal_request_system.request_recipe.recipe do request.enc. result_item = "item:opcoes:quantidade" (o cliente le em
   recipe+0x60/+0x68/+0x70), register_item = "ficha:quantidade" (Ficha da Chloe 3836), success_rate em milesimos, time em segundos. */
static struct _RequestCraftRecipe* RequestCraftRecipes;
static Int32 RequestCraftRecipeCount;
static Int32 RequestCraftSeed = 0x5EED;

const struct _RequestCraftRecipe* RequestCraftFindRecipe(UInt32 Code) {
    for (Int32 Index = 0; Index < RequestCraftRecipeCount; Index++) {
        if ((UInt32)RequestCraftRecipes[Index].Code == Code) return &RequestCraftRecipes[Index];
    }
    return NULL;
}

static Int32 RequestCraftParseColon(Archive* Object, Int32 Node, CString Name, UInt64* Values, Int32 Capacity) {
    Char Text[96] = { 0 };
    if (!ParseAttributeString(Object, Node, Name, Text, sizeof(Text))) return 0;
    Int32 Count = 0;
    CString Cursor = Text;
    while (Count < Capacity && *Cursor) {
        Values[Count++] = strtoull(Cursor, &Cursor, 10);
        if (*Cursor != ':') break;
        Cursor += 1;
    }
    return Count;
}

Bool RequestCraftLoadData(CString RuntimeDataPath) {
    Archive Data = { 0 };
    CString FilePath = PathCombineNoAlloc(RuntimeDataPath, "request.enc");
    if (!ArchiveLoadFromFileEncrypted(&Data, FilePath, true)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Request craft data unavailable: path=%s", FilePath);
        return false;
    }

    Int32 Parent = ArchiveNodeGetChildByPath(&Data, -1, "cabal_request_system.request_recipe");
    Int32 Capacity = 0, Skipped = 0;
    for (ArchiveIterator* Iterator = Parent >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Parent, "recipe") : NULL; Iterator;
        Iterator = ArchiveQueryNodeIteratorNext(&Data, Iterator)) Capacity += 1;
    free(RequestCraftRecipes);
    RequestCraftRecipes = Capacity ? calloc(Capacity, sizeof(*RequestCraftRecipes)) : NULL;
    RequestCraftRecipeCount = 0;

    struct _RequestCraftBase {
        Int32 Level;
        Int32 ExpMin;
        Int32 ExpMax;
    } Bases[16] = { 0 };
    Int32 BaseCount = 0;
    Int32 RootNode = ArchiveNodeGetChildByPath(&Data, -1, "cabal_request_system");
    for (ArchiveIterator* BaseIt = RootNode >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, RootNode, "request_base") : NULL;
        BaseIt && BaseCount < 16; BaseIt = ArchiveQueryNodeIteratorNext(&Data, BaseIt)) {
        struct _RequestCraftBase* Base = &Bases[BaseCount];
        if (ParseAttributeInt32(&Data, BaseIt->Index, "request_level", &Base->Level) &&
            ParseAttributeInt32(&Data, BaseIt->Index, "request_exp_min", &Base->ExpMin) &&
            ParseAttributeInt32(&Data, BaseIt->Index, "request_exp_max", &Base->ExpMax)) {
            BaseCount += 1;
        }
    }

    for (ArchiveIterator* Iterator = RequestCraftRecipes ? ArchiveQueryNodeIteratorFirst(&Data, Parent, "recipe") : NULL; Iterator;
        Iterator = ArchiveQueryNodeIteratorNext(&Data, Iterator)) {
        struct _RequestCraftRecipe* Recipe = &RequestCraftRecipes[RequestCraftRecipeCount];
        UInt64 Register[2] = { 0 }, Result[3] = { 0 };
        if (!ParseAttributeInt32(&Data, Iterator->Index, "request_code", &Recipe->Code) ||
            !ParseAttributeInt32(&Data, Iterator->Index, "register_exp", &Recipe->RegisterExp) ||
            !ParseAttributeInt64(&Data, Iterator->Index, "register_cost", &Recipe->RegisterCost) ||
            !ParseAttributeInt32(&Data, Iterator->Index, "success_rate", &Recipe->SuccessRate) ||
            !ParseAttributeInt32(&Data, Iterator->Index, "result_exp", &Recipe->ResultExp) ||
            !ParseAttributeInt32(&Data, Iterator->Index, "time", &Recipe->Time) ||
            RequestCraftParseColon(&Data, Iterator->Index, "result_item", Result, 3) < 1 ||
            Recipe->Code < 0 || Recipe->Code >= 1024 * 8) {
            Skipped += 1;
            continue;
        }
        ParseAttributeInt32(&Data, Iterator->Index, "request_level", &Recipe->Level);
        Int32 TargetLevel = Recipe->Level <= 1 ? 1 : Recipe->Level;
        Recipe->MaxExp = REQUEST_CRAFT_MAX_EXP;
        for (Int32 BaseIndex = 0; BaseIndex < BaseCount; BaseIndex++) {
            if (Bases[BaseIndex].Level == TargetLevel) {
                Int32 Cap = Bases[BaseIndex].ExpMax;
                Recipe->MaxExp = Cap >= REQUEST_CRAFT_MAX_EXP ? REQUEST_CRAFT_MAX_EXP : (Cap + 1);
                break;
            }
        }
        if (Recipe->MaxExp == REQUEST_CRAFT_MAX_EXP && TargetLevel < 10) {
            Recipe->MaxExp = TargetLevel * 1000;
        }
        RequestCraftParseColon(&Data, Iterator->Index, "register_item", Register, 2);
        Recipe->RegisterItemID = (UInt32)Register[0];
        Recipe->RegisterItemCount = (Int32)Register[1];
        Recipe->ResultItem = Result[0];
        Recipe->ResultOptions = Result[1];
        Recipe->ResultCount = Result[2] > 0 ? (Int32)Result[2] : 1;
        Bool ValidMaterials = true;
        for (ArchiveIterator* Material = ArchiveQueryNodeIteratorFirst(&Data, Iterator->Index, "material"); Material;
            Material = ArchiveQueryNodeIteratorNext(&Data, Material)) {
            if (Recipe->MaterialCount >= REQUEST_CRAFT_MAX_MATERIALS) { ValidMaterials = false; break; }
            struct _RequestCraftMaterial* Row = &Recipe->Materials[Recipe->MaterialCount];
            if (!ParseAttributeUInt32(&Data, Material->Index, "request_material_itemindex", &Row->ItemID) ||
                !ParseAttributeUInt64(&Data, Material->Index, "request_material_itemoption", &Row->ItemOption) ||
                !ParseAttributeInt32(&Data, Material->Index, "craft_material_itemcount", &Row->Count) || Row->Count <= 0) {
                ValidMaterials = false;
                break;
            }
            Recipe->MaterialCount += 1;
        }
        if (!ValidMaterials) {
            memset(Recipe, 0, sizeof(*Recipe));
            Skipped += 1;
            continue;
        }
        RequestCraftRecipeCount += 1;
    }
    ArchiveUnload(&Data);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Request craft data ready: recipes=%d skipped=%d", RequestCraftRecipeCount, Skipped);
    return RequestCraftRecipeCount > 0;
}

static Bool RequestCraftFlag(const UInt8* Flags, UInt32 Code) {
    return Code < 1024 * 8 && (Flags[Code / 8] & (1 << (Code % 8)));
}

static Void RequestCraftSetFlag(UInt8* Flags, UInt32 Code, Bool Enabled) {
    if (Code >= 1024 * 8) return;
    if (Enabled) Flags[Code / 8] |= (UInt8)(1 << (Code % 8));
    else Flags[Code / 8] &= (UInt8)~(1 << (Code % 8));
}

/* Receitas base sem custo de registro ja vem registradas por padrao */
static Bool RequestCraftIsRegistered(ClientContextRef Client, const struct _RequestCraftRecipe* Recipe) {
    if (Recipe->RegisterCost <= 0 && Recipe->RegisterItemCount <= 0 && Recipe->RegisterExp <= 0) return true;
    return RequestCraftFlag(Client->RequestCraft.Registered, (UInt32)Recipe->Code);
}

Void RequestCraftFinish(ClientContextRef Client, Int32 SlotIndex) {
    struct _RequestCraftState* State = &Client->RequestCraft;
    const struct _RequestCraftRecipe* Recipe = RequestCraftFindRecipe(State->Slots[SlotIndex].Code);
    Int32 Rate = Recipe ? Recipe->SuccessRate : 0;
    Bool Success = RandomRange(&RequestCraftSeed, 0, 999) < Rate;
    State->Slots[SlotIndex].Status = Success ? REQUEST_CRAFT_STATUS_SUCCESS : REQUEST_CRAFT_STATUS_FAIL;
    State->Slots[SlotIndex].EndTime = 0;
    if (Success && Recipe) {
        UInt32 MaxExp = Recipe->MaxExp > 0 ? (UInt32)Recipe->MaxExp : REQUEST_CRAFT_MAX_EXP;
        if (State->Exp < MaxExp) {
            State->Exp = MIN(REQUEST_CRAFT_MAX_EXP, State->Exp + (UInt32)MAX(0, Recipe->ResultExp));
        }
    }
}

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* RequestCraftConnection;

static Bool RequestCraftConnectionReady(Void) {
    if (RequestCraftConnection && PQstatus(RequestCraftConnection) == CONNECTION_OK) return true;
    if (RequestCraftConnection) { PQfinish(RequestCraftConnection); RequestCraftConnection = NULL; }
    RequestCraftConnection = ServerOptionsConnectDatabase("cabal-request-craft");
    return RequestCraftConnection && PQstatus(RequestCraftConnection) == CONNECTION_OK;
}
#endif

Bool RequestCraftLoad(ClientContextRef Client, Int32 CharacterID) {
    memset(&Client->RequestCraft, 0, sizeof(Client->RequestCraft));
    Client->RequestCraftLoaded = false;
    if (CharacterID <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!RequestCraftConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", CharacterID);
    const char* Params[1] = { Id };
    PGresult* Result = PQexecParams(RequestCraftConnection, "SELECT payload FROM character_request_craft WHERE character_id = $1::int",
        1, NULL, Params, NULL, NULL, 1);
    if (!Result || PQresultStatus(Result) != PGRES_TUPLES_OK) { PQclear(Result); return false; }
    if (PQntuples(Result) == 1) {
        Int32 Length = PQgetlength(Result, 0, 0);
        if (Length == (Int32)sizeof(Client->RequestCraft)) memcpy(&Client->RequestCraft, PQgetvalue(Result, 0, 0), Length);
        else LogMessageFormat(LOG_LEVEL_ERROR, "Request craft payload invalid: character=%d length=%d", CharacterID, Length);
    }
    PQclear(Result);
    Client->RequestCraftLoaded = true;
    /* Garante que todas as receitas base (nivel 0 e amizade 0) ou sem custo de registro fiquem marcadas */
    for (Int32 Index = 0; Index < RequestCraftRecipeCount; Index++) {
        const struct _RequestCraftRecipe* Recipe = &RequestCraftRecipes[Index];
        if ((Recipe->Level <= 0 && Recipe->RegisterExp <= 0) ||
            (Recipe->RegisterCost <= 0 && Recipe->RegisterItemCount <= 0)) {
            RequestCraftSetFlag(Client->RequestCraft.Registered, (UInt32)Recipe->Code, true);
        }
    }
    /* Pedidos que venceram com o personagem fora: o resultado ja aparece na lista do login */
    Timestamp Now = GetTimestamp();
    Bool Changed = false;
    for (Int32 Index = 0; Index < REQUEST_CRAFT_MAX_SLOTS; Index++) {
        if (Client->RequestCraft.Slots[Index].Status != REQUEST_CRAFT_STATUS_IN_PROGRESS ||
            Client->RequestCraft.Slots[Index].EndTime > (Int64)Now) continue;
        RequestCraftFinish(Client, Index);
        Changed = true;
    }
    if (Changed) RequestCraftSave(Client);
    return true;
#else
    return false;
#endif
}

Bool RequestCraftSave(ClientContextRef Client) {
    if (!Client || !Client->RequestCraftLoaded || Client->CharacterDatabaseID <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!RequestCraftConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", Client->CharacterDatabaseID);
    const char* Params[2] = { Id, (const char*)&Client->RequestCraft };
    int Lengths[2] = { 0, (int)sizeof(Client->RequestCraft) };
    int Formats[2] = { 0, 1 };
    PGresult* Result = PQexecParams(RequestCraftConnection,
        "INSERT INTO character_request_craft (character_id, payload) VALUES ($1::int, $2::bytea) "
        "ON CONFLICT (character_id) DO UPDATE SET payload = EXCLUDED.payload, updated_at = CURRENT_TIMESTAMP",
        2, NULL, Params, Lengths, Formats, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    if (!Ok) LogMessageFormat(LOG_LEVEL_ERROR, "Request craft save failed: character=%d %s", Client->CharacterDatabaseID,
        Result ? PQresultErrorMessage(Result) : "");
    PQclear(Result);
    return Ok;
#else
    return false;
#endif
}

#pragma pack(push, 1)
struct _RequestCraftLoginSlot {
    UInt8 SlotIndex;
    UInt32 Code;
    Int64 Remaining;
    UInt8 Status;
};
#pragma pack(pop)
_Static_assert(sizeof(struct _RequestCraftLoginSlot) == 14, "registro do Pedido no login: 14 bytes");

Int32 RequestCraftAppendSlots(ClientContextRef Client) {
    Int32 Count = 0;
    Timestamp Now = GetTimestamp();
    for (Int32 Index = 0; Index < REQUEST_CRAFT_MAX_SLOTS; Index++) {
        if (Client->RequestCraft.Slots[Index].Status == REQUEST_CRAFT_STATUS_FREE) continue;
        struct _RequestCraftLoginSlot* Row = PacketAppendStruct(struct _RequestCraftLoginSlot);
        Row->SlotIndex = (UInt8)Index;
        Row->Code = Client->RequestCraft.Slots[Index].Code;
        Row->Remaining = MAX(0, Client->RequestCraft.Slots[Index].EndTime - (Int64)Now);
        Row->Status = Client->RequestCraft.Slots[Index].Status;
        Count += 1;
    }
    return Count;
}

Void RequestCraftWriteInitialize(ClientContextRef Client, UInt8 *Frame, Int32 SlotRecords) {
    struct _RequestCraftState* State = &Client->RequestCraft;
    Frame[0x193B] = (UInt8)SlotRecords;
    memcpy(Frame + 0x193C, &State->Exp, 4);

    UInt8 RegisteredBitmap[1024];
    memcpy(RegisteredBitmap, State->Registered, 1024);
    for (Int32 Index = 0; Index < RequestCraftRecipeCount; Index++) {
        const struct _RequestCraftRecipe* R = &RequestCraftRecipes[Index];
        if (R->RegisterCost <= 0 && R->RegisterItemCount <= 0 && R->RegisterExp <= 0) {
            RequestCraftSetFlag(RegisteredBitmap, (UInt32)R->Code, true);
        }
    }
    memcpy(Frame + 0x1940, RegisteredBitmap, 1024);
    memcpy(Frame + 0x1D40, &State->SortingOrder, 4);
    memcpy(Frame + 0x1D44, State->Favorite, 1024);
}

Int32 RequestCraftSlotLimit(RTCharacterRef Character) {
    Int32 Extra = Character ? (Int32)Character->PremiumRequestAmitySlots : 0;
    Timestamp Now = GetTimestamp();
    for (UInt32 Index = 0; Character && Index < Character->BlessingBeadCount && Index < RUNTIME_CHARACTER_MAX_BLESSING_BEADS; Index++) {
        const RTActiveBlessingBead* Bead = &Character->BlessingBeads[Index];
        if (Bead->ExpiredAt <= Now) continue;
        const struct _RTBlessingBeadProfile* Profile = RTBlessingBeadProfileGet(Bead->BeadID, Bead->ItemID);
        if (Profile) Extra += (Int32)Profile->RequestAmitySlots;
    }
    return MIN(REQUEST_CRAFT_MAX_SLOTS, REQUEST_CRAFT_BASE_SLOTS + Extra);
}

Void RequestCraftSetFavorite(ClientContextRef Client, UInt32 RequestCode, Bool Enabled) {
    if (!Client || !Client->RequestCraftLoaded) return;
    if (RequestCode == REQUEST_CRAFT_SORTING_CODE) Client->RequestCraft.SortingOrder = Enabled ? 1 : 0;
    else RequestCraftSetFlag(Client->RequestCraft.Favorite, RequestCode, Enabled);
    RequestCraftSave(Client);
}

/* A client line selects a slot and a quantity. Validate the complete payment before touching inventory. */
static Bool RequestCraftConsumeMaterials(RTRuntimeRef Runtime, RTCharacterRef Character, const struct _RequestCraftRecipe* Recipe,
    UInt32 Count, const C2S_DATA_REQUEST_CRAFT_MATERIAL* Lines) {
    if (Count > RUNTIME_INVENTORY_TOTAL_SIZE || (Count && !Lines)) return false;
    UInt64 Have[REQUEST_CRAFT_MAX_MATERIALS] = { 0 };
    Bool Seen[RUNTIME_INVENTORY_TOTAL_SIZE] = { 0 };
    Bool Remove[RUNTIME_INVENTORY_TOTAL_SIZE];
    UInt64 NewOptions[RUNTIME_INVENTORY_TOTAL_SIZE];
    Int64 Now = time(NULL);
    for (UInt32 Index = 0; Index < Count; Index++) {
        UInt32 SlotIndex = Lines[Index].InventorySlotIndex;
        UInt32 Required = Lines[Index].Count;
        if (SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE || Seen[SlotIndex] || !Required) return false;
        Seen[SlotIndex] = true;
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)SlotIndex);
        if (!Slot || RTItemDurationIsExpired(Slot->ItemDuration, Now)) return false;
        RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
        if (!Data) return false;
        UInt64 Mask = Data->MaxStackSize > 1 ? RTItemStackCountMask(Data->ItemType) : 0;
        UInt64 Metadata = Slot->ItemOptions & ~Mask;
        UInt64 Stack = Mask ? MAX(1, Slot->ItemOptions & Mask) : 1;
        if (Required > Stack) return false;
        UInt64 ItemOption = Mask == 0x7f ? Metadata >> 7 : Mask == 0xffff ? Metadata >> 16 : Metadata;
        Int32 Material = -1;
        for (Int32 M = 0; M < Recipe->MaterialCount; M++) {
            const struct _RequestCraftMaterial* Wanted = &Recipe->Materials[M];
            if ((Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX) != (Wanted->ItemID & RUNTIME_ITEM_MASK_INDEX) ||
                (Wanted->ItemOption && ItemOption && Wanted->ItemOption != ItemOption)) continue;
            Material = M;
            break;
        }
        if (Material < 0) return false;
        Have[Material] += Required;
        Remove[Index] = Stack == Required;
        NewOptions[Index] = Metadata | (Stack - Required);
    }
    for (Int32 M = 0; M < Recipe->MaterialCount; M++) {
        if (Have[M] != (UInt64)Recipe->Materials[M].Count) return false;
    }
    for (UInt32 Index = 0; Index < Count; Index++) {
        Int32 SlotIndex = (Int32)Lines[Index].InventorySlotIndex;
        if (Remove[Index]) RTInventoryClearSlot(Runtime, &Character->InventoryInfo, SlotIndex);
        else RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex)->ItemOptions = NewOptions[Index];
    }
    return true;
}

Bool RequestCraftRegister(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character, UInt32 Code, UInt32 Count,
    const C2S_DATA_REQUEST_CRAFT_MATERIAL* Lines, const char** Reason) {
    const struct _RequestCraftRecipe* Recipe = RequestCraftFindRecipe(Code);
    if (!Recipe) { *Reason = "unknown_recipe"; return false; }
    if (RequestCraftIsRegistered(Client, Recipe)) {
        // If already registered, succeed idempotently so the client UI unlocks without failing
        return true;
    }
    if ((Int32)Client->RequestCraft.Exp < Recipe->RegisterExp) { *Reason = "amity"; return false; }
    if (Count == 0) {
        if (Recipe->RegisterCost <= 0 && Recipe->RegisterItemCount > 0) { *Reason = "token_required"; return false; }
        UInt64* Alz = &Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
        if ((Int64)*Alz < Recipe->RegisterCost) { *Reason = "alz"; return false; }
        *Alz -= (UInt64)Recipe->RegisterCost;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    } else {
        if (Recipe->RegisterItemCount <= 0) { *Reason = "no_token_cost"; return false; }
        struct _RequestCraftRecipe Token = { 0 };
        Token.MaterialCount = 1;
        Token.Materials[0].ItemID = Recipe->RegisterItemID;
        Token.Materials[0].Count = Recipe->RegisterItemCount;
        if (!RequestCraftConsumeMaterials(Runtime, Character, &Token, Count, Lines)) { *Reason = "tokens"; return false; }
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    }
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    RequestCraftSetFlag(Client->RequestCraft.Registered, Code, true);
    RequestCraftSave(Client);
    return true;
}

Bool RequestCraftStart(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character, UInt32 Code, UInt8 SlotIndex,
    UInt32 Count, const C2S_DATA_REQUEST_CRAFT_MATERIAL* Lines, const char** Reason) {
    const struct _RequestCraftRecipe* Recipe = RequestCraftFindRecipe(Code);
    if (!Recipe) { *Reason = "unknown_recipe"; return false; }
    if (SlotIndex >= RequestCraftSlotLimit(Character)) { *Reason = "slot_locked"; return false; }
    if (Client->RequestCraft.Slots[SlotIndex].Status != REQUEST_CRAFT_STATUS_FREE) { *Reason = "slot_busy"; return false; }
    if (!RequestCraftIsRegistered(Client, Recipe)) { *Reason = "not_registered"; return false; }
    if ((Int32)Client->RequestCraft.Exp < Recipe->RegisterExp) { *Reason = "amity"; return false; }
    if (!RequestCraftConsumeMaterials(Runtime, Character, Recipe, Count, Lines)) { *Reason = "materials"; return false; }
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    Client->RequestCraft.Slots[SlotIndex].Status = REQUEST_CRAFT_STATUS_IN_PROGRESS;
    Client->RequestCraft.Slots[SlotIndex].Code = Code;
    Client->RequestCraft.Slots[SlotIndex].EndTime = (Int64)GetTimestamp() + MAX(0, Recipe->Time);
    RequestCraftSave(Client);
    return true;
}

/* Retirar: sucesso entrega o item no slot que o cliente escolheu (ele mesmo poe o item na tela); falha so libera o slot */
Bool RequestCraftEnd(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character, UInt8 SlotIndex,
    UInt32 InventorySlotIndex, const char** Reason) {
    if (SlotIndex >= REQUEST_CRAFT_MAX_SLOTS) { *Reason = "slot"; return false; }
    UInt8 Status = Client->RequestCraft.Slots[SlotIndex].Status;
    if (Status != REQUEST_CRAFT_STATUS_SUCCESS && Status != REQUEST_CRAFT_STATUS_FAIL) { *Reason = "not_finished"; return false; }
    if (Status == REQUEST_CRAFT_STATUS_SUCCESS) {
        const struct _RequestCraftRecipe* Recipe = RequestCraftFindRecipe(Client->RequestCraft.Slots[SlotIndex].Code);
        if (!Recipe) { *Reason = "unknown_recipe"; return false; }
        struct _RTItemSlot Slot = { 0 };
        Slot.Item.Serial = Recipe->ResultItem;
        Slot.ItemOptions = Recipe->ResultOptions;
        RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Slot.Item.ID);
        if (!Data) { *Reason = "unknown_item"; return false; }
        if (Data->MaxStackSize > 1 && Recipe->ResultCount > 1) {
            Slot.ItemOptions = (UInt64)MIN((Int64)Data->MaxStackSize, MAX(1, (Int64)Slot.ItemOptions) * Recipe->ResultCount);
        }
        Slot.SlotIndex = (UInt16)InventorySlotIndex;
        if (InventorySlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE || RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)InventorySlotIndex)) {
            *Reason = "inventory_slot";
            return false;
        }
        if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Slot)) { *Reason = "inventory"; return false; }
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    }
    memset(&Client->RequestCraft.Slots[SlotIndex], 0, sizeof(Client->RequestCraft.Slots[SlotIndex]));
    RequestCraftSave(Client);
    return true;
}

Void RequestCraftUpdateAll(ServerContextRef Server) {
    static Timestamp LastCheck;
    Timestamp Tick = GetMonotonicMilliseconds();
    if (Tick - LastCheck < 1000 || !Server || !Server->ClientSocket) return;
    LastCheck = Tick;
    Timestamp Now = GetTimestamp();
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index += 1) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client || !Client->RequestCraftLoaded || Client->CharacterEntity.Serial == 0) continue;
        Bool Changed = false;
        for (Int32 SlotIndex = 0; SlotIndex < REQUEST_CRAFT_MAX_SLOTS; SlotIndex++) {
            if (Client->RequestCraft.Slots[SlotIndex].Status != REQUEST_CRAFT_STATUS_IN_PROGRESS ||
                Client->RequestCraft.Slots[SlotIndex].EndTime > (Int64)Now) continue;
            RequestCraftFinish(Client, SlotIndex);
            Changed = true;
            S2C_DATA_NFY_REQUEST_CRAFT_UPDATE* Notification = PacketInit(S2C_DATA_NFY_REQUEST_CRAFT_UPDATE);
            Notification->Command = S2C_NFY_REQUEST_CRAFT_UPDATE;
            Notification->CharacterIndex = Client->CharacterIndex;
            Notification->RequestSlotIndex = (UInt8)SlotIndex;
            Notification->RequestCode = Client->RequestCraft.Slots[SlotIndex].Code;
            Notification->Exp = Client->RequestCraft.Exp;
            Notification->Success = Client->RequestCraft.Slots[SlotIndex].Status == REQUEST_CRAFT_STATUS_SUCCESS ? 1 : 0;
            SocketSend(Server->ClientSocket, Connection, Notification);
            LogMessageFormat(LOG_LEVEL_CONNECTION, "REQUEST CRAFT done: character=%d slot=%d recipe=%u success=%u amity=%u",
                Client->CharacterDatabaseID, SlotIndex, Notification->RequestCode, (UInt32)Notification->Success, Notification->Exp);
        }
        if (Changed) RequestCraftSave(Client);
    }
}
