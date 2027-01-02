#include "Server.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "WorldSessions.h"

// Select Server: forwards the account/IP of the client that left the world to the Auth, which then lets that
// client reconnect without sending credentials (official behaviour, capture 20261030-125800).
IPC_PROCEDURE_BINDING(OnWorldReturning, IPC_WORLD_NFYRETURNING, IPC_DATA_WORLD_NFYRETURNING) {
	IPC_DATA_AUTH_NFYRETURNING* Notification = PacketInit(IPC_DATA_AUTH_NFYRETURNING);
	Notification->Command = IPC_AUTH_NFYRETURNING;
	Notification->AccountID = Packet->AccountID;
	memcpy(Notification->SessionIP, Packet->SessionIP, sizeof(Notification->SessionIP));
	return SocketSendAll(Server->AuthSocket, Notification);
}

IPC_PROCEDURE_BINDING(OnWorldLogout, IPC_WORLD_NFYLOGOUT, IPC_DATA_WORLD_NFYLOGOUT) {
	// Ignore late disconnects from a source channel after the session moved.
	if (!WorldSessionForget(Client, Packet->AccountID, Packet->SessionKey)) return;
	IPC_DATA_AUTH_NFYLOGOUT* Notification = PacketInit(IPC_DATA_AUTH_NFYLOGOUT);
	Notification->Command = IPC_AUTH_NFYLOGOUT;
	Notification->AccountID = Packet->AccountID;
	memcpy(Notification->SessionKey, Packet->SessionKey, sizeof(Notification->SessionKey));
	return SocketSendAll(Server->AuthSocket, Notification);
}
