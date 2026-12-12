#include "MasterSvr/IPCProcs.h"
#include "MasterSvr/Server.h"
#include "MasterSvr/WorldSessions.h"
#include "MasterSvr/SessionEviction.h"
#include <assert.h>
static struct _ClientContext Worlds[2];
static struct _SocketConnection Links[2];
static Int32 Kicks, Releases;
static IPC_DATA_WORLD_EVICT_SESSION LastKick;
Void __wrap_SocketSend(SocketRef Socket, SocketConnectionRef Connection, Void* Data) {
    (void)Socket; assert(Connection==&Links[0] || Connection==&Links[1]);
    LastKick=*(IPC_DATA_WORLD_EVICT_SESSION*)Data; assert(LastKick.AccountID==2 && strcmp(LastKick.SessionKey,"old-key")==0); Kicks++;
}
Void __wrap_SocketSendAll(SocketRef Socket, Void* Data) {
    (void)Socket; IPC_DATA_AUTH_NFYLOGOUT* P=Data; assert(P->Command==IPC_AUTH_NFYLOGOUT && P->AccountID==2 && strcmp(P->SessionKey,"old-key")==0); Releases++;
}
ClientContextRef ServerGetWorld(ServerContextRef S, Int32 ID) { (void)S; return ID>=2&&ID<=3 ? &Worlds[ID-2] : NULL; }
int main(void) {
    struct _ServerContext* S=calloc(1,sizeof(*S)); assert(S); struct _Socket Socket={0}; S->WorldSocket=&Socket; S->Flags=SERVER_FLAGS_AUTH_CONNECTED;
    ArrayInitializeEmpty(&Socket.Connections,sizeof(struct _SocketConnection),2);
    for(Int32 I=0;I<2;I++) { Worlds[I].Flags=CLIENT_FLAGS_WORLD_INITIALIZED; Worlds[I].World.WorldID=I+2; Worlds[I].Connection=&Links[I]; Links[I].Userdata=&Worlds[I]; *(SocketConnectionRef)ArrayAppendUninitializedElement(&Socket.Connections)=Links[I]; }
    WorldSessionRemember(&Worlds[0],2,"old-key"); WorldSessionRemember(&Worlds[1],3,"other-account");
    IPC_DATA_AUTH_EVICT_SESSION Request={0}; Request.Signature.Length=sizeof(Request); Request.Command=IPC_AUTH_EVICT_SESSION; Request.AccountID=2; Request.RequestID=100; strcpy(Request.SessionKey,"old-key");
    OnAuthEvictSession(S,NULL,NULL,NULL,&Request); assert(Kicks==2 && Releases==0);
    IPC_DATA_WORLD_EVICT_SESSION_ACK Ack={0}; Ack.Signature.Length=sizeof(Ack); Ack.Command=IPC_WORLD_EVICT_SESSION_ACK; Ack.AccountID=2; Ack.RequestID=100; Ack.Success=true;
    OnWorldEvictSessionAck(S,&Socket,&Worlds[0],NULL,&Ack); assert(Releases==0);
    Ack.RequestID=99; OnWorldEvictSessionAck(S,&Socket,&Worlds[1],NULL,&Ack); assert(Releases==0);
    Ack.RequestID=100; OnWorldEvictSessionAck(S,&Socket,&Worlds[1],NULL,&Ack); assert(Releases==1);
    assert(!WorldSessionForget(&Worlds[0],2,"old-key")); assert(WorldSessionForget(&Worlds[1],3,"other-account"));
    OnWorldEvictSessionAck(S,&Socket,&Worlds[1],NULL,&Ack); assert(Releases==1);
    ArrayDeinitialize(&Socket.Connections); free(S); puts("Eviction waits for every World save, fences replies and clears only the old session: PASS"); return 0;
}
