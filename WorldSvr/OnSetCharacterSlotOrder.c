#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Server.h"

/* EP42 "Edit character location" (select screen): the client sends the new order of the 16 slots as one
   UInt64, one nibble per position (default 0x0123456789ABCDEF). It is kept on the account and returned
   in GET_CHARACTERS; the client sends no other request and expects no answer. */
CLIENT_PROCEDURE_BINDING(SET_CHARACTER_SLOT_ORDER) {
    if (!(Client->Flags & CLIENT_FLAGS_CHARACTER_INDEX_LOADED) || Client->Account.AccountID < 1) goto error;

    /* Every slot 0..15 must appear exactly once */
    UInt32 Seen = 0;
    for (Int32 Index = 0; Index < 16; Index++) Seen |= 1u << ((Packet->SlotOrder >> (Index * 4)) & 0xF);
    if (Seen != 0xFFFF) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Character slot order rejected: %016llx", (unsigned long long)Packet->SlotOrder);
        return;
    }

    Client->Account.CharacterSlotOrder = Packet->SlotOrder;

    IPC_DATA_WORLD_UPDATE_ACCOUNT_CHARACTER_DATA* Request = PacketInit(IPC_DATA_WORLD_UPDATE_ACCOUNT_CHARACTER_DATA);
    Request->Command = IPC_WORLD_UPDATE_ACCOUNT_CHARACTER_DATA;
    Request->ConnectionID = Connection->ID;
    Request->AccountID = Client->Account.AccountID;
    Request->CharacterSlotID = Client->Account.CharacterSlotID;
    Request->CharacterSlotOrder = Client->Account.CharacterSlotOrder;
    Request->CharacterSlotFlags = Client->Account.CharacterSlotFlags;
    SocketSendAll(Server->MasterSocket, Request);
    return;

error:
    return SocketDisconnect(Socket, Connection);
}
