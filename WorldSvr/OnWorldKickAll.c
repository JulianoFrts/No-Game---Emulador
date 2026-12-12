#include "IPCProcs.h"
#include "Server.h"

IPC_PROCEDURE_BINDING(OnWorldKickAll, IPC_WORLD_KICKALL, IPC_DATA_WORLD_KICKALL) {
	Int32 DisconnectedCount = 0;
	if (!Server || !Server->ClientSocket || !Packet || Packet->Command != IPC_WORLD_KICKALL) return;

	for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
		SocketConnectionRef ClientConnection = (SocketConnectionRef)ArrayGetElementAtIndex(
			&Server->ClientSocket->Connections,
			Index
		);
		if (!ClientConnection || (ClientConnection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;

		SocketDisconnect(Server->ClientSocket, ClientConnection);
		DisconnectedCount++;
	}

	LogMessageFormat(
		LOG_LEVEL_CONNECTION,
		"Session reset: disconnecting %d client(s) after Auth/Master connection reset",
		DisconnectedCount
	);
}
