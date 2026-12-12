#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Server.h"
#include "EditorPresence.h"

Void ServerNotifyCharacterTransfer(
    ServerContextRef Server,
    ClientContextRef Client,
    UInt8 WorldID
) {
    IPC_DATA_WORLD_NFYTRANSFER* Notification = PacketInit(IPC_DATA_WORLD_NFYTRANSFER);
    Notification->Command = IPC_WORLD_NFYTRANSFER;
    Notification->AccountID = Client->Account.AccountID;
    Notification->CharacterID = Client->CharacterDatabaseID;
    Notification->WorldID = WorldID;
    Notification->ClientVersion = Client->ClientVersion;
    memcpy(Notification->SessionIP, Client->Connection->AddressIP, MAX_ADDRESSIP_LENGTH);
    memcpy(Notification->SessionKey, Client->SessionKey, sizeof(Notification->SessionKey));
    Notification->GMFlags = Client->ActiveGMFlags;
    Notification->HasPendingGMTP = Client->HasPendingTransferGMTP;
    Notification->TargetMapWorldID = Client->TransferGMTargetMapWorldID;
    Notification->TargetX = Client->TransferGMTargetX;
    Notification->TargetY = Client->TransferGMTargetY;
    Notification->TargetCharacterDatabaseID = Client->TransferGMTargetCharacterDatabaseID;
    Notification->HasGMReturn = Client->HasGMReturn;
    Notification->GMReturnChannelID = Client->GMReturnChannelID;
    Notification->GMReturnWorldID = Client->GMReturnWorldID;
    Notification->GMReturnX = Client->GMReturnX;
    Notification->GMReturnY = Client->GMReturnY;
    Client->HasPendingTransferGMTP = false;
    Client->ChannelTransferNotified = true;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Channel transfer announced: account=%d character=%d source=%u target=%u",
        Client->Account.AccountID, Client->CharacterDatabaseID, (UInt32)Server->Config->WorldSvr.WorldID, (UInt32)WorldID);
    SocketSendAll(Server->MasterSocket, Notification);
}

IPC_PROCEDURE_BINDING(OnWorldTransfer, IPC_WORLD_ACKTRANSFER, IPC_DATA_WORLD_ACKTRANSFER) {
    if (!ClientConnection || !Client || !Client->TransferPending) return;

    Client->TransferPending = false;
    if (!Packet->Success || Packet->Account.AccountID < 1) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Channel transfer rejected by Master: world=%u index=%u", (UInt32)(Server->Config ? Server->Config->WorldSvr.WorldID : 0), Packet->CharacterIndex);
        return SocketDisconnect(Server->ClientSocket, ClientConnection);
    }

    Int32 CharacterID = (Packet->CharacterIndex - Packet->CharacterIndex % MAX_CHARACTER_COUNT) / MAX_CHARACTER_COUNT;
    if (!EditorPresenceAcquire(CharacterID)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Channel transfer blocked by character presence: world=%u character=%d", (UInt32)(Server->Config ? Server->Config->WorldSvr.WorldID : 0), CharacterID);
        return SocketDisconnect(Server->ClientSocket, ClientConnection);
    }
    memcpy(&Client->Account, &Packet->Account, sizeof(GAME_DATA_ACCOUNT));
    memcpy(Client->SessionKey, Packet->SessionKey, sizeof(Client->SessionKey));
    Client->ClientVersion = Packet->ClientVersion;
    Client->TransferGMFlags = Packet->GMFlags;
    Client->ActiveGMFlags = Packet->GMFlags;
    Client->HasPendingTransferGMTP = Packet->HasPendingGMTP;
    Client->TransferGMTargetMapWorldID = Packet->TargetMapWorldID;
    Client->TransferGMTargetX = Packet->TargetX;
    Client->TransferGMTargetY = Packet->TargetY;
    Client->TransferGMTargetCharacterDatabaseID = Packet->TargetCharacterDatabaseID;
    Client->HasGMReturn = Packet->HasGMReturn;
    Client->GMReturnChannelID = Packet->GMReturnChannelID;
    Client->GMReturnWorldID = Packet->GMReturnWorldID;
    Client->GMReturnX = Packet->GMReturnX;
    Client->GMReturnY = Packet->GMReturnY;
    Client->Flags |= CLIENT_FLAGS_VERIFIED | CLIENT_FLAGS_CHARACTER_INDEX_LOADED;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Account %d switched channel", Client->Account.AccountID);

    // Continue the INITIALIZE the client already sent; the MasterSvr checks the character owner again
    C2S_DATA_INITIALIZE Request = { 0 };
    Request.Signature.Length = sizeof(Request);
    Request.Command = C2S_INITIALIZE;
    Request.CharacterIndex = Packet->CharacterIndex;
    PROC_INITIALIZE(Server, Server->ClientSocket, Client, ClientConnection, Runtime, NULL, &Request);
}
