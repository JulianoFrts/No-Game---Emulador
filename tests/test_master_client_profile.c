#include "MasterSvr/IPCProcs.h"
#include "MasterSvr/MasterDB.h"
#include <assert.h>
#include <stdlib.h>
static struct _ClientContext world;
static IPC_DATA_WORLD_VERIFYLINKS forwarded;
ClientContextRef ServerGetWorld(ServerContextRef server,Int32 id) {(void)server;return id==2?&world:NULL;}
Bool MasterDBGetOrCreateAccount(DatabaseRef db,MASTERDB_DATA_ACCOUNT *account) {(void)db;return account->AccountID==12;}
Void SocketSend(SocketRef socket,SocketConnectionRef connection,Void *packet) {(void)socket;(void)connection;assert(((PacketRef)packet)->Length==sizeof(forwarded));memcpy(&forwarded,packet,sizeof(forwarded));}
int main(void) {
    ServerContextRef server=calloc(1,sizeof(*server));ConfigRef config=calloc(1,sizeof(*config));assert(server&&config);
    server->Config=config;config->MasterSvr.ServerID=1;
    IPC_DATA_AUTH_VERIFYLINKS request={0};request.ServerID=1;request.WorldID=2;request.AccountID=12;
    request.ClientVersion=681;request.AuthKey=123;request.EntityID=7;memcpy(request.SessionIP,"127.0.0.1",10);
    OnAuthVerifyLinks(server,NULL,NULL,NULL,&request);
    assert(forwarded.ClientVersion==681 && forwarded.AuthKey==123 && forwarded.EntityID==7);
    assert(forwarded.Account.AccountID==12 && strcmp(forwarded.SessionIP,"127.0.0.1")==0);
    request.ClientVersion=275;OnAuthVerifyLinks(server,NULL,NULL,NULL,&request);
    assert(forwarded.ClientVersion==275);
    free(config);free(server);return 0;
}
