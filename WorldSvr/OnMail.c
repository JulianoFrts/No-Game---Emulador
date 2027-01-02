#include "DatabaseConnection.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "RuntimeLib/Item.h"
#include "Server.h"

/* Inbox: the mailbox is not stored yet, so every list is empty, as in the official capture of an empty mailbox. */
CLIENT_PROCEDURE_BINDING(MAIL_CHECK) {
    if (!Character) return SocketDisconnect(Socket, Connection);
    S2C_DATA_MAIL_CHECK* Response = PacketInit(S2C_DATA_MAIL_CHECK);
    Response->Command = S2C_MAIL_CHECK;
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(MAIL_LIST) {
    if (!Character) return SocketDisconnect(Socket, Connection);
    S2C_DATA_MAIL_LIST* Response = PacketInit(S2C_DATA_MAIL_LIST);
    Response->Command = S2C_MAIL_LIST;
    Response->Result = 0;
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(MAIL_STATUS) {
    if (!Character) return SocketDisconnect(Socket, Connection);
    S2C_DATA_MAIL_STATUS* Response = PacketInit(S2C_DATA_MAIL_STATUS);
    Response->Command = S2C_MAIL_STATUS;
    Response->Result = 0;
    return SocketSend(Socket, Connection, Response);
}

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>

/* Same connection settings as OnSettings.c; table from SQL/PostgreSQL/MasterDB/0010 */
static PGconn* MailConnection;

static Bool MailConnectionReady(Void) {
    if (MailConnection && PQstatus(MailConnection) == CONNECTION_OK) return true;
    if (MailConnection) { PQfinish(MailConnection); MailConnection = NULL; }
    MailConnection = ServerOptionsConnectDatabase("cabal-mail");
    return MailConnection && PQstatus(MailConnection) == CONNECTION_OK;
}

/* Stores the mail with its attachments in one transaction. Returns the new mail id, 0 when the recipient does not exist or the
 * store failed; the caller takes the items and Alz from the sender only after this succeeded. */
static UInt32 MailStore(Int32 Kind, Int32 SenderID, const Char* SenderNameOverride, const Char* Recipient, const Char* Title, const Char* Body, UInt64 Alz, const struct _RTItemSlot* Items, Int32 ItemCount) {
    if (!MailConnectionReady()) return 0;
    PGresult* Begin = PQexec(MailConnection, "BEGIN");
    Bool Started = Begin && PQresultStatus(Begin) == PGRES_COMMAND_OK;
    PQclear(Begin);
    if (!Started) return 0;

    char Sender[16], AlzText[24], KindText[16];
    snprintf(Sender, sizeof(Sender), "%d", SenderID);
    snprintf(AlzText, sizeof(AlzText), "%llu", (unsigned long long)Alz);
    snprintf(KindText, sizeof(KindText), "%d", Kind);
    const char* Params[7] = {
        Sender,
        Recipient,
        Title,
        Body,
        AlzText,
        SenderNameOverride ? SenderNameOverride : "",
        KindText
    };
    PGresult* Result = PQexecParams(MailConnection,
        "INSERT INTO character_mail(sender_id, sender_name, recipient_id, title, body, alz, sent_alz, kind) "
        "SELECT $1::int, COALESCE(NULLIF($6, ''), (SELECT name FROM characters WHERE id = $1::int), 'Sistema'), c.id, $3, $4, $5::bigint, $5::bigint, $7::smallint "
        "FROM characters c WHERE lower(c.name) = lower($2) LIMIT 1 RETURNING id",
        7, NULL, Params, NULL, NULL, 0);
    UInt32 MailID = 0;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) MailID = (UInt32)strtoul(PQgetvalue(Result, 0, 0), NULL, 10);
    PQclear(Result);

    Bool Ok = MailID != 0;
    for (Int32 Index = 0; Ok && Index < ItemCount; Index++) {
        char Id[16], Position[8], Hex[2 + sizeof(struct _RTItemSlot) * 2 + 1] = "\\x";
        snprintf(Id, sizeof(Id), "%u", MailID);
        snprintf(Position, sizeof(Position), "%d", Index);
        for (Int32 Byte = 0; Byte < (Int32)sizeof(struct _RTItemSlot); Byte++) snprintf(Hex + 2 + Byte * 2, 3, "%02x", ((const UInt8*)&Items[Index])[Byte]);
        const char* ItemParams[3] = {Id, Position, Hex};
        PGresult* Insert = PQexecParams(MailConnection, "INSERT INTO character_mail_item(mail_id, position, slot) VALUES ($1::int, $2::int, $3::bytea)", 3, NULL, ItemParams, NULL, NULL, 0);
        Ok = Insert && PQresultStatus(Insert) == PGRES_COMMAND_OK;
        PQclear(Insert);
    }

    PGresult* End = PQexec(MailConnection, Ok ? "COMMIT" : "ROLLBACK");
    Bool Committed = Ok && End && PQresultStatus(End) == PGRES_COMMAND_OK;
    PQclear(End);
    return Committed ? MailID : 0;
}

Bool ServerSendSystemMail(
    Int32 Kind,
    const Char* SenderName,
    const Char* Recipient,
    const Char* Title,
    const Char* Body,
    UInt64 Alz,
    const struct _RTItemSlot* Items,
    Int32 ItemCount
) {
    if (!Recipient || !Recipient[0] || ItemCount < 0 || ItemCount > 4) return false;
    const Char* EffectiveSender = (SenderName && SenderName[0]) ? SenderName : "Sistema";
    return MailStore(Kind, 0, EffectiveSender, Recipient, Title ? Title : "", Body ? Body : "", Alz, Items, ItemCount) != 0;
}
/* Returns the recipient's character id, 0 when there is no such character */
static UInt32 MailRecipientID(const Char* Recipient) {
    if (!MailConnectionReady()) return 0;
    const char* Params[1] = {Recipient};
    PGresult* Result = PQexecParams(MailConnection, "SELECT id FROM characters WHERE lower(name) = lower($1) LIMIT 1", 1, NULL, Params, NULL, NULL, 0);
    UInt32 ID = 0;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) ID = (UInt32)strtoul(PQgetvalue(Result, 0, 0), NULL, 10);
    PQclear(Result);
    return ID;
}

/* Number of mails in the recipient's inbox (the client allows 100), -1 on error */
static Int32 MailInboxCount(UInt32 CharacterID) {
    if (!MailConnectionReady()) return -1;
    char Id[16];
    snprintf(Id, sizeof(Id), "%u", CharacterID);
    const char* Params[1] = {Id};
    PGresult* Result = PQexecParams(MailConnection, "SELECT count(*) FROM character_mail WHERE recipient_id = $1::int AND NOT deleted AND sent_at >= now() - interval '90 days'", 1, NULL, Params, NULL, NULL, 0);
    Int32 Count = (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) ? atoi(PQgetvalue(Result, 0, 0)) : -1;
    PQclear(Result);
    return Count;
}

/* Copies the body of a mail the character received (Sent = false) or sent (Sent = true); false when it is not theirs */
static Bool MailLoadBody(Int32 CharacterID, UInt32 MailID, Bool Sent, Char* Body, Int32 BodySize) {
    if (!MailConnectionReady()) return false;
    char Id[16], Owner[16];
    snprintf(Id, sizeof(Id), "%u", MailID);
    snprintf(Owner, sizeof(Owner), "%d", CharacterID);
    const char* Params[2] = {Id, Owner};
    PGresult* Result = PQexecParams(MailConnection,
        Sent ? "SELECT body FROM character_mail WHERE id = $1::int AND sender_id = $2::int AND NOT sender_deleted"
             : "SELECT body FROM character_mail WHERE id = $1::int AND recipient_id = $2::int AND NOT deleted AND sent_at >= now() - interval '90 days'",
        2, NULL, Params, NULL, NULL, 0);
    Bool Found = false;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) {
        snprintf(Body, BodySize, "%s", PQgetvalue(Result, 0, 0));
        Found = true; /* lida so com o C2S 2118, que o cliente manda ao abrir */
    }
    PQclear(Result);
    return Found;
}
static Void MailMarkRead(Int32 CharacterID, UInt32 MailID) {
    if (!MailConnectionReady()) return;
    char Id[16], Owner[16];
    snprintf(Id, sizeof(Id), "%u", MailID);
    snprintf(Owner, sizeof(Owner), "%d", CharacterID);
    const char* Params[2] = {Id, Owner};
    PGresult* Result = PQexecParams(MailConnection, "UPDATE character_mail SET is_read = true WHERE id = $1::int AND recipient_id = $2::int AND NOT is_read", 2, NULL, Params, NULL, NULL, 0);
    if (!Result || PQresultStatus(Result) != PGRES_COMMAND_OK) LogMessageFormat(LOG_LEVEL_ERROR, "MAIL_MARK_READ failed: mail=%u %s", MailID, PQerrorMessage(MailConnection));
    PQclear(Result);
}

/* Anexo pendente impede apagar, a mesma regra do cliente (0x14061ADF0, msg 1522 "Voce nao pode deletar o e-mail com Alz ou itens anexados") */
#define MAIL_NOTHING_PENDING " AND alz = 0 AND NOT EXISTS (SELECT 1 FROM character_mail_item i WHERE i.mail_id = character_mail.id AND NOT i.claimed)"

/* Marks one mail the character received as deleted; returns how many rows changed */
static Int32 MailDelete(Int32 CharacterID, UInt32 MailID) {
    if (!MailConnectionReady()) return -1;
    char Id[16], Owner[16];
    snprintf(Id, sizeof(Id), "%u", MailID);
    snprintf(Owner, sizeof(Owner), "%d", CharacterID);
    const char* Params[2] = {Id, Owner};
    PGresult* Result = PQexecParams(MailConnection, "UPDATE character_mail SET deleted = true WHERE id = $1::int AND recipient_id = $2::int AND NOT deleted" MAIL_NOTHING_PENDING, 2, NULL, Params, NULL, NULL, 0);
    Int32 Count = (Result && PQresultStatus(Result) == PGRES_COMMAND_OK) ? atoi(PQcmdTuples(Result)) : -1;
    PQclear(Result);
    return Count;
}

/* Marks every mail the character received as deleted, except those with attachments not received yet; returns how many */
static Int32 MailDeleteAll(Int32 CharacterID) {
    if (!MailConnectionReady()) return -1;
    char Owner[16];
    snprintf(Owner, sizeof(Owner), "%d", CharacterID);
    const char* Params[1] = {Owner};
    PGresult* Result = PQexecParams(MailConnection, "UPDATE character_mail SET deleted = true WHERE recipient_id = $1::int AND NOT deleted" MAIL_NOTHING_PENDING, 1, NULL, Params, NULL, NULL, 0);
    Int32 Count = (Result && PQresultStatus(Result) == PGRES_COMMAND_OK) ? atoi(PQcmdTuples(Result)) : -1;
    PQclear(Result);
    return Count;
}
/* Hides sent mails from the sender's Sent tab (MailID 0xFFFFFFFF = all); the recipient keeps the mail */
static Int32 MailDeleteSent(Int32 CharacterID, UInt32 MailID) {
    if (!MailConnectionReady()) return -1;
    char Owner[16], Id[16];
    snprintf(Owner, sizeof(Owner), "%d", CharacterID);
    snprintf(Id, sizeof(Id), "%d", MailID == 0xFFFFFFFF ? -1 : (Int32)MailID);
    const char* Params[2] = {Owner, Id};
    PGresult* Result = PQexecParams(MailConnection, "UPDATE character_mail SET sender_deleted = true WHERE sender_id = $1::int AND NOT sender_deleted AND ($2::int = -1 OR id = $2::int)", 2, NULL, Params, NULL, NULL, 0);
    Int32 Count = (Result && PQresultStatus(Result) == PGRES_COMMAND_OK) ? atoi(PQcmdTuples(Result)) : -1;
    PQclear(Result);
    return Count;
}
/* Items of a mail the character received, as raw RTItemSlot rows; returns how many (0 when none or not theirs) */
static Int32 MailLoadItems(Int32 CharacterID, UInt32 MailID, struct _RTItemSlot* Items, Int32 Max) {
    if (!MailConnectionReady()) return 0;
    char Id[16], Owner[16];
    snprintf(Id, sizeof(Id), "%u", MailID);
    snprintf(Owner, sizeof(Owner), "%d", CharacterID);
    const char* Params[2] = {Id, Owner};
    PGresult* Result = PQexecParams(MailConnection,
        "SELECT encode(i.slot, 'hex') FROM character_mail_item i JOIN character_mail m ON m.id = i.mail_id "
        "WHERE m.id = $1::int AND m.recipient_id = $2::int AND NOT m.deleted AND NOT i.claimed AND m.sent_at >= now() - interval '90 days' ORDER BY i.position",
        2, NULL, Params, NULL, NULL, 0);
    Int32 Count = 0;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK) {
        for (Int32 Row = 0; Row < PQntuples(Result) && Count < Max; Row++) {
            const char* Hex = PQgetvalue(Result, Row, 0);
            if (strlen(Hex) != sizeof(struct _RTItemSlot) * 2) continue;
            for (Int32 Byte = 0; Byte < (Int32)sizeof(struct _RTItemSlot); Byte++) {
                unsigned Value = 0;
                sscanf(Hex + Byte * 2, "%2x", &Value);
                ((UInt8*)&Items[Count])[Byte] = (UInt8)Value;
            }
            Count += 1;
        }
    }
    PQclear(Result);
    return Count;
}

/* Removes the items from the mail in one statement (so two requests can never both get them); returns how many were removed */
static Int32 MailClaimItems(Int32 CharacterID, UInt32 MailID) {
    if (!MailConnectionReady()) return -1;
    char Id[16], Owner[16];
    snprintf(Id, sizeof(Id), "%u", MailID);
    snprintf(Owner, sizeof(Owner), "%d", CharacterID);
    const char* Params[2] = {Id, Owner};
    PGresult* Result = PQexecParams(MailConnection,
        "WITH gone AS (UPDATE character_mail_item i SET claimed = true FROM character_mail m WHERE i.mail_id = m.id AND m.id = $1::int AND m.recipient_id = $2::int AND NOT m.deleted AND NOT i.claimed AND m.sent_at >= now() - interval '90 days' RETURNING i.mail_id), "
        "mark AS (UPDATE character_mail SET attachments_taken = true WHERE id IN (SELECT mail_id FROM gone)) SELECT mail_id FROM gone",
        2, NULL, Params, NULL, NULL, 0);
    Int32 Count = (Result && PQresultStatus(Result) == PGRES_TUPLES_OK) ? PQntuples(Result) : -1;
    PQclear(Result);
    return Count;
}

/* Takes the Alz out of the mail (atomically) and returns the amount; 0 when there is none */
static UInt64 MailClaimAlz(Int32 CharacterID, UInt32 MailID) {
    if (!MailConnectionReady()) return 0;
    char Id[16], Owner[16];
    snprintf(Id, sizeof(Id), "%u", MailID);
    snprintf(Owner, sizeof(Owner), "%d", CharacterID);
    const char* Params[2] = {Id, Owner};
    PGresult* Result = PQexecParams(MailConnection,
        "WITH old AS (SELECT id, alz FROM character_mail WHERE id = $1::int AND recipient_id = $2::int AND NOT deleted AND alz > 0 AND sent_at >= now() - interval '90 days' FOR UPDATE) "
        "UPDATE character_mail m SET alz = 0, attachments_taken = true FROM old WHERE m.id = old.id RETURNING old.alz",
        2, NULL, Params, NULL, NULL, 0);
    UInt64 Alz = 0;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) Alz = strtoull(PQgetvalue(Result, 0, 0), NULL, 10);
    PQclear(Result);
    return Alz;
}
/* Returns a mail the character received to its sender with the attachments still in it. Result as the client expects:
 * 0 returned, 3 sender not found, 4 sender mailbox full, 1 not allowed (attachments already taken, already returned, not theirs). */
static UInt32 MailReturn(Int32 CharacterID, UInt32 MailID, Char* SenderName, Int32 NameSize) {
    if (!MailConnectionReady()) return 1;
    char Id[16], Owner[16];
    snprintf(Id, sizeof(Id), "%u", MailID);
    snprintf(Owner, sizeof(Owner), "%d", CharacterID);
    UInt32 Outcome = 1;

    PGresult* Begin = PQexec(MailConnection, "BEGIN");
    Bool Started = Begin && PQresultStatus(Begin) == PGRES_COMMAND_OK;
    PQclear(Begin);
    if (!Started) return 1;

    const char* Params[2] = {Id, Owner};
    PGresult* Result = PQexecParams(MailConnection,
        "SELECT m.sender_id, c.name, (SELECT count(*) FROM character_mail x WHERE x.recipient_id = m.sender_id AND NOT x.deleted AND x.sent_at >= now() - interval '90 days') "
        "FROM character_mail m LEFT JOIN characters c ON c.id = m.sender_id "
        "WHERE m.id = $1::int AND m.recipient_id = $2::int AND NOT m.deleted AND NOT m.attachments_taken AND NOT m.returned AND m.sent_at >= now() - interval '90 days' "
        "AND (m.alz > 0 OR EXISTS (SELECT 1 FROM character_mail_item i WHERE i.mail_id = m.id AND NOT i.claimed)) FOR UPDATE OF m",
        2, NULL, Params, NULL, NULL, 0);
    Bool Ok = false;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) {
        if (PQgetisnull(Result, 0, 1)) Outcome = 3;
        else if (atoi(PQgetvalue(Result, 0, 2)) >= 100) Outcome = 4;
        else {
            snprintf(SenderName, NameSize, "%s", PQgetvalue(Result, 0, 1));
            const char* Insert[2] = {Id, Owner};
            PGresult* Copy = PQexecParams(MailConnection,
                "INSERT INTO character_mail(sender_id, sender_name, recipient_id, title, body, alz, sent_alz, returned) "
                "SELECT $2::int, COALESCE((SELECT name FROM characters WHERE id = $2::int), ''), m.sender_id, m.title, m.body, m.alz, m.alz, true "
                "FROM character_mail m WHERE m.id = $1::int RETURNING id",
                2, NULL, Insert, NULL, NULL, 0);
            if (Copy && PQresultStatus(Copy) == PGRES_TUPLES_OK && PQntuples(Copy) == 1) {
                const char* Move[2] = {Id, PQgetvalue(Copy, 0, 0)};
                PGresult* Items = PQexecParams(MailConnection, "INSERT INTO character_mail_item(mail_id, position, slot) SELECT $2::int, position, slot FROM character_mail_item WHERE mail_id = $1::int AND NOT claimed", 2, NULL, Move, NULL, NULL, 0);
                Bool ItemsOk = Items && PQresultStatus(Items) == PGRES_COMMAND_OK;
                PQclear(Items);
                const char* Close[1] = {Id};
                PGresult* Done = PQexecParams(MailConnection, "UPDATE character_mail SET deleted = true, alz = 0 WHERE id = $1::int", 1, NULL, Close, NULL, NULL, 0);
                Ok = ItemsOk && Done && PQresultStatus(Done) == PGRES_COMMAND_OK;
                PQclear(Done);
            }
            PQclear(Copy);
            if (Ok) Outcome = 0;
        }
    }
    PQclear(Result);

    PGresult* End = PQexec(MailConnection, Outcome == 0 ? "COMMIT" : "ROLLBACK");
    PQclear(End);
    return Outcome;
}
/* Takes an event inventory item out of the list (atomically); false when it is not the character's or was already received */
static Bool EventClaimItem(Int32 CharacterID, UInt32 EventItemID, UInt64* Item, UInt64* Options, UInt32* Duration, Int32* Days) {
    if (!MailConnectionReady()) return false;
    char Id[16], Owner[16];
    snprintf(Id, sizeof(Id), "%u", EventItemID);
    snprintf(Owner, sizeof(Owner), "%d", CharacterID);
    const char* Params[2] = {Id, Owner};
    PGresult* Result = PQexecParams(MailConnection,
        "UPDATE character_event_item SET claimed = true WHERE id = $1::int AND character_id = $2::int AND NOT claimed RETURNING item, item_options, kind, item_days",
        2, NULL, Params, NULL, NULL, 0);
    Bool Found = Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1;
    if (Found) {
        *Item = (UInt64)strtoll(PQgetvalue(Result, 0, 0), NULL, 10);
        *Options = (UInt64)strtoll(PQgetvalue(Result, 0, 1), NULL, 10);
        *Duration = (UInt32)strtoul(PQgetvalue(Result, 0, 2), NULL, 10);
        *Days = atoi(PQgetvalue(Result, 0, 3));
    }
    PQclear(Result);
    return Found;
}

/* Puts back an event item whose slot turned out not to be usable */
static Void EventRestoreItem(UInt32 EventItemID) {
    if (!MailConnectionReady()) return;
    char Id[16];
    snprintf(Id, sizeof(Id), "%u", EventItemID);
    const char* Params[1] = {Id};
    PGresult* Result = PQexecParams(MailConnection, "UPDATE character_event_item SET claimed = false WHERE id = $1::int", 1, NULL, Params, NULL, NULL, 0);
    PQclear(Result);
}
/* Cash inventory: the unreceived items of a character (newest first, as the user asked), as 21 byte official records appended to the packet being built.
 * No maximo 200 por vez (4 KB): no login a lista divide o buffer de envio de 64 KB com o INITIALIZE, e estourar desconecta. Os demais aparecem
 * quando o cliente pede a lista de novo (abrir ou atualizar a aba). */
Int32 CashAppendList(Int32 CharacterID) {
    if (!MailConnectionReady()) return 0;
    char Owner[16];
    snprintf(Owner, sizeof(Owner), "%d", CharacterID);
    const char* Params[1] = {Owner};
    PGresult* Result = PQexecParams(MailConnection,
        "SELECT id, item, item_options, duration_index FROM character_cash_item WHERE character_id = $1::int AND NOT claimed ORDER BY purchased_at DESC, id DESC LIMIT 200",
        1, NULL, Params, NULL, NULL, 0);
    Int32 Count = 0;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK) {
        Count = PQntuples(Result);
        for (Int32 Row = 0; Row < Count; Row++) {
            UInt8* Record = PacketAppendMemory(21);
            UInt32 ID = (UInt32)strtoul(PQgetvalue(Result, Row, 0), NULL, 10);
            UInt64 Item = (UInt64)strtoll(PQgetvalue(Result, Row, 1), NULL, 10);
            UInt64 Options = (UInt64)strtoll(PQgetvalue(Result, Row, 2), NULL, 10);
            memcpy(Record, &ID, 4);
            memcpy(Record + 4, &Item, 8);
            memcpy(Record + 12, &Options, 8);
            Record[20] = (UInt8)atoi(PQgetvalue(Result, Row, 3));
        }
    }
    PQclear(Result);
    return Count;
}

/* Takes one cash item out of the list atomically; false when it is not the character's or was already received */
static Bool CashClaimItem(Int32 CharacterID, UInt32 ID, UInt64* Item, UInt64* Options, Int32* DurationIndex, Int32* Days) {
    if (!MailConnectionReady()) return false;
    char Id[16], Owner[16];
    snprintf(Id, sizeof(Id), "%u", ID);
    snprintf(Owner, sizeof(Owner), "%d", CharacterID);
    const char* Params[2] = {Id, Owner};
    PGresult* Result = PQexecParams(MailConnection,
        "UPDATE character_cash_item SET claimed = true WHERE id = $1::int AND character_id = $2::int AND NOT claimed RETURNING item, item_options, duration_index, days",
        2, NULL, Params, NULL, NULL, 0);
    Bool Found = Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1;
    if (Found) {
        *Item = (UInt64)strtoll(PQgetvalue(Result, 0, 0), NULL, 10);
        *Options = (UInt64)strtoll(PQgetvalue(Result, 0, 1), NULL, 10);
        *DurationIndex = atoi(PQgetvalue(Result, 0, 2));
        *Days = atoi(PQgetvalue(Result, 0, 3));
    }
    PQclear(Result);
    return Found;
}

/* Adds an item bought in the cash shop to the cash inventory of the character (received later with C2S 419) */
Bool CashAddItem(Int32 CharacterID, UInt64 Item, UInt64 Options, Int32 DurationIndex, Int32 Days) {
    if (!MailConnectionReady()) return false;

    /* Normalizacao de duracao: nunca armazenar "permanente + data de validade" (indice 31 com days>0)
       nem "indefinido + data de validade" (indice 0 com days>0). Recalcula para o indice time-limited
       adequado ou para 31 (permanente sem data) quando days == 0. */
    Int32 RawIndex = DurationIndex;
    Int32 RawDays = Days;
    if (Days > 0 && (DurationIndex == 31 || DurationIndex == 0)) {
        DurationIndex = RTItemDurationIndexForDays(Days);
        LogMessageFormat(LOG_LEVEL_WARNING, "CASH_ITEM duration normalized: char=%d raw_index=%d raw_days=%d -> normalized_index=%d",
            CharacterID, RawIndex, RawDays, DurationIndex);
    } else if (Days == 0 && DurationIndex != 31) {
        DurationIndex = 31;
        LogMessageFormat(LOG_LEVEL_WARNING, "CASH_ITEM duration normalized: char=%d raw_index=%d days=0 -> permanent_index=31",
            CharacterID, RawIndex);
    }

    char Owner[16], ItemText[24], OptionsText[24], Duration[16], DaysText[16];
    snprintf(Owner, sizeof(Owner), "%d", CharacterID);
    snprintf(ItemText, sizeof(ItemText), "%lld", (long long)Item);
    snprintf(OptionsText, sizeof(OptionsText), "%lld", (long long)Options);
    snprintf(Duration, sizeof(Duration), "%d", DurationIndex);
    snprintf(DaysText, sizeof(DaysText), "%d", Days);
    const char* Params[5] = {Owner, ItemText, OptionsText, Duration, DaysText};
    PGresult* Result = PQexecParams(MailConnection,
        "INSERT INTO character_cash_item (character_id, item, item_options, duration_index, days) VALUES ($1::int, $2::bigint, $3::bigint, $4::int, $5::int)",
        5, NULL, Params, NULL, NULL, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    PQclear(Result);
    return Ok;
}

static Void CashRestoreItem(UInt32 ID) {
    if (!MailConnectionReady()) return;
    char Id[16];
    snprintf(Id, sizeof(Id), "%u", ID);
    const char* Params[1] = {Id};
    PGresult* Result = PQexecParams(MailConnection, "UPDATE character_cash_item SET claimed = false WHERE id = $1::int", 1, NULL, Params, NULL, NULL, 0);
    PQclear(Result);
}
#else
static Int32 CashAppendList(Int32 CharacterID) { (void)CharacterID; return 0; }
static Bool CashClaimItem(Int32 CharacterID, UInt32 ID, UInt64* Item, UInt64* Options, Int32* DurationIndex, Int32* Days) { (void)CharacterID; (void)ID; (void)Item; (void)Options; (void)DurationIndex; (void)Days; return false; }
static Void CashRestoreItem(UInt32 ID) { (void)ID; }
Bool CashAddItem(Int32 CharacterID, UInt64 Item, UInt64 Options, Int32 DurationIndex, Int32 Days) { (void)CharacterID; (void)Item; (void)Options; (void)DurationIndex; (void)Days; return false; }
static Bool EventClaimItem(Int32 CharacterID, UInt32 EventItemID, UInt64* Item, UInt64* Options, UInt32* Duration, Int32* Days) { (void)CharacterID; (void)EventItemID; (void)Item; (void)Options; (void)Duration; (void)Days; return false; }
static Void EventRestoreItem(UInt32 EventItemID) { (void)EventItemID; }
static UInt32 MailReturn(Int32 CharacterID, UInt32 MailID, Char* SenderName, Int32 NameSize) { (void)CharacterID; (void)MailID; (void)SenderName; (void)NameSize; return 1; }
static Int32 MailLoadItems(Int32 CharacterID, UInt32 MailID, struct _RTItemSlot* Items, Int32 Max) { (void)CharacterID; (void)MailID; (void)Items; (void)Max; return 0; }
static Int32 MailClaimItems(Int32 CharacterID, UInt32 MailID) { (void)CharacterID; (void)MailID; return -1; }
static UInt64 MailClaimAlz(Int32 CharacterID, UInt32 MailID) { (void)CharacterID; (void)MailID; return 0; }
static Int32 MailDeleteSent(Int32 CharacterID, UInt32 MailID) { (void)CharacterID; (void)MailID; return -1; }
static Int32 MailDeleteAll(Int32 CharacterID) { (void)CharacterID; return -1; }
static Int32 MailDelete(Int32 CharacterID, UInt32 MailID) { (void)CharacterID; (void)MailID; return -1; }
static Void MailMarkRead(Int32 CharacterID, UInt32 MailID) { (void)CharacterID; (void)MailID; }
static UInt32 MailRecipientID(const Char* Recipient) { (void)Recipient; return 0; }
static Int32 MailInboxCount(UInt32 CharacterID) { (void)CharacterID; return -1; }
static UInt32 MailStore(Int32 Kind, Int32 SenderID, const Char* SenderNameOverride, const Char* Recipient, const Char* Title, const Char* Body, UInt64 Alz, const struct _RTItemSlot* Items, Int32 ItemCount) { (void)Kind; (void)SenderID; (void)SenderNameOverride; (void)Recipient; (void)Title; (void)Body; (void)Alz; (void)Items; (void)ItemCount; return 0; }
static Bool MailLoadBody(Int32 CharacterID, UInt32 MailID, Bool Sent, Char* Body, Int32 BodySize) { (void)CharacterID; (void)MailID; (void)Sent; (void)Body; (void)BodySize; return false; }
#endif

/* RTItemDuration word of an item: 5 bit duration type plus, when the type has a lifetime (or Days is given), the expiry date (year since 2000, month, day,
 * hour, minute) in the server's local time (Time.UtcOffsetHours hours, default -3). Layout confirmed by the official cash item
 * received in capture 20261031-171842 (type 20 = 90 days, date 90 days after the purchase). */
static UInt32 MailItemDurationWord(Int32 DurationIndex, Int32 Days) { return RTItemDurationWord(DurationIndex, Days); }

#define MAIL_MAX_TEXT 1000

/* Mails with up to 4 items and Alz: validated first, stored in the database, and only then taken from the sender */
CLIENT_PROCEDURE_BINDING(MAIL_SEND) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    S2C_DATA_MAIL_SEND* Response = PacketInit(S2C_DATA_MAIL_SEND);
    Response->Command = S2C_MAIL_SEND;
    Response->Result = 8;

    UInt32 Length = Packet->Signature.Length;
    if (Length < sizeof(C2S_DATA_MAIL_SEND) + 1 || Packet->TextLength > MAIL_MAX_TEXT ||
        Length != sizeof(C2S_DATA_MAIL_SEND) + (UInt32)Packet->TextLength + 1) {
        LogMessageFormat(LOG_LEVEL_ERROR, "MAIL_SEND refused: length=%u text=%u", Length, (UInt32)Packet->TextLength);
        return SocketSend(Socket, Connection, Response);
    }

    // The recipient must exist (client message "O nome do personagem est\u00e1 incorreto ou n\u00e3o existe") and have room (100 mails)
    Char RecipientName[26] = { 0 };
    memcpy(RecipientName, Packet->Recipient, sizeof(Packet->Recipient));
    UInt32 RecipientID = MailRecipientID(RecipientName);
    if (!RecipientID) {
        LogMessageFormat(LOG_LEVEL_ERROR, "MAIL_SEND refused: recipient %s does not exist", RecipientName);
        Response->Result = 6;
        return SocketSend(Socket, Connection, Response);
    }
    if (MailInboxCount(RecipientID) >= 100) {
        Response->Result = 9;
        return SocketSend(Socket, Connection, Response);
    }

    UInt64 Alz = Packet->Alz;
    if (Alz > Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ]) {
        LogMessageFormat(LOG_LEVEL_ERROR, "MAIL_SEND refused: alz=%llu", (unsigned long long)Alz);
        Response->Result = 5;
        return SocketSend(Socket, Connection, Response);
    }

    struct _RTItemSlot Items[4];
    Int32 SlotIndices[4];
    Int32 ItemCount = 0;
    for (Int32 Index = 0; Index < 4; Index++) {
        Int32 SlotIndex = Packet->InventorySlots[Index];
        if (SlotIndex == -1) continue;

        Bool Duplicate = false;
        for (Int32 Previous = 0; Previous < ItemCount; Previous++) if (SlotIndices[Previous] == SlotIndex) Duplicate = true;
        RTItemSlotRef ItemSlot = Duplicate ? NULL : RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex);
        // Bound items cannot be mailed
        if (!ItemSlot || RTItemIsWarOnly(ItemSlot->Item) || ItemSlot->Item.IsCharacterBinding || ItemSlot->Item.IsAccountBinding || ItemSlot->Item.IsTradableBinding) {
            LogMessageFormat(LOG_LEVEL_ERROR, "MAIL_SEND refused: item slot %d", SlotIndex);
            Response->Result = 3;
            return SocketSend(Socket, Connection, Response);
        }
        Items[ItemCount] = *ItemSlot;
        SlotIndices[ItemCount] = SlotIndex;
        ItemCount += 1;
    }

    Char Recipient[26] = { 0 }, Title[42] = { 0 }, Body[MAIL_MAX_TEXT + 1] = { 0 };
    memcpy(Recipient, Packet->Recipient, sizeof(Packet->Recipient));
    memcpy(Title, Packet->Title, sizeof(Packet->Title));
    memcpy(Body, Packet->Text, Packet->TextLength);

    UInt32 MailID = MailStore(MAIL_KIND_COMMON, Client->CharacterDatabaseID, NULL, Recipient, Title, Body, Alz, Items, ItemCount);
    if (!MailID) {
        LogMessageFormat(LOG_LEVEL_ERROR, "MAIL_SEND failed: recipient=%s", Recipient);
        return SocketSend(Socket, Connection, Response);
    }

    // The mail is stored: now take the attachments from the sender
    for (Int32 Index = 0; Index < ItemCount; Index++) RTInventoryClearSlot(Runtime, &Character->InventoryInfo, SlotIndices[Index]);
    if (Alz || ItemCount) {
        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= Alz;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        /* O correio ja esta gravado: salva o remetente agora, para uma queda do canal nao deixar o anexo nos dois */
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
    }
    LogMessageFormat(LOG_LEVEL_INFO, "MAIL_SEND mail=%u recipient=%s items=%d alz=%llu", MailID, Recipient, ItemCount, (unsigned long long)Alz);

    Response->Result = 0;
    Response->MailID = MailID;
    snprintf(Response->Recipient, sizeof(Response->Recipient), "%s", Recipient);
    Response->SenderAlz = (UInt32)MIN(Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ], (UInt64)0xFFFFFFFF);
    return SocketSend(Socket, Connection, Response);
}
static Void MailRead(ServerContextRef Server, SocketRef Socket, ClientContextRef Client, SocketConnectionRef Connection, UInt32 MailID, Bool Sent) {
    Char Body[MAIL_MAX_TEXT + 1] = { 0 };
    Bool Found = MailLoadBody(Client->CharacterDatabaseID, MailID, Sent, Body, sizeof(Body));
    UInt16 TextLength = Found ? (UInt16)strlen(Body) : 0;

    if (Sent) {
        S2C_DATA_MAIL_READ_SENT* Response = PacketInit(S2C_DATA_MAIL_READ_SENT);
        Response->Command = S2C_MAIL_READ_SENT;
        Response->Result = Found ? 1 : 0;
        Response->MailID = MailID;
        Response->TextLength = TextLength;
        PacketAppendMemoryCopy(Body, TextLength + 1);
        SocketSend(Socket, Connection, Response);
    }
    else {
        S2C_DATA_MAIL_READ* Response = PacketInit(S2C_DATA_MAIL_READ);
        Response->Command = S2C_MAIL_READ;
        Response->Result = Found ? 1 : 0;
        Response->MailID = MailID;
        Response->TextLength = TextLength;
        PacketAppendMemoryCopy(Body, TextLength + 1);
        SocketSend(Socket, Connection, Response);
    }
}

CLIENT_PROCEDURE_BINDING(MAIL_READ) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);
    MailRead(Server, Socket, Client, Connection, Packet->MailID, false);
}

CLIENT_PROCEDURE_BINDING(MAIL_MARK_READ) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);
    MailMarkRead(Client->CharacterDatabaseID, Packet->MailID);
}

CLIENT_PROCEDURE_BINDING(MAIL_READ_SENT) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);
    MailRead(Server, Socket, Client, Connection, Packet->MailID, true);
}

CLIENT_PROCEDURE_BINDING(MAIL_RECIPIENT) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    Char Recipient[18] = { 0 };
    memcpy(Recipient, Packet->Recipient, sizeof(Packet->Recipient));
    UInt32 ID = MailRecipientID(Recipient);

    S2C_DATA_MAIL_RECIPIENT* Response = PacketInit(S2C_DATA_MAIL_RECIPIENT);
    Response->Command = S2C_MAIL_RECIPIENT;
    if (ID) {
        Response->Result = 1;
        Response->CharacterIndex = ID * 16;
        Response->Unknown1 = 5;
        Response->Unknown2 = 9;
        Response->Unknown3 = 0x1140;
    }
    return SocketSend(Socket, Connection, Response);
}

/* Marks every mail the character received as deleted (Deletar Tudo); returns how many */
CLIENT_PROCEDURE_BINDING(MAIL_DELETE) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);
    Int32 Count = Packet->MailID == 0xFFFFFFFF ? MailDeleteAll(Client->CharacterDatabaseID) : MailDelete(Client->CharacterDatabaseID, Packet->MailID);
    LogMessageFormat(LOG_LEVEL_INFO, "MAIL_DELETE mail=%u deleted=%d", Packet->MailID, Count);

    S2C_DATA_MAIL_DELETE* Response = PacketInit(S2C_DATA_MAIL_DELETE);
    Response->Command = S2C_MAIL_DELETE;
    Response->Result = Count < 0 || (Count == 0 && Packet->MailID != 0xFFFFFFFF) ? 1 : 0;
    Response->MailID = Packet->MailID;
    return SocketSend(Socket, Connection, Response);
}
CLIENT_PROCEDURE_BINDING(MAIL_DELETE_SENT) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);
    Int32 Count = MailDeleteSent(Client->CharacterDatabaseID, Packet->MailID);
    LogMessageFormat(LOG_LEVEL_INFO, "MAIL_DELETE_SENT mail=%u deleted=%d", Packet->MailID, Count);

    S2C_DATA_MAIL_DELETE_SENT* Response = PacketInit(S2C_DATA_MAIL_DELETE_SENT);
    Response->Command = S2C_MAIL_DELETE_SENT;
    Response->Result = Count < 0 ? 0 : 1;
    Response->MailID = Packet->MailID;
    return SocketSend(Socket, Connection, Response);
}
CLIENT_PROCEDURE_BINDING(MAIL_RECEIVE_ITEMS) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    S2C_DATA_MAIL_RECEIVE_ITEMS* Response = PacketInit(S2C_DATA_MAIL_RECEIVE_ITEMS);
    Response->Command = S2C_MAIL_RECEIVE_ITEMS;
    Response->Result = 1;
    Response->MailID = Packet->MailID;

    struct _RTItemSlot Items[4];
    Int32 Count = MailLoadItems(Client->CharacterDatabaseID, Packet->MailID, Items, 4);
    Bool Valid = Count > 0;
    for (Int32 Index = 0; Valid && Index < Count; Index++) {
        Int32 SlotIndex = Packet->Slots[Index];
        Valid = SlotIndex >= 0 && SlotIndex < RUNTIME_INVENTORY_TOTAL_SIZE && RTInventoryIsSlotEmpty(Runtime, &Character->InventoryInfo, SlotIndex);
        for (Int32 Previous = 0; Valid && Previous < Index; Previous++) if (Packet->Slots[Previous] == SlotIndex) Valid = false;
    }
    if (!Valid || MailClaimItems(Client->CharacterDatabaseID, Packet->MailID) != Count) {
        LogMessageFormat(LOG_LEVEL_ERROR, "MAIL_RECEIVE_ITEMS refused: mail=%u items=%d slots=%d,%d,%d,%d", Packet->MailID, Count, Packet->Slots[0], Packet->Slots[1], Packet->Slots[2], Packet->Slots[3]);
        return SocketSend(Socket, Connection, Response);
    }

    Response->Result = 0;
    Response->Count = Count;
    // The client receiver (0x1408DB4A8) always reads 4 slots and skips the ones with a zero item; official frame of 138 bytes
    struct _RTItemSlot* Out = (struct _RTItemSlot*)PacketAppendMemory(sizeof(struct _RTItemSlot) * 4);
    memset(Out, 0, sizeof(struct _RTItemSlot) * 4);
    for (Int32 Index = 0; Index < Count; Index++) {
        Items[Index].SlotIndex = (UInt16)Packet->Slots[Index];
        if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Items[Index])) {
            LogMessageFormat(LOG_LEVEL_ERROR, "MAIL_RECEIVE_ITEMS: could not place item %u in slot %d", Items[Index].Item.ID, Packet->Slots[Index]);
        }
        Out[Index] = Items[Index];
    }
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    LogMessageFormat(LOG_LEVEL_INFO, "MAIL_RECEIVE_ITEMS mail=%u items=%d", Packet->MailID, Count);
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(MAIL_RECEIVE_ALZ) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    S2C_DATA_MAIL_RECEIVE_ALZ* Response = PacketInit(S2C_DATA_MAIL_RECEIVE_ALZ);
    Response->Command = S2C_MAIL_RECEIVE_ALZ;
    Response->Result = 1;
    Response->MailID = Packet->MailID;

    UInt64 Alz = MailClaimAlz(Client->CharacterDatabaseID, Packet->MailID);
    if (Alz) {
        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] += Alz;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
        Response->Result = 0;
        // The client receiver (0x1408DB310) replaces its Alz by this value and shows the difference as the amount received
        Response->Alz = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    }
    LogMessageFormat(LOG_LEVEL_INFO, "MAIL_RECEIVE_ALZ mail=%u alz=%llu", Packet->MailID, (unsigned long long)Alz);
    return SocketSend(Socket, Connection, Response);
}
CLIENT_PROCEDURE_BINDING(MAIL_RETURN) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    S2C_DATA_MAIL_RETURN* Response = PacketInit(S2C_DATA_MAIL_RETURN);
    Response->Command = S2C_MAIL_RETURN;
    Response->MailID = Packet->MailID;
    Response->Result = MailReturn(Client->CharacterDatabaseID, Packet->MailID, Response->Name, sizeof(Response->Name));
    LogMessageFormat(LOG_LEVEL_INFO, "MAIL_RETURN mail=%u result=%u to=%s", Packet->MailID, Response->Result, Response->Name);
    return SocketSend(Socket, Connection, Response);
}
CLIENT_PROCEDURE_BINDING(EVENT_RECEIVE_ITEM) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    S2C_DATA_EVENT_RECEIVE_ITEM* Response = PacketInit(S2C_DATA_EVENT_RECEIVE_ITEM);
    Response->Command = S2C_EVENT_RECEIVE_ITEM;
    Response->Result = 0;

    Int32 SlotIndex = Packet->SlotCount >= 1 ? (Int32)Packet->Slots[0] : -1;
    LogMessageFormat(LOG_LEVEL_INFO, "EVENT_RECEIVE_ITEM event=%u slots=%d first=%d", Packet->EventItemID, (Int32)Packet->SlotCount, SlotIndex);
    if (SlotIndex < 0 || SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE || !RTInventoryIsSlotEmpty(Runtime, &Character->InventoryInfo, SlotIndex)) {
        return SocketSend(Socket, Connection, Response);
    }

    UInt64 Item = 0, Options = 0;
    UInt32 Duration = 0;
    Int32 Days = 0;
    if (!EventClaimItem(Client->CharacterDatabaseID, Packet->EventItemID, &Item, &Options, &Duration, &Days)) return SocketSend(Socket, Connection, Response);

    struct _RTItemSlot Slot = { 0 };
    Slot.Item.Serial = Item;
    Slot.ItemOptions = Options;
    Slot.SlotIndex = (UInt16)SlotIndex;
    // `kind` of the event record is the duration type of the item (0 = permanent), the same 5 bit field the quest rewards use
    // The event record's kind is the 5 bit duration type of the item; 0 with no days means permanent (type 31, as the official server sends)
    Slot.ItemDuration.Serial = MailItemDurationWord(Duration ? (Int32)Duration : (Days > 0 ? 0 : 31), Days);
    if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Slot)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_RECEIVE_ITEM: item %llx could not be placed in slot %d", (unsigned long long)Item, SlotIndex);
        EventRestoreItem(Packet->EventItemID);
        return SocketSend(Socket, Connection, Response);
    }
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;

    Response->Result = 1;
    return SocketSend(Socket, Connection, Response);
}
CLIENT_PROCEDURE_BINDING(CLIENT_READY_QUERY) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);
    const char* Reply = (ServerOptionsGet()->ReplyReadyQuery ? "1" : "0");
    if (!Reply || Reply[0] != '1') return;

    S2C_DATA_CLIENT_READY_QUERY* Response = PacketInit(S2C_DATA_CLIENT_READY_QUERY);
    Response->Command = S2C_CLIENT_READY_QUERY;
    Response->Result = 1;
    return SocketSend(Socket, Connection, Response);
}
CLIENT_PROCEDURE_BINDING(CASH_INVENTORY_LIST) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);
    S2C_DATA_CASH_INVENTORY_LIST* Response = PacketInit(S2C_DATA_CASH_INVENTORY_LIST);
    Response->Command = S2C_CASH_INVENTORY_LIST;
    Response->Result = 5;
    Response->Count = (UInt16)CashAppendList(Client->CharacterDatabaseID);
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(CASH_INVENTORY_RECEIVE) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    S2C_DATA_CASH_INVENTORY_RECEIVE* Response = PacketInit(S2C_DATA_CASH_INVENTORY_RECEIVE);
    Response->Command = S2C_CASH_INVENTORY_RECEIVE;
    Response->ID = 0;
    Response->SlotIndex = 0xFFFF;

    UInt64 Item = 0, Options = 0;
    Int32 DurationIndex = 31, Days = 0;
    if (!CashClaimItem(Client->CharacterDatabaseID, Packet->ID, &Item, &Options, &DurationIndex, &Days)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "CASH_INVENTORY_RECEIVE refused: id=%u reason=claim_failed", Packet->ID);
        SocketSend(Socket, Connection, Response);
        return;
    }

    /* 1) Respeita o SlotIndex enviado pelo cliente (com fallback para o primeiro slot livre nas abas do inventario) */
    Int32 SlotIndex = -1;
    if (Packet->SlotIndex < RUNTIME_INVENTORY_TOTAL_SIZE &&
        RTInventoryIsSlotEmpty(Runtime, &Character->InventoryInfo, (Int32)Packet->SlotIndex)) {
        SlotIndex = (Int32)Packet->SlotIndex;
    } else if (Packet->SlotIndex >= 51 && (Packet->SlotIndex - 51) < RUNTIME_INVENTORY_TOTAL_SIZE &&
               RTInventoryIsSlotEmpty(Runtime, &Character->InventoryInfo, (Int32)(Packet->SlotIndex - 51))) {
        SlotIndex = (Int32)(Packet->SlotIndex - 51);
    } else {
        for (Int32 Candidate = 0; Candidate < RUNTIME_INVENTORY_TOTAL_SIZE; Candidate++) {
            if (RTInventoryIsSlotEmpty(Runtime, &Character->InventoryInfo, Candidate)) {
                SlotIndex = Candidate;
                break;
            }
        }
    }
    if (SlotIndex < 0 || SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) {
        LogMessageFormat(LOG_LEVEL_ERROR, "CASH_INVENTORY_RECEIVE refused: id=%u slot=%d reason=inventory_full", Packet->ID, SlotIndex);
        CashRestoreItem(Packet->ID);
        SocketSend(Socket, Connection, Response);
        return;
    }

    /* 2) Colocar no inventario do jogador */
    RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, (UInt32)(Item & RUNTIME_ITEM_MASK_INDEX));
    Options = RTItemNormalizeOptions(ItemData, Options);

    struct _RTItemSlot Slot = { 0 };
    Slot.Item.Serial = Item;
    Slot.ItemOptions = Options;
    Slot.SlotIndex = (UInt16)SlotIndex;
    Slot.ItemDuration.Serial = MailItemDurationWord(DurationIndex, Days);
    if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Slot)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "CASH_INVENTORY_RECEIVE: item %llx could not be placed in slot %d, restoring claim",
            (unsigned long long)Item, SlotIndex);
        CashRestoreItem(Packet->ID);
        SocketSend(Socket, Connection, Response);
        return;
    }
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;

    /* 3) Resposta ao cliente (S2C 419 remove o item reclamado da UI do Inventario Cash e destrava a fila de Receba Tudo) */
    Response->ID = Packet->ID;
    Response->Item = Item;
    Response->ItemOptions = Options;
    Response->SlotIndex = (UInt16)SlotIndex;
    Response->ItemDuration = Slot.ItemDuration.Serial;
    LogMessageFormat(LOG_LEVEL_INFO, "CASH_INVENTORY_RECEIVE id=%u item=%llx slot=%d", Packet->ID, (unsigned long long)Item, SlotIndex);
    SocketSend(Socket, Connection, Response);
}
