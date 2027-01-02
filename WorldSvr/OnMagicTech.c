#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Server.h"
#include <RuntimeLib/MagicTech.h>

static Int32 MagicTechNextSeed(RTCharacterRef Character) {
    return (Int32)(GetMonotonicMilliseconds() ^ (UInt64)(UInt32)Character->CharacterIndex ^ ((UInt64)(UInt32)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ]));
}

static Void MagicTechSyncCharacter(RTCharacterRef Character) {
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
}

CLIENT_PROCEDURE_BINDING(ARTIFACT_ASSEMBLE) {
    if (!Character) goto error;

    S2C_DATA_ARTIFACT_ASSEMBLE* Response = PacketInit(S2C_DATA_ARTIFACT_ASSEMBLE);
    Response->Command = S2C_ARTIFACT_ASSEMBLE;

    Int32 Seed = MagicTechNextSeed(Character);
    UInt8 OptID = 0;
    Response->Result = (UInt32)RTMagicTechAssemble(
        Runtime,
        Character,
        Packet->InventorySlotIndex,
        Packet->AssembleSlotIndex,
        &Seed,
        &OptID
    );
    Response->OptID = OptID;
    if (Response->Result == 1) MagicTechSyncCharacter(Character);
    SocketSend(Socket, Connection, Response);
    return;

error:
    SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(ARTIFACT_UPGRADE) {
    if (!Character) goto error;

    S2C_DATA_ARTIFACT_UPGRADE* Response = PacketInit(S2C_DATA_ARTIFACT_UPGRADE);
    Response->Command = S2C_ARTIFACT_UPGRADE;

    Int32 Seed = MagicTechNextSeed(Character);
    Response->Result = (UInt32)RTMagicTechUpgrade(
        Runtime,
        Character,
        Packet->InventorySlotIndex,
        Packet->IsUnique,
        Packet->PartSlotIndex,
        &Seed
    );
    if (Response->Result == 1 || Response->Result == 2) MagicTechSyncCharacter(Character);
    SocketSend(Socket, Connection, Response);
    return;

error:
    SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(ARTIFACT_TUNING) {
    if (!Character) goto error;

    S2C_DATA_ARTIFACT_TUNING* Response = PacketInit(S2C_DATA_ARTIFACT_TUNING);
    Response->Command = S2C_ARTIFACT_TUNING;

    UInt32 Count = Packet->MaterialCount;
    size_t ExpectedLength = sizeof(C2S_DATA_ARTIFACT_TUNING) + (size_t)Count * sizeof(UInt16);
    if (Count == 0 || Count > 64 || Packet->Signature.Length < ExpectedLength) {
        Response->Result = 10;
        SocketSend(Socket, Connection, Response);
        return;
    }

    Int32 Seed = MagicTechNextSeed(Character);
    UInt8 OptID = 0;
    Response->Result = (UInt32)RTMagicTechTuning(
        Runtime,
        Character,
        Packet->InventorySlotIndex,
        Packet->AssembleSlotIndex,
        Packet->MaterialSlots,
        Count,
        &Seed,
        &OptID
    );
    Response->OptID = OptID;
    if (Response->Result == 1) MagicTechSyncCharacter(Character);
    SocketSend(Socket, Connection, Response);
    return;

error:
    SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(ARTIFACT_TUNING_CONFIRM) {
    if (!Character) goto error;

    S2C_DATA_ARTIFACT_TUNING_CONFIRM* Response = PacketInit(S2C_DATA_ARTIFACT_TUNING_CONFIRM);
    Response->Command = S2C_ARTIFACT_TUNING_CONFIRM;
    Response->Result = (UInt32)RTMagicTechTuningConfirm(
        Runtime,
        Character,
        Packet->InventorySlotIndex,
        Packet->AssembleSlotIndex,
        Packet->Apply
    );
    if (Response->Result == 1) MagicTechSyncCharacter(Character);
    SocketSend(Socket, Connection, Response);
    return;

error:
    SocketDisconnect(Socket, Connection);
}
