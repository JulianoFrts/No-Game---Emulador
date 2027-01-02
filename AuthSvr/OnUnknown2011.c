#include "ClientProtocol.h"
#include "ClientProcs.h"
#include "Server.h"

/* O cliente EP42 (681/684) envia C2S 2011 (10 bytes, sem payload) duas vezes apos o 5383,
   durante o login. O AuthSvr nao precisa responder; apenas aceita o pacote legitimo do cliente.
   Qualquer outro comando fora do protocolo e bloqueado em ClientSocketOnReceived. */
CLIENT_PROCEDURE_BINDING(OnUnknown2011, C2S_UNKNOWN2011, C2S_DATA_UNKNOWN2011) {
    if (!(Client->Flags & CLIENT_FLAGS_CONNECTED)) {
        return SocketDisconnect(Socket, Connection);
    }
}
