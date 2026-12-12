#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"

/* Armazenamento de Amplificador ainda nao existe no servidor (ClientProtocolDefinition.h). Responde falha para o cliente soltar a
   janela; sem resposta ele ficava esperando e bloqueava mover itens no inventario ate reabrir o jogo. */
#define AMPLIFIER_STORAGE_REFUSE(__NAME__, __LABEL__)                                                               \
CLIENT_PROCEDURE_BINDING(__NAME__) {                                                                                \
    if (!Character) return SocketDisconnect(Socket, Connection);                                                    \
    S2C_DATA_ ## __NAME__* Response = PacketInit(S2C_DATA_ ## __NAME__);                                            \
    Response->Command = S2C_ ## __NAME__;                                                                           \
    Response->Result = 0;                                                                                           \
    LogMessageFormat(LOG_LEVEL_CONNECTION, "AMPLIFIER STORAGE %s refused (not implemented): character=%d bytes=%u",  \
        __LABEL__, Client ? Client->CharacterDatabaseID : 0, (UInt32)Packet->Signature.Length);                     \
    SocketSend(Socket, Connection, Response);                                                                       \
}

AMPLIFIER_STORAGE_REFUSE(AMPLIFIER_STORAGE_SETUP, "setup")
AMPLIFIER_STORAGE_REFUSE(AMPLIFIER_STORAGE_STORE, "store")
AMPLIFIER_STORAGE_REFUSE(AMPLIFIER_STORAGE_TAKE, "take")
