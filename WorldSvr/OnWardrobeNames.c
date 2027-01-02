#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "WardrobeNames.h"

CLIENT_PROCEDURE_BINDING(COSTUME_WAREHOUSE_NAME_LIST) {
    (void)Server; (void)Runtime;
    /* There is currently no storage for custom preset names. The receiver
     * clears its names on this packet; replace this path before adding names. */
    if (!Client || !Character || !Packet || Client->ClientVersion != 681 ||
        Client->Account.AccountID <= 0 || Client->CharacterDatabaseID <= 0 ||
        Packet->Signature.Length != sizeof(*Packet)) return;
    uint8_t frame[10];
    if (WardrobeNamesEmpty(frame,sizeof(frame))) SocketSend(Socket,Connection,frame);
}
