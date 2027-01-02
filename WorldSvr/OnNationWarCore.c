#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Server.h"
#include "NationWar.h"

/* Missao de Guerra: Nucleo do Legado (regras em NationWarField.c). Todo pedido tem resposta, mesmo recusado: o cliente fica travado
 * para o proximo clique ate ela chegar (byte_141054534). */

_Static_assert(sizeof(C2S_DATA_REQ_WAR_CORE_CAPTURE) == 14, "C2S 651 size");
_Static_assert(sizeof(C2S_DATA_REQ_WAR_CREATE_BARRIER) == 14, "C2S 652 size");
_Static_assert(sizeof(C2S_DATA_REQ_WAR_CREATE_GUARDIAN) == 18, "C2S 653 size");
_Static_assert(sizeof(C2S_DATA_REQ_WAR_CORE_RELEASE) == 14, "C2S 654 size");
_Static_assert(sizeof(S2C_DATA_REQ_WAR_CORE_CAPTURE) == 7, "S2C 651 size");
_Static_assert(sizeof(S2C_DATA_REQ_WAR_CREATE_BARRIER) == 10, "S2C 652 size");
_Static_assert(sizeof(S2C_DATA_REQ_WAR_CREATE_GUARDIAN) == 7, "S2C 653 size");
_Static_assert(sizeof(S2C_DATA_NFY_WAR_ALZ) == 26, "S2C 614 size");

static Void LogCoreRequest(ClientContextRef Client, RTCharacterRef Character, const Char* Name, Int32 FortID, Int32 Result) {
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR core %s: character=%d nation=%u fort=%d position=(%d,%d) result=%d", Name,
        Client->CharacterDatabaseID, (UInt32)Character->Nation, FortID, Character->Movement.PositionCurrent.X,
        Character->Movement.PositionCurrent.Y, Result);
}

CLIENT_PROCEDURE_BINDING(REQ_WAR_CORE_CAPTURE) {
    if (!Character) return;
    Int32 Result = NationWarFieldCapture(Server, Client, Character, Packet->FortID);
    LogCoreRequest(Client, Character, "capture", Packet->FortID, Result);
    S2C_DATA_REQ_WAR_CORE_CAPTURE* Response = PacketInit(S2C_DATA_REQ_WAR_CORE_CAPTURE);
    Response->Command = S2C_REQ_WAR_CORE_CAPTURE;
    Response->Result = (UInt8)Result;
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(REQ_WAR_CREATE_BARRIER) {
    if (!Character) return;
    Int32 Result = NationWarFieldCreateBarrier(Server, Client, Character, Packet->FortID);
    LogCoreRequest(Client, Character, "barrier", Packet->FortID, Result);
    S2C_DATA_REQ_WAR_CREATE_BARRIER* Response = PacketInit(S2C_DATA_REQ_WAR_CREATE_BARRIER);
    Response->Command = S2C_REQ_WAR_CREATE_BARRIER;
    Response->Result = Result;
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(REQ_WAR_CREATE_GUARDIAN) {
    if (!Character) return;
    Int32 Result = NationWarFieldCreateGuardian(Server, Client, Character, Packet->FortID, Packet->PayType == 1);
    LogCoreRequest(Client, Character, "guardian", Packet->FortID, Result);
    S2C_DATA_REQ_WAR_CREATE_GUARDIAN* Response = PacketInit(S2C_DATA_REQ_WAR_CREATE_GUARDIAN);
    Response->Command = S2C_REQ_WAR_CREATE_GUARDIAN;
    Response->Result = (UInt8)Result;
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(REQ_WAR_CORE_RELEASE) {
    if (!Character) return;
    S2C_DATA_REQ_WAR_CORE_RELEASE* Response = PacketInit(S2C_DATA_REQ_WAR_CORE_RELEASE);
    Response->Command = S2C_REQ_WAR_CORE_RELEASE;
    Response->FortID = Packet->FortID;
    SocketSend(Socket, Connection, Response);
}
