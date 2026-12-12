#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/MercenaryProtocol.h"
#include "WorldSvr/MercenaryState.h"
#include "WorldSvr/MercenaryService.h"
#include <assert.h>
#include <stdio.h>

static struct _RTItemData card;
static struct _RTWorld world1,world2;
static RTWorldRef currentWorld=&world1;
static RTCharacterRef owner;
static ClientContextRef ownerClient;
static unsigned sends,disconnects,commits,spawns,removals,stops;
static UInt16 stopX,stopY;
static Int32 commitResult=1;
static Bool alive=true;
static UInt8 last[64];
Void SocketSend(SocketRef socket,SocketConnectionRef connection,Void* packet) {
    assert(((PacketRef)packet)->Length<=sizeof last);memcpy(last,packet,((PacketRef)packet)->Length);sends++;
}
Void SocketDisconnect(SocketRef socket,SocketConnectionRef connection) { disconnects++; }
Void BroadcastToWorld(ServerContextRef server,RTWorldRef world,RTEntity entity,Int32 x,Int32 y,Void* packet) {
    UInt16 op=MercenaryRead16((UInt8*)packet+4);
    if (op==2150) spawns++;
    else if (op==2151) removals++;
    else if (op==2153) {
        assert(((PacketRef)packet)->Length==18);
        assert(MercenaryRead32((UInt8*)packet+6)==owner->CharacterIndex);
        assert(MercenaryRead32((UInt8*)packet+10)==7);
        stopX=MercenaryRead16((UInt8*)packet+14);stopY=MercenaryRead16((UInt8*)packet+16);stops++;
    } else assert(0);
}
ClientContextRef ServerGetClientByEntity(ServerContextRef server,RTEntity entity) { return ownerClient; }
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef rt,Int32 id) { return id==33555575 ? &card : NULL; }
Bool __wrap_RTCharacterIsAlive(RTRuntimeRef rt,RTCharacterRef character) { return alive; }
RTWorldRef __wrap_RTRuntimeGetWorldByCharacter(RTRuntimeRef rt,RTCharacterRef character) { return currentWorld; }
RTCharacterRef __wrap_RTRuntimeGetCharacter(RTRuntimeRef rt,RTEntity entity) { return entity.Serial==owner->ID.Serial ? owner : NULL; }
Void __wrap_RTMovementUpdateDeadReckoning(RTRuntimeRef rt,RTMovementRef movement) {}
Int32 MercenaryStateCommit(Int32 account,Int32 character,const struct _RTMercenaryInfo* before,
    RTCharacterInventoryInfoRef inventory,struct _RTMercenaryChange* change) {
    assert(account==10 && character==20);commits++;
    if (commitResult==1) change->State.Revision=before->Revision+1;return commitResult;
}

int main(void) {
    RTRuntimeRef rt=calloc(1,sizeof(*rt));rt->Context=RTRuntimeDataContextCreate();
    RTRuntimeDataContextRef d=rt->Context;d->MercenaryDefinitionCount=1;
    RTDataMercenaryDefinitionRef def=&d->MercenaryDefinitionList[0];
    def->ID=7;def->CardItemID=33555575;def->RequiredLevel=100;def->DurationMs=600000;
    def->MercenaryGradeCount=1;def->MercenaryGradeList[0].Grade=1;def->MercenaryGradeList[0].MercenaryLevelCount=1;
    def->MercenaryGradeList[0].MercenaryLevelList[0].Level=1;
    d->MercenarySummonItemCount=1;d->MercenarySummonItemList[0].ItemID=33555594;card.ItemType=RUNTIME_ITEM_TYPE_MERCENARY_CARD;
    owner=calloc(1,sizeof(*owner));owner->ID.Serial=1;owner->CharacterIndex=99;owner->MercenaryInfo.Loaded=true;
    owner->Info.Level[0].Level=100;owner->InventoryInfo.Count=1;owner->InventoryInfo.Slots[0].Item.ID=33555575;
    owner->InventoryInfo.Slots[0].SlotIndex=9;
    struct _ClientContext client={0};ownerClient=&client;client.ClientVersion=681;client.Flags=CLIENT_FLAGS_VERIFIED;
    client.Account.AccountID=10;client.CharacterDatabaseID=20;client.CharacterEntity=owner->ID;
    struct _Config config={0};struct _Socket socket={0};struct _SocketConnection connection={0};
    client.Connection=&connection;connection.Userdata=&client;
    ArrayInitialize(&socket.Connections,sizeof connection,&connection,1);
    struct _ServerContext server={0};server.Runtime=rt;server.Config=&config;server.ClientSocket=&socket;
    world1.Type=world2.Type=RUNTIME_WORLD_TYPE_DUNGEON;
    UInt8 registration[]={0xe2,0xb7,12,0,0,0,0,0,0x5e,8,9,0};
    PROC_MERCENARY_REGISTER(&server,&socket,&client,&connection,rt,owner,(Void*)registration);
    assert(commits==1 && owner->MercenaryInfo.Count==1 && owner->InventoryInfo.Count==0 && MercenaryRead32(last+6)==0);
    owner->InventoryInfo.Count=1;owner->InventoryInfo.Slots[0].Item.ID=33555594;
    owner->InventoryInfo.Slots[0].SlotIndex=9;owner->InventoryInfo.Slots[0].ItemOptions=2;
    UInt8 summon[]={0xe2,0xb7,16,0,0,0,0,0,0x5f,8,7,0,0,0,9,0};
    PROC_MERCENARY_SUMMON(&server,&socket,&client,&connection,rt,owner,(Void*)summon);
    assert(commits==1 && !spawns && owner->InventoryInfo.Slots[0].ItemOptions==2); /* preview off */
    config.Mercenary.SummoningPreview=1;
    owner->SyncState.PendingMask=RUNTIME_CHARACTER_SYNC_INVENTORY;
    PROC_MERCENARY_SUMMON(&server,&socket,&client,&connection,rt,owner,(Void*)summon);
    assert(commits==1);owner->SyncState.PendingMask=0;
    PROC_MERCENARY_SUMMON(&server,&socket,&client,&connection,rt,owner,(Void*)summon);
    assert(commits==2 && spawns==1 && owner->MercenaryActive.Count==1 && owner->InventoryInfo.Slots[0].ItemOptions==1);
    assert(MercenaryRead32(last+6)==1 && !(owner->SyncMask&RUNTIME_CHARACTER_SYNC_INVENTORY));
    unsigned before=sends;MercenarySendSnapshot(&server,&client,owner);assert(sends==before+1 && MercenaryRead16(last+4)==2150);
    UInt8 dismiss[]={0xe2,0xb7,14,0,0,0,0,0,0x61,8,7,0,0,0};
    PROC_MERCENARY_DISMISS(&server,&socket,&client,&connection,rt,owner,(Void*)dismiss);
    assert(!owner->MercenaryActive.Count && removals==1 && MercenaryRead32(last+6)==1);
    PROC_MERCENARY_DISMISS(&server,&socket,&client,&connection,rt,owner,(Void*)dismiss);
    assert(MercenaryRead16(last+4)==2145 && MercenaryRead32(last+6)==2); /* nao invocado */

    /* Runtime cleanup never changes the persisted roster or charges again. */
    owner->MercenaryActive.Count=1;owner->MercenaryActive.Slots[0]=(struct _RTMercenaryActiveSlot){.ID=7,.Grade=1,.Level=1,.World=&world1};
    MercenaryUpdateAll(&server);assert(!owner->MercenaryActive.Count && owner->MercenaryInfo.Count==1 && commits==2);
    assert(MercenaryRead16(last+4)==2146 && MercenaryRead32(last+6)==RUNTIME_MERCENARY_CANCEL_TIME_OVER);
    owner->MercenaryActive.Count=1;owner->MercenaryActive.Slots[0]=(struct _RTMercenaryActiveSlot){.ID=7,.Grade=1,.Level=1,.World=&world1,.ExpiresAt=UINT64_MAX};
    alive=false;MercenaryUpdateAll(&server);assert(!owner->MercenaryActive.Count);alive=true;
    assert(MercenaryRead16(last+4)==2146 && MercenaryRead32(last+6)==RUNTIME_MERCENARY_CANCEL_DEAD);
    owner->MercenaryActive.Count=1;owner->MercenaryActive.Slots[0]=(struct _RTMercenaryActiveSlot){.ID=7,.Grade=1,.Level=1,.World=&world1,.ExpiresAt=UINT64_MAX};
    currentWorld=&world2;MercenaryUpdateAll(&server);assert(!owner->MercenaryActive.Count);currentWorld=&world1;
    assert(MercenaryRead16(last+4)==2146 && MercenaryRead32(last+6)==RUNTIME_MERCENARY_CANCEL_DUNGEON_OUT);
    owner->MercenaryActive.Count=1;owner->MercenaryActive.Slots[0]=(struct _RTMercenaryActiveSlot){.ID=7,.World=&world1,.ExpiresAt=UINT64_MAX};
    /* M2: em grupo o mercenario fica (ocupa uma vaga) */
    owner->PartyID=client.PartyID=1;client.PartyMemberCount=5;MercenaryUpdateAll(&server);assert(owner->MercenaryActive.Count==1);
    assert(MercenaryPartyOccupancy(&server,&client)==6); /* 5 jogadores + 1 mercenario */
    client.PartyMemberCount=6;
    PROC_MERCENARY_SUMMON(&server,&socket,&client,&connection,rt,owner,(Void*)summon);
    assert(MercenaryRead16(last+4)==2143 && MercenaryRead32(last+6)==RUNTIME_MERCENARY_SUMMON_PARTY_FULL && commits==2);
    owner->PartyID=client.PartyID=0;client.PartyMemberCount=0;
    config.Mercenary.SummonCooldownSec=180;owner->MercenaryActive.SummonReadyAt=UINT64_MAX;
    PROC_MERCENARY_SUMMON(&server,&socket,&client,&connection,rt,owner,(Void*)summon);
    assert(MercenaryRead32(last+6)==RUNTIME_MERCENARY_SUMMON_COOLDOWN && commits==2);owner->MercenaryActive.SummonReadyAt=0;config.Mercenary.SummonCooldownSec=0;
    owner->MercenaryActive.Count=1;owner->MercenaryActive.Slots[0]=(struct _RTMercenaryActiveSlot){.ID=7,.World=&world1};
    MercenaryCancelAll(&server,owner,&world1);assert(!owner->MercenaryActive.Count);

    /* Warp interno: MercenaryRelocateAll move o mercenario para (X,Y) do dono e envia S2C 2153 STOP/SetPosition. */
    owner->Info.Position.X=123;owner->Info.Position.Y=234;
    owner->MercenaryActive.Count=1;
    owner->MercenaryActive.Slots[0]=(struct _RTMercenaryActiveSlot){
        .ID=7,.Grade=1,.Level=1,.World=&world1,.X=10,.Y=20,.ExpiresAt=UINT64_MAX,.MovementReady=true,.Movement.IsDeadReckoning=true
    };
    stops=0;stopX=0;stopY=0;
    MercenaryRelocateAll(&server,owner,&world1);
    assert(stops==1 && stopX==123 && stopY==234);
    assert(owner->MercenaryActive.Slots[0].X==123 && owner->MercenaryActive.Slots[0].Y==234);
    assert(!owner->MercenaryActive.Slots[0].Movement.IsDeadReckoning);

    /* Pausa de calabouco: congela expiracao (ExpiresAt entre DungeonPausedAt e now nao cancela), mas morte ainda cancela. */
    Timestamp now=GetMonotonicMilliseconds();
    world1.DungeonPaused=true;
    world1.DungeonPausedAt=now>50000 ? now-50000 : 1;
    owner->MercenaryActive.Slots[0].ExpiresAt=world1.DungeonPausedAt+10000;
    MercenaryUpdateAll(&server);
    assert(owner->MercenaryActive.Count==1);
    alive=false;
    MercenaryUpdateAll(&server);
    assert(!owner->MercenaryActive.Count && MercenaryRead32(last+6)==RUNTIME_MERCENARY_CANCEL_DEAD);
    alive=true;world1.DungeonPaused=false;world1.DungeonPausedAt=0;

    commitResult=-1;before=sends;
    PROC_MERCENARY_SUMMON(&server,&socket,&client,&connection,rt,owner,(Void*)summon);
    assert(disconnects==1 && sends==before && !owner->MercenaryInfo.Loaded && !owner->MercenaryActive.Count);
    assert(owner->InventoryInfo.Slots[0].ItemOptions==1 && !(owner->SyncMask&RUNTIME_CHARACTER_SYNC_INVENTORY));
    /* Native level-up commits once; a max-level refusal never consumes again. */
    commitResult=1;owner->MercenaryInfo.Loaded=true;
    def->MercenaryGradeList[0].MercenaryLevelCount=2;
    def->MercenaryGradeList[0].MercenaryLevelList[0]=(struct _RTDataMercenaryLevel){.Level=1,.LevelItemID=67108895,.LevelItemCount=1,.SuccessRate=1000};
    def->MercenaryGradeList[0].MercenaryLevelList[1].Level=2;
    d->MercenaryLimitCount=1;d->MercenaryLimitList[0]=(struct _RTDataMercenaryLimit){.ID=7,.MaxLevel=2,.MaxGrade=1};
    owner->InventoryInfo.Slots[0].Item.ID=67108895;owner->InventoryInfo.Slots[0].ItemOptions=2;
    UInt8 upgrade[]={0xe2,0xb7,15,0,0,0,0,0,0xc0,10,7,1,0,9,0};
    unsigned committedBefore=commits;
    PROC_MERCENARY_LEVEL_UP(&server,&socket,&client,&connection,rt,owner,(Void*)upgrade);
    assert(commits==committedBefore+1 && owner->MercenaryInfo.Slots[0].Level==2 && owner->InventoryInfo.Slots[0].ItemOptions==1);
    assert(MercenaryRead16(last+2)==8 && MercenaryRead16(last+6)==0);
    PROC_MERCENARY_LEVEL_UP(&server,&socket,&client,&connection,rt,owner,(Void*)upgrade);
    assert(commits==committedBefore+1 && owner->InventoryInfo.Slots[0].ItemOptions==1 && MercenaryRead16(last+6)==30001);
    d->MercenaryCreationCount=1;d->MercenaryCreationList[0]=(struct _RTDataMercenaryCreation){.ID=7,.ItemID=33555565,.ItemCount=3};
    card.Width=card.Height=1;owner->InventoryInfo.Slots[0].Item.ID=33555565;owner->InventoryInfo.Slots[0].ItemOptions=3;
    UInt8 craft[]={0xe2,0xb7,17,0,0,0,0,0,0xbe,10,7,10,0,1,0,9,0};
    PROC_MERCENARY_CRAFT(&server,&socket,&client,&connection,rt,owner,(Void*)craft);
    assert(commits==committedBefore+2 && owner->MercenaryInfo.Count==1 && owner->InventoryInfo.Count==1);
    assert(owner->InventoryInfo.Slots[0].SlotIndex==10 && owner->InventoryInfo.Slots[0].Item.ID==33555575);
    assert(MercenaryRead16(last+2)==38 && !MercenaryRead16(last+6) && MercenaryRead32(last+8)==33555575);
    ArrayDeinitialize(&socket.Connections);RTRuntimeDataContextDestroy(d);free(rt);free(owner);
    puts("mercenary handlers/lifetime: OK");return 0;
}
