#include "SessionEviction.h"
#include "IPCProcs.h"
typedef struct _WorldSessionEviction {
    UInt64 RequestID; Int32 AccountID; Char Key[MAX_SESSIONKEY_LENGTH+1]; Timestamp Deadline;
    struct _WorldSessionEviction* Next;
} WorldSessionEviction;
static Void Reply(ServerContextRef Server, UInt64 RequestID, Int32 AccountID, Bool Success) {
    IPC_DATA_WORLD_EVICT_SESSION_ACK* P=PacketInit(IPC_DATA_WORLD_EVICT_SESSION_ACK); P->Command=IPC_WORLD_EVICT_SESSION_ACK;
    P->RequestID=RequestID; P->AccountID=AccountID; P->Success=Success; SocketSendAll(Server->MasterSocket,P);
}
IPC_PROCEDURE_BINDING(OnEvictSession, IPC_WORLD_EVICT_SESSION, IPC_DATA_WORLD_EVICT_SESSION) {
    if(Packet->Signature.Length!=sizeof(*Packet) || !Packet->RequestID || Packet->AccountID<1 || !Packet->SessionKey[0] ||
       !memchr(Packet->SessionKey,0,sizeof(Packet->SessionKey))) return;
    Int32 Count=0; for(WorldSessionEviction* E=Server->SessionEvictions;E;E=E->Next) { if(E->RequestID==Packet->RequestID) return; Count++; }
    if(Count>=32) { Reply(Server,Packet->RequestID,Packet->AccountID,false); return; }
    WorldSessionEviction* E=calloc(1,sizeof(*E)); if(!E) FatalError("World eviction allocation failed");
    E->AccountID=Packet->AccountID; E->RequestID=Packet->RequestID; memcpy(E->Key,Packet->SessionKey,sizeof(E->Key));
    E->Deadline=GetMonotonicMilliseconds()+ServerOptionsGet()->SessionEvictionTimeoutMs; E->Next=Server->SessionEvictions; Server->SessionEvictions=E;
    for(Int32 I=0;I<Server->ClientSocket->Connections.Count;I++) {
        SocketConnectionRef C=ArrayGetElementAtIndex(&Server->ClientSocket->Connections,I); ClientContextRef Player=C?C->Userdata:NULL;
        if(!Player || Player->Account.AccountID!=E->AccountID || strncmp(Player->SessionKey,E->Key,sizeof(E->Key))) continue;
        Player->SessionHandoffPending=true; /* Auth release waits for the final save ACK below. */
        SocketDisconnect(Server->ClientSocket,C);
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION,"Duplicate login: closing old session account=%d in World %u",E->AccountID,(UInt32)(Server->Config?Server->Config->WorldSvr.WorldID:0));
}
Void ServerPollSessionEvictions(ServerContextRef Server) {
    if(!(Server->Flags&SERVER_FLAGS_MASTER_CONNECTED)) return;
    WorldSessionEviction** Link=&Server->SessionEvictions; Timestamp Now=GetMonotonicMilliseconds();
    while(*Link) {
        WorldSessionEviction* E=*Link; Bool Busy=false;
        for(Int32 I=0;I<Server->ClientSocket->Connections.Count;I++) {
            SocketConnectionRef C=ArrayGetElementAtIndex(&Server->ClientSocket->Connections,I); ClientContextRef P=C?C->Userdata:NULL;
            if(P && P->Account.AccountID==E->AccountID && !strncmp(P->SessionKey,E->Key,sizeof(E->Key))) { Busy=true; break; }
        }
        for(Int32 I=0;I<Server->CharacterSaveCount;I++) if(Server->CharacterSaves[I].AccountID==E->AccountID) Busy=true;
        if(Busy && Now<E->Deadline) { Link=&E->Next; continue; }
        Reply(Server,E->RequestID,E->AccountID,!Busy); *Link=E->Next; free(E);
    }
}
