#include "WorldSvr/IPCProcs.h"
#include "WorldSvr/ClientProcedures.h"
#include <assert.h>
#include <stdlib.h>
static int allowed, initialized, disconnected;
Bool EditorPresenceAcquire(Int32 account) { assert(account==2);return allowed; }
Void SocketDisconnect(SocketRef socket,SocketConnectionRef connection){disconnected++;}
Void SocketSendAll(SocketRef socket,Void* packet){(void)socket;(void)packet;}
CLIENT_PROCEDURE_BINDING(INITIALIZE){initialized++;assert(Client->Account.AccountID==2);}
int main(void){
 ServerContextRef server=calloc(1,sizeof(*server));assert(server);
 struct _ClientContext client={0};client.Account.AccountID=-1;client.TransferPending=true;
 struct _SocketConnection connection={0};
 IPC_DATA_WORLD_ACKTRANSFER packet={0};packet.Success=true;packet.Account.AccountID=2;packet.ClientVersion=681;
 packet.CharacterIndex=2*MAX_CHARACTER_COUNT;
 OnWorldTransfer(server,NULL,NULL,NULL,&connection,&client,NULL,NULL,&packet);
 assert(disconnected==1&&initialized==0&&client.Account.AccountID==-1);
 allowed=1;client.TransferPending=true;
 OnWorldTransfer(server,NULL,NULL,NULL,&connection,&client,NULL,NULL,&packet);
 assert(disconnected==1&&initialized==1&&client.Account.AccountID==2);
 free(server);return 0;
}
