#include "SharedDatabase.h"
#include "DatabaseConnection.h"

#if defined(CABAL_DATABASE_POSTGRESQL) && defined(CABAL_SHARED_DATABASE)
/* Aqui PQfinish e o de verdade, da libpq */
#undef PQfinish

/* Com o banco fora do ar, cada tentativa pode segurar o servidor ate o connect_timeout: espera entre uma e outra */
#define SHARED_DATABASE_RETRY_MS 3000

static PGconn* Shared;
static Timestamp RetryAt;

PGconn* ServerSharedDatabaseAcquire(const char* Application) {
    if (Shared && PQstatus(Shared) == CONNECTION_OK) return Shared;

    Timestamp Now = GetMonotonicMilliseconds();
    if (Now < RetryAt) return Shared; /* continua com status de erro: quem chamou trata como banco indisponivel */
    if (!Shared) Shared = ServerOptionsConnectDedicated("cabal-world");
    else PQreset(Shared); /* mesmo objeto: os ponteiros guardados continuam valendo */

    if (Shared && PQstatus(Shared) == CONNECTION_OK) {
        RetryAt = 0;
        LogMessage(LOG_LEVEL_INFO, "Shared database connection ready (one per WorldSvr)");
    } else {
        RetryAt = GetMonotonicMilliseconds() + SHARED_DATABASE_RETRY_MS;
        LogMessageFormat(LOG_LEVEL_ERROR, "Shared database connection failed (%s): %s", Application,
            Shared ? PQerrorMessage(Shared) : "out of memory");
    }
    return Shared;
}

void ServerSharedDatabaseRelease(PGconn* Connection) {
    if (Connection && Connection != Shared) PQfinish(Connection);
}

Void ServerSharedDatabaseUpdate(Void) {
    if (!Shared || PQstatus(Shared) != CONNECTION_OK || PQtransactionStatus(Shared) == PQTRANS_IDLE) return;
    LogMessage(LOG_LEVEL_ERROR, "Shared database left inside a transaction; rolling back");
    PQclear(PQexec(Shared, "ROLLBACK"));
}

Void ServerSharedDatabaseStop(Void) {
    if (Shared) PQfinish(Shared);
    Shared = NULL;
}
#else
Void ServerSharedDatabaseUpdate(Void) {}
Void ServerSharedDatabaseStop(Void) {}
#endif
