#include "IPCProtocol.h"
#include "Notification.h"

static Void AppendWorldList(
	ServerContextRef Server,
	UInt8* WorldCount
) {
	for (Int32 Index = 0; Index < Server->WorldSocket->Connections.Count; Index++) {
		SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
			&Server->WorldSocket->Connections,
			Index
		);
		ClientContextRef Client = (ClientContextRef)Connection->Userdata;

		/* Canal de Missao de Guerra fora do horario: conectado, mas fora da lista */
		if ((Client->Flags & CLIENT_FLAGS_WORLD_INITIALIZED) && !Client->World.Hidden) {
			IPC_DATA_AUTH_WORLD* World = PacketAppendStruct(IPC_DATA_AUTH_WORLD);
			World->WorldID = Client->World.WorldID;
			memcpy(World->WorldHost, Client->World.WorldHost, sizeof(World->WorldHost));
			World->WorldPort = Client->World.WorldPort;
			World->WorldType = Client->World.WorldType;
			World->PlayerCount = Client->World.PlayerCount;
			World->MaxPlayerCount = Client->World.MaxPlayerCount;
			World->MinLevel = Client->World.MinLevel;
			World->LevelRange = Client->World.LevelRange;
			World->WarMapID = Client->World.WarMapID;

			*WorldCount += 1;
		}
	}
}

Void BroadcastWorldList(
    ServerContextRef Server
) {
	IPC_DATA_AUTH_NFYWORLDLIST* Notification = PacketInit(IPC_DATA_AUTH_NFYWORLDLIST);
	Notification->Command = IPC_AUTH_NFYWORLDLIST;
	Notification->WorldCount = 0;
	AppendWorldList(Server, &Notification->WorldCount);
	SocketSendAll(Server->AuthSocket, Notification);

	// The WorldSvr answers the in game channel list (Select Channel) with the same entries
	IPC_DATA_WORLD_NFYWORLDLIST* WorldNotification = PacketInit(IPC_DATA_WORLD_NFYWORLDLIST);
	WorldNotification->Command = IPC_WORLD_NFYWORLDLIST;
	WorldNotification->WorldCount = 0;
	AppendWorldList(Server, &WorldNotification->WorldCount);
	SocketSendAll(Server->WorldSocket, WorldNotification);
}

Void BroadcastAuthSessionReset(
	ServerContextRef Server
) {
	if (!Server || !Server->WorldSocket) return;

	IPC_DATA_WORLD_KICKALL* Notification = PacketInit(IPC_DATA_WORLD_KICKALL);
	Notification->Command = IPC_WORLD_KICKALL;

	for (Int32 Index = 0; Index < Server->WorldSocket->Connections.Count; Index++) {
		SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
			&Server->WorldSocket->Connections,
			Index
		);
		if (!Connection || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;

		ClientContextRef World = (ClientContextRef)Connection->Userdata;
		if (!World || !(World->Flags & CLIENT_FLAGS_WORLD_INITIALIZED)) continue;

		SocketSend(Server->WorldSocket, Connection, Notification);
	}
}
