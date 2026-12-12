#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static RTEventData captured;
static int events;
static int warnings;
static Timestamp now = 10000;

Timestamp __wrap_GetMonotonicMilliseconds(void) {
    return now;
}

extern Void RTMobAttackTarget(RTRuntimeRef runtime,RTWorldRef world,RTMobRef mob,RTCharacterRef character);
Void __wrap_RTRuntimeBroadcastEventData(RTRuntimeRef runtime,Int32 type,RTWorldRef world,
    RTEntity source,RTEntity target,Int32 x,Int32 y,RTEventData data) {
    (void)runtime;(void)world;(void)source;(void)target;(void)x;(void)y;
    if (type == RUNTIME_EVENT_MOB_ATTACK) {
        captured = data;
        events++;
    } else if (type == RUNTIME_EVENT_MANDARAT_MARKED_ATTACK_WARNING) {
        warnings++;
    } else {
        assert(type == RUNTIME_EVENT_MOB_DESPAWN);
    }
}

static void test_guardian_marked_attack(RTRuntimeRef runtime) {
    runtime->Context = RTRuntimeDataContextCreate();
    runtime->Context->MobAttackIndexCount = 1;
    runtime->Context->MobAttackIndexList[0] = (struct _RTDataMobAttackIndex){
        .MobID = 3818, .MobAttackLinkCount = 1, .MobAttackLinkList = {{1937}}
    };
    runtime->Context->MobAttackCount = 1;
    runtime->Context->MobAttackList[0] = (struct _RTDataMobAttack){
        .ID = 1937, .MobAttackDataCount = 1,
        .MobAttackDataList = {{.AttackType = 15, .RangeType = 6, .Reach = 14, .Range = 14,
                              .RangeMark = 1, .RangeMarkDelay = 4100}}
    };
    RTWorldRef world = calloc(1, sizeof(*world));
    assert(world);
    world->WorldIndex = 166;
    world->DungeonID = 4378;
    world->Mandarat.Enabled = true;
    world->Mandarat.RoomKind = RUNTIME_MANDARAT_ROOM_BOSS;
    world->Mandarat.BossMobIndex = 0;
    world->Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(*world->Tiles));
    assert(world->Tiles);
    RTMobRef boss = RTMobTableAppend(&world->MobTable);
    struct _RTMobData data = {
        .Index = 3818, .Level = 1, .HP = 100, .AttackRate = 100, .CanAttack = true,
        .DefaultSkill = {.PhysicalAttackMin = 10, .PhysicalAttackMax = 10, .Distance = 8, .Interval = 1000},
        .SpecialSkill = {.PhysicalAttackMin = 20, .PhysicalAttackMax = 20, .Distance = 8, .Interval = 1000}
    };
    boss->ID = (RTEntity){.WorldIndex = 166, .EntityType = RUNTIME_ENTITY_TYPE_MOB, .EntityIndex = 124};
    boss->Data = &data;
    boss->Spawn.MobSpeciesID = 3818;
    boss->Spawn.AreaX = boss->Movement.PositionCurrent.X = 200;
    boss->Spawn.AreaY = boss->Movement.PositionCurrent.Y = 200;
    boss->IsSpawned = true;
    RTMobInit(runtime, boss);
    boss->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 29;

    for (int index = 0; index < 2; index++) {
        RTCharacterRef character = RTRuntimeCreateCharacter(runtime);
        character->Info.Position.WorldID = world->WorldIndex;
        character->Movement.PositionCurrent.X = 201 + index;
        character->Movement.PositionCurrent.Y = 200;
        character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 1;
        character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 100;
        character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 100;
        world->Characters[world->CharacterCount++] = character->ID;
    }
    boss->Aggro.Entities[0] = world->Characters[0];
    boss->Aggro.Count = 1;
    RTMobUpdate(runtime, world, boss);
    assert(warnings == 1 && events == 0);
    now += 4099;
    RTMobUpdate(runtime, world, boss);
    assert(events == 0);
    RTCharacterRef evading = RTRuntimeGetCharacter(runtime, world->Characters[0]);
    evading->Movement.PositionCurrent.X = 215;
    now++;
    RTMobUpdate(runtime, world, boss);
    assert(events == 1 && captured.MobAttack.ResultCount == 1 && !captured.MobAttack.IsDefaultSkill);
    assert(captured.MobAttack.PatternAttackID == 1937);
    assert(captured.MobAttack.Results[0].Entity.Serial == world->Characters[1].Serial);
    assert(captured.MobAttack.Results[0].AppliedDamage == 40);
    assert(evading->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 100);
    RTMobUpdate(runtime, world, boss);
    assert(events == 1 && warnings == 1);

    RTMobInit(runtime, boss);
    boss->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 29;
    evading->Movement.PositionCurrent.X = 201;
    now += 1000;
    RTMobUpdate(runtime, world, boss);
    assert(events == 1 && warnings == 2);
    boss->ControlUntil = now + 5000;
    RTMobUpdate(runtime, world, boss);
    now += 4100;
    RTMobUpdate(runtime, world, boss);
    assert(events == 1 && !boss->MarkedAttack.ImpactAt);

    free(world->MobTable.Mobs);
    free(world->Tiles);
    free(world);
    RTRuntimeDataContextDestroy(runtime->Context);
}
int main(int argc,char **argv) {
    assert(argc==2);RTRuntimeRef runtime=calloc(1,sizeof(*runtime));assert(runtime);
    runtime->Config.ExpMultiplier=1;
    struct _RTBattleAttributes attacker={0},defender={0};struct _RTBattleResult result={0};
    attacker.Values[RUNTIME_ATTRIBUTE_ATTACK]=20;attacker.Values[RUNTIME_ATTRIBUTE_ATTACK_RATE]=100;
    defender.Values[RUNTIME_ATTRIBUTE_HP_MAX]=100;defender.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=100;
    if (!strcmp(argv[1],"guardian")) {
        test_guardian_marked_attack(runtime);
    } else if (!strcmp(argv[1],"critical")) {
        attacker.Values[RUNTIME_ATTRIBUTE_CRITICAL_RATE]=100;attacker.Values[RUNTIME_ATTRIBUTE_CRITICAL_RATE_MAX]=100;
        attacker.Values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE]=100;
        attacker.Values[RUNTIME_ATTRIBUTE_NORMAL_ATTACK_DAMAGE_UP]=1000;
        RTCalculateNormalAttackResult(runtime,RUNTIME_BATTLE_SKILL_TYPE_SWORD,1,&attacker,1,&defender,&result);
        // With no defense the reference formula doubles the attack (20 -> 40), the critical then adds 100%
        assert(result.AttackType==RUNTIME_ATTACK_TYPE_CRITICAL && result.AppliedDamage==80);
    } else if (!strcmp(argv[1],"minimum")) {
        attacker.Values[RUNTIME_ATTRIBUTE_ATTACK]=1;defender.Values[RUNTIME_ATTRIBUTE_DEFENSE_RATE]=1;
        RTCalculateNormalAttackResult(runtime,RUNTIME_BATTLE_SKILL_TYPE_SWORD,1,&attacker,1,&defender,&result);
        assert(result.AttackType==RUNTIME_ATTACK_TYPE_NORMAL && result.AppliedDamage==1);
    } else {
        struct _RTMob mob={0};struct _RTMobData data={0};struct _RTCharacter *character=calloc(1,sizeof(*character));assert(character);
        RTWorldRef world=calloc(1,sizeof(*world));assert(world);
        mob.Data=&data;mob.ActiveSkill=&data.DefaultSkill;data.Level=1;
        data.DefaultSkill.PhysicalAttackMin=20;data.DefaultSkill.PhysicalAttackMax=20;
        data.DefaultSkill.Interval=1000;mob.Attributes=attacker;
        mob.Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=50;
        character->Attributes=defender;character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level=1;
        RTMobAttackTarget(runtime,world,&mob,character);
        assert(events==1 && character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]==60);
        assert(character->Info.Resource.DiffHP==40 && (character->SyncMask&RUNTIME_CHARACTER_SYNC_INFO));
        assert(captured.MobAttack.MobHP==50 && captured.MobAttack.Results[0].TargetHP==60);
        assert(captured.MobAttack.Results[0].AppliedDamage==40 && !captured.MobAttack.Results[0].IsDead);
        assert(captured.MobAttack.IsDefaultSkill);
        data.SpecialSkill = data.DefaultSkill;
        mob.ActiveSkill = &data.SpecialSkill;
        character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=15;character->Info.Resource.DiffHP=85;
        RTMobAttackTarget(runtime,world,&mob,character);
        assert(events==2 && character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]==0);
        assert(captured.MobAttack.Results[0].TargetHP==0 && captured.MobAttack.Results[0].IsDead);
        assert(!captured.MobAttack.IsDefaultSkill);

        // The JHK uses HP-trigger stats, but its animation IDs come from smob.enc.
        runtime->Context=RTRuntimeDataContextCreate();
        data.Index=2949;
        data.AttackPattern=RUNTIME_MOB_ATTACK_PATTERN_TYPE_HP_TRIGGER;
        runtime->Context->MobAttackIndexCount=1;
        runtime->Context->MobAttackIndexList[0]=(struct _RTDataMobAttackIndex){
            .MobID=2949, .MobAttackLinkCount=3, .MobAttackLinkList={{1151},{1152},{9999}}
        };
        runtime->Context->MobAttackCount=2;
        runtime->Context->MobAttackList[0]=(struct _RTDataMobAttack){
            .ID=1151, .MobAttackDataCount=1, .MobAttackDataList={{.AttackType=1,.Reach=14}}
        };
        runtime->Context->MobAttackList[1]=(struct _RTDataMobAttack){
            .ID=1152, .MobAttackDataCount=1, .MobAttackDataList={{.AttackType=1,.Reach=14}}
        };
        character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=100;
        character->Info.Resource.DiffHP=0;
        RTMobAttackTarget(runtime,world,&mob,character);
        assert(events==3 && captured.MobAttack.PatternAttackID>=1151 && captured.MobAttack.PatternAttackID<=1152);
        assert(captured.MobAttack.Results[0].AppliedDamage==40);
        assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]==60);

        // Missing profiles and attacks of unsupported type fall back to the normal visual.
        runtime->Context->MobAttackList[0].MobAttackDataList[0].AttackType=7;
        runtime->Context->MobAttackList[1].MobAttackDataList[0].AttackType=7;
        RTMobAttackTarget(runtime,world,&mob,character);
        assert(events==4 && captured.MobAttack.PatternAttackID==0 && !captured.MobAttack.IsDefaultSkill);
        RTRuntimeDataContextDestroy(runtime->Context);
        free(character);free(world);
    }
    free(runtime);return 0;
}
