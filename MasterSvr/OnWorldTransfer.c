#include "Server.h"
#include "IPCProcs.h"
#include "MasterDB.h"
#include "Notification.h"
#include "WorldSessions.h"

static Void ServerRemoveCharacterTransfer(
	ServerContextRef Server,
	Int32 Index
) {
	Server->CharacterTransferCount -= 1;
	Server->CharacterTransfers[Index] = Server->CharacterTransfers[Server->CharacterTransferCount];
}

static Void ServerPurgeCharacterTransfers(
	ServerContextRef Server,
	Timestamp Now
) {
	for (Int32 Index = Server->CharacterTransferCount - 1; Index >= 0; Index--) {
		if (Server->CharacterTransfers[Index].ExpirationTimestamp <= Now) {
			ServerRemoveCharacterTransfer(Server, Index);
		}
	}
}

IPC_PROCEDURE_BINDING(OnWorldNotifyTransfer, IPC_WORLD_NFYTRANSFER, IPC_DATA_WORLD_NFYTRANSFER) {
	Timestamp Now = GetMonotonicMilliseconds();
	ServerPurgeCharacterTransfers(Server, Now);

	// A newer switch of the same character replaces the previous one
	for (Int32 Index = Server->CharacterTransferCount - 1; Index >= 0; Index--) {
		if (Server->CharacterTransfers[Index].CharacterID == Packet->CharacterID) {
			ServerRemoveCharacterTransfer(Server, Index);
		}
	}

	if (Server->CharacterTransferCount >= SERVER_MAX_CHARACTER_TRANSFER_COUNT) {
		LogMessageFormat(LOG_LEVEL_ERROR, "Character transfer list is full, switch of character %d dropped", Packet->CharacterID);
		return;
	}

	struct _ServerCharacterTransfer* Transfer = &Server->CharacterTransfers[Server->CharacterTransferCount];
	Transfer->AccountID = Packet->AccountID;
    Transfer->ClientVersion = Packet->ClientVersion;
	Transfer->CharacterID = Packet->CharacterID;
	Transfer->WorldID = Packet->WorldID;
	Transfer->SourceWorldID = Client->World.WorldID;
	memcpy(Transfer->SessionIP, Packet->SessionIP, MAX_ADDRESSIP_LENGTH);
	Transfer->SessionIP[MAX_ADDRESSIP_LENGTH] = '\0';
	memcpy(Transfer->SessionKey, Packet->SessionKey, sizeof(Transfer->SessionKey));
	Transfer->ExpirationTimestamp = Now + SERVER_CHARACTER_TRANSFER_TIMEOUT;
	Transfer->GMFlags = Packet->GMFlags;
	Transfer->HasPendingGMTP = Packet->HasPendingGMTP;
	Transfer->TargetMapWorldID = Packet->TargetMapWorldID;
	Transfer->TargetX = Packet->TargetX;
	Transfer->TargetY = Packet->TargetY;
	Transfer->TargetCharacterDatabaseID = Packet->TargetCharacterDatabaseID;
	Transfer->HasGMReturn = Packet->HasGMReturn;
	Transfer->GMReturnChannelID = Packet->GMReturnChannelID;
	Transfer->GMReturnWorldID = Packet->GMReturnWorldID;
	Transfer->GMReturnX = Packet->GMReturnX;
	Transfer->GMReturnY = Packet->GMReturnY;
	Server->CharacterTransferCount += 1;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Master registered channel transfer: account=%d character=%d source=%u target=%u",
        Packet->AccountID, Packet->CharacterID, (UInt32)Client->World.WorldID, (UInt32)Packet->WorldID);
}

IPC_PROCEDURE_BINDING(OnWorldRequestTransfer, IPC_WORLD_REQTRANSFER, IPC_DATA_WORLD_REQTRANSFER) {
	IPC_DATA_WORLD_ACKTRANSFER* Response = PacketInit(IPC_DATA_WORLD_ACKTRANSFER);
	Response->Command = IPC_WORLD_ACKTRANSFER;
	Response->ConnectionID = Packet->ConnectionID;
	Response->CharacterIndex = Packet->CharacterIndex;
	Response->Success = false;

	ServerPurgeCharacterTransfers(Server, GetMonotonicMilliseconds());

	// Only usable once, by the announced character, from the same address, on the picked channel
	Int32 AccountID = 0;
	for (Int32 Index = 0; Index < Server->CharacterTransferCount; Index++) {
		struct _ServerCharacterTransfer* Transfer = &Server->CharacterTransfers[Index];
		if (Transfer->CharacterID != Packet->CharacterID) continue;

		if (Transfer->WorldID == Client->World.WorldID &&
			strncmp(Transfer->SessionIP, Packet->SessionIP, MAX_ADDRESSIP_LENGTH) == 0) {
			AccountID = Transfer->AccountID;
            Response->ClientVersion = Transfer->ClientVersion;
			memcpy(Response->SessionKey, Transfer->SessionKey, sizeof(Response->SessionKey));
			Response->GMFlags = Transfer->GMFlags;
			Response->HasPendingGMTP = Transfer->HasPendingGMTP;
			Response->TargetMapWorldID = Transfer->TargetMapWorldID;
			Response->TargetX = Transfer->TargetX;
			Response->TargetY = Transfer->TargetY;
			Response->TargetCharacterDatabaseID = Transfer->TargetCharacterDatabaseID;
			Response->HasGMReturn = Transfer->HasGMReturn;
			Response->GMReturnChannelID = Transfer->GMReturnChannelID;
			Response->GMReturnWorldID = Transfer->GMReturnWorldID;
			Response->GMReturnX = Transfer->GMReturnX;
			Response->GMReturnY = Transfer->GMReturnY;
			ClientContextRef Source = ServerGetWorld(Server, Transfer->SourceWorldID);
			if (Source) WorldSessionForget(Source, Transfer->AccountID, Transfer->SessionKey);
			WorldSessionRemember(Client, Transfer->AccountID, Transfer->SessionKey);
		}

		ServerRemoveCharacterTransfer(Server, Index);
		break;
	}

	if (AccountID < 1) goto error;

	MASTERDB_DATA_ACCOUNT Account = { 0 };
	Account.AccountID = AccountID;
	if (!MasterDBGetOrCreateAccount(Server->Database, &Account)) goto error;

	Response->Success = true;
	Response->Account.AccountID = Account.AccountID;
	memcpy(Response->Account.SessionIP, Account.SessionIP, MAX_ADDRESSIP_LENGTH);
	Response->Account.SessionTimeout = Account.SessionTimeout;
	Response->Account.CharacterSlotID = Account.CharacterSlotID;
	Response->Account.CharacterSlotOrder = Account.CharacterSlotOrder;
	Response->Account.CharacterSlotFlags = Account.CharacterSlotFlags;
	memcpy(Response->Account.CharacterPassword, Account.CharacterPassword, MAX_SUBPASSWORD_LENGTH);
	Response->Account.CharacterQuestion = Account.CharacterQuestion;
	memcpy(Response->Account.CharacterAnswer, Account.CharacterAnswer, MAX_SUBPASSWORD_ANSWER_LENGTH);
	memcpy(&Response->Account.WarehouseData, &Account.WarehouseData, sizeof(MASTERDB_DATA_ACCOUNT_WAREHOUSE_DATA));

error:
	LogMessageFormat(LOG_LEVEL_CONNECTION, "Master channel transfer result: character=%d world=%u accepted=%d", Packet->CharacterID, (UInt32)Client->World.WorldID, (Int32)Response->Success);
	SocketSend(Socket, Connection, Response);
}
