#pragma once
#include <CoreLib/ServerOptions.h>
#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
/* Explicit parameters override libpq environment defaults. Never log credentials. */
static inline PGconn* ServerOptionsConnectDatabase(const char* Application) {
    const ServerOptions* O=ServerOptionsGet();
    char Port[16], Timeout[16], Statement[64];
    snprintf(Port,sizeof(Port),"%lld",(long long)O->DatabasePort);
    snprintf(Timeout,sizeof(Timeout),"%lld",(long long)O->DatabaseConnectTimeoutSeconds);
    snprintf(Statement,sizeof(Statement),"-c statement_timeout=%lld",(long long)O->DatabaseStatementTimeoutMs);
    const char* Keys[]={"host","port","dbname","user","password","application_name","connect_timeout","options",NULL};
    const char* Values[]={O->DatabaseHost,Port,O->DatabaseName,O->DatabaseUser,O->DatabasePassword,Application,Timeout,Statement,NULL};
    return PQconnectdbParams(Keys,Values,0);
}
#endif
