#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/IPCProcs.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static UInt8 sentPacket[65536];
static unsigned sentLength;
Void SocketSend(SocketRef socket, SocketConnectionRef connection, Void *packet) {
    (void)socket; (void)connection;
    sentLength=((PacketRef)packet)->Length;
    assert(sentLength<=sizeof(sentPacket));memcpy(sentPacket,packet,sentLength);
}
Void SocketSendAll(SocketRef socket, Void *packet) {(void)socket;(void)packet;}
Void SocketDisconnect(SocketRef socket, SocketConnectionRef connection) {(void)socket;(void)connection;abort();}
static UInt32 read32(const UInt8 *p) {UInt32 v;memcpy(&v,p,4);return v;}
static UInt64 read64(const UInt8 *p) {UInt64 v;memcpy(&v,p,8);return v;}

int main(int argc,char **argv) {
    Bool ep42=argc>1 && strcmp(argv[1],"ep42")==0;
    ServerContextRef server=calloc(1,sizeof(*server));
    ClientContextRef client=calloc(1,sizeof(*client));
    IPC_DATA_WORLD_ACKGETCHARACTERS *input=calloc(1,sizeof(*input));
    assert(server&&client&&input);
#ifdef EP42_PROFILE_AVAILABLE
    client->ClientVersion=ep42 ? 681 : 275;
#endif
    client->Account.CharacterSlotFlags=7;
    client->Account.CharacterSlotID=2;
    client->Account.CharacterSlotOrder=UINT64_C(0xfedcba9876543210);
    for (int i=0;i<2;i++) {
        GAME_DATA_CHARACTER_INDEX *c=&input->Characters[i*8];
        c->ID=100+i;c->CreationDate=UINT64_C(0x12345678);c->Style=0x12345678;
        c->Level=123+i;c->SkillRank=4;c->HonorPoint=1234;c->Alz=5678;
        c->MapID=1;c->PositionX=22;c->PositionY=33;
        strcpy(c->Name,i ? "ExampleTwo" : "ExampleOne");
        c->EquipmentCount=1;c->Equipment[0].Item.ID=123;c->Equipment[0].SlotIndex=2;
    }
    OnWorldGetCharacters(server,NULL,NULL,NULL,(void*)1,client,NULL,NULL,input);
    assert(client->Characters[0].ID==100 && client->Characters[8].ID==101);
    assert(client->Flags&CLIENT_FLAGS_CHARACTER_INDEX_LOADED);
    if (ep42) {
        assert(sentLength==48+16*2168);
        assert(read32(sentPacket+32)==7 && read32(sentPacket+6)==0);
        assert(read32(sentPacket+20)==2);
        assert(read32(sentPacket+48)==1600 && read32(sentPacket+48+8*2168)==1624);
        assert(read32(sentPacket+48+24)==123);
        assert(strcmp((char*)sentPacket+48+47,"ExampleOne")==0);
        assert(read64(sentPacket+48+64)==1234 && read64(sentPacket+48+113)==5678);
        assert(sentPacket[48+126]==1);
        assert(read64(sentPacket+48+128)==123);
        assert(read32(sentPacket+48+2168)==0);
        assert(input->Characters[0].ID==100); /* Wire translation leaves source intact. */
        client->Account.CharacterPassword[0]='1';client->Account.CharacterSlotFlags=5;
        input->Characters[0].EquipmentCount=3;
        input->Characters[0].Equipment[1].Item.ID=456;input->Characters[0].Equipment[1].SlotIndex=31;
        input->Characters[0].Equipment[2].Item.ID=789;input->Characters[0].Equipment[2].SlotIndex=999;
        OnWorldGetCharacters(server,NULL,NULL,NULL,(void*)1,client,NULL,NULL,input);
        assert(read32(sentPacket+32)==5 && read32(sentPacket+6)==1); /* Native slot getter 0x1405b53fc; password setter 0x140645de0. */
        assert(sentPacket[48+126]==2 && read32(sentPacket+48+76)==456);
    } else {
        assert(sizeof(GAME_DATA_CHARACTER_INDEX)==1959);
        assert(sentLength==44+16*1959);
        assert(read32(sentPacket+44)==1600 && read32(sentPacket+44+8*1959)==1624);
        UInt64 hash=UINT64_C(14695981039346656037);
        for(unsigned i=0;i<sentLength;i++){hash^=sentPacket[i];hash*=UINT64_C(1099511628211);}
        printf("legacy wire fnv1a64=%016llx\n",(unsigned long long)hash);
        assert(hash==UINT64_C(0x81fd05d76cc90e1d)); /* Captured before adding the EP42 branch. */
    }
    free(input);free(client);free(server);return 0;
}
