#include "Server.h"
#include "IPCProcs.h"
#include "MasterDB.h"
#include "Notification.h"
#include "WorldSessions.h"

IPC_PROCEDURE_BINDING(OnAuthVerifyLinks, IPC_AUTH_VERIFYLINKS, IPC_DATA_AUTH_VERIFYLINKS) {
	if (Server->Config->MasterSvr.ServerID != Packet->ServerID) goto error;

	ClientContextRef World = ServerGetWorld(Server, Packet->WorldID);
	if (!World) goto error;

	MASTERDB_DATA_ACCOUNT Account = { 0 };
	Account.AccountID = Packet->AccountID;

	if (!MasterDBGetOrCreateAccount(Server->Database, &Account)) goto error;

	IPC_DATA_WORLD_VERIFYLINKS* Request = PacketInit(IPC_DATA_WORLD_VERIFYLINKS);
	Request->Command = IPC_WORLD_VERIFYLINKS;
	Request->ConnectionID = Packet->ConnectionID;
	Request->ServerID = Packet->ServerID;
	Request->WorldID = Packet->WorldID;
	Request->AuthKey = Packet->AuthKey;
	Request->EntityID = Packet->EntityID;
    Request->ClientVersion = Packet->ClientVersion;
	memcpy(Request->SessionKey, Packet->SessionKey, sizeof(Request->SessionKey));
	// Client address seen by the AuthSvr, the WorldSvr compares it with its own client connection
	memcpy(Request->SessionIP, Packet->SessionIP, MAX_ADDRESSIP_LENGTH);
	Request->Account.AccountID = Account.AccountID;
	memcpy(Request->Account.SessionIP, Account.SessionIP, MAX_ADDRESSIP_LENGTH);
	Request->Account.SessionTimeout = Account.SessionTimeout;
	Request->Account.CharacterSlotID = Account.CharacterSlotID;
	Request->Account.CharacterSlotOrder = Account.CharacterSlotOrder;
	Request->Account.CharacterSlotFlags = Account.CharacterSlotFlags;
	memcpy(Request->Account.CharacterPassword, Account.CharacterPassword, MAX_SUBPASSWORD_LENGTH);
	Request->Account.CharacterQuestion = Account.CharacterQuestion;
	memcpy(Request->Account.CharacterAnswer, Account.CharacterAnswer, MAX_SUBPASSWORD_ANSWER_LENGTH);
	memcpy(&Request->Account.WarehouseData, &Account.WarehouseData, sizeof(MASTERDB_DATA_ACCOUNT_WAREHOUSE_DATA));
	WorldSessionRemember(World, Packet->AccountID, Packet->SessionKey);

	// A new login drops channel switches of the account that were never used, or the character could enter twice
	for (Int32 Index = Server->CharacterTransferCount - 1; Index >= 0; Index--) {
		if (Server->CharacterTransfers[Index].AccountID != Packet->AccountID) continue;
		Server->CharacterTransferCount -= 1;
		Server->CharacterTransfers[Index] = Server->CharacterTransfers[Server->CharacterTransferCount];
	}
	return SocketSend(Server->WorldSocket, World->Connection, Request);

error:
	{
		IPC_DATA_AUTH_VERIFYRESULT* Response = PacketInit(IPC_DATA_AUTH_VERIFYRESULT);
		Response->Command = IPC_AUTH_VERIFYRESULT;
		Response->ConnectionID = Packet->ConnectionID;
		Response->ServerID = Packet->ServerID;
		Response->WorldID = Packet->WorldID;
		Response->Status = 0;
		SocketSend(Socket, Connection, Response);
	}
}
