#include "WorldSvr/MercenaryCombat.h"
#include "WorldSvr/MercenaryBuffService.h"
#include "WorldSvr/MercenaryProtocol.h"
#include "WorldSvr/Server.h"
#include "WorldSvr/ClientSocket.h"
#include "RuntimeLib/MercenaryEffects.h"
#include <assert.h>
#include <stdio.h>

static unsigned packets,attacks,moves,stops,damageCalls,kills,buffs,refreshes;
static UInt8 wire[2048];
static RTEntity source;
static struct _ClientContext testClient;
Void BroadcastToWorld(ServerContextRef server,RTWorldRef world,RTEntity excluded,Int32 x,Int32 y,Void* packet) {
    UInt16 n=MercenaryRead16((UInt8*)packet+2),op=MercenaryRead16((UInt8*)packet+4);
    assert(n<=sizeof wire);memcpy(wire,packet,n);packets++;
    if (op==2154) attacks++;else if (op==2152) moves++;else if (op==2153) stops++;else if (op==2149) buffs++;else assert(0);
}
ClientContextRef ServerGetClientByEntity(ServerContextRef server,RTEntity id) {
    return testClient.CharacterEntity.Serial == id.Serial ? &testClient : NULL;
}
Void SocketSend(SocketRef socket,SocketConnectionRef connection,Void* packet) {}
Void __wrap_RTMobApplyDamage(RTRuntimeRef rt,RTWorldRef world,RTMobRef mob,RTEntity who,Int32 damage) {
    damageCalls++;source=who;mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=MAX(0,mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]-damage);
}
Bool __wrap_RTCharacterIncrementQuestMobCounter(RTRuntimeRef rt,RTCharacterRef owner,Int32 species) { kills++;return false; }
Bool __wrap_RTWorldIncrementPartyQuestMobCounter(RTRuntimeRef rt,RTWorldRef world,Int32 species,UInt16* index,Bool* completed) { return false; }
Void __wrap_RTCharacterAddExp(RTRuntimeRef rt,RTCharacterRef owner,UInt64 exp) {}
UInt64 __wrap_RTCharacterAddMobAbilityExp(RTRuntimeRef rt,RTCharacterRef owner,UInt64 exp) { return 0; }
Void __wrap_RTCharacterRefreshEquipmentAttributes(RTRuntimeRef rt,RTCharacterRef owner) { refreshes++; }
/* M3: dois personagens no mesmo grupo, achados pelas conexoes */
static RTCharacterRef partyChars[2];static RTWorldRef partyWorld;
UInt32 GuildCreditMonsterAPContribution(Int32 CharacterID, UInt32 APCount) {
    (void)CharacterID; (void)APCount; return 0;
}
RTCharacterRef __wrap_RTRuntimeGetCharacter(RTRuntimeRef rt,RTEntity id) {
    for (Int32 i=0;i<2;i++) if (partyChars[i] && partyChars[i]->ID.Serial==id.Serial) return partyChars[i];
    return NULL;
}
RTWorldRef __wrap_RTRuntimeGetWorldByCharacter(RTRuntimeRef rt,RTCharacterRef c) { return partyWorld; }

int main(void) {
    RTRuntimeRef rt=calloc(1,sizeof(*rt));rt->Context=RTRuntimeDataContextCreate();
    RTWorldRef world=calloc(1,sizeof(*world));world->Type=RUNTIME_WORLD_TYPE_DUNGEON;
    world->Tiles=calloc(RUNTIME_WORLD_SIZE*RUNTIME_WORLD_SIZE,sizeof(UInt32));
    for (Int32 x=0;x<RUNTIME_MOVEMENT_MAX_DISTANCE_LENGTH;x++)
        for (Int32 y=0;y<RUNTIME_MOVEMENT_MAX_DISTANCE_LENGTH;y++)
            rt->MovementDistanceCache[x+y*RUNTIME_MOVEMENT_MAX_DISTANCE_LENGTH]=sqrtf((Float32)(x*x+y*y));
    struct _RTCharacter owner={0};owner.ID.EntityType=RUNTIME_ENTITY_TYPE_CHARACTER;owner.ID.EntityIndex=1;owner.CharacterIndex=123;
    owner.Movement.PositionCurrent=(RTPosition){20,20};owner.Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=100;
    memset(&testClient,0,sizeof(testClient));testClient.CharacterEntity=owner.ID;
    owner.MercenaryActive.Count=1;
    struct _RTMercenaryActiveSlot* active=&owner.MercenaryActive.Slots[0];
    active->ID=7;active->Grade=active->Level=1;active->World=world;active->X=20;active->Y=20;active->ExpiresAt=UINT64_MAX;
    rt->Context->MercenaryDefinitionCount=1;
    rt->Context->MercenaryDefinitionList[0]=(struct _RTDataMercenaryDefinition){.ID=7,.AttackEnabled=1,.MovementSpeed=390};
    rt->Context->MercenaryAttackCount=1;RTDataMercenaryAttackRef table=&rt->Context->MercenaryAttackList[0];
    table->ID=7;table->MercenaryAttackGradeCount=1;table->MercenaryAttackGradeList[0].Grade=1;
    table->MercenaryAttackGradeList[0].MercenaryAttackLevelCount=1;
    table->MercenaryAttackGradeList[0].MercenaryAttackLevelList[0]=(struct _RTDataMercenaryAttackLevel){.Level=1,.BaseValue=2000,
        .AttackRate=100,.CriticalRate=100,.CriticalDamage=500,.Attack1Reach=1,.Attack1Range=2,.Attack1Type=1,.Attack1Delay=3000};
    struct _RTMobData data={.Level=100};world->MobTable.Count=3;
    world->MobTable.Mobs=calloc(3,sizeof(struct _RTMob));
    for (Int32 i=0;i<3;i++) {
        RTMobRef mob=&world->MobTable.Mobs[i];mob->Data=&data;mob->ID.EntityType=RUNTIME_ENTITY_TYPE_MOB;mob->ID.EntityIndex=i+1;
        mob->IsSpawned=true;mob->Movement.PositionCurrent=(RTPosition){21+i,20};
        mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=i ? 50000 : 5000;
        mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX]=50000;mob->Spawn.MobSpeciesID=10;
    }
    struct _ServerContext server={0};server.Runtime=rt;
    /* Defensive posture: no owner attack and no mob attack means follow only, never pull an untouched pack. */
    MercenaryCombatUpdate(&server,&owner,world,1000);assert(!attacks && !damageCalls);
    /* The mercenary attacks the exact mob the owner attacked, and no splash hits nearby uninvolved mobs. */
    testClient.MercenaryTargetEntity=world->MobTable.Mobs[0].ID;
    testClient.MercenaryTargetTimestamp=1300;
    world->MobTable.Mobs[0].Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=1;
    MercenaryCombatUpdate(&server,&owner,world,1300);
    assert(attacks==1 && damageCalls==1 && source.Serial==owner.ID.Serial && kills==1);
    assert(world->MobTable.Mobs[0].DropOwner.Serial==owner.ID.Serial);
    assert(world->MobTable.Mobs[1].Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]==50000);
    assert(MercenaryRead32(wire+19)==1);
    MercenaryCombatUpdate(&server,&owner,world,1500);assert(attacks==1); /* cooldown */
    /* A stale player target expires; aggro caused by prior merc damage is not a defensive trigger. */
    rt->Context->MercenaryDefinitionList[0].AttackEnabled=0;
    world->MobTable.Mobs[1].Aggro.Count=1;world->MobTable.Mobs[1].Aggro.Entities[0]=owner.ID;
    testClient.MercenaryTargetEntity=kEntityNull;testClient.MercenaryTargetTimestamp=0;
    MercenaryCombatUpdate(&server,&owner,world,5000);assert(attacks==1);
    owner.Movement.PositionCurrent.X=25;MercenaryCombatUpdate(&server,&owner,world,5300);assert(moves==1);
    assert(active->Movement.IsDeadReckoning);
    /* Interrupted movement reports its actual tile before returning to idle. */
    active->Movement.TickCount=(UInt32)(GetMonotonicMilliseconds()-10000);
    MercenaryCombatUpdate(&server,&owner,world,5600);assert(stops==1 && active->X==25);
    /* The last mob that attacked the owner is a defensive target for five seconds. */
    rt->Context->MercenaryDefinitionList[0].AttackEnabled=1;
    owner.Movement.PositionCurrent=(RTPosition){20,20};
    active->X=21;active->Y=20;active->Movement.PositionCurrent=(RTPosition){21,20};
    active->NextAttackAt=0;active->NextThinkAt=0;
    owner.LastMobAttackerForMercenary=world->MobTable.Mobs[1].ID;
    owner.LastMobAttackForMercenaryAt=6000;
    MercenaryCombatUpdate(&server,&owner,world,6200);
    assert(attacks==2 && damageCalls==2);
    active->NextThinkAt=0;
    MercenaryCombatUpdate(&server,&owner,world,12001);
    assert(attacks==2); /* expired defensive target: no autonomous cleanup */
    RTDataMercenaryDefinitionRef def=&rt->Context->MercenaryDefinitionList[0];
    def->MercenaryGradeCount=1;def->MercenaryGradeList[0].Grade=1;def->MercenaryGradeList[0].MercenaryLevelCount=1;
    def->MercenaryGradeList[0].MercenaryLevelList[0]=(struct _RTDataMercenaryLevel){.Level=1,.PassiveSingle=37};
    rt->Context->MercenaryBuffCount=1;
    RTDataMercenaryBuffRef buff=&rt->Context->MercenaryBuffList[0];buff->ID=37;buff->BuffGroup=13;buff->SkillType=1;
    buff->MercenaryBuffForceCount=1;buff->MercenaryBuffForceList[0]=(struct _RTDataMercenaryBuffForce){.ForceID=8,.Value={4,0.1f},.DurationMs=8000,.CooldownMs=2000};
    MercenaryBuffUpdate(&server,&owner,world,6000);assert(buffs==1 && refreshes==1 && MercenaryRead32(wire+25)==1);
    MercenaryBuffUpdate(&server,&owner,world,7000);assert(buffs==1);
    MercenaryBuffUpdate(&server,&owner,world,8000);assert(buffs==2 && refreshes==1 && MercenaryRead32(wire+25)==2);
    MercenaryBuffCancel(&server,&owner,world,active);assert(buffs==3 && refreshes==2 && MercenaryRead32(wire+25)==3);
    assert(!active->Effects[0].BuffID);

    /* Mercenary must NEVER attack obstacles, even when the owner explicitly targets them. */
    rt->Context->MercenaryDefinitionList[0].AttackEnabled = 1;
    testClient.MercenaryTargetEntity=world->MobTable.Mobs[1].ID;
    testClient.MercenaryTargetTimestamp=10000;
    owner.Movement.PositionCurrent = (RTPosition){20, 20};
    active->X = 20; active->Y = 20;
    active->Movement.PositionCurrent = (RTPosition){20, 20};
    active->NextAttackAt = 0;
    active->NextThinkAt = 0;

    struct _RTMobData obstacleData = {.Level = 100, .IsObstacle = true};
    world->MobTable.Mobs[1].Data = &obstacleData;
    world->MobTable.Mobs[1].Aggro.Count = 1;
    world->MobTable.Mobs[1].Aggro.Entities[0] = owner.ID;
    world->MobTable.Mobs[1].Movement.PositionCurrent = (RTPosition){21, 20};
    MercenaryCombatUpdate(&server, &owner, world, 10000);
    assert(attacks == 2); /* Obstacle must not be attacked */

    obstacleData.IsObstacle = false;
    obstacleData.IsLootChest = true;
    active->NextThinkAt = 0;
    MercenaryCombatUpdate(&server, &owner, world, 10200);
    assert(attacks == 2); /* Loot chest must not be attacked */

    obstacleData.IsLootChest = false;
    obstacleData.Property = 3;
    active->NextThinkAt = 0;
    MercenaryCombatUpdate(&server, &owner, world, 10400);
    assert(attacks == 2); /* Property 3 must not be attacked */

    obstacleData.Property = 0;
    world->MobTable.Mobs[1].Spawn.MissionGate = 1;
    active->NextThinkAt = 0;
    MercenaryCombatUpdate(&server, &owner, world, 10600);
    assert(attacks == 2); /* Mission gate must not be attacked */

    world->MobTable.Mobs[1].Spawn.MissionGate = 0;
    world->MobTable.Mobs[1].IsWall = true;
    active->NextThinkAt = 0;
    MercenaryCombatUpdate(&server, &owner, world, 10800);
    assert(attacks == 2); /* Wall must not be attacked */

    world->MobTable.Mobs[1].IsWall = false;
    world->MobTable.Mobs[1].Data = &data; /* Restore normal monster */

    /* Player cannot attack through wall (line-of-sight blocked): mercenary must not attack */
    world->Tiles[21 + 20 * RUNTIME_WORLD_SIZE] = RUNTIME_WORLD_TILE_WALL;
    testClient.MercenaryTargetEntity=world->MobTable.Mobs[1].ID;
    testClient.MercenaryTargetTimestamp=11000;
    active->NextThinkAt = 0;
    MercenaryCombatUpdate(&server, &owner, world, 11000);
    assert(attacks == 2); /* Blocked by wall: no attack */
    world->Tiles[21 + 20 * RUNTIME_WORLD_SIZE] = 0;

    /* Immune mob test: mob 2 guarded by mob 3 */
    world->ImmuneLinks[0].TargetIndex = world->MobTable.Mobs[1].ID.EntityIndex;
    world->ImmuneLinks[0].GuardIndex = world->MobTable.Mobs[2].ID.EntityIndex;
    world->ImmuneLinkCount = 1;
    world->MobTable.Mobs[2].IsSpawned = true;
    world->MobTable.Mobs[2].Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 50000;
    active->NextThinkAt = 0;
    MercenaryCombatUpdate(&server, &owner, world, 11200);
    assert(attacks == 2); /* Guard is alive: mob 2 is immune, mercenary must NOT attack */

    /* Kill guard: mob 2 is now attackable */
    world->MobTable.Mobs[2].Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 0;
    world->MobTable.Mobs[2].IsDead = true;
    testClient.MercenaryTargetEntity=world->MobTable.Mobs[1].ID;
    testClient.MercenaryTargetTimestamp=11400;
    active->NextThinkAt = 0;
    MercenaryCombatUpdate(&server, &owner, world, 11400);
    assert(attacks == 3); /* Guard dead: mob 2 attacked! */

    /* Immediate interruption: if target becomes immune while mercenary has started moving towards it,
     * mercenary immediately halts with SendStop and re-evaluates/walks towards owner */
    unsigned stopsBefore = stops;
    world->MobTable.Mobs[1].Movement.PositionCurrent = (RTPosition){28, 20};
    world->MobTable.Mobs[1].Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 50000;
    testClient.MercenaryTargetEntity=world->MobTable.Mobs[1].ID;
    testClient.MercenaryTargetTimestamp=11600;
    active->NextThinkAt = 0;
    active->NextAttackAt = 11600; /* on cooldown */
    MercenaryCombatUpdate(&server, &owner, world, 11600);
    assert(moves == 2 && active->Movement.IsDeadReckoning); /* Mercenary started moving toward target */

    /* Target becomes immune: next tick mercenary must abort path with SendStop */
    world->ImmuneLinks[0].TargetIndex = world->MobTable.Mobs[1].ID.EntityIndex;
    world->ImmuneLinks[0].GuardIndex = world->MobTable.Mobs[2].ID.EntityIndex;
    world->ImmuneLinkCount = 1;
    world->MobTable.Mobs[2].Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 50000;
    world->MobTable.Mobs[2].IsDead = false;
    active->NextThinkAt = 0;
    MercenaryCombatUpdate(&server, &owner, world, 11800);
    assert(stops == stopsBefore + 1); /* Immediately stopped! */
    assert(!active->Movement.IsDeadReckoning);
    world->ImmuneLinkCount = 0;

    /* M3: passivo de grupo vai no dono e no membro proximo num 2149 so; ativo (2148) com recarga e regras do cliente */
    def->MercenaryGradeList[0].MercenaryLevelList[0]=(struct _RTDataMercenaryLevel){.Level=1,.PassiveParty=38,.ActiveParty=39};
    rt->Context->MercenaryBuffCount=3;
    rt->Context->MercenaryBuffList[1]=(struct _RTDataMercenaryBuff){.ID=38,.BuffGroup=14,.MercenaryBuffForceCount=1};
    rt->Context->MercenaryBuffList[1].MercenaryBuffForceList[0]=(struct _RTDataMercenaryBuffForce){.ForceID=8,.Value={3,0},.DurationMs=8000,.CooldownMs=2000};
    rt->Context->MercenaryBuffList[2]=(struct _RTDataMercenaryBuff){.ID=39,.BuffGroup=15,.MercenaryBuffForceCount=1};
    rt->Context->MercenaryBuffList[2].MercenaryBuffForceList[0]=(struct _RTDataMercenaryBuffForce){.ForceID=9,.Value={5,0},.DurationMs=10000,.CooldownMs=30000};
    struct _RTCharacter member={0};member.ID.EntityType=RUNTIME_ENTITY_TYPE_CHARACTER;member.ID.EntityIndex=2;member.CharacterIndex=456;
    member.Movement.PositionCurrent=(RTPosition){22,20};member.Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=100;
    owner.PartyID=member.PartyID=9;partyChars[0]=&owner;partyChars[1]=&member;partyWorld=world;
    struct _ClientContext clients[2]={0};clients[0].CharacterEntity=owner.ID;clients[1].CharacterEntity=member.ID;
    struct _SocketConnection connections[2]={0};connections[0].Userdata=&clients[0];connections[1].Userdata=&clients[1];
    struct _Socket socket={0};ArrayInitialize(&socket.Connections,sizeof connections[0],connections,2);server.ClientSocket=&socket;
    unsigned before=buffs;
    MercenaryBuffUpdate(&server,&owner,world,20000);
    assert(buffs==before+1 && MercenaryRead16(wire+4)==2149 && wire[20]==2 && MercenaryRead32(wire+21)==123 && MercenaryRead32(wire+29)==456);
    assert(active->Effects[1].BuffID==38 && member.MercenaryReceived.Effects[0].BuffID==38 && member.MercenaryReceived.Effects[0].OwnerIndex==123);
    Int32 values[RUNTIME_ATTRIBUTE_COUNT]={0};
    RTMercenaryApplyAllAttributes(rt->Context,&member.MercenaryActive,&member.MercenaryReceived,values,20000);
    assert(values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE]==3);
    assert(MercenaryUseActiveBuff(&server,&owner,world,21000)==RUNTIME_MERCENARY_ACTIVE_BUFF_SUCCESS);
    assert(member.MercenaryReceived.Effects[1].BuffID==39 && active->Effects[3].BuffID==39);
    assert(MercenaryUseActiveBuff(&server,&owner,world,22000)==RUNTIME_MERCENARY_ACTIVE_BUFF_COOLDOWN);
    owner.MercenaryActive.Count=2;owner.MercenaryActive.Slots[1]=(struct _RTMercenaryActiveSlot){.ID=8,.Grade=1,.Level=1,.World=world,.ExpiresAt=UINT64_MAX};
    assert(MercenaryUseActiveBuff(&server,&owner,world,60000)==RUNTIME_MERCENARY_ACTIVE_BUFF_TWO_SUMMONED);
    owner.MercenaryActive.Count=1;memset(&owner.MercenaryActive.Slots[1],0,sizeof owner.MercenaryActive.Slots[1]);
    member.Movement.PositionCurrent=(RTPosition){100,100}; /* longe: o ativo precisa de membro por perto */
    assert(MercenaryUseActiveBuff(&server,&owner,world,60000)==RUNTIME_MERCENARY_ACTIVE_BUFF_NO_MEMBER);
    MercenaryBuffCancel(&server,&owner,world,active);
    assert(!member.MercenaryReceived.Effects[0].BuffID && !member.MercenaryReceived.Effects[1].BuffID);
    server.ClientSocket=NULL;ArrayDeinitialize(&socket.Connections);
    free(world->MobTable.Mobs);free(world->Tiles);free(world);RTRuntimeDataContextDestroy(rt->Context);free(rt);
    puts("mercenary combat service: defensive target lease, damage attribution, cooldown and follow: OK");return 0;
}
