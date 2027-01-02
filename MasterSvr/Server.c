#include "AuthSocket.h"
#include "WorldSocket.h"
#include "MasterDB.h"
#include "Server.h"
#include "Notification.h"
#include "PartyService.h"
#include "SessionEviction.h"

Void ServerRun(
	ServerContextRef Server,
	CString ConfigFilePath
) {
    LogMessage(LOG_LEVEL_INFO, "Loading configuration...");
    
    if (!LoadConfig(Server->Config, ConfigFilePath)) {
        FatalError("Loading configuration failed!");
    }

    Char Directory[MAX_PATH];
    PathGetCurrentDirectory(Directory, MAX_PATH);

    SocketInitPlainServer(
        Server->AuthSocket,
        1,
        &AuthSocketOnConnect,
        &AuthSocketOnDisconnect,
        NULL,
        &AuthSocketOnReceived,
        Server
    );

    SocketInitPlainServer(
        Server->WorldSocket,
        Server->Config->MasterSvr.MaxWorldCount,
        &WorldSocketOnConnect,
        &WorldSocketOnDisconnect,
        NULL,
        &WorldSocketOnReceived,
        Server
    );

    LogMessageFormat(
        LOG_LEVEL_INFO, 
        "Connecting to master database...\n\n\thost = %s\n\tusername = %s\n\tpassword = ****\n\tdatabase = %s\n\tport = %d\n",
        Server->Config->MasterDB.Host,
        Server->Config->MasterDB.Username,
        Server->Config->MasterDB.Database,
        Server->Config->MasterDB.Port
    );
    
    Server->Database = DatabaseConnect(
        Server->Config->MasterDB.Host,
        Server->Config->MasterDB.Username,
        Server->Config->MasterDB.Password,
        Server->Config->MasterDB.Database,
        Server->Config->MasterDB.Port
    );
    
    if (!Server->Database) {
        FatalError("Database connection failed");
    }

    MasterDBPrepareStatements(Server->Database);

    SocketListen(
        Server->WorldSocket,
        Server->Config->MasterSvr.Port
    );

    srand(GetTimestamp());
    ShutdownInstallHandler();

    while (!ShutdownRequested()) {
        Timestamp TickStarted = GetMonotonicMilliseconds();
        Server->Timestamp = GetTimestamp();

        if (!(Server->Flags & SERVER_FLAGS_AUTH_CONNECTED) &&
            !(Server->AuthSocket->Flags & (SOCKET_FLAGS_CONNECTING | SOCKET_FLAGS_CONNECTED))) {
            SocketConnect(
                Server->AuthSocket,
                Server->Config->AuthSvr.Host,
                Server->Config->AuthSvr.Port,
                0
            );
        }

        SocketUpdate(Server->AuthSocket);
        SocketUpdate(Server->WorldSocket);
        MasterPollSessionEvictions(Server);
        MasterPollGMFindQueries(Server);
        if (TickStarted - Server->PartyUpdateTimestamp >= (Timestamp)ServerOptionsGet()->PartySweepIntervalMs) {
            Server->PartyUpdateTimestamp = TickStarted;
            PartyServiceAdvance(Server->Parties, TickStarted);
        }

        if (Server->WorldListBroadcastTimestamp < Server->WorldListUpdateTimestamp &&
            (Server->Flags & SERVER_FLAGS_AUTH_CONNECTED)) {
            Server->WorldListBroadcastTimestamp = Server->Timestamp;
            Server->WorldListUpdateTimestamp = Server->WorldListBroadcastTimestamp;
            BroadcastWorldList(Server);
        }
        WaitForNextTick(TickStarted, (UInt32)ServerOptionsGet()->ServerTickMs);
    }

    // Requests are handled synchronously, no transaction is open here
    LogMessage(LOG_LEVEL_INFO, "Shutdown requested, closing database...");
    DatabaseDisconnect(Server->Database);
    Server->Database = NULL;
    PartyServiceDestroy(Server->Parties);
    Server->Parties = NULL;
}

ClientContextRef ServerGetWorld(
    ServerContextRef Server,
    Int32 WorldID
) {
    for (Int32 Index = 0; Index < Server->WorldSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
            &Server->WorldSocket->Connections,
            Index
        );
        ClientContextRef Client = (ClientContextRef)Connection->Userdata;

        if ((Client->Flags & CLIENT_FLAGS_WORLD_INITIALIZED) &&
            Client->World.WorldID == WorldID) {
            return Client;
        }
    }

    return NULL;
}
