#include "SessionEviction.h"
#include "IPCProcs.h"
#include "WorldSessions.h"
typedef struct _SessionEviction {
    UInt64 RequestID; Int32 AccountID; Char Key[MAX_SESSIONKEY_LENGTH+1];
    Bool Waiting[256]; Timestamp Deadline; struct _SessionEviction* Next;
} SessionEviction;

static Bool Waiting(SessionEviction* E) { for (Int32 I=0;I<256;I++) if(E->Waiting[I]) return true; return false; }
static Void Complete(ServerContextRef Server, SessionEviction* E) {
    for (Int32 I=0;I<Server->WorldSocket->Connections.Count;I++) {
        SocketConnectionRef C=ArrayGetElementAtIndex(&Server->WorldSocket->Connections,I);
        ClientContextRef W=C?C->Userdata:NULL; if(W) WorldSessionForget(W,E->AccountID,E->Key);
    }
    IPC_DATA_AUTH_NFYLOGOUT* P=PacketInit(IPC_DATA_AUTH_NFYLOGOUT); P->Command=IPC_AUTH_NFYLOGOUT;
    P->AccountID=E->AccountID; memcpy(P->SessionKey,E->Key,sizeof(P->SessionKey)); SocketSendAll(Server->AuthSocket,P);
    LogMessageFormat(LOG_LEVEL_CONNECTION,"Duplicate login cleanup finished: account=%d, all Worlds saved",E->AccountID);
}
IPC_PROCEDURE_BINDING(OnAuthEvictSession, IPC_AUTH_EVICT_SESSION, IPC_DATA_AUTH_EVICT_SESSION) {
    if(Socket!=Server->AuthSocket || !(Server->Flags&SERVER_FLAGS_AUTH_CONNECTED) || Packet->Signature.Length!=sizeof(*Packet) ||
       Packet->AccountID<1 || !Packet->RequestID || !Packet->SessionKey[0] || !memchr(Packet->SessionKey,0,sizeof(Packet->SessionKey))) return;
    Int32 Count=0;
    for(SessionEviction* E=Server->Evictions;E;E=E->Next) { if(E->AccountID==Packet->AccountID) return; Count++; }
    if(Count>=32) return;
    SessionEviction* E=calloc(1,sizeof(*E)); if(!E) FatalError("Session eviction allocation failed");
    E->AccountID=Packet->AccountID; E->RequestID=Packet->RequestID; memcpy(E->Key,Packet->SessionKey,sizeof(E->Key));
    E->Deadline=GetMonotonicMilliseconds()+ServerOptionsGet()->SessionEvictionTimeoutMs;
    for(Int32 I=Server->CharacterTransferCount-1;I>=0;I--) {
        struct _ServerCharacterTransfer* T=&Server->CharacterTransfers[I];
        if(T->AccountID==E->AccountID && !strncmp(T->SessionKey,E->Key,sizeof(E->Key))) { Server->CharacterTransferCount--; *T=Server->CharacterTransfers[Server->CharacterTransferCount]; }
    }
    E->Next=Server->Evictions; Server->Evictions=E;
    for(Int32 I=0;I<Server->WorldSocket->Connections.Count;I++) {
        SocketConnectionRef C=ArrayGetElementAtIndex(&Server->WorldSocket->Connections,I); ClientContextRef W=C?C->Userdata:NULL;
        if(!W || !(W->Flags&CLIENT_FLAGS_WORLD_INITIALIZED) || (C->Flags&SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;
        E->Waiting[W->World.WorldID]=true;
        IPC_DATA_WORLD_EVICT_SESSION* P=PacketInit(IPC_DATA_WORLD_EVICT_SESSION); P->Command=IPC_WORLD_EVICT_SESSION;
        P->RequestID=E->RequestID; P->AccountID=E->AccountID; memcpy(P->SessionKey,E->Key,sizeof(P->SessionKey));
        SocketSend(Server->WorldSocket,W->Connection,P);
    }
    if(!Waiting(E)) { Complete(Server,E); Server->Evictions=E->Next; free(E); }
}
IPC_PROCEDURE_BINDING(OnWorldEvictSessionAck, IPC_WORLD_EVICT_SESSION_ACK, IPC_DATA_WORLD_EVICT_SESSION_ACK) {
    if(Socket!=Server->WorldSocket || !Client || !(Client->Flags&CLIENT_FLAGS_WORLD_INITIALIZED) || Packet->Signature.Length!=sizeof(*Packet)) return;
    SessionEviction** Link=&Server->Evictions;
    while(*Link) {
        SessionEviction* E=*Link;
        if(E->RequestID!=Packet->RequestID || E->AccountID!=Packet->AccountID || !E->Waiting[Client->World.WorldID]) { Link=&E->Next; continue; }
        E->Waiting[Client->World.WorldID]=false;
        if(!Packet->Success || !Waiting(E)) {
            if(Packet->Success) Complete(Server,E);
            else LogMessageFormat(LOG_LEVEL_CONNECTION,"Duplicate login cleanup failed: account=%d world=%u",E->AccountID,(UInt32)Client->World.WorldID);
            *Link=E->Next; free(E);
        }
        return;
    }
}
Void MasterPollSessionEvictions(ServerContextRef Server) {
    Timestamp Now=GetMonotonicMilliseconds(); SessionEviction** Link=&Server->Evictions;
    while(*Link) { SessionEviction* E=*Link; if(Now<E->Deadline) { Link=&E->Next; continue; }
        LogMessageFormat(LOG_LEVEL_CONNECTION,"Duplicate login cleanup timed out: account=%d; no forced session release",E->AccountID);
        *Link=E->Next; free(E);
    }
}
Void MasterCancelSessionEvictionsForWorld(ServerContextRef Server, UInt8 WorldID) {
    SessionEviction** Link=&Server->Evictions;
    while(*Link) { SessionEviction* E=*Link; if(!E->Waiting[WorldID]) { Link=&E->Next; continue; } *Link=E->Next; free(E); }
}
