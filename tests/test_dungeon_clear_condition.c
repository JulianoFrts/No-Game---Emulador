#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <string.h>

/* [ClearCondition] (MissionDungeon.scp): the listed MobIdx must be dead before the dungeon can end.
   A listed mob that is scripted (SpawnDefault=0) and never spawned does not block the end. */
static RTWorldRef PrepareWorld(RTRuntimeRef Runtime, RTDungeonDataRef* Data) {
    *Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    (*Data)->DungeonID = 4096;
    (*Data)->ClearConditionMobCount = 2;
    (*Data)->ClearConditionMobIndices[0] = 64;
    (*Data)->ClearConditionMobIndices[1] = 86;

    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = 4096;
    RTMobRef Boss = RTMobTableAppend(&World->MobTable);
    Boss->ID.EntityIndex = 64;
    Boss->Spawn.SpawnDefault = 1;
    Boss->IsSpawned = true;
    RTMobRef Scripted = RTMobTableAppend(&World->MobTable);
    Scripted->ID.EntityIndex = 86;
    Scripted->Spawn.SpawnDefault = 0;
    return World;
}

static void TestAliveListedMobBlocksEnd(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data;
    RTWorldRef World = PrepareWorld(Runtime, &Data);
    assert(!RTDungeonClearConditionMet(Runtime, World, Data));

    RTWorldGetMob(Runtime, World, 64)->IsDead = true;
    assert(RTDungeonClearConditionMet(Runtime, World, Data));
}

static void TestSpawnedScriptedMobMustDie(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data;
    RTWorldRef World = PrepareWorld(Runtime, &Data);
    RTWorldGetMob(Runtime, World, 64)->IsDead = true;
    RTWorldGetMob(Runtime, World, 86)->IsSpawned = true;
    assert(!RTDungeonClearConditionMet(Runtime, World, Data));
}

static void TestNoConditionAlwaysMet(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data;
    RTWorldRef World = PrepareWorld(Runtime, &Data);
    Data->ClearConditionMobCount = 0;
    assert(RTDungeonClearConditionMet(Runtime, World, Data));
}

static void TestRequiredBossMustBeDefeated(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data;
    RTWorldRef World = PrepareWorld(Runtime, &Data);
    Data->ClearConditionMobCount = 1;
    Data->ClearConditionMobIndices[0] = 86;
    Data->ClearConditionRequiresKill = true;
    RTMobRef Boss = RTWorldGetMob(Runtime, World, 86);

    assert(!RTDungeonClearConditionMet(Runtime, World, Data));
    Boss->IsDead = true;
    assert(!RTDungeonClearConditionMet(Runtime, World, Data));
    Boss->IsDead = false;
    Boss->IsSpawned = true;
    Boss->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 100;
    RTMobApplyDamage(Runtime, World, Boss, kEntityNull, 100);
    RTWorldDespawnMob(Runtime, World, Boss);
    assert(RTDungeonClearConditionMet(Runtime, World, Data));
    RTRuntimeDestroy(Runtime);
}

static void TestMultiRowTriggerFiresAllActionGroups(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 4339;
    Data->TriggerCount = 2;
    Data->TriggerData = calloc(2, sizeof(struct _RTDungeonTriggerData));
    Data->TriggerData[0] = (struct _RTDungeonTriggerData){ .TriggerID = 3, .ActionGroupID = 4 };
    Data->TriggerData[1] = (struct _RTDungeonTriggerData){ .TriggerID = 3, .ActionGroupID = 5 };

    Data->TriggerActionCount = 2;
    Data->TriggerActionData = calloc(2, sizeof(struct _RTDungeonTriggerActionData));
    Data->TriggerActionData[0] = (struct _RTDungeonTriggerActionData){
        .ActionGroupID = 4, .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN, .TargetID = 23, .Delay = 100,
    };
    Data->TriggerActionData[1] = (struct _RTDungeonTriggerActionData){
        .ActionGroupID = 5, .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN, .TargetID = 24, .Delay = 100,
    };

    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = 4339;
    World->WorldIndex = 100;
    RTMobRef M23 = RTMobTableAppend(&World->MobTable);
    M23->ID.EntityType = RUNTIME_ENTITY_TYPE_MOB;
    M23->ID.WorldIndex = 100;
    M23->ID.EntityIndex = 23;
    RTMobRef M24 = RTMobTableAppend(&World->MobTable);
    M24->ID.EntityType = RUNTIME_ENTITY_TYPE_MOB;
    M24->ID.WorldIndex = 100;
    M24->ID.EntityIndex = 24;

    assert(RTDungeonTriggerEvent(Runtime, World, 3));
    assert(World->DungeonActionCount == 2);
    RTRuntimeDestroy(Runtime);
}

int main(void) {
    TestAliveListedMobBlocksEnd();
    TestSpawnedScriptedMobMustDie();
    TestNoConditionAlwaysMet();
    TestRequiredBossMustBeDefeated();
    TestMultiRowTriggerFiresAllActionGroups();
    return 0;
}
