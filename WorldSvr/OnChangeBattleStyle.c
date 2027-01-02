#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "AbilityState.h"
#include "BattleMode.h"
#include "ComboMode.h"
#include "Notification.h"
#include "Server.h"
#include <RuntimeLib/ClassChange.h>
#include <RuntimeLib/Inventory.h>

_Static_assert(sizeof(C2S_DATA_CHANGE_BATTLE_STYLE) == 16, "C2S 2645");
_Static_assert(sizeof(S2C_DATA_CHANGE_BATTLE_STYLE) == 10, "S2C 2645");

static Void ChangeBattleStyleNotice(ServerContextRef Server, ClientContextRef Client, const Char* Text) {
    const UInt16 SenderLength = 0, MessageLength = (UInt16)strlen(Text);
    S2C_DATA_NFY_SYSTEM_CHAT* Chat = PacketInit(S2C_DATA_NFY_SYSTEM_CHAT);
    Chat->Command = S2C_NFY_SYSTEM_CHAT;
    Chat->PayloadLength = (UInt16)(sizeof(SenderLength) + sizeof(MessageLength) + MessageLength);
    PacketAppendMemoryCopy(&SenderLength, sizeof(SenderLength));
    PacketAppendMemoryCopy(&MessageLength, sizeof(MessageLength));
    PacketAppendMemoryCopy(Text, MessageLength);
    SocketSend(Server->ClientSocket, Client->Connection, Chat);
}

#define CHANGE_BATTLE_STYLE_ALZ 80000000ULL
#define CHANGE_BATTLE_STYLE_HOLY_WATER 33556371
#define CHANGE_BATTLE_STYLE_WING_LEVEL 130 /* ForceWing.enc, nivel minimo para usar a Agua Sagrada */

/* Entrega da classe nova: um correio so, que ja esta na caixa quando o jogador entra de novo */
static Bool ChangeBattleStyleSendItems(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character, Int32 BattleStyleIndex) {
    /* O correio leva ate 4 anexos: os da classe e a Agua Sagrada */
    Int32 Items[RUNTIME_CLASS_CHANGE_ITEM_COUNT + 1] = { 0 };
    struct _RTItemSlot Slots[RUNTIME_CLASS_CHANGE_ITEM_COUNT + 1];
    memset(Slots, 0, sizeof(Slots));
    Int32 Count = RTClassChangeItems(BattleStyleIndex, Items);
    /* Quem ainda nao liberou a Asa Arcana recebe o item que a libera; quem ja tem continua com ela */
    if (Character->ForceWingInfo.Info.Grade == 0 &&
        Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level >= CHANGE_BATTLE_STYLE_WING_LEVEL) {
        Items[Count++] = CHANGE_BATTLE_STYLE_HOLY_WATER;
    }
    for (Int32 Index = 0; Index < Count; Index++) {
        if (!RTRuntimeGetItemDataByIndex(Runtime, Items[Index])) return false;
        Slots[Index].Item.ID = (UInt32)Items[Index];
    }
    return ServerSendSystemMail(MAIL_KIND_BATTLE_STYLE, "Sistema", Client->CharacterName, "Estilo de Luta",
        "Itens do novo Estilo de Luta: livros de tecnica, caixas de SIGMetal (20 dias) e 80.000.000 de Alz.",
        CHANGE_BATTLE_STYLE_ALZ, Slots, Count);
}

/* Devolve o motivo da recusa; NULL = trocou */
static const Char* ChangeBattleStyle(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 SlotIndex, Int32 NewStyle) {
    RTRuntimeRef Runtime = Server->Runtime;
    RTItemSlotRef Kit = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex);
    RTItemDataRef KitData = Kit ? RTRuntimeGetItemDataByIndex(Runtime, Kit->Item.ID) : NULL;
    if (!KitData || KitData->ItemType != RUNTIME_ITEM_TYPE_BATTLE_STLYE_CHANGE_KIT) return "Este item nao muda o estilo de luta";
    const Char* Refusal = RTClassChangeRefusal(Character, KitData->ItemID, NewStyle);
    if (Refusal) return Refusal;

    const Int32 OldStyle = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
    const struct _RuntimeDataCharacterTemplate* Templates = Server->RuntimeData->CharacterTemplate;
    if (Templates[NewStyle - 1].BattleStyleIndex != NewStyle || Templates[NewStyle - 1].SkillSlots.Count < 1 ||
        !RTRuntimeDataCharacterInitStatGet(Runtime->Context, OldStyle) || !RTRuntimeDataCharacterInitStatGet(Runtime->Context, NewStyle)) {
        return "Faltam dados deste estilo de luta no servidor";
    }

    /* Runas e correio vao ao banco antes: se um falhar, o personagem e o kit continuam como estavam */
    struct _RTCharacterSoulAbilityInfo Previous = Character->SoulAbilityInfo, Next;
    const Int32 Runes = RTClassChangeAbilities(&Previous, NewStyle, &Next);
    if (Runes > 0 && !AbilityStateSave(Client->CharacterDatabaseID, &Next)) return "Nao foi possivel gravar as runas. Tente de novo";
    if (!ChangeBattleStyleSendItems(Runtime, Client, Character, NewStyle)) {
        if (Runes > 0 && !AbilityStateSave(Client->CharacterDatabaseID, &Previous)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "BATTLE STYLE rune rollback failed: character=%d", Client->CharacterDatabaseID);
        }
        return "Nao foi possivel enviar os itens por correio. Tente de novo";
    }

    Character->SoulAbilityInfo = Next;
    if (Kit->ItemOptions > 1) Kit->ItemOptions -= 1;
    else RTInventoryClearSlot(Runtime, &Character->InventoryInfo, SlotIndex);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    /* Modo de Batalha, Aura e Combo da classe antiga acabam aqui: o efeito nao pode ir junto para o proximo login */
    BattleModeCancelAll(Runtime, Character, GetMonotonicMilliseconds());
    ComboModeEnd(Character);
    /* Os dados foram conferidos acima: daqui em diante nao ha recusa */
    RTClassChangeApply(Runtime, Character, NewStyle, &Templates[OldStyle - 1].SkillSlots, &Templates[NewStyle - 1].SkillSlots);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "BATTLE STYLE changed: character=%d %d->%d runes=%d skills=%u skill_points=%u stat_points=%u",
        Client->CharacterDatabaseID, OldStyle, NewStyle, Runes, Character->SkillSlotInfo.Count, (UInt32)Character->Info.Skill.Point,
        (UInt32)Character->Info.Stat[RUNTIME_CHARACTER_STAT_PNT]);
    return NULL;
}

CLIENT_PROCEDURE_BINDING(CHANGE_BATTLE_STYLE) {
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) return SocketDisconnect(Socket, Connection);
    const Char* Refusal = ChangeBattleStyle(Server, Client, Character, Packet->InventorySlotIndex, Packet->BattleStyleIndex);
    if (Refusal) {
        LogMessageFormat(LOG_LEVEL_ERROR, "BATTLE STYLE refused: character=%d slot=%u style=%d reason=%s", Client->CharacterDatabaseID,
            (UInt32)Packet->InventorySlotIndex, Packet->BattleStyleIndex, Refusal);
        ChangeBattleStyleNotice(Server, Client, Refusal);
    }
    S2C_DATA_CHANGE_BATTLE_STYLE* Response = PacketInit(S2C_DATA_CHANGE_BATTLE_STYLE);
    Response->Command = S2C_CHANGE_BATTLE_STYLE;
    Response->Result = Refusal ? 1 : 0;
    SocketSend(Socket, Connection, Response);
}
