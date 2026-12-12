#include "DatabaseConnection.h"
#include "ClientProtocol.h"
#include "ClientProcs.h"
#include "Server.h"

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
#endif

// Inbox lists (C2S 2005 = received, 2006 = sent), read from `character_mail` (SQL/PostgreSQL/MasterDB/0010).
// Official layout (capture 20261031-124948, 18.208.255.50:38111): 6 byte body header `01 00 00 00 00 <count>`,
// then 202 byte (received) or 158 byte (sent) records. Bytes not listed below were stack residue in the capture.
//   received: u32 id @0, u8 category @4 (1 unread / 2 read / 3 returned by the recipient: do not use for attachments), u32 unix time @5, u8 1 @21, sender @22[17],
//             title @39[41], u8 read flag @89
//   sent:     u32 id @0, u32 unix time @4, recipient @12[17], title @29[41], u64 Alz @70, 4 item slots of 20 bytes @78
#define MAIL_LIST_MAX 50
#define MAIL_RECEIVED_RECORD 202
#define MAIL_SENT_RECORD 158

#ifdef CABAL_DATABASE_POSTGRESQL
PGconn* MailConnection;

Bool MailConnectionReady(Void) {
    if (MailConnection && PQstatus(MailConnection) == CONNECTION_OK) return true;
    if (MailConnection) { PQfinish(MailConnection); MailConnection = NULL; }
    MailConnection = ServerOptionsConnectDatabase("cabal-chat-mail");
    return MailConnection && PQstatus(MailConnection) == CONNECTION_OK;
}

static PGresult* MailQuery(Bool Sent, UInt32 CharacterID) {
    if (!MailConnectionReady()) return NULL;
    char Id[16];
    snprintf(Id, sizeof(Id), "%u", CharacterID);
    const char* Params[1] = {Id};
    PGresult* Result = PQexecParams(MailConnection,
        Sent ? "SELECT m.id, extract(epoch FROM m.sent_at)::bigint, c.name, m.title, false, m.sent_alz, "
               "(SELECT string_agg(encode(i.slot, 'hex'), ',' ORDER BY i.position) FROM character_mail_item i WHERE i.mail_id = m.id) "
               "FROM character_mail m JOIN characters c ON c.id = m.recipient_id "
               "WHERE m.sender_id = $1::int AND NOT m.sender_deleted ORDER BY m.id DESC LIMIT 50"
             : "SELECT m.id, extract(epoch FROM m.sent_at)::bigint, m.sender_name, m.title, m.is_read, m.alz, "
               "(SELECT string_agg(encode(i.slot, 'hex'), ',' ORDER BY i.position) FROM character_mail_item i WHERE i.mail_id = m.id AND NOT i.claimed), m.returned "
               "FROM character_mail m WHERE m.recipient_id = $1::int AND NOT m.deleted AND m.sent_at >= now() - interval '90 days' ORDER BY m.id DESC LIMIT 50",
        1, NULL, Params, NULL, NULL, 0);
    if (!Result || PQresultStatus(Result) != PGRES_TUPLES_OK) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Mail list query failed: %s", MailConnection ? PQerrorMessage(MailConnection) : "no connection");
        PQclear(Result);
        return NULL;
    }
    return Result;
}

static Void MailCopyText(UInt8* Target, Int32 Size, const char* Text) {
    strncpy((char*)Target, Text, Size - 1);
}

static Int32 MailHexByte(const char* Hex) {
    Int32 Value = 0;
    for (Int32 Index = 0; Index < 2; Index += 1) {
        char C = Hex[Index];
        Value = Value * 16 + (C >= 'a' ? C - 'a' + 10 : (C >= 'A' ? C - 'A' + 10 : C - '0'));
    }
    return Value;
}

// Alz (u64) and up to 4 item slots of the record. Sent: Alz @70, slots @78 (20 bytes: Item 8, ItemOptions 8, duration type 4).
// Received: Alz @81, slots @90 (28 bytes: Item 8, ItemOptions 8, duration type 4, Unknown1 8). `Items` is a comma separated list of the
// hex encoded 30 byte RTItemSlot rows (Item 8, Unknown1 8, ItemOptions 8, SlotIndex 2, ItemDuration 4).
// The client previews the item with `type << 27` (0x140619AE8, 0x140619BE0): only the 5 bit type, 0x1F for a permanent item in the official capture.
static Void MailAppendAttachments(UInt8* Record, Bool Sent, const char* Alz, const char* Items) {
    UInt64 AlzValue = strtoull(Alz, NULL, 10);
    memcpy(Record + (Sent ? 70 : 81), &AlzValue, sizeof(AlzValue));

    Int32 Slot = 0;
    for (const char* Cursor = Items; Cursor[0] && Slot < 4; Slot += 1) {
        UInt8 Raw[30];
        for (Int32 Byte = 0; Byte < 30; Byte += 1) Raw[Byte] = (UInt8)MailHexByte(Cursor + Byte * 2);
        UInt8* Target = Record + (Sent ? 78 + Slot * 20 : 90 + Slot * 28);
        memcpy(Target, Raw, 8);
        memcpy(Target + 8, Raw + 16, 8);
        UInt32 DurationType = Raw[29] >> 3;
        memcpy(Target + 16, &DurationType, sizeof(DurationType));
        if (!Sent) memcpy(Target + 20, Raw + 8, 8);
        Cursor += 60;
        if (Cursor[0] == ',') Cursor += 1;
    }
}

static Void MailAppendRecords(PGresult* Result, Bool Sent) {
    Int32 Count = PQntuples(Result);
    Int32 Size = Sent ? MAIL_SENT_RECORD : MAIL_RECEIVED_RECORD;
    for (Int32 Index = 0; Index < Count; Index += 1) {
        UInt8* Record = PacketAppendMemory(Size);
        memset(Record, 0, Size);
        UInt32 ID = (UInt32)strtoul(PQgetvalue(Result, Index, 0), NULL, 10);
        UInt32 Time = (UInt32)strtoul(PQgetvalue(Result, Index, 1), NULL, 10);
        Bool Read = PQgetvalue(Result, Index, 4)[0] == 't';
        memcpy(Record, &ID, sizeof(ID));
        if (Sent) {
            memcpy(Record + 4, &Time, sizeof(Time));
            MailCopyText(Record + 12, 17, PQgetvalue(Result, Index, 2));
            MailCopyText(Record + 29, 41, PQgetvalue(Result, Index, 3));
            MailAppendAttachments(Record, Sent, PQgetvalue(Result, Index, 5), PQgetvalue(Result, Index, 6));
        }
        else {
            Record[4] = PQgetvalue(Result, Index, 7)[0] == 't' ? 3 : (Read ? 2 : 1);
            memcpy(Record + 5, &Time, sizeof(Time));
            Record[21] = 1;
            MailCopyText(Record + 22, 17, PQgetvalue(Result, Index, 2));
            MailCopyText(Record + 39, 41, PQgetvalue(Result, Index, 3));
            // The client treats the byte before the Alz (@80) and the byte before the first item (@89) as "already received"; it enables
            // Retornar only when the mail is read (category 2) and one of them is 0 with something attached.
            Record[80] = strtoull(PQgetvalue(Result, Index, 5), NULL, 10) ? 0 : 1;
            Record[89] = PQgetvalue(Result, Index, 6)[0] ? 0 : 1;
            MailAppendAttachments(Record, Sent, PQgetvalue(Result, Index, 5), PQgetvalue(Result, Index, 6));
        }
    }
}
/* count and highest id of the live mails: changes on delete and on new mail, not on reading */
static Int64 MailSignatureOf(UInt32 CharacterID) {
    Int64 Signature = -1;
    PGresult* Result = NULL;
    if (MailConnectionReady()) {
        char Id[16];
        snprintf(Id, sizeof(Id), "%u", CharacterID);
        const char* Params[1] = {Id};
        Result = PQexecParams(MailConnection, "SELECT count(*) * 1000000 + COALESCE(max(id), 0) FROM character_mail WHERE recipient_id = $1::int AND NOT deleted AND sent_at >= now() - interval '90 days'", 1, NULL, Params, NULL, NULL, 0);
    }
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) Signature = strtoll(PQgetvalue(Result, 0, 0), NULL, 10);
    PQclear(Result);
    return Signature;
}
#endif

static Void MailSendList(ClientContextRef Client, SocketRef Socket, SocketConnectionRef Connection, Bool Sent) {
    S2C_DATA_MESSENGER_LIST_2005* Response = Sent ? (S2C_DATA_MESSENGER_LIST_2005*)PacketInit(S2C_DATA_MESSENGER_LIST_2006) : PacketInit(S2C_DATA_MESSENGER_LIST_2005);
    Response->Command = Sent ? S2C_MESSENGER_LIST_2006 : S2C_MESSENGER_LIST_2005;
    Response->Data[0] = 1;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGresult* Result = MailQuery(Sent, Client->CharacterIndex >> 4);
    if (Result) {
        Response->Data[5] = (UInt8)PQntuples(Result);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Mail %s list sent to character %u: %d mails", Sent ? "sent" : "received", Client->CharacterIndex >> 4, PQntuples(Result));
        MailAppendRecords(Result, Sent);
        PQclear(Result);
    }
#else
    (void)Client;
#endif
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(OnMessengerList2005, C2S_MESSENGER_LIST_2005, C2S_DATA_MESSENGER_REQUEST) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    Client->MailTracked = true;
#ifdef CABAL_DATABASE_POSTGRESQL
    Client->MailSignature = MailSignatureOf(Client->CharacterIndex >> 4);
#endif
    MailSendList(Client, Socket, Connection, false);
}

CLIENT_PROCEDURE_BINDING(OnMessengerList2006, C2S_MESSENGER_LIST_2006, C2S_DATA_MESSENGER_REQUEST) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    MailSendList(Client, Socket, Connection, true);
}

Void MailPushUpdates(ServerContextRef Server) {
#ifdef CABAL_DATABASE_POSTGRESQL
    static Timestamp LastCheck = 0;
    if (Server->Timestamp == LastCheck) return;
    LastCheck = Server->Timestamp;

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index += 1) {
        SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = (ClientContextRef)Connection->Userdata;
        if (Client && (Client->Flags & CLIENT_FLAGS_AUTHENTICATED) && Client->EventTracked) {
            Int64 EventSignature = EventInventorySignature(Client->CharacterIndex >> 4);
            if (EventSignature >= 0 && EventSignature != Client->EventSignature) {
                Client->EventSignature = EventSignature;
                EventInventorySendList(Client, Server->ClientSocket, Connection);
            }
        }
        if (!Client || !(Client->Flags & CLIENT_FLAGS_AUTHENTICATED) || !Client->MailTracked) continue;

        Int64 Signature = MailSignatureOf(Client->CharacterIndex >> 4);
        if (Signature < 0 || Signature == Client->MailSignature) continue;
        Client->MailSignature = Signature;
        MailSendList(Client, Server->ClientSocket, Connection, false);
    }
#else
    (void)Server;
#endif
}