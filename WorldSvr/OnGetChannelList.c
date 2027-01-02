#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Server.h"

IPC_PROCEDURE_BINDING(OnWorldWorldList, IPC_WORLD_NFYWORLDLIST, IPC_DATA_WORLD_NFYWORLDLIST) {
	IPC_DATA_AUTH_WORLD* Worlds = (IPC_DATA_AUTH_WORLD*)&Packet->Data[0];
	Int32 WorldCount = MIN(Packet->WorldCount, MAX_SERVER_COUNT);
	if (sizeof(*Packet) + sizeof(IPC_DATA_AUTH_WORLD) * WorldCount > Packet->Signature.Length) return;

	Server->WorldListServerID = Master->ServerID;
	Server->WorldListCount = 0;
	for (Int32 Index = 0; Index < WorldCount; Index++) {
		struct _ServerWorldListItem* World = &Server->WorldList[Server->WorldListCount];
		World->WorldID = Worlds[Index].WorldID;
		World->PlayerCount = Worlds[Index].PlayerCount;
		World->MaxPlayerCount = Worlds[Index].MaxPlayerCount;
		memcpy(World->WorldHost, Worlds[Index].WorldHost, sizeof(World->WorldHost));
		World->WorldHost[MAX_HOSTNAME_LENGTH] = '\0';
		World->WorldPort = Worlds[Index].WorldPort;
		World->WorldType = Worlds[Index].WorldType;
		World->MinLevel = Worlds[Index].MinLevel;
		World->LevelRange = Worlds[Index].LevelRange;
		World->WarMapID = Worlds[Index].WarMapID;
		Server->WorldListCount += 1;
	}
}

Void ServerSendChannelList(ServerContextRef Server, SocketRef Socket, SocketConnectionRef Connection) {
	S2C_DATA_GET_CHANNEL_LIST* Response = PacketInit(S2C_DATA_GET_CHANNEL_LIST);
	Response->Command = S2C_GET_CHANNEL_LIST;
	Response->ServerID = Server->WorldListServerID;
	Response->WorldCount = 0;

	for (Int32 Index = 0; Index < Server->WorldListCount; Index++) {
		struct _ServerWorldListItem* World = &Server->WorldList[Index];
		S2C_DATA_INITIALIZE_SERVER* Channel = PacketAppendStruct(S2C_DATA_INITIALIZE_SERVER);
		Channel->ServerID = Response->ServerID;
		Channel->WorldID = World->WorldID;
		Channel->PlayerCount = World->PlayerCount;
		Channel->MaxPlayerCount = World->MaxPlayerCount;
		memcpy(Channel->Address.Host, World->WorldHost, MAX_HOSTNAME_LENGTH);
		Channel->Address.Port = World->WorldPort;
		Channel->WorldType = World->WorldType;
		Channel->MinLevel = World->MinLevel;
		Channel->LevelRange = World->LevelRange;
		Channel->WarMapID = World->WarMapID;
		Response->WorldCount += 1;
	}

	SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(GET_CHANNEL_LIST) {
	if (!(Client->Flags & CLIENT_FLAGS_VERIFIED) || Client->Account.AccountID < 1) return SocketDisconnect(Socket, Connection);
	ServerSendChannelList(Server, Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(GET_UNKNOWN_5383) {
	if (!(Client->Flags & CLIENT_FLAGS_VERIFIED) || Client->Account.AccountID < 1) goto error;

	// Same answer as the AuthSvr gives for 5383
	S2C_DATA_GET_UNKNOWN_5383* Response = PacketInit(S2C_DATA_GET_UNKNOWN_5383);
	Response->Command = S2C_GET_UNKNOWN_5383;
	return SocketSend(Socket, Connection, Response);

error:
	return SocketDisconnect(Socket, Connection);
}
