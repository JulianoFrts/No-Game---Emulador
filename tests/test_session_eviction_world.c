#include "WorldSvr/IPCProcs.h"
#include "WorldSvr/SessionEviction.h"
#include <assert.h>
static Int32 Kicks, Acks;
Void __wrap_SocketDisconnect(SocketRef Socket, SocketConnectionRef Connection) { (void)Socket; Connection->Flags |= SOCKET_CONNECTION_FLAGS_DISCONNECTED; Kicks++; }
Void __wrap_SocketSendAll(SocketRef Socket, Void* Data) { (void)Socket; IPC_DATA_WORLD_EVICT_SESSION_ACK* P=Data; assert(P->Success && P->RequestID==77 && P->AccountID==2); Acks++; }
int main(void) {
    struct _ServerContext* S=calloc(1,sizeof(*S)); assert(S); struct _Socket Socket={0}; S->ClientSocket=&Socket; S->Flags=SERVER_FLAGS_MASTER_CONNECTED;
    ArrayInitializeEmpty(&Socket.Connections,sizeof(struct _SocketConnection),2);
    struct _ClientContext Client={0}, Other={0}; Client.Account.AccountID=2; strcpy(Client.SessionKey,"old-key"); Other.Account.AccountID=3;
    SocketConnectionRef A=ArrayAppendUninitializedElement(&Socket.Connections); memset(A,0,sizeof(*A)); A->Userdata=&Client;
    SocketConnectionRef B=ArrayAppendUninitializedElement(&Socket.Connections); memset(B,0,sizeof(*B)); B->Userdata=&Other;
    IPC_DATA_WORLD_EVICT_SESSION Request={0}; Request.Signature.Length=sizeof(Request); Request.Command=IPC_WORLD_EVICT_SESSION; Request.RequestID=77; Request.AccountID=2; strcpy(Request.SessionKey,"old-key");
    OnEvictSession(S,NULL,NULL,NULL,NULL,NULL,NULL,NULL,&Request); assert(Kicks==1 && Client.SessionHandoffPending && !Other.SessionHandoffPending);
    ServerPollSessionEvictions(S); assert(Acks==0);
    /* Disconnect callback ran; final DB sync is still pending. */
    A->Userdata=NULL; S->CharacterSaveCount=1; S->CharacterSaves[0].AccountID=2;
    ServerPollSessionEvictions(S); assert(Acks==0);
    S->CharacterSaveCount=0; ServerPollSessionEvictions(S); assert(Acks==1);
    ServerPollSessionEvictions(S); assert(Acks==1);
    ArrayDeinitialize(&Socket.Connections); free(S); puts("World evicts only the old account session and acknowledges after final save: PASS"); return 0;
}
