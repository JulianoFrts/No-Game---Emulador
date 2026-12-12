#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <string.h>

/* Our rule for dungeons whose wave markers nothing spawns (4372 Provação Infinita): marker 0 at the start; the next
   marker once the current wave had a live mob and now has none; after the last wave, the objective mob. */
static struct _RTDungeonTriggerActionData Actions[] = {
    { .DungeonID = 4372, .ActionGroupID = 1, .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN, .TargetID = 2 },
    { .DungeonID = 4372, .ActionGroupID = 1, .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN, .TargetID = 3 },
    { .DungeonID = 4372, .ActionGroupID = 16, .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN, .TargetID = 19 },
};

static RTMobRef AddMob(RTWorldRef World, Int32 Index) {
    RTMobRef Mob = RTMobTableAppend(&World->MobTable);
    Mob->ID.EntityIndex = (UInt16)Index;
    return Mob;
}

static void TestWavesAdvanceThenObjective(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 4372;
    Data->TriggerActionData = Actions;
    Data->TriggerActionCount = 3;
    Data->WaveMarkerCount = 2;
    Data->WaveMarkers[0] = 0;
    Data->WaveGroups[0] = 1;
    Data->WaveMarkers[1] = 17;
    Data->WaveGroups[1] = 16;
    Data->WaveFinalMob = 144;

    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->DungeonID = 4372;
    RTMobRef A = AddMob(World, 2), B = AddMob(World, 3), C = AddMob(World, 19);
    RTDungeonWaveReset(World);

    assert(RTDungeonWaveNextSpawn(Runtime, World, Data, 0) == 0);
    assert(RTDungeonWaveNextSpawn(Runtime, World, Data, 100) == -1);   /* wave 1 not spawned yet */
    A->IsSpawned = true;
    assert(RTDungeonWaveNextSpawn(Runtime, World, Data, 600) == -1);   /* a mob of the wave is alive */
    A->IsDead = true;
    assert(RTDungeonWaveNextSpawn(Runtime, World, Data, 900) == 17);   /* B was not drawn: wave closed */
    C->IsSpawned = true;
    assert(RTDungeonWaveNextSpawn(Runtime, World, Data, 1000) == -1);
    C->IsDead = true;
    assert(RTDungeonWaveNextSpawn(Runtime, World, Data, 1100) == 144); /* after the last wave: objective mob */
    assert(RTDungeonWaveNextSpawn(Runtime, World, Data, 1200) == -1);
    (void)B;
}

static void TestWaveThatNeverSpawnsIsSkippedAfterTimeout(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 4372;
    Data->TriggerActionData = Actions;
    Data->TriggerActionCount = 3;
    Data->WaveMarkerCount = 2;
    Data->WaveMarkers[0] = 0;
    Data->WaveGroups[0] = 1;
    Data->WaveMarkers[1] = 17;
    Data->WaveGroups[1] = 16;
    Data->WaveFinalMob = -1;
    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->DungeonID = 4372;
    AddMob(World, 2);
    AddMob(World, 3);
    RTDungeonWaveReset(World);

    assert(RTDungeonWaveNextSpawn(Runtime, World, Data, 0) == 0);
    assert(RTDungeonWaveNextSpawn(Runtime, World, Data, RUNTIME_DUNGEON_WAVE_SPAWN_TIMEOUT_MS - 1) == -1);
    assert(RTDungeonWaveNextSpawn(Runtime, World, Data, RUNTIME_DUNGEON_WAVE_SPAWN_TIMEOUT_MS + 1) == 17);
}

static void TestNoWavesNoSpawn(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    RTDungeonWaveReset(World);
    assert(RTDungeonWaveNextSpawn(Runtime, World, Data, 0) == -1);
}

int main(void) {
    TestWavesAdvanceThenObjective();
    TestWaveThatNeverSpawnsIsSkippedAfterTimeout();
    TestNoWavesNoSpawn();
    return 0;
}
