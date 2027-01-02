#include "ClientProcedures.h"

CLIENT_PROCEDURE_BINDING(REQUEST_CHARACTER_SELECTION) {
    if (Packet->Signature.Length != sizeof(*Packet) ||
        !(Client->Flags & CLIENT_FLAGS_VERIFIED) || Client->Account.AccountID < 1 ||
        !Character) {
        return SocketDisconnect(Socket, Connection);
    }

    // Opcode 985 maps to 0x140633194: nonzero byte at offset 6 triggers event 45.
    // Permission must not despawn the character or discard pending saves.
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Account %d requested character selection", Client->Account.AccountID);
    S2C_DATA_REQUEST_CHARACTER_SELECTION* Response = PacketInit(S2C_DATA_REQUEST_CHARACTER_SELECTION);
    Response->Command = S2C_REQUEST_CHARACTER_SELECTION;
    Response->Success = 1;
    SocketSend(Socket, Connection, Response);
}
