#include "ClientProtocol.h"
#include "ClientProcs.h"
#include "Server.h"

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
extern PGconn* MailConnection;
#endif

// Event inventory list. Official reply (capture 20261031-143952): Result 5 (bit 1 resets the list, bit 4 clears the pending flag),
// Count, then Count records of 97 bytes:
//   @0 Item u64, @8 ItemOptions u64, @16 u32 kind (5 bit value kept in the item, 10 login reward / 17 granted), @20 u8 1,
//   @21 u32 unique id, @25 u32 received (unix), @33 u32 expires (unix), @41 u32 text kind (0 = free text), @46 label[51]
#define EVENT_RECORD_SIZE 97
#define EVENT_LIST_MAX 100

Int64 EventInventorySignature(UInt32 CharacterID) {
    Int64 Signature = -1;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (MailConnectionReady()) {
        char Id[16];
        snprintf(Id, sizeof(Id), "%u", CharacterID);
        const char* Params[1] = {Id};
        PGresult* Result = PQexecParams(MailConnection,
            "SELECT count(*) * 1000000 + COALESCE(max(id), 0) FROM character_event_item WHERE character_id = $1::int AND NOT claimed AND (expires_at IS NULL OR expires_at > now())",
            1, NULL, Params, NULL, NULL, 0);
        if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) Signature = strtoll(PQgetvalue(Result, 0, 0), NULL, 10);
        PQclear(Result);
    }
#else
    (void)CharacterID;
#endif
    return Signature;
}

Void EventInventorySendList(ClientContextRef Client, SocketRef Socket, SocketConnectionRef Connection) {
    S2C_DATA_EVENT_INVENTORY* Response = PacketInit(S2C_DATA_EVENT_INVENTORY);
    Response->Command = S2C_EVENT_INVENTORY;
    Response->Result = 0x05;
    Response->Count = 0;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (MailConnectionReady()) {
        char Id[16];
        snprintf(Id, sizeof(Id), "%u", Client->CharacterIndex >> 4);
        const char* Params[1] = {Id};
        PGresult* Result = PQexecParams(MailConnection,
            "SELECT item, item_options, kind, id, extract(epoch FROM received_at)::bigint, COALESCE(extract(epoch FROM expires_at)::bigint, 0), label "
            "FROM character_event_item WHERE character_id = $1::int AND NOT claimed AND (expires_at IS NULL OR expires_at > now()) "
            "ORDER BY received_at DESC, id DESC LIMIT 100",
            1, NULL, Params, NULL, NULL, 0);
        if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK) {
            Int32 Count = PQntuples(Result);
            for (Int32 Row = 0; Row < Count; Row += 1) {
                UInt8* Record = PacketAppendMemory(EVENT_RECORD_SIZE);
                memset(Record, 0, EVENT_RECORD_SIZE);
                UInt64 Item = (UInt64)strtoll(PQgetvalue(Result, Row, 0), NULL, 10);
                UInt64 Options = (UInt64)strtoll(PQgetvalue(Result, Row, 1), NULL, 10);
                UInt32 Kind = (UInt32)strtoul(PQgetvalue(Result, Row, 2), NULL, 10);
                UInt32 EventID = (UInt32)strtoul(PQgetvalue(Result, Row, 3), NULL, 10);
                UInt32 Received = (UInt32)strtoul(PQgetvalue(Result, Row, 4), NULL, 10);
                UInt32 Expires = (UInt32)strtoul(PQgetvalue(Result, Row, 5), NULL, 10);
                memcpy(Record + 0, &Item, 8);
                memcpy(Record + 8, &Options, 8);
                memcpy(Record + 16, &Kind, 4);
                Record[20] = 1;
                memcpy(Record + 21, &EventID, 4);
                memcpy(Record + 25, &Received, 4);
                if (!Expires) Expires = Received + 30 * 24 * 3600; // the client treats 0 as already expired
                memcpy(Record + 33, &Expires, 4);
                strncpy((char*)Record + 46, PQgetvalue(Result, Row, 6), 50);
            }
            Response->Count = (UInt16)Count;
        }
        PQclear(Result);
    }
#endif
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(OnEventInventory, C2S_EVENT_INVENTORY, C2S_DATA_EVENT_INVENTORY) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    Client->EventTracked = true;
    Client->EventSignature = EventInventorySignature(Client->CharacterIndex >> 4);
    EventInventorySendList(Client, Socket, Connection);
}