#include "WorldSvr/MobSpawn.h"
#include <assert.h>
#include <stdlib.h>

static UInt8 sent[1024];static UInt32 sent_length;
Void SocketSend(SocketRef socket, SocketConnectionRef connection, Void *packet) {
    (void)socket;(void)connection;sent_length=((PacketRef)packet)->Length;
    assert(sent_length<=sizeof(sent));memcpy(sent,packet,sent_length);
}
Void SocketDisconnect(SocketRef socket,SocketConnectionRef connection) {(void)socket;(void)connection;abort();}
int main(void) {
    UInt8 source[7+2*sizeof(S2C_DATA_MOBS_SPAWN_INDEX)]={0},before[sizeof(source)],output[183];
    S2C_DATA_MOBS_SPAWN *s=(void*)source;s->Signature.Magic=0xb7e2;s->Signature.Length=sizeof(source);s->Command=202;s->Count=2;
    s->Data[0].Entity.Serial=12;s->Data[0].MobSpeciesID=40;s->Data[0].Level=17;
    s->Data[0].MaxHP=0x100000001ULL;s->Data[0].CurrentHP=123;
    s->Data[1].Entity.Serial=13;s->Data[1].MobSpeciesID=658;s->Data[1].Level=99;
    s->Data[1].PositionBegin.X=88;s->Data[1].PositionEnd.Y=77;
    memcpy(before,source,sizeof(source));
    assert(Ep42TranslateMobSpawn(s,sizeof(source),output,sizeof(output))==183);
    assert(((PacketRef)output)->Length==183 && output[6]==2);
    UInt16 species;memcpy(&species,output+7+12,2);assert(species==40);
    memcpy(&species,output+7+88+12,2);assert(species==658);
    assert(output[7+31]==17 && output[7+32]==0 && output[7+88+31]==99);
    assert(memcmp(output+7,source+7,30)==0);
    assert(memcmp(output+7+88,source+7+59,30)==0);
    assert(memcmp(source,before,sizeof(source))==0);
    assert(!Ep42TranslateMobSpawn(s,sizeof(source)-1,output,sizeof(output)));
    assert(!Ep42TranslateMobSpawn(s,sizeof(source),output,sizeof(output)-1));
    struct _ServerContext server={0};struct _ClientContext client={0};
    client.ClientVersion=681;ServerSendProfiledNotification(&server,&client,s);
    assert(sent_length==183 && memcmp(sent,output,183)==0);
    client.ClientVersion=275;ServerSendProfiledNotification(&server,&client,s);
    assert(sent_length==sizeof(source) && memcmp(sent,before,sizeof(source))==0);
    assert(memcmp(source,before,sizeof(source))==0);
    UInt8 despawn[16] = {0xe2, 0xb7, 16, 0, 205, 0, 3, 0, 8, 3, 0x14, 16, 0, 0, 0, 0};
    client.ClientVersion = 681;
    ServerSendProfiledNotification(&server, &client, despawn);
    assert(sent_length == sizeof(despawn) && memcmp(sent, despawn, sizeof(despawn)) == 0);
    client.ClientVersion = 275;
    ServerSendProfiledNotification(&server, &client, despawn);
    assert(sent_length == 11 && sent[2] == 11 && sent[10] == 0x14);
    /* EP42 assistant records have a different progression/HP layout. They
     * must not be broadcast to a legacy client sharing the same world. */
    UInt8 mercenary[40]={0xe2,0xb7,40,0,0x6a,8};
    sent_length=0;ServerSendProfiledNotification(&server,&client,mercenary);assert(!sent_length);
    client.ClientVersion=681;ServerSendProfiledNotification(&server,&client,mercenary);assert(sent_length==40);
    return 0;
}
