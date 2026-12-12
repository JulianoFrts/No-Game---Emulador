#include "WorldSvr/EditorPresence.h"
#include <libpq-fe.h>
#include "DatabaseConnection.h"
#include <assert.h>
#include <stdlib.h>
#include <unistd.h>

static int TryEdit(PGconn* db) {
    PGresult* r=PQexec(db,"SELECT pg_try_advisory_lock(1128350273,2000000001)");
    assert(PQresultStatus(r)==PGRES_TUPLES_OK);
    int ok=strcmp(PQgetvalue(r,0,0),"t")==0;PQclear(r);return ok;
}
int main(void) {
    if(!getenv("CABAL_EDITOR_INTEGRATION")) return 77;
    const char* config=getenv("CABAL_TEST_INI"); assert(config && ServerOptionsLoad(config));
    assert(ServerOptionsGet()->EditorPresence);
    PGconn* check=ServerOptionsConnectDatabase("cabal-test-presence");assert(PQstatus(check)==CONNECTION_OK);
    ServerContextRef server=calloc(1,sizeof(*server));assert(server);
    server->Config=&server->Memory.ConfigMemory;server->ClientSocket=&server->Memory.ClientSocketMemory;
    server->Config->WorldSvr.WorldID=250;
    ArrayInitializeEmpty(&server->ClientSocket->Connections,sizeof(struct _SocketConnection),2);
    struct _ClientContext client={0};client.CharacterDatabaseID=2000000001;client.EditorCharacterLoading=true;
    struct _SocketConnection connection={0};connection.Userdata=&client;
    ArrayAppendElement(&server->ClientSocket->Connections,&connection);
    EditorPresenceStart(server);assert(EditorPresenceAcquire(client.CharacterDatabaseID));assert(!TryEdit(check));
    EditorPresencePoll(server);assert(!TryEdit(check));
    client.EditorCharacterLoading=false;client.CharacterEntity.Serial=1;
    usleep(600000);EditorPresencePoll(server);assert(!TryEdit(check));
    client.CharacterEntity.Serial=0;
    server->CharacterSaveCount=1;server->CharacterSaves[0].CharacterID=client.CharacterDatabaseID;
    usleep(600000);EditorPresencePoll(server);assert(!TryEdit(check));
    server->CharacterSaveCount=0;
    usleep(600000);EditorPresencePoll(server);assert(TryEdit(check));
    assert(!EditorPresenceAcquire(client.CharacterDatabaseID));
    PQclear(PQexec(check,"SELECT pg_advisory_unlock_all()"));
    assert(EditorPresenceAcquire(client.CharacterDatabaseID));assert(!TryEdit(check));
    EditorPresenceStop();assert(TryEdit(check));
    PQclear(PQexec(check,"SELECT pg_advisory_unlock_all()"));
    PQclear(PQexec(check,"DELETE FROM editor_world_presence WHERE world_id=250"));
    PQfinish(check);ArrayDeinitialize(&server->ClientSocket->Connections);free(server);
    return 0;
}
