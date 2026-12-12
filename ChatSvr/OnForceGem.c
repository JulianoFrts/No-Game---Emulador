#include "ClientProtocol.h"
#include "Server.h"

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
extern PGconn* MailConnection;
#endif

// Gems belong to the account; the WorldSvr spends them (cash shop) and the client only refreshes its counter with S2C 2068, which it
// handles on this connection. MailPushUpdates polls the balance and sends it when it changes (14/11: purchase showed only after relog).
Int64 ForceGemBalance(UInt32 CharacterID) {
    Int64 Balance = -1;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (MailConnectionReady()) {
        char Id[16];
        snprintf(Id, sizeof(Id), "%u", CharacterID);
        const char* Params[1] = {Id};
        PGresult* Result = PQexecParams(MailConnection,
            "SELECT b.force_gems::text FROM characters c JOIN editor_account_balances b ON b.account_id = c.account_id WHERE c.id = $1::int",
            1, NULL, Params, NULL, NULL, 0);
        if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) Balance = strtoll(PQgetvalue(Result, 0, 0), NULL, 10);
        PQclear(Result);
    }
#else
    (void)CharacterID;
#endif
    return Balance;
}

Void ForceGemSend(SocketRef Socket, SocketConnectionRef Connection, Int64 Balance) {
    S2C_DATA_FORCE_GEM* Response = PacketInit(S2C_DATA_FORCE_GEM);
    Response->Command = S2C_FORCE_GEM;
    Response->Result = 1;
    Response->ForceGem = Balance > 0xffffffffLL ? 0xffffffffU : (UInt32)Balance;
    SocketSend(Socket, Connection, Response);
}

// The WorldSvr holds the purchase reply for 700 ms (WorldSvr/OnGetCashBalance.c) so this 2068 arrives first: the shop redraws its Gems
// counter only when the purchase reply arrives, and showed the previous purchase's balance when 2068 came later (14/11).
#define FORCE_GEM_POLL_MS 250

Void ForceGemPushUpdates(ServerContextRef Server) {
    static Timestamp LastCheck = 0;
    Timestamp Now = GetMonotonicMilliseconds();
    if (Now - LastCheck < FORCE_GEM_POLL_MS) return;
    LastCheck = Now;

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index += 1) {
        SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = (ClientContextRef)Connection->Userdata;
        if (!Client || !(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) continue;

        // The first reading only records the balance the client got with INITIALIZE; later changes are pushed
        Int64 Gems = ForceGemBalance(Client->CharacterIndex >> 4);
        if (Gems < 0 || (Client->GemTracked && Gems == Client->GemBalance)) continue;
        if (Client->GemTracked) {
            ForceGemSend(Server->ClientSocket, Connection, Gems);
            LogMessageFormat(LOG_LEVEL_CONNECTION, "Gems update sent to character %u: %lld", Client->CharacterIndex >> 4, (long long)Gems);
        }
        Client->GemTracked = true;
        Client->GemBalance = Gems;
    }
}
