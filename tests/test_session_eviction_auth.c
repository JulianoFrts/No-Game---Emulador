#include "AuthSvr/SessionEviction.h"
#include "Shared/IPCProtocol.h"
#include <assert.h>
static Int32 Requests, Kicks;
Void __wrap_SocketSendAll(SocketRef Socket, Void* Data) { (void)Socket; IPC_DATA_AUTH_EVICT_SESSION* P=Data; assert(P->Command==IPC_AUTH_EVICT_SESSION && P->AccountID==2 && P->RequestID && !strcmp(P->SessionKey,"old-key")); Requests++; }
Void __wrap_SocketDisconnect(SocketRef Socket, SocketConnectionRef Connection) { (void)Socket; Connection->Flags|=SOCKET_CONNECTION_FLAGS_DISCONNECTED; Kicks++; }
int main(void) {
    struct _ServerContext Server={0}; struct _Socket Clients={0}, Masters={0}; Server.ClientSocket=&Clients; Server.MasterSocket=&Masters;
    ArrayInitializeEmpty(&Clients.Connections,sizeof(struct _SocketConnection),2); ArrayInitializeEmpty(&Masters.Connections,sizeof(struct _SocketConnection),1);
    struct _ClientContext Old={0}, Login={0}; Old.AccountID=Login.AccountID=2; strcpy(Old.SessionKey,"old-key"); Old.SessionClaimPendingWorldVerification=true;
    SocketConnectionRef A=ArrayAppendUninitializedElement(&Clients.Connections); memset(A,0,sizeof(*A)); A->Userdata=&Old;
    SocketConnectionRef B=ArrayAppendUninitializedElement(&Clients.Connections); memset(B,0,sizeof(*B)); B->Userdata=&Login;
    struct _MasterContext Master={0}; Master.ServerID=1; SocketConnectionRef M=ArrayAppendUninitializedElement(&Masters.Connections); memset(M,0,sizeof(*M)); M->Userdata=&Master;
    AUTHDB_DATA_SESSION Session={0}; Session.AccountID=2; Session.Online=true; strcpy(Session.SessionKey,"old-key");
    assert(!AuthRequestSessionEviction(&Server,&Login,B,false,&Session)); assert(Requests==0 && Kicks==0);
    assert(AuthRequestSessionEviction(&Server,&Login,B,true,&Session)); assert(Requests==1 && Kicks==1 && !Old.SessionClaimPendingWorldVerification);
    /* A DB failure or a nonmatching account cannot turn into an account kick. */
    Session.Online=false; assert(!AuthRequestSessionEviction(&Server,&Login,B,true,&Session)); assert(Requests==1);
    Session.Online=true; Session.AccountID=3; assert(!AuthRequestSessionEviction(&Server,&Login,B,true,&Session)); assert(Requests==1);
    ArrayDeinitialize(&Clients.Connections); ArrayDeinitialize(&Masters.Connections); puts("Only valid credentials for the matching online account can request eviction: PASS"); return 0;
}
