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

    SocketInitEncryptedServer(
        Server->ClientSocket,
        Server->Config->ChatSvr.MaxConnectionCount,
        &ClientSocketOnConnect,
        &ClientSocketOnDisconnect,
        &ClientSocketOnSend,
        &ClientSocketOnReceived,
        Server
    );

    SocketListen(Server->ClientSocket, Server->Config->ChatSvr.Port);
    ShutdownInstallHandler();
    srand(GetTimestamp());

    while (!ShutdownRequested()) {
        Timestamp TickStarted = GetMonotonicMilliseconds();
        Server->Timestamp = GetTimestamp();
        SocketUpdate(Server->ClientSocket);
        MailPushUpdates(Server);
        ForceGemPushUpdates(Server);
        GuildPushUpdates(Server);
        WaitForNextTick(TickStarted, (UInt32)ServerOptionsGet()->ServerTickMs);
    }
}
