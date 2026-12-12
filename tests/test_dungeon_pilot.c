#include "RuntimeLib/Runtime.h"
#include <assert.h>

struct EventLog {
    Int32 Count;
    UInt16 DespawnOrder[3];
};

static Void RecordEvent(RTRuntimeRef Runtime, RTEventRef Event, Void* Context) {
    struct EventLog* Log = Context;
    if (Event->Type != RUNTIME_EVENT_MOB_DESPAWN) return;
    assert(Log->Count < 3);
    Log->DespawnOrder[Log->Count++] = Event->TargetID.EntityIndex;
}

static void TestDungeonPilot(Int32 DungeonID) {
    struct EventLog Log = {0};
    RTRuntimeRef Runtime = RTRuntimeCreate(RecordEvent, &Log);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = DungeonID;
    Data->MissionTimeout = 1200;
    Data->PatternPartCount = 1;
    Data->PatternPartIndices[0] = DungeonID;
    RTMissionDungeonPatternPartDataRef Part =
        &Runtime->MissionDungeonPatternPartData[Runtime->MissionDungeonPatternPartDataCount++];
    Part->ID = DungeonID;
    for (Int32 Index = 1; Index <= 3; Index++) {
        RTMobRef Mob = RTMobTableAppend(&Part->MobTable);
        Mob->ID.EntityIndex = Index;
        Mob->IsSpawned = true;
        Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 1;
    }
    Data->TriggerData = calloc(1, sizeof(*Data->TriggerData));
    Data->TriggerCapacity = 1;
    assert(Data->TriggerData);
    Data->TriggerCount = 1;
    Data->TriggerData[0] = (struct _RTDungeonTriggerData){.TriggerID = 1, .ActionGroupID = 1};
    Data->TriggerActionData = calloc(4, sizeof(*Data->TriggerActionData));
    Data->TriggerActionCapacity = 4;
    assert(Data->TriggerActionData);
    Data->TriggerActionCount = 4;
    const Int32 Targets[] = {1, 999, 2, 3};
    for (Int32 Index = 0; Index < Data->TriggerActionCount; Index++) {
        Data->TriggerActionData[Index] = (struct _RTDungeonTriggerActionData){
            .ActionGroupID = 1, .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_KILL,
            .TargetID = Targets[Index], .Delay = Index == 0 ? 20000 : 10000,
        };
    }

    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = DungeonID;

    assert(!RTDungeonTriggerEvent(Runtime, World, 1));
    Timestamp BeforeStart = GetMonotonicMilliseconds();
    assert(RTDungeonStart(Runtime, World));
    assert(World->Active && !World->Closed);
    Timestamp Deadline = World->DungeonDeadline;
    assert(Deadline >= BeforeStart + 1200000);
    assert(Deadline <= GetMonotonicMilliseconds() + 1200000);
    assert(RTDungeonStart(Runtime, World));
    assert(World->DungeonDeadline == Deadline);
    // The pilot's empty mission_mobs field does not prove a win.
    assert(!RTDungeonEnd(Runtime, World));
    RTWorldIncrementQuestMobCounter(Runtime, World, 1177);
    assert(!World->Closed);

    assert(RTDungeonTriggerEvent(Runtime, World, 1));
    assert(World->DungeonActionCount == 4 && Log.Count == 0);
    Timestamp FirstDue = World->DungeonActions[0].DueAt;
    Timestamp LastDue = World->DungeonActions[3].DueAt;
    assert(RTDungeonTriggerEvent(Runtime, World, 1));
    assert(World->DungeonActionCount == 4 && World->DungeonActions[0].DueAt == FirstDue);
    RTDungeonUpdate(Runtime, World, FirstDue - 1);
    assert(Log.Count == 0);
    RTDungeonUpdate(Runtime, World, FirstDue);
    assert(Log.Count == 2 && Log.DespawnOrder[0] == 2 && Log.DespawnOrder[1] == 3);
    RTDungeonUpdate(Runtime, World, LastDue);
    assert(Log.Count == 3 && Log.DespawnOrder[2] == 1);
    assert(World->DungeonActionCount == 0 && !World->Closed);
    assert(RTMobIsAlive(&Part->MobTable.Mobs[0]));

    assert(RTDungeonTriggerEvent(Runtime, World, 1));
    World->DungeonDeadline = GetMonotonicMilliseconds();
    RTRuntimeUpdate(Runtime);
    assert(World->Closed && World->DungeonActions == NULL && World->DungeonActionCount == 0 && Log.Count == 3);
    assert(!RTDungeonStart(Runtime, World));
    assert(!RTDungeonTriggerEvent(Runtime, World, 1));
    assert(!RTDungeonEnd(Runtime, World));

    RTRuntimeDestroy(Runtime);
}

/* Official [ClearCondition] (4104: mobs 0 and 1 dead) is the pilot's verified win: with it, the end request succeeds
   once the listed mobs are dead, and is refused while any of them lives. */
static void TestPilotEndsByClearCondition(Int32 DungeonID) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = DungeonID;
    Data->MissionTimeout = 1200;
    Data->PatternPartCount = 1;
    Data->PatternPartIndices[0] = DungeonID;
    Data->ClearConditionMobCount = 1;
    Data->ClearConditionMobIndices[0] = 2;
    RTMissionDungeonPatternPartDataRef Part =
        &Runtime->MissionDungeonPatternPartData[Runtime->MissionDungeonPatternPartDataCount++];
    Part->ID = DungeonID;
    for (Int32 Index = 1; Index <= 2; Index++) {
        RTMobRef Mob = RTMobTableAppend(&Part->MobTable);
        Mob->ID.EntityIndex = Index;
        Mob->IsSpawned = true;
        Mob->Spawn.SpawnDefault = 1;
    }
    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = DungeonID;
    assert(RTDungeonStart(Runtime, World));

    RTMobRef Boss = RTWorldGetMob(Runtime, World, 2);
    assert(Boss);
    Boss->IsSpawned = true;
    Boss->IsDead = false;
    assert(!RTDungeonEnd(Runtime, World));
    Boss->IsDead = true;
    Boss->IsSpawned = false;
    assert(RTDungeonEnd(Runtime, World));
    assert(World->Closed);
    RTRuntimeDestroy(Runtime);
}

int main(void) {
    TestDungeonPilot(4103);
    TestPilotEndsByClearCondition(4103);
    if (setenv("CABAL_LOCOMOTIVA_PILOT", "1", 1) != 0) return 1;
    TestDungeonPilot(4104);
    TestPilotEndsByClearCondition(4104);
    return 0;
}
