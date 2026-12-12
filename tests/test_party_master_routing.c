#include "MasterSvr/IPCProcs.h"
#include "MasterSvr/Server.h"
#include "WorldSvr/ClientProtocol.h"
#include <assert.h>
#include <stdlib.h>
static struct _ClientContext Worlds[2];
static struct _SocketConnection Connections[2];
typedef struct { Int32 World; IPC_DATA_WORLD_PARTY_DELIVERY Packet; } Sent;
static Sent Deliveries[64]; static Int32 Count;
static Timestamp Now;
Timestamp __wrap_GetMonotonicMilliseconds(void) { return Now; }
ClientContextRef ServerGetWorld(ServerContextRef Server, Int32 World) { (void)Server; return World >= 2 && World <= 3 ? &Worlds[World-2] : NULL; }
Void SocketSend(SocketRef Socket, SocketConnectionRef Connection, Void* Data) {
    (void)Socket; assert(Count < 64);
    IPC_DATA_WORLD_PARTY_DELIVERY* P = Data; assert(P->Command == IPC_WORLD_PARTY_DELIVERY && P->PacketLength <= PARTY_DELIVERY_MAX);
    Deliveries[Count].World = Connection == &Connections[0] ? 2 : 3; Deliveries[Count++].Packet = *P;
}
static Sent* find(UInt32 Character, UInt16 Command) {
    for (Int32 I = 0; I < Count; I++) { UInt16 C; memcpy(&C, Deliveries[I].Packet.Data + 4, 2); if (Deliveries[I].Packet.CharacterIndex == Character && C == Command) return &Deliveries[I]; }
    return NULL;
}
static Void presence(ServerContextRef Server, Int32 World, UInt32 Character, UInt64 Session, UInt8 Mode) {
    IPC_DATA_WORLD_PARTY_PRESENCE P = {0}; P.Signature.Length = sizeof(P); P.Command = IPC_WORLD_PARTY_PRESENCE;
    P.CharacterIndex = Character; P.Session = Session; P.Mode = Mode;
    P.Status[16] = 99; P.Status[38] = 2; P.Status[39] = 'A' + Character / 16;
    OnPartyPresence(Server, NULL, &Worlds[World-2], &Connections[World-2], &P);
}
static Void request(ServerContextRef Server, Int32 World, UInt32 Character, UInt64 Session, const Void* Data, UInt16 Length) {
    IPC_DATA_WORLD_PARTY_REQUEST P = {0}; P.Signature.Length = sizeof(P); P.Command = IPC_WORLD_PARTY_REQUEST;
    P.CharacterIndex = Character; P.Session = Session; P.PacketLength = Length; memcpy(P.Data, Data, Length);
    OnPartyRequest(Server, NULL, &Worlds[World-2], &Connections[World-2], &P);
}
int main(void) {
    struct _ServerContext* Server = calloc(1, sizeof(*Server)); assert(Server);
    for (Int32 I=0; I<2; I++) { Worlds[I].Flags = CLIENT_FLAGS_WORLD_INITIALIZED; Worlds[I].World.WorldID = I+2; Worlds[I].Connection = &Connections[I]; }
    presence(Server, 2, 16, 100, PARTY_PRESENCE_ENTER); presence(Server, 2, 32, 200, PARTY_PRESENCE_ENTER);
    C2S_DATA_PARTY_INVITE Invite = {0}; Invite.Signature.Length = sizeof(Invite); Invite.Command = C2S_PARTY_INVITE; Invite.Action = 1; Invite.TargetIndex = 32;
    request(Server, 2, 16, 100, &Invite, sizeof(Invite)); assert(find(32, 2012));
    C2S_DATA_PARTY_RESPOND Reply = {0}; Reply.Signature.Length = sizeof(Reply); Reply.Command = C2S_PARTY_RESPOND; Reply.InviterIndex = 16; Reply.Accept = 1;
    Count = 0; request(Server, 2, 32, 200, &Reply, sizeof(Reply));
    Sent* List = find(32, 2016); assert(List && List->World == 2 && List->Packet.Data[25+16] == 2);
    UInt32 ID; memcpy(&ID, List->Packet.Data+6, 4);
    Now=1000; presence(Server, 2, 32, 200, PARTY_PRESENCE_OFFLINE);
    Count=0; presence(Server, 3, 32, 300, PARTY_PRESENCE_ENTER);
    List=find(32,2016); assert(List && List->World==3 && List->Packet.Session==300);
    UInt32 Restored; memcpy(&Restored,List->Packet.Data+6,4); assert(Restored==ID);
    C2S_DATA_PARTY_LOOT_RULE Rule = {0}; Rule.Signature.Length=sizeof(Rule); Rule.Command=C2S_PARTY_LOOT_RULE; Rule.ItemRule=2; Rule.BoundItemRule=2;
    Count=0; request(Server,2,16,100,&Rule,sizeof(Rule)); assert(find(16,2034)->World==2 && find(32,2034)->World==3);
    IPC_DATA_WORLD_PARTY_LOOT_NOTICE Loot = {0}; Loot.Signature.Length = sizeof(Loot);
    Loot.CharacterIndex = 16; Loot.Session = 100; Loot.PacketLength = sizeof(S2C_DATA_PARTY_LOOT_ITEM_NOTIFY);
    S2C_DATA_PARTY_LOOT_ITEM_NOTIFY* Item = (Void*)Loot.Data;
    Item->Signature.Length = Loot.PacketLength; Item->Command = S2C_PARTY_LOOT_ITEM_NOTIFY;
    Item->TargetCharacterIndex = 16; Item->ItemID = 101;
    Count=0; OnPartyLootNotice(Server,NULL,&Worlds[0],&Connections[0],&Loot);
    assert(find(32,2036) && find(32,2036)->World==3 && find(32,2036)->Packet.Session==300);
    assert(!find(16,2036));
    Count=0; OnPartyLootNotice(Server,NULL,&Worlds[1],&Connections[1],&Loot); assert(Count==0);
    /* No socket from the old session may act on the remotely connected member. */
    C2S_DATA_PARTY_LEAVE Leave={0}; Leave.Signature.Length=sizeof(Leave); Leave.Command=C2S_PARTY_LEAVE;
    Count=0; request(Server,2,32,200,&Leave,sizeof(Leave)); assert(Count==0);
    presence(Server,2,32,200,PARTY_PRESENCE_UPDATE); assert(Count==0);
    request(Server,3,32,300,&Leave,sizeof(Leave)); assert(find(32,2019)->World==3 && find(16,2020)->World==2);
    PartyServiceDestroy(Server->Parties); free(Server); puts("Master IPC routes preserved client packets to the authenticated current channel: PASS"); return 0;
}
