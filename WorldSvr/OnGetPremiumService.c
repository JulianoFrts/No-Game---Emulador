#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "PremiumService.h"

Void PremiumServiceSendState(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    if (!Server || !Client || !Character || !Client->Connection) return;

    S2C_DATA_GET_PREMIUM_SERVICE* Response = PacketInit(S2C_DATA_GET_PREMIUM_SERVICE);
    Response->Command = S2C_GET_PREMIUM_SERVICE;
    Timestamp Now = GetTimestamp();
    if (Character->PremiumServiceType && Character->PremiumExpiredAt >= Now) {
        Response->ServiceType = Character->PremiumServiceType;
        Response->ExpirationDate = Character->PremiumExpiredAt;
    } else {
        Response->ServiceType = 0;
        Response->ExpirationDate = 0;
    }
    // Official EP42 frame (opcode 324) has 34 bytes: the last 12 payload bytes are zero, one u32 fewer than EP35
    if (Client->ClientVersion == 681) Response->Signature.Length -= sizeof(UInt32);
    SocketSend(Server->ClientSocket, Client->Connection, Response);
}

CLIENT_PROCEDURE_BINDING(GET_PREMIUM_SERVICE) {
	if (!(Client->Flags & CLIENT_FLAGS_VERIFIED) || Client->Account.AccountID < 1) goto error;

    if (Client->ClientVersion == 681) {
        UInt8 Buffer[7] = { 0 };
        UInt16 Magic = 0xb7e2, Length = 7, Command = 322;
        memcpy(Buffer, &Magic, 2);
        memcpy(Buffer + 2, &Length, 2);
        memcpy(Buffer + 4, &Command, 2);
        Buffer[6] = 1;
        SocketSend(Socket, Connection, Buffer);
        ServerBroadcastGuildUpdate323(Server, Character);
        return;
    }

	IPC_DATA_WORLD_REQPREMIUMSERVICE* Request = PacketInit(IPC_DATA_WORLD_REQPREMIUMSERVICE);
	Request->Command = IPC_WORLD_REQPREMIUMSERVICE;
	Request->ConnectionID = Connection->ID;
	Request->AccountID = Client->Account.AccountID;
	return SocketSendAll(Server->MasterSocket, Request);

error:
	return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(GET_PREMIUM_SERVICE_EP42) {
    if (Client->ClientVersion != 681 || Packet->Signature.Length != sizeof(*Packet)) return;
    if (!(Client->Flags & CLIENT_FLAGS_VERIFIED) || Client->Account.AccountID < 1) goto error;

    PremiumServiceSendState(Server, Client, Character);

    IPC_DATA_WORLD_REQPREMIUMSERVICE* Request = PacketInit(IPC_DATA_WORLD_REQPREMIUMSERVICE);
    Request->Command = IPC_WORLD_REQPREMIUMSERVICE;
    Request->ConnectionID = Connection->ID;
    Request->AccountID = Client->Account.AccountID;
    return SocketSendAll(Server->MasterSocket, Request);

error:
    return SocketDisconnect(Socket, Connection);
}

IPC_PROCEDURE_BINDING(OnWorldGetPremiumService, IPC_WORLD_ACKPREMIUMSERVICE, IPC_DATA_WORLD_ACKPREMIUMSERVICE) {
	/* The player may have disconnected while the Master was answering. */
	if (!ClientConnection || !Client || !Packet || Packet->Signature.Length != sizeof(*Packet)) return;

    S2C_DATA_GET_PREMIUM_SERVICE* Response = PacketInit(S2C_DATA_GET_PREMIUM_SERVICE);
    Response->Command = S2C_GET_PREMIUM_SERVICE;
    Response->ServiceType = Packet->ServiceType;
    Response->ExpirationDate = Packet->ExpiredAt;
    // Official EP42 frame (opcode 324) has 34 bytes: the last 12 payload bytes are zero, one u32 fewer than EP35
    if (Client->ClientVersion == 681) Response->Signature.Length -= sizeof(UInt32);
    return SocketSend(Server->ClientSocket, ClientConnection, Response);
}
