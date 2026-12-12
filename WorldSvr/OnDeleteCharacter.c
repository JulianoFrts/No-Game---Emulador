#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"

#define DELETE_CHARACTER_STATUS_DBERROR 0x01
#define DELETE_CHARACTER_STATUS_SUCCESS 0xA1
#define DELETE_CHARACTER_STATUS_GUILD_MASTER 0xB2

static Void SendDeleteResult(ServerContextRef Server, SocketRef Socket, SocketConnectionRef Connection, UInt8 Status) {
	S2C_DATA_DELETE_CHARACTER* Response = PacketInit(S2C_DATA_DELETE_CHARACTER);
	Response->Command = S2C_DELETE_CHARACTER;
	Response->Status = Status;
	Response->ForceGem = 0;
	SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(DELETE_CHARACTER) {
	if (!(Client->Flags & CLIENT_FLAGS_CHARACTER_INDEX_LOADED) || Client->Account.AccountID < 1) goto error;
	if (Packet->Signature.Length < sizeof(*Packet)) goto error;

	Int32 SlotIndex = (Int32)(Packet->CharacterIndex % MAX_CHARACTER_COUNT);
	Int32 CharacterID = (Int32)(Packet->CharacterIndex / MAX_CHARACTER_COUNT);
	LogMessageFormat(LOG_LEVEL_ERROR, "DELETE_CHARACTER request: account=%d character_index=%u id=%d slot=%d length=%u",
		Client->Account.AccountID, Packet->CharacterIndex, CharacterID, SlotIndex, (UInt32)Packet->Signature.Length);

	// With a sub-password set the account must have unlocked it: either the explicit deletion check (1040) or an unlocked
	// session (VERIFY_SUBPASSWORD sets SessionTimeout; the EP42 client sends only 135 after that)
	Bool IsSubpasswordSet = strlen(Client->Account.CharacterPassword) > 0;
	Bool IsUnlocked = (Client->Flags & CLIENT_FLAGS_VERIFIED_SUBPASSWORD_DELETION) || Client->Account.SessionTimeout > time(NULL);
	if (IsSubpasswordSet && !IsUnlocked) {
		LogMessageFormat(LOG_LEVEL_ERROR, "DELETE_CHARACTER refused: sub-password not verified and session locked");
		SendDeleteResult(Server, Socket, Connection, DELETE_CHARACTER_STATUS_DBERROR);
		return;
	}

	if (CharacterID < 1 || Client->Characters[SlotIndex].ID != (UInt32)CharacterID) {
		LogMessageFormat(LOG_LEVEL_ERROR, "DELETE_CHARACTER refused: slot %d holds character %d, not %d", SlotIndex, (Int32)Client->Characters[SlotIndex].ID, CharacterID);
		SendDeleteResult(Server, Socket, Connection, DELETE_CHARACTER_STATUS_DBERROR);
		return;
	}

	IPC_DATA_WORLD_REQDELETECHARACTER* Request = PacketInit(IPC_DATA_WORLD_REQDELETECHARACTER);
	Request->Command = IPC_WORLD_REQDELETECHARACTER;
	Request->ConnectionID = Connection->ID;
	Request->AccountID = Client->Account.AccountID;
	Request->CharacterID = CharacterID;
	Request->SlotIndex = (UInt8)SlotIndex;
	return SocketSendAll(Server->MasterSocket, Request);

error:
	return SocketDisconnect(Socket, Connection);
}

IPC_PROCEDURE_BINDING(OnWorldDeleteCharacter, IPC_WORLD_ACKDELETECHARACTER, IPC_DATA_WORLD_ACKDELETECHARACTER) {
	if (!ClientConnection || !Client) goto error;

	UInt8 Status = DELETE_CHARACTER_STATUS_DBERROR;
	if (Packet->Result == IPC_CHARACTER_DELETE_SUCCESS) {
		Status = DELETE_CHARACTER_STATUS_SUCCESS;
		if (Packet->SlotIndex < MAX_CHARACTER_COUNT) {
			memset(&Client->Characters[Packet->SlotIndex], 0, sizeof(Client->Characters[Packet->SlotIndex]));
			Client->Flags &= ~CLIENT_FLAGS_VERIFIED_SUBPASSWORD_DELETION;
		}
	} else if (Packet->Result == IPC_CHARACTER_DELETE_GUILD_MASTER) {
		Status = DELETE_CHARACTER_STATUS_GUILD_MASTER;
	}

	return SendDeleteResult(Server, Server->ClientSocket, ClientConnection, Status);

error:
	return SocketDisconnect(Socket, Connection);
}
