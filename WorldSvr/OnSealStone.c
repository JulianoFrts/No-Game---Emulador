#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include <RuntimeLib/Inventory.h>
#include <RuntimeLib/SealStone.h>

_Static_assert(sizeof(C2S_DATA_DIVINE_SEAL) == 14 && sizeof(C2S_DATA_CHAOS_SEAL) == 14, "C2S 2768 / 2787");
_Static_assert(sizeof(C2S_DATA_EXTREME_SEAL) == 18, "C2S 2769");
_Static_assert(sizeof(S2C_DATA_DIVINE_SEAL) == 15 && sizeof(S2C_DATA_CHAOS_SEAL) == 15, "S2C 2768 / 2787");
_Static_assert(sizeof(S2C_DATA_EXTREME_SEAL) == 18, "S2C 2769");

static Int32 SealStoneRequest(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character, const Char* Name, Int32 StoneType,
    Int32 TargetSlotIndex, Int32 StoneSlotIndex, UInt64* Options) {
    const Int32 Result = RTSealStoneUse(Runtime, Character, StoneType, TargetSlotIndex, StoneSlotIndex, Options);
    if (Result == RUNTIME_SEAL_RESULT_SEALED || Result == RUNTIME_SEAL_RESULT_RELEASED) {
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    }
    RTItemSlotRef Target = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, TargetSlotIndex);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "%s: character=%d target_slot=%d stone_slot=%d item=%llu options=%llu result=%d", Name,
        Client->CharacterDatabaseID, TargetSlotIndex, StoneSlotIndex, Target ? (unsigned long long)Target->Item.Serial : 0ULL,
        (unsigned long long)*Options, Result);
    return Result;
}

/* Cliente 0x1408CB1A0: 1 = selado, 2 = devolvido, 0 = "falhou ao usar", 8 = precisa do nivel 1, 9 = so no nivel 0, 10 = item que
   nao aceita, 13 = tipo errado, 14 = grau errado */
CLIENT_PROCEDURE_BINDING(DIVINE_SEAL) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);
    Int32 Result = RUNTIME_SEAL_RESULT_ERROR;
    UInt64 Options = 0;
    if (Packet->Signature.Length == sizeof(*Packet)) {
        Result = SealStoneRequest(Runtime, Client, Character, "DIVINE_SEAL", RUNTIME_ITEM_TYPE_DIVINE_SEAL_STONE,
            Packet->TargetSlotIndex, Packet->StoneSlotIndex, &Options);
    }

    S2C_DATA_DIVINE_SEAL* Response = PacketInit(S2C_DATA_DIVINE_SEAL);
    Response->Command = S2C_DIVINE_SEAL;
    Response->Options = Options;
    switch (Result) {
    case RUNTIME_SEAL_RESULT_SEALED: Response->Result = 1; break;
    case RUNTIME_SEAL_RESULT_RELEASED: Response->Result = 2; break;
    case RUNTIME_SEAL_RESULT_NO_LEVEL: Response->Result = 8; break;
    case RUNTIME_SEAL_RESULT_LEVEL_NOT_ZERO: Response->Result = 9; break;
    case RUNTIME_SEAL_RESULT_WRONG_CATEGORY: Response->Result = 13; break;
    case RUNTIME_SEAL_RESULT_WRONG_GRADE: Response->Result = 14; break;
    case RUNTIME_SEAL_RESULT_ERROR: Response->Result = 0; break;
    default: Response->Result = 10; break;
    }
    SocketSend(Socket, Connection, Response);
}

/* Cliente 0x1408CB674: 0 = selado, 1 = devolvido, 2 = "falhou ao usar", 5 = passa do maximo da peca, 7 = item que nao aceita,
   11 = categoria diferente, 12 = item com prazo */
CLIENT_PROCEDURE_BINDING(EXTREME_SEAL) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);
    Int32 Result = RUNTIME_SEAL_RESULT_ERROR;
    UInt64 Options = 0;
    if (Packet->Signature.Length == sizeof(*Packet)) {
        Result = SealStoneRequest(Runtime, Client, Character, "EXTREME_SEAL", RUNTIME_ITEM_TYPE_EXTREME_SEAL_STONE,
            Packet->TargetSlotIndex, Packet->StoneSlotIndex, &Options);
    }

    S2C_DATA_EXTREME_SEAL* Response = PacketInit(S2C_DATA_EXTREME_SEAL);
    Response->Command = S2C_EXTREME_SEAL;
    Response->Options = Options;
    switch (Result) {
    case RUNTIME_SEAL_RESULT_SEALED: Response->Result = 0; break;
    case RUNTIME_SEAL_RESULT_RELEASED: Response->Result = 1; break;
    case RUNTIME_SEAL_RESULT_ERROR: Response->Result = 2; break;
    case RUNTIME_SEAL_RESULT_LEVEL_LIMIT: Response->Result = 5; break;
    case RUNTIME_SEAL_RESULT_WRONG_CATEGORY: Response->Result = 11; break;
    case RUNTIME_SEAL_RESULT_PERIODIC: Response->Result = 12; break;
    default: Response->Result = 7; break;
    }
    SocketSend(Socket, Connection, Response);
}

/* Cliente 0x1408C8EA4: 1 = selado, 2 = devolvido, 0 = "falhou ao usar" (nao ha mensagem propria para cada recusa) */
CLIENT_PROCEDURE_BINDING(CHAOS_SEAL) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);
    Int32 Result = RUNTIME_SEAL_RESULT_ERROR;
    UInt64 Options = 0;
    if (Packet->Signature.Length == sizeof(*Packet)) {
        Result = SealStoneRequest(Runtime, Client, Character, "CHAOS_SEAL", RUNTIME_ITEM_TYPE_CHAOS_SEAL_STONE,
            Packet->TargetSlotIndex, Packet->StoneSlotIndex, &Options);
    }

    S2C_DATA_CHAOS_SEAL* Response = PacketInit(S2C_DATA_CHAOS_SEAL);
    Response->Command = S2C_CHAOS_SEAL;
    Response->Options = Options;
    Response->Result = Result == RUNTIME_SEAL_RESULT_SEALED ? 1 : Result == RUNTIME_SEAL_RESULT_RELEASED ? 2 : 0;
    SocketSend(Socket, Connection, Response);
}
