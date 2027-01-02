#pragma once
#include <CoreLib/ServerOptions.h>
#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
/* Explicit parameters override libpq environment defaults. Never log credentials.
 * Abre uma conexao propria. Use direto so para o que precisa de sessao exclusiva, como o LISTEN. */
static inline PGconn* ServerOptionsConnectDedicated(const char* Application) {
    const ServerOptions* O=ServerOptionsGet();
    char Port[16], Timeout[16], Statement[64];
    snprintf(Port,sizeof(Port),"%lld",(long long)O->DatabasePort);
    snprintf(Timeout,sizeof(Timeout),"%lld",(long long)O->DatabaseConnectTimeoutSeconds);
    snprintf(Statement,sizeof(Statement),"-c statement_timeout=%lld",(long long)O->DatabaseStatementTimeoutMs);
    const char* Keys[]={"host","port","dbname","user","password","application_name","connect_timeout","options",NULL};
    const char* Values[]={O->DatabaseHost,Port,O->DatabaseName,O->DatabaseUser,O->DatabasePassword,Application,Timeout,Statement,NULL};
    return PQconnectdbParams(Keys,Values,0);
}

#ifdef CABAL_SHARED_DATABASE
/* WorldSvr: todos os sistemas dividem uma conexao so (WorldSvr/SharedDatabase.c). O processo tem uma thread e cada sistema termina a
 * sua consulta ou transacao antes de devolver o controle, entao nunca ha dois usando ao mesmo tempo.
 * O ponteiro e o mesmo a vida toda: "fechar" a conexao dividida nao fecha nada, e uma queda e refeita no proprio objeto. Por isso
 * quem guarda o PGconn* num static continua valido mesmo que outro sistema tenha visto a queda primeiro. */
PGconn* ServerSharedDatabaseAcquire(const char* Application);
void ServerSharedDatabaseRelease(PGconn* Connection);
#define ServerOptionsConnectDatabase(Application) ServerSharedDatabaseAcquire(Application)
#define PQfinish(Connection) ServerSharedDatabaseRelease(Connection)
#else
#define ServerOptionsConnectDatabase(Application) ServerOptionsConnectDedicated(Application)
#endif
#endif
