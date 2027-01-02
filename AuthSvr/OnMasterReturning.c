#include "IPCProtocol.h"
#include "IPCProcs.h"
#include "ClientVersionProfile.h"
#include "Notification.h"
#include "AuthDB.h"
#include "Server.h"

// Accounts that just left a world with Select Server, keyed by client IP. An entry is consumed by the first
// CHECKVERSION of a new connection from that IP within the window and then removed.
#define RETURNING_CAPACITY 16
#define RETURNING_WINDOW_SECONDS 120

static struct { Char IP[MAX_ADDRESSIP_LENGTH + 1]; Int32 AccountID; Int64 Expires; } Returning[RETURNING_CAPACITY];

Void AuthRememberReturningAccount(CString IP, Int32 AccountID) {
	Int64 Now = (Int64)time(NULL);
	Int32 Slot = -1;
	for (Int32 Index = 0; Index < RETURNING_CAPACITY; Index++) {
		if (Returning[Index].AccountID > 0 && strcmp(Returning[Index].IP, IP) == 0) { Slot = Index; break; }
		if (Slot < 0 && (Returning[Index].AccountID <= 0 || Returning[Index].Expires <= Now)) Slot = Index;
	}
	if (Slot < 0) Slot = 0;
	memset(&Returning[Slot], 0, sizeof(Returning[Slot]));
	strncpy(Returning[Slot].IP, IP, MAX_ADDRESSIP_LENGTH);
	Returning[Slot].AccountID = AccountID;
	Returning[Slot].Expires = Now + RETURNING_WINDOW_SECONDS;
}

Bool AuthTakeReturningAccount(CString IP, Int32* AccountID) {
	Int64 Now = (Int64)time(NULL);
	for (Int32 Index = 0; Index < RETURNING_CAPACITY; Index++) {
		if (Returning[Index].AccountID > 0 && Returning[Index].Expires > Now && strcmp(Returning[Index].IP, IP) == 0) {
			*AccountID = Returning[Index].AccountID;
			memset(&Returning[Index], 0, sizeof(Returning[Index]));
			return true;
		}
	}
	return false;
}

Void AuthExpireReturningSessions(ServerContextRef Server) {
	Int64 Now = (Int64)time(NULL);
	for (Int32 Index = 0; Index < RETURNING_CAPACITY; Index++) {
		if (Returning[Index].AccountID <= 0 || Returning[Index].Expires > Now) continue;
		AUTHDB_DATA_SESSION Session = { 0 };
		if (AuthDBSelectSession(Server->Database, Returning[Index].AccountID, &Session) && Session.Online) {
			AuthDBReleaseSession(Server->Database, Returning[Index].AccountID, Session.SessionKey);
		}
		memset(&Returning[Index], 0, sizeof(Returning[Index]));
	}
}

IPC_PROCEDURE_BINDING(OnMasterReturning, IPC_AUTH_NFYRETURNING, IPC_DATA_AUTH_NFYRETURNING) {
	if (Packet->AccountID < 1) return;
	AuthRememberReturningAccount(Packet->SessionIP, Packet->AccountID);

	// Previous Screen: the client reconnects while its 141 is still on the way, so its CHECKVERSION can arrive before this
	// notice. A connection from that IP that passed CHECKVERSION but has not started a normal login is resumed now.
	for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
		SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
		if (!Connection || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;
		ClientContextRef Client = (ClientContextRef)Connection->Userdata;
		if (!Client || (Client->Flags & CLIENT_FLAGS_AUTHENTICATED) || !(Client->Flags & CLIENT_FLAGS_VERSION_CHECKED) ||
			(Client->Flags & CLIENT_FLAGS_PUBLICKEY_INITIALIZED) || !AuthIsEp42ClientVersion(Client->ClientVersion)) continue;
		if (strcmp(Connection->AddressIP, Packet->SessionIP) != 0) continue;
		Int32 AccountID = 0;
		if (AuthTakeReturningAccount(Packet->SessionIP, &AccountID)) AuthResumeSession(Server, Connection, AccountID);
		break;
	}
	LogMessageFormat(LOG_LEVEL_CONNECTION, "Account %d returned to the server selection from %s", Packet->AccountID, Packet->SessionIP);
}

IPC_PROCEDURE_BINDING(OnMasterLogout, IPC_AUTH_NFYLOGOUT, IPC_DATA_AUTH_NFYLOGOUT) {
	if (Packet->AccountID < 1 || !Packet->SessionKey[0]) return;
	if (!AuthDBReleaseSession(Server->Database, Packet->AccountID, Packet->SessionKey)) {
		LogMessageFormat(LOG_LEVEL_WARNING, "Could not release auth session for account %d", Packet->AccountID);
	}
}
