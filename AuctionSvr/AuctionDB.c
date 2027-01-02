#include "DatabaseConnection.h"
#include "CharacterPresence.h"
#include "Context.h"

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>

// Listings, sales and bookmarks live in the master database (SQL/PostgreSQL/MasterDB/0046_auction.sql)
static PGconn* AuctionConnection;

Bool AuctionConnectionReady(Void) {
    if (AuctionConnection && PQstatus(AuctionConnection) == CONNECTION_OK) return true;
    if (AuctionConnection) { PQfinish(AuctionConnection); AuctionConnection = NULL; }
    AuctionConnection = ServerOptionsConnectDatabase("cabal-auction");
    return AuctionConnection && PQstatus(AuctionConnection) == CONNECTION_OK;
}

Void* AuctionQuery(CString Query, Int32 ParameterCount, const Char* const* Parameters) {
    if (!AuctionConnectionReady()) return NULL;
    PGresult* Result = PQexecParams(AuctionConnection, Query, ParameterCount, NULL, Parameters, NULL, NULL, 0);
    ExecStatusType Status = Result ? PQresultStatus(Result) : PGRES_FATAL_ERROR;
    if (Status != PGRES_TUPLES_OK && Status != PGRES_COMMAND_OK) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Auction query failed: %s", PQerrorMessage(AuctionConnection));
        PQclear(Result);
        return NULL;
    }
    return Result;
}

Bool AuctionLoadCharacter(ClientContextRef Client) {
    Char Id[16];
    snprintf(Id, sizeof(Id), "%d", Client->CharacterID);
    // The request only names the character: it must be in the game now, from this same address
    const Char* Presence[2] = { Id, Client->Connection->AddressIP };
    PGresult* Result = AuctionQuery(CHARACTER_PRESENCE_CHECK_SQL, 2, Presence);
    Bool InWorld = Result && PQntuples(Result) == 1;
    PQclear(Result);
    if (!InWorld) {
        LogMessageFormat(LOG_LEVEL_WARNING, "Auction login refused, character not in world: ip=%s character=%d",
            Client->Connection->AddressIP, Client->CharacterID);
        return false;
    }

    const Char* Params[1] = { Id };
    Result = AuctionQuery("SELECT account_id, name FROM characters WHERE id = $1::int", 1, Params);
    Bool Found = Result && PQntuples(Result) == 1;
    if (Found) {
        Client->AccountID = atoi(PQgetvalue(Result, 0, 0));
        snprintf(Client->CharacterName, sizeof(Client->CharacterName), "%s", PQgetvalue(Result, 0, 1));
    }
    PQclear(Result);
    return Found;
}
#else
Bool AuctionConnectionReady(Void) { return false; }
Void* AuctionQuery(CString Query, Int32 ParameterCount, const Char* const* Parameters) { (void)Query; (void)ParameterCount; (void)Parameters; return NULL; }
Bool AuctionLoadCharacter(ClientContextRef Client) { (void)Client; return false; }
#endif
