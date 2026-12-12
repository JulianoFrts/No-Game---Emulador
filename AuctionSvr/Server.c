#include "ClientSocket.h"
#include "Server.h"

Void ServerRun(
    ServerContextRef Server,
    CString ConfigFilePath
) {
    LogMessage(LOG_LEVEL_INFO, "Loading configuration...");

    if (!LoadConfig(Server->Config, ConfigFilePath)) {
        FatalError("Loading configuration failed!");
    }

    if (!AuctionConnectionReady()) {
        LogMessage(LOG_LEVEL_WARNING, "Auction database not available yet, retrying on the first request");
    }

    SocketInitEncryptedServer(
        Server->ClientSocket,
        Server->Config->AuctionSvr.MaxConnectionCount,
        &ClientSocketOnConnect,
        &ClientSocketOnDisconnect,
        &ClientSocketOnSend,
        &ClientSocketOnReceived,
        Server
    );

    SocketListen(Server->ClientSocket, Server->Config->AuctionSvr.Port);
    ShutdownInstallHandler();
    srand(GetTimestamp());

    while (!ShutdownRequested()) {
        Timestamp TickStarted = GetMonotonicMilliseconds();
        Server->Timestamp = GetTimestamp();
        SocketUpdate(Server->ClientSocket);
        WaitForNextTick(TickStarted, (UInt32)ServerOptionsGet()->ServerTickMs);
    }
}
