#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "CharacterNation.h"
#include "Notification.h"
#include "Server.h"

/* Nacao (C2S/S2C 356, aviso 357). No jogo so Capella (1) ou Procyon (2); GM (3) e Sem Nacao (0) so pelo editor.
   - Janela do oficial Morison (Porto Lux): primeira escolha, a partir do nivel 52, sem custo.
   - Item de troca (tipo 170): ja ter nacao, 10.000.000 de Alz e o item; passa para a outra nacao. */

#define NATION_CHANGE_FEE 10000000ULL
#define NATION_MIN_LEVEL 52
#define NATION_RESULT_OK 0
#define NATION_RESULT_NO_ALZ 1
#define NATION_RESULT_FAILED 2

static Void NationReply(SocketRef Socket, SocketConnectionRef Connection, UInt8 Result, UInt8 Nation, UInt64 AlzSpent) {
    S2C_DATA_NATION_CHANGE* Response = PacketInit(S2C_DATA_NATION_CHANGE);
    Response->Command = S2C_NATION_CHANGE;
    Response->Result = Result;
    Response->Nation = Nation;
    Response->AlzSpent = AlzSpent;
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(NATION_CHANGE) {
    if (!Client || !Character) return SocketDisconnect(Socket, Connection);
    UInt8 Current = Character->Nation;
    UInt8 Target = 0;
    UInt64 AlzSpent = 0;
    const char *Reason = NULL;
    RTItemSlotRef ItemSlot = NULL;

    if (Packet->UseItem == 0) {
        if (Current != 0) Reason = "already_has_nation";
        else if (Packet->Nation != 1 && Packet->Nation != 2) Reason = "invalid_nation";
        else if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < NATION_MIN_LEVEL) Reason = "level";
        else Target = Packet->Nation;
    } else {
        ItemSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)Packet->InventorySlotIndex);
        RTItemDataRef ItemData = ItemSlot ? RTRuntimeGetItemDataByIndex(Runtime, ItemSlot->Item.ID) : NULL;
        if (Current != 1 && Current != 2) Reason = "no_nation";
        else if (!ItemData || ItemData->ItemType != RUNTIME_ITEM_TYPE_NATION_CHANGE_ITEM) Reason = "item";
        else if (Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < NATION_CHANGE_FEE) {
            LogMessageFormat(LOG_LEVEL_ERROR, "NATION change refused: character=%d reason=alz", Client->CharacterDatabaseID);
            return NationReply(Socket, Connection, NATION_RESULT_NO_ALZ, Current, 0);
        }
        else { Target = (Current == 1) ? 2 : 1; AlzSpent = NATION_CHANGE_FEE; }
    }

    if (!Reason && !ServerSaveCharacterNation(Client->CharacterDatabaseID, Target)) Reason = "database";
    if (Reason) {
        LogMessageFormat(LOG_LEVEL_ERROR, "NATION change refused: character=%d reason=%s current=%u requested=%u item=%u",
            Client->CharacterDatabaseID, Reason, (UInt32)Current, (UInt32)Packet->Nation, Packet->UseItem);
        return NationReply(Socket, Connection, NATION_RESULT_FAILED, Current, 0);
    }

    if (ItemSlot) {
        // Item empilhado perde 1; o ultimo some do slot
        if (ItemSlot->ItemOptions > 1) ItemSlot->ItemOptions -= 1;
        else RTInventoryClearSlot(Runtime, &Character->InventoryInfo, ItemSlot->SlotIndex);
        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= AlzSpent;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    }
    Character->Nation = Target;
    NationReply(Socket, Connection, NATION_RESULT_OK, Target, AlzSpent);

    // Quem esta por perto ve a nova nacao (o proprio cliente ja trocou pela resposta)
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (World) {
        S2C_DATA_NFY_NATION_CHANGE* Notification = PacketInit(S2C_DATA_NFY_NATION_CHANGE);
        Notification->Command = S2C_NFY_NATION_CHANGE;
        Notification->CharacterIndex = Character->CharacterIndex;
        Notification->Nation = Target;
        BroadcastVisibleToWorld(Server, World, Character->ID, Character, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Notification);
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION change: character=%d from=%u to=%u item=%u alz=%llu", Client->CharacterDatabaseID,
        (UInt32)Current, (UInt32)Target, Packet->UseItem, (unsigned long long)AlzSpent);
}
