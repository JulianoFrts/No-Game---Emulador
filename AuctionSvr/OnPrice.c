#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "Server.h"

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>

// Prices of one lot (the item of one inventory slot): 0 when there is nothing to compare with
static UInt64 AuctionPriceOf(CString Query, UInt64 ItemID, UInt64 ItemOptions) {
    Char Item[24], Options[24];
    snprintf(Item, sizeof(Item), "%lld", (long long)ItemID);
    snprintf(Options, sizeof(Options), "%lld", (long long)ItemOptions);
    const Char* Params[2] = { Item, Options };
    PGresult* Result = AuctionQuery(Query, 2, Params);
    UInt64 Price = 0;
    if (Result && PQntuples(Result) == 1 && !PQgetisnull(Result, 0, 0)) Price = (UInt64)strtoll(PQgetvalue(Result, 0, 0), NULL, 10);
    PQclear(Result);
    return Price;
}
#endif

// Average price of the sales of the last 7 days, the lowest listing when nothing was sold
CLIENT_PROCEDURE_BINDING(AVERAGE_PRICE) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    S2C_DATA_AVERAGE_PRICE* Response = PacketInit(S2C_DATA_AVERAGE_PRICE);
    Response->Command = S2C_AVERAGE_PRICE;
#ifdef CABAL_DATABASE_POSTGRESQL
    Response->Price = AuctionPriceOf(
        "SELECT COALESCE("
        "(SELECT (sum(price * quantity) / NULLIF(sum(quantity), 0))::bigint FROM auction_sale "
        " WHERE item = $1::bigint AND item_options = $2::bigint AND sold_at > now() - interval '7 days'), "
        "(SELECT min(price) FROM auction_item WHERE item = $1::bigint AND item_options = $2::bigint AND quantity > 0 AND expires_at > now()))",
        Packet->ItemID, Packet->ItemOptions);
#endif
    SocketSend(Socket, Connection, Response);
}

// Lowest price for sale now
CLIENT_PROCEDURE_BINDING(MINIMUM_PRICE) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    S2C_DATA_MINIMUM_PRICE* Response = PacketInit(S2C_DATA_MINIMUM_PRICE);
    Response->Command = S2C_MINIMUM_PRICE;
    Response->Result = 0;
#ifdef CABAL_DATABASE_POSTGRESQL
    Response->Price = AuctionPriceOf(
        "SELECT min(price) FROM auction_item WHERE item = $1::bigint AND item_options = $2::bigint AND quantity > 0 AND expires_at > now()",
        Packet->ItemID, Packet->ItemOptions);
#endif
    SocketSend(Socket, Connection, Response);
}
