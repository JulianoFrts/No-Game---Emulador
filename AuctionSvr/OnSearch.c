#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "Server.h"

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
#endif

// Search (C2S 111): listings for sale in the categories, by price (SortOrder 1 = cheapest first, as in the capture)
CLIENT_PROCEDURE_BINDING(SEARCH) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    S2C_DATA_SEARCH* Response = PacketInit(S2C_DATA_SEARCH);
    Response->Command = S2C_SEARCH;
    Response->Result = 0;
    Response->SortOrder = Packet->SortOrder;
#ifdef CABAL_DATABASE_POSTGRESQL
    Char Category2[8], Category3[8], Category4[8], Limit[16];
    snprintf(Category2, sizeof(Category2), "%u", (UInt32)Packet->Category2);
    snprintf(Category3, sizeof(Category3), "%u", (UInt32)Packet->Category3);
    snprintf(Category4, sizeof(Category4), "%u", (UInt32)Packet->Category4);
    snprintf(Limit, sizeof(Limit), "%d", MAX(1, MIN(Server->Config->Auction.MaxSearchResultCount, 255)));
    const Char* Params[4] = { Category2, Category3, Category4, Limit };
    PGresult* Result = AuctionQuery(Packet->SortOrder
        ? "SELECT slot, item, item_options, item_duration, quantity, price_type, price, account_id, seller_name FROM auction_item "
          "WHERE quantity > 0 AND expires_at > now() AND g2 = $1::int AND ($2::int = 0 OR g3 = $2::int) AND ($3::int = 0 OR g4 = $3::int) "
          "ORDER BY price ASC, id LIMIT $4::int"
        : "SELECT slot, item, item_options, item_duration, quantity, price_type, price, account_id, seller_name FROM auction_item "
          "WHERE quantity > 0 AND expires_at > now() AND g2 = $1::int AND ($2::int = 0 OR g3 = $2::int) AND ($3::int = 0 OR g4 = $3::int) "
          "ORDER BY price DESC, id LIMIT $4::int",
        4, Params);
    if (Result) {
        Int32 Count = PQntuples(Result);
        for (Int32 Row = 0; Row < Count; Row += 1) {
            const Char* Name = PQgetvalue(Result, Row, 8);
            UInt8 NameLength = (UInt8)MIN(strlen(Name), 16);
            S2C_DATA_SEARCH_RESULT* Record = (S2C_DATA_SEARCH_RESULT*)PacketAppendMemory(sizeof(S2C_DATA_SEARCH_RESULT));
            Record->SlotIndex = (UInt8)atoi(PQgetvalue(Result, Row, 0));
            Record->ItemID = (UInt64)strtoll(PQgetvalue(Result, Row, 1), NULL, 10);
            Record->ItemOptions = (UInt64)strtoll(PQgetvalue(Result, Row, 2), NULL, 10);
            Record->ItemDuration = (UInt32)strtoll(PQgetvalue(Result, Row, 3), NULL, 10);
            Record->Quantity = (UInt16)atoi(PQgetvalue(Result, Row, 4));
            Record->PriceType = (UInt8)atoi(PQgetvalue(Result, Row, 5));
            Record->Price = (UInt64)strtoll(PQgetvalue(Result, Row, 6), NULL, 10);
            Record->AccountID = (UInt32)strtoul(PQgetvalue(Result, Row, 7), NULL, 10);
            Record->NameLength = NameLength;
            if (NameLength) PacketAppendMemoryCopy(Name, NameLength);
            PacketAppendValue(UInt8, 0);
        }
        Response->ResultCount = (UInt16)Count;
        PQclear(Result);
    }
#endif
    LogMessageFormat(LOG_LEVEL_INFO, "Auction search %u/%u/%u/%u sort %u: %u results", (UInt32)Packet->Category2, (UInt32)Packet->Category3,
        (UInt32)Packet->Category4, (UInt32)Packet->Category5, (UInt32)Packet->SortOrder, (UInt32)Response->ResultCount);
    SocketSend(Socket, Connection, Response);
}

// Listings of the account (C2S 112), including the expired ones and the sold lots still to be collected
CLIENT_PROCEDURE_BINDING(ITEM_LIST) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    S2C_DATA_ITEM_LIST* Response = PacketInit(S2C_DATA_ITEM_LIST);
    Response->Command = S2C_ITEM_LIST;
    Response->Result = 0;
#ifdef CABAL_DATABASE_POSTGRESQL
    Char Account[16];
    snprintf(Account, sizeof(Account), "%d", Client->AccountID);
    const Char* Params[1] = { Account };
    PGresult* Result = AuctionQuery(
        "SELECT slot, item, item_options, item_duration, quantity, price_type, price, sold, "
        "extract(epoch FROM expires_at)::bigint, extract(epoch FROM registered_at)::bigint "
        "FROM auction_item WHERE account_id = $1::int ORDER BY slot LIMIT 255",
        1, Params);
    if (Result) {
        Int32 Count = PQntuples(Result);
        for (Int32 Row = 0; Row < Count; Row += 1) {
            S2C_DATA_ITEM_LIST_SLOT* Record = (S2C_DATA_ITEM_LIST_SLOT*)PacketAppendMemory(sizeof(S2C_DATA_ITEM_LIST_SLOT));
            Record->SlotIndex = (UInt8)atoi(PQgetvalue(Result, Row, 0));
            Record->ItemID = (UInt64)strtoll(PQgetvalue(Result, Row, 1), NULL, 10);
            Record->ItemOptions = (UInt64)strtoll(PQgetvalue(Result, Row, 2), NULL, 10);
            Record->ItemDuration = (UInt32)strtoll(PQgetvalue(Result, Row, 3), NULL, 10);
            Record->Quantity = (UInt16)atoi(PQgetvalue(Result, Row, 4));
            Record->PriceType = (UInt8)atoi(PQgetvalue(Result, Row, 5));
            Record->Price = (UInt64)strtoll(PQgetvalue(Result, Row, 6), NULL, 10);
            Record->SoldCount = (UInt16)atoi(PQgetvalue(Result, Row, 7));
            Record->ExpirationDate = (UInt64)strtoll(PQgetvalue(Result, Row, 8), NULL, 10);
            Record->RegistrationDate = (UInt64)strtoll(PQgetvalue(Result, Row, 9), NULL, 10);
        }
        Response->Count = (UInt8)Count;
        PQclear(Result);
    }
#endif
    LogMessageFormat(LOG_LEVEL_INFO, "Auction item list of account %d: %u listings", Client->AccountID, (UInt32)Response->Count);
    SocketSend(Socket, Connection, Response);
}
