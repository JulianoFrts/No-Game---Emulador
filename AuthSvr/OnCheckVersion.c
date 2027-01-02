#include "ClientProtocol.h"
#include "ClientProcs.h"
#include "ClientVersionProfile.h"
#include "Enumerations.h"
#include "Notification.h"
#include "Server.h"

CLIENT_PROCEDURE_BINDING(OnCheckVersion, C2S_CHECKVERSION, C2S_DATA_CHECKVERSION) {
    if (!(Client->Flags & CLIENT_FLAGS_CONNECTED)) {
        return SocketDisconnect(Socket, Connection);
    }

    S2C_DATA_CHECKVERSION* Response = PacketInit(S2C_DATA_CHECKVERSION);
    Response->Command = S2C_CHECKVERSION;

    LogMessageFormat(LOG_LEVEL_INFO, "Client Version: %d", Packet->ClientVersion);

    if (Server->Config->Auth.CheckVersion) {
        /* EP42 681/684: devolve a versao negociada para o cliente aceitar o handshake.
           Versoes fora do perfil EP42 mantem a versao configurada no AuthSvr. */
        Response->ClientVersion = AuthIsEp42ClientVersion(Packet->ClientVersion)
            ? Packet->ClientVersion
            : Server->Config->Auth.ClientVersion;
        Response->ServerMagicKey = Server->Config->Auth.ServerMagicKey;
    }
    else {
        Response->ClientVersion = Packet->ClientVersion;
        Response->ServerMagicKey = Server->Config->Auth.ServerMagicKey;
    }

    Client->ClientVersion = Packet->ClientVersion;
    Client->Flags |= CLIENT_FLAGS_VERSION_CHECKED;
    SocketSend(Socket, Connection, Response);

    // Select Server (EP42): the world told us this IP is coming back, so the client is already logged in
    Int32 ReturningAccountID = 0;
    if (AuthIsEp42ClientVersion(Packet->ClientVersion) && !(Client->Flags & CLIENT_FLAGS_AUTHENTICATED) &&
        AuthTakeReturningAccount(Connection->AddressIP, &ReturningAccountID)) {
        AuthResumeSession(Server, Connection, ReturningAccountID);
    }
}