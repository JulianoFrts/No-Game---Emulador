#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "Server.h"

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
#endif

// Saved searches of the account. `category` keeps the 12 category bytes of the record (Category[5], SubCategory[2]).
#define AUCTION_BOOKMARK_CATEGORY_SIZE (sizeof(UInt16) * 5 + 2)
#define AUCTION_BOOKMARK_MAX 32

static Int32 AuctionHexValue(Char Character) {
    if (Character >= '0' && Character <= '9') return Character - '0';
    if (Character >= 'a' && Character <= 'f') return Character - 'a' + 10;
    if (Character >= 'A' && Character <= 'F') return Character - 'A' + 10;
    return 0;
}

CLIENT_PROCEDURE_BINDING(BOOKMARK_LIST) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    S2C_DATA_BOOKMARK_LIST* Response = PacketInit(S2C_DATA_BOOKMARK_LIST);
    Response->Command = S2C_BOOKMARK_LIST;
    Response->Result = 1;
#ifdef CABAL_DATABASE_POSTGRESQL
    Char Account[16];
    snprintf(Account, sizeof(Account), "%d", Client->AccountID);
    const Char* Params[1] = { Account };
    PGresult* Result = AuctionQuery("SELECT slot, encode(category, 'hex'), description FROM auction_bookmark WHERE account_id = $1::int ORDER BY slot LIMIT 32", 1, Params);
    if (Result) {
        Int32 Count = PQntuples(Result);
        for (Int32 Row = 0; Row < Count; Row += 1) {
            S2C_DATA_BOOKMARK* Record = (S2C_DATA_BOOKMARK*)PacketAppendMemory(sizeof(S2C_DATA_BOOKMARK));
            Record->SlotIndex = (UInt8)atoi(PQgetvalue(Result, Row, 0));
            const Char* Hex = PQgetvalue(Result, Row, 1);
            UInt8* Category = (UInt8*)&Record->Category[0];
            for (Int32 Byte = 0; Byte < (Int32)AUCTION_BOOKMARK_CATEGORY_SIZE && Hex[Byte * 2] && Hex[Byte * 2 + 1]; Byte += 1) {
                Category[Byte] = (UInt8)(AuctionHexValue(Hex[Byte * 2]) * 16 + AuctionHexValue(Hex[Byte * 2 + 1]));
            }
            // Stored as UTF-8 (BOOKMARK_SET), sent back as latin1
            const UInt8* Text = (const UInt8*)PQgetvalue(Result, Row, 2);
            Int32 Length = 0;
            for (Int32 Index = 0; Text[Index] && Length < (Int32)sizeof(Record->Description) - 1; Index += 1) {
                if (Text[Index] < 0x80) Record->Description[Length++] = (Char)Text[Index];
                else if ((Text[Index] & 0xE0) == 0xC0 && Text[Index + 1]) { Record->Description[Length++] = (Char)(((Text[Index] & 0x1F) << 6) | (Text[Index + 1] & 0x3F)); Index += 1; }
            }
        }
        Response->Count = (UInt8)Count;
        PQclear(Result);
    }
#endif
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(BOOKMARK_SET) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    S2C_DATA_BOOKMARK_SET* Response = PacketInit(S2C_DATA_BOOKMARK_SET);
    Response->Command = S2C_BOOKMARK_SET;
    Response->Result = 0;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (Packet->Bookmark.SlotIndex < AUCTION_BOOKMARK_MAX) {
        Char Account[16], Slot[8], Category[2 + AUCTION_BOOKMARK_CATEGORY_SIZE * 2 + 1] = "\\x", Description[50] = { 0 };
        snprintf(Account, sizeof(Account), "%d", Client->AccountID);
        snprintf(Slot, sizeof(Slot), "%u", (UInt32)Packet->Bookmark.SlotIndex);
        const UInt8* Bytes = (const UInt8*)&Packet->Bookmark.Category[0];
        for (Int32 Byte = 0; Byte < (Int32)AUCTION_BOOKMARK_CATEGORY_SIZE; Byte += 1) snprintf(Category + 2 + Byte * 2, 3, "%02x", Bytes[Byte]);
        memcpy(Description, Packet->Bookmark.Description, sizeof(Packet->Bookmark.Description));
        // The client writes latin1 (the capture has "Núcleo"); the column is text, so the name goes as latin1 converted to UTF-8
        Char Utf8[sizeof(Description) * 2] = { 0 };
        Int32 Length = 0;
        for (Int32 Index = 0; Description[Index] && Length < (Int32)sizeof(Utf8) - 2; Index += 1) {
            UInt8 Byte = (UInt8)Description[Index];
            if (Byte < 0x20) continue;
            if (Byte < 0x80) Utf8[Length++] = (Char)Byte;
            else { Utf8[Length++] = (Char)(0xC0 | (Byte >> 6)); Utf8[Length++] = (Char)(0x80 | (Byte & 0x3F)); }
        }
        const Char* Params[4] = { Account, Slot, Category, Utf8 };
        PGresult* Result = AuctionQuery(
            "INSERT INTO auction_bookmark (account_id, slot, category, description) VALUES ($1::int, $2::int, $3::bytea, $4) "
            "ON CONFLICT (account_id, slot) DO UPDATE SET category = EXCLUDED.category, description = EXCLUDED.description",
            4, Params);
        if (Result) Response->Result = 1;
        PQclear(Result);
    }
#endif
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(BOOKMARK_DELETE) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    S2C_DATA_BOOKMARK_DELETE* Response = PacketInit(S2C_DATA_BOOKMARK_DELETE);
    Response->Command = S2C_BOOKMARK_DELETE;
    Response->Result = 0;
#ifdef CABAL_DATABASE_POSTGRESQL
    Char Account[16], Slot[8];
    snprintf(Account, sizeof(Account), "%d", Client->AccountID);
    snprintf(Slot, sizeof(Slot), "%u", (UInt32)Packet->SlotIndex);
    const Char* Params[2] = { Account, Slot };
    PGresult* Result = AuctionQuery("DELETE FROM auction_bookmark WHERE account_id = $1::int AND slot = $2::int", 2, Params);
    if (Result) Response->Result = 1;
    PQclear(Result);
#endif
    SocketSend(Socket, Connection, Response);
}
