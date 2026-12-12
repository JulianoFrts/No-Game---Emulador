#include "RuntimeLib/Runtime.h"
#include "CoreLib/Archive.h"
#include "CoreLib/ParsePrimitives.h"
#include <assert.h>

static void TestMissionMobArrayParsesEachGroupFromFieldZero(void) {
    Archive ArchiveData;
    ArchiveLoadEmpty(&ArchiveData);
    Char Source[] = "<root><pp mission_mobs=\"2:4,3:2,1:4\"/></root>";
    assert(ArchiveParseFromSource(&ArchiveData, Source, (Int32)strlen(Source), false));
    Int32 Node = ArchiveNodeGetChildByPath(&ArchiveData, -1, "root.pp");
    assert(Node >= 0);

    Int32 Values[3 * 8] = { 0 };
    Int32 Groups = ParseAttributeInt32Array2D(
        &ArchiveData, Node, "mission_mobs", Values, 3, 8, ':', ',');
    assert(Groups == 3);
    assert(Values[0] == 2 && Values[1] == 4 && Values[2] == 0);
    assert(Values[3] == 3 && Values[4] == 2 && Values[5] == 0);
    assert(Values[6] == 1 && Values[7] == 4 && Values[8] == 0);
    ArchiveUnload(&ArchiveData);
}

static void TestObjectiveGate(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 500;
    Data->PatternPartCount = 2;
    Data->PatternPartIndices[0] = 501;
    Data->PatternPartIndices[1] = 502;

    RTMissionDungeonPatternPartDataRef First =
        &Runtime->MissionDungeonPatternPartData[Runtime->MissionDungeonPatternPartDataCount++];
    First->ID = 501;
    First->MissionNpcID = 90;
    First->MissionMobCount = 1;
    First->MissionMobs[0] = (struct _RTQuestUnitMobData){ .MobID = 10, .MaxCount = 1 };

    RTMissionDungeonPatternPartDataRef Second =
        &Runtime->MissionDungeonPatternPartData[Runtime->MissionDungeonPatternPartDataCount++];
    Second->ID = 502;
    Second->MissionNpcID = 91;
    Second->MissionMobCount = 1;
    Second->MissionMobs[0] = (struct _RTQuestUnitMobData){ .MobID = 20, .MaxCount = 1 };

    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = Data->DungeonID;
    assert(RTDungeonStart(Runtime, World));
    assert(World->PatternPartIndex == 0);

    RTWorldIncrementQuestMobCounter(Runtime, World, 999);
    assert(World->PatternPartIndex == 0);
    assert(World->MissionMobs[0].Count == 0);

    RTWorldIncrementQuestMobCounter(Runtime, World, 10);
    assert(World->PatternPartIndex == 1);
    assert(World->MissionMobs[0].MobID == 20);
    assert(World->MissionMobs[0].Count == 0);
    assert(!RTDungeonEnd(Runtime, World));

    RTWorldIncrementQuestMobCounter(Runtime, World, 20);
    assert(World->PatternPartIndex == 1 && !World->Closed);
    assert(RTDungeonEnd(Runtime, World));
    assert(World->Closed);

    RTRuntimeDestroy(Runtime);
}

static void TestObjectiveMobWithoutTriggerDataIsActivated(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 505;
    Data->PatternPartCount = 1;
    Data->PatternPartIndices[0] = 1500;

    RTMissionDungeonPatternPartDataRef Pattern =
        &Runtime->MissionDungeonPatternPartData[Runtime->MissionDungeonPatternPartDataCount++];
    Pattern->ID = 1500;
    Pattern->MissionMobCount = 1;
    // Legacy cont.enc `mission_mobs="649:1"` parses the required count into
    // Count, leaving MaxCount empty until the runtime normalizes it.
    Pattern->MissionMobs[0] = (struct _RTQuestUnitMobData){ .MobID = 649, .Count = 1 };

    RTMobRef DormantMob = RTMobTableAppend(&Pattern->MobTable);
    assert(DormantMob);
    DormantMob->ID.EntityIndex = 272;
    DormantMob->Spawn.PatternPartID = Pattern->ID;
    DormantMob->Spawn.MobSpeciesID = 649;
    DormantMob->Spawn.SpawnDefault = 0;
    DormantMob->Spawn.SpawnCount = 1;
    DormantMob->RemainingSpawnCount = 1;

    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = Data->DungeonID;
    assert(RTDungeonStart(Runtime, World));

    RTMobRef RuntimeMob = &World->MobTable.Mobs[0];
    assert(RuntimeMob->Spawn.SpawnDefault == 1);
    assert(RTMobCanRespawn(RuntimeMob));
    assert(World->MissionMobCount == 1 && World->MissionMobs[0].MobID == 649);
    assert(World->MissionMobs[0].Count == 0 && World->MissionMobs[0].MaxCount == 1);

    RTRuntimeDestroy(Runtime);
}

static void TestObjectiveFallbackActivatesEnoughDistinctMobDefinitions(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 507;
    Data->PatternPartCount = 1;
    Data->PatternPartIndices[0] = 1502;

    RTMissionDungeonPatternPartDataRef Pattern =
        &Runtime->MissionDungeonPatternPartData[Runtime->MissionDungeonPatternPartDataCount++];
    Pattern->ID = 1502;
    Pattern->MissionMobCount = 1;
    Pattern->MissionMobs[0] = (struct _RTQuestUnitMobData){ .MobID = 649, .MaxCount = 2 };
    for (Int32 Index = 0; Index < 2; Index++) {
        RTMobRef Mob = RTMobTableAppend(&Pattern->MobTable);
        assert(Mob);
        Mob->ID.EntityIndex = Index == 0 ? 323 : 330;
        Mob->Spawn.PatternPartID = Pattern->ID;
        Mob->Spawn.MobSpeciesID = 649;
        Mob->Spawn.SpawnDefault = 0;
        Mob->Spawn.SpawnCount = 1;
        Mob->RemainingSpawnCount = 1;
    }

    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = Data->DungeonID;
    assert(RTDungeonStart(Runtime, World));
    assert(World->MissionMobs[0].MaxCount == 2);
    assert(World->MobTable.Count == 2);
    assert(World->MobTable.Mobs[0].Spawn.SpawnDefault == 1);
    assert(World->MobTable.Mobs[1].Spawn.SpawnDefault == 1);

    RTRuntimeDestroy(Runtime);
}

static void TestObjectiveSpawnFallbackPreservesScriptedStages(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 506;
    Data->PatternPartCount = 1;
    Data->PatternPartIndices[0] = 1501;
    Data->TriggerCount = 1;

    RTMissionDungeonPatternPartDataRef Pattern =
        &Runtime->MissionDungeonPatternPartData[Runtime->MissionDungeonPatternPartDataCount++];
    Pattern->ID = 1501;
    Pattern->MissionMobCount = 1;
    Pattern->MissionMobs[0] = (struct _RTQuestUnitMobData){ .MobID = 650, .MaxCount = 1 };
    RTMobRef DormantMob = RTMobTableAppend(&Pattern->MobTable);
    assert(DormantMob);
    DormantMob->ID.EntityIndex = 1;
    DormantMob->Spawn.PatternPartID = Pattern->ID;
    DormantMob->Spawn.MobSpeciesID = 650;
    DormantMob->Spawn.SpawnDefault = 0;
    DormantMob->Spawn.SpawnCount = 1;
    DormantMob->RemainingSpawnCount = 1;

    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = Data->DungeonID;
    assert(RTDungeonStart(Runtime, World));
    assert(World->MobTable.Mobs[0].Spawn.SpawnDefault == 0);

    RTRuntimeDestroy(Runtime);
}

static void TestMissingDungeonPatternDoesNotRefuseEntry(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 504;
    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = Data->DungeonID;

    assert(RTDungeonStart(Runtime, World));
    assert(World->Active && !World->Closed && World->PatternPartIndex == -1);
    RTRuntimeDestroy(Runtime);
}

static void TestDuplicateTriggerIDsAndRecursionLimit(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 501;
    Data->TriggerCount = 2;
    Data->TriggerCapacity = 3;
    Data->TriggerData = calloc((size_t)Data->TriggerCapacity, sizeof(*Data->TriggerData));
    Data->TriggerActionCount = 1;
    Data->TriggerActionCapacity = 2;
    Data->TriggerActionData = calloc((size_t)Data->TriggerActionCapacity, sizeof(*Data->TriggerActionData));
    assert(Data->TriggerData && Data->TriggerActionData);
    Data->TriggerData[0] = (struct _RTDungeonTriggerData){
        .TriggerID = 1, .ActionGroupID = 1, .DeadMobCount = 1, .DeadMobs = { 99 },
    };
    Data->TriggerData[1] = (struct _RTDungeonTriggerData){ .TriggerID = 1, .ActionGroupID = 2 };
    Data->TriggerActionData[0] = (struct _RTDungeonTriggerActionData){
        .ActionGroupID = 2, .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_EVENT_CALL, .TargetID = 2,
    };
    Data->TriggerData[1].ActionGroupID = 2;
    Data->TriggerCount++;
    Data->TriggerData[2] = (struct _RTDungeonTriggerData){ .TriggerID = 2, .ActionGroupID = 3 };
    Data->TriggerActionCount++;
    Data->TriggerActionData[1] = (struct _RTDungeonTriggerActionData){
        .ActionGroupID = 3, .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_EVENT_CALL, .TargetID = 1,
    };

    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = Data->DungeonID;
    assert(RTDungeonTriggerEvent(Runtime, World, 1));
    assert(World->DungeonTriggerDepth == 0);

    RTRuntimeDestroy(Runtime);
}

static void TestFiftyMobTriggerState(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 502;
    Data->TriggerCount = 300;
    Data->TriggerCapacity = Data->TriggerCount;
    Data->TriggerData = calloc((size_t)Data->TriggerCapacity, sizeof(*Data->TriggerData));
    Data->TriggerActionCount = 2;
    Data->TriggerActionCapacity = 2;
    Data->TriggerActionData = calloc((size_t)Data->TriggerActionCapacity, sizeof(*Data->TriggerActionData));
    assert(Data->TriggerData && Data->TriggerActionData);
    Data->TriggerData[0].TriggerID = 1;
    Data->TriggerData[0].ActionGroupID = 1;
    Data->TriggerData[0].LiveMobCount = RUNTIME_DUNGEON_TRIGGER_MAX_MOB_COUNT;
    Data->TriggerData[1].TriggerID = 2;
    Data->TriggerData[1].ActionGroupID = 2;
    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = Data->DungeonID;
    for (Int32 Index = 0; Index < RUNTIME_DUNGEON_TRIGGER_MAX_MOB_COUNT; Index++) {
        RTMobRef Mob = RTMobTableAppend(&World->MobTable);
        Mob->ID.EntityIndex = Index;
        Mob->IsSpawned = true;
        Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 1;
        Data->TriggerData[0].LiveMobs[Index] = Index;
    }
    Data->TriggerActionData[0] = (struct _RTDungeonTriggerActionData){
        .ActionGroupID = 1,
        .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_EVENT_CALL,
        .TargetID = 2,
    };
    Data->TriggerActionData[1] = (struct _RTDungeonTriggerActionData){
        .ActionGroupID = 2,
        .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_EVENT_CALL,
        .TargetID = 1,
    };
    assert(RTDungeonTriggerEvent(Runtime, World, 1));
    assert(World->DungeonTriggerDepth == 0);
    RTRuntimeDestroy(Runtime);
}

static void TestDragonaRunsEveryMatchingTriggerGroup(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 4364;
    Data->TriggerCount = 3;
    Data->TriggerActionCount = 3;
    Data->TriggerData = calloc(3, sizeof(*Data->TriggerData));
    Data->TriggerActionData = calloc(3, sizeof(*Data->TriggerActionData));
    assert(Data->TriggerData && Data->TriggerActionData);
    for (Int32 Index = 0; Index < 3; Index++) {
        Data->TriggerData[Index].TriggerID = 78;
        Data->TriggerData[Index].ActionGroupID = 81 + Index;
        Data->TriggerActionData[Index] = (struct _RTDungeonTriggerActionData){
            .ActionGroupID = 81 + Index, .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN,
            .TargetID = 129 + Index, .Delay = 500,
        };
    }
    Data->TriggerData[1].DeadMobCount = 1;
    Data->TriggerData[1].DeadMobs[0] = 999;
    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = Data->DungeonID;
    assert(RTDungeonTriggerEvent(Runtime, World, 78));
    assert(World->DungeonActionCount == 2);
    assert(World->DungeonActions[0].ActionIndex == 0 && World->DungeonActions[1].ActionIndex == 2);
    RTRuntimeDestroy(Runtime);
}

static void TestSoftDeleteAndLinkedKillActions(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 503;
    Data->TriggerCount = 1;
    Data->TriggerCapacity = 1;
    Data->TriggerData = calloc(1, sizeof(*Data->TriggerData));
    Data->TriggerActionCount = 2;
    Data->TriggerActionCapacity = 2;
    Data->TriggerActionData = calloc(2, sizeof(*Data->TriggerActionData));
    assert(Data->TriggerData && Data->TriggerActionData);
    Data->TriggerData[0] = (struct _RTDungeonTriggerData){ .TriggerID = 3, .ActionGroupID = 4 };
    Data->TriggerActionData[0] = (struct _RTDungeonTriggerActionData){
        .ActionGroupID = 4, .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SOFT_DELETE, .TargetID = 1,
    };
    Data->TriggerActionData[1] = (struct _RTDungeonTriggerActionData){
        .ActionGroupID = 4, .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_KILL_BY_LINK_MOB, .TargetID = 2,
    };
    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = Data->DungeonID;
    RTMobRef SoftDeleted = RTMobTableAppend(&World->MobTable);
    RTMobRef KilledByLink = RTMobTableAppend(&World->MobTable);
    SoftDeleted->ID.EntityIndex = 1;
    KilledByLink->ID.EntityIndex = 2;
    SoftDeleted->IsSpawned = KilledByLink->IsSpawned = true;
    SoftDeleted->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 1;
    KilledByLink->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 1;

    assert(RTDungeonTriggerEvent(Runtime, World, 3));
    assert(SoftDeleted->IsPermanentDeath && SoftDeleted->IsSpawned);
    assert(KilledByLink->IsDead && !KilledByLink->IsSpawned);
    RTRuntimeDestroy(Runtime);
}

static void TestDungeonFragmentDrops(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 4389;
    Data->SuppressCurrencyDrops = true;
    Data->DropItemCount = 2;
    Data->DropItems = calloc(Data->DropItemCount, sizeof(*Data->DropItems));
    assert(Data->DropItems);
    Data->DropItems[0] = (struct _RTDungeonDropItem){
        .MobSpeciesID = 4536, .MaxItemOptions = 20,
        .Item = { .ItemID = { .ID = 33554732 }, .ItemOptions = 10, .DropRate = INT32_MAX },
    };
    Data->DropItems[1] = (struct _RTDungeonDropItem){
        .MinMobLevel = 160, .MaxMobLevel = 240,
        .Item = { .ItemID = { .ID = 33554732 }, .ItemOptions = 1, .DropRate = INT32_MAX },
    };
    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->WorldIndex = 181;
    World->DungeonID = 4389;
    World->Seed = 2;
    RTCharacterRef Character = RTRuntimeCreateCharacter(Runtime);
    RTMobRef Mob = RTMobTableAppend(&World->MobTable);
    Mob->ID.WorldIndex = World->WorldIndex;
    Mob->ID.EntityIndex = 1;
    Mob->ID.EntityType = RUNTIME_ENTITY_TYPE_MOB;
    Mob->Spawn.MobSpeciesID = 4530;
    Mob->Data = &Runtime->MobData[4530];
    Mob->Data->Level = 160;
    Mob->DropOwner = Character->ID;
    RTWorldDespawnMob(Runtime, World, Mob);
    assert(World->ItemCount == 1 && World->Items[0].Item.ID == 33554732 && World->Items[0].ItemOptions == 1);

    Mob->Spawn.MobSpeciesID = 4536;
    Mob->Data->Level = 180;
    Bool SawMin = false, SawMax = false;
    for (Int32 Roll = 0; Roll < 128; Roll++) {
        struct _RTDropResult Result = { 0 };
        assert(RTCalculateDungeonDrop(Runtime, World, Mob, 80, &Result));
        assert(Result.ItemID.ID == 33554732 && Result.ItemOptions >= 10 && Result.ItemOptions <= 20);
        SawMin |= Result.ItemOptions == 10;
        SawMax |= Result.ItemOptions == 20;
    }
    assert(SawMin && SawMax);

    Mob->Spawn.MobSpeciesID = 4595;
    Mob->Data->Level = 130;
    RTWorldDespawnMob(Runtime, World, Mob);
    assert(World->ItemCount == 1);
    Mob->Spawn.MobSpeciesID = 4594;
    Mob->Data->Level = 3;
    RTWorldDespawnMob(Runtime, World, Mob);
    assert(World->ItemCount == 1);
    RTRuntimeDestroy(Runtime);
}

static void TestChaosArenaBossClearsWavesAndChestDropsTwentyItems(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 4116;
    Data->TriggerCount = 1;
    Data->TriggerData = calloc(1, sizeof(*Data->TriggerData));
    Data->TriggerActionCount = 1;
    Data->TriggerActionData = calloc(1, sizeof(*Data->TriggerActionData));
    assert(Data->TriggerData && Data->TriggerActionData);
    Data->TriggerData[0] = (struct _RTDungeonTriggerData){ .TriggerID = 13, .ActionGroupID = 13 };
    Data->TriggerActionData[0] = (struct _RTDungeonTriggerActionData){
        .ActionGroupID = 13, .TargetID = 3, .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN, .Delay = 100,
    };
    Data->DropItemCount = 1;
    Data->DropItems = calloc(1, sizeof(*Data->DropItems));
    assert(Data->DropItems);
    Data->DropItems[0] = (struct _RTDungeonDropItem){
        .MobSpeciesID = 4389, .Item = { .ItemID = { .ID = 1214 }, .DropRate = INT32_MAX / 2 },
    };

    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = Data->DungeonID;
    World->WorldIndex = 55;
    World->Active = true;
    World->Seed = 2;
    RTCharacterRef Character = RTRuntimeCreateCharacter(Runtime);
    const Int32 Species[] = {1578, 1577, 1577, 4389, 1584};
    for (Int32 Index = 0; Index < 5; Index++) {
        RTMobRef Mob = RTMobTableAppend(&World->MobTable);
        Mob->ID.WorldIndex = World->WorldIndex;
        Mob->ID.EntityType = RUNTIME_ENTITY_TYPE_MOB;
        Mob->ID.EntityIndex = (UInt16)Index;
        Mob->Data = &Runtime->MobData[Species[Index]];
        Mob->Spawn.MobSpeciesID = Species[Index];
        Mob->Movement.PositionCurrent.X = 81;
        Mob->Movement.PositionCurrent.Y = 208;
        Mob->IsSpawned = Index != 2 && Index != 3;
        Mob->DropOwner = Character->ID;
    }
    RTMobRef Boss = &World->MobTable.Mobs[0];
    Boss->ID.EntityIndex = 294;
    Boss->Spawn.KillTriggerID = 13;
    RTMobRef Chest = &World->MobTable.Mobs[3];
    Chest->Spawn.Type = 1;
    Chest->Spawn.AreaX = 81;
    Chest->Spawn.AreaY = 208;
    Chest->Movement.PositionCurrent.X = 85;
    World->MobTable.Mobs[4].Spawn.MissionGate = 1;
    World->DungeonActions = calloc(1, sizeof(*World->DungeonActions));
    assert(World->DungeonActions);
    World->DungeonActionCount = 1;
    World->DungeonActions[0].ActionIndex = 99;
    RTWorldDespawnMob(Runtime, World, Boss);

    assert(World->ItemCount == 0);
    assert(World->DungeonActionCount == 1 && World->DungeonActions[0].ActionIndex == 0 && World->WaveFinished);
    assert(World->MobTable.Mobs[1].IsDead && World->MobTable.Mobs[1].IsPermanentDeath);
    assert(World->MobTable.Mobs[2].IsPermanentDeath);
    assert(!Chest->IsPermanentDeath && World->MobTable.Mobs[4].IsSpawned);

    Chest->IsSpawned = true;
    RTWorldDespawnMob(Runtime, World, Chest);
    assert(World->ItemCount == 20);
    for (Int32 Index = 0; Index < World->ItemCount; Index++) {
        assert(World->Items[Index].Item.ID == 1214);
        assert(World->Items[Index].X == 81 && World->Items[Index].Y == 208);
    }
    RTRuntimeDestroy(Runtime);
}

static void TestEstacaoRuinaKeepsFullMap(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTWorldRef World = &Runtime->Dungeons[0];
    World->DungeonID = 245;
    World->WorldIndex = 14;
    RTWorldRef Template = &Runtime->Worlds[Runtime->WorldCount++];
    Template->WorldIndex = 14;
    World->Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(*World->Tiles));
    Template->Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(*Template->Tiles));
    assert(World->Tiles && Template->Tiles);
    RTMissionDungeonPatternPartDataRef Part = &Runtime->MissionDungeonPatternPartData[0];
    Part->ID = 1497;
    Part->HasMesh = true;
    RTDungeonApplyPatternPartMesh(Runtime, World, Part);
    assert(!(World->Tiles[46 + 44 * RUNTIME_WORLD_SIZE] & RUNTIME_WORLD_TILE_WALL));
    free(World->Tiles);
    World->Tiles = NULL;
    RTRuntimeDestroy(Runtime);
}

static void TestDeleteActionCancelsScheduledSpawn(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 4384;
    Data->TriggerCount = 2;
    Data->TriggerData = calloc(2, sizeof(*Data->TriggerData));
    Data->TriggerActionCount = 2;
    Data->TriggerActionData = calloc(2, sizeof(*Data->TriggerActionData));
    assert(Data->TriggerData && Data->TriggerActionData);
    Data->TriggerData[0] = (struct _RTDungeonTriggerData){ .TriggerID = 1, .ActionGroupID = 101 };
    Data->TriggerData[1] = (struct _RTDungeonTriggerData){ .TriggerID = 2, .ActionGroupID = 102 };
    Data->TriggerActionData[0] = (struct _RTDungeonTriggerActionData){
        .ActionGroupID = 101,
        .TargetID = 204,
        .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN,
        .Delay = 15000,
    };
    Data->TriggerActionData[1] = (struct _RTDungeonTriggerActionData){
        .ActionGroupID = 102,
        .TargetID = 204,
        .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_DELETE,
        .Delay = 0,
    };

    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = Data->DungeonID;
    World->WorldIndex = 172;
    World->Active = true;

    RTMobRef Add = RTMobTableAppend(&World->MobTable);
    Add->ID.WorldIndex = World->WorldIndex;
    Add->ID.EntityType = RUNTIME_ENTITY_TYPE_MOB;
    Add->ID.EntityIndex = 204;
    Add->Data = &Runtime->MobData[1];
    Add->Spawn.MobSpeciesID = 1;
    Add->EventSpawnTimestamp = 12345;

    assert(RTDungeonTriggerEvent(Runtime, World, 1));
    assert(World->DungeonActionCount == 1);
    assert(!Add->IsSpawned);

    assert(RTDungeonTriggerEvent(Runtime, World, 2));
    assert(World->DungeonActionCount == 0);
    assert(Add->IsPermanentDeath);
    assert(Add->EventSpawnTimestamp == 0);

    RTDungeonUpdate(Runtime, World, GetMonotonicMilliseconds() + 30000);
    assert(!Add->IsSpawned && Add->IsPermanentDeath);
    RTRuntimeDestroy(Runtime);
}

int main(void) {
    TestMissionMobArrayParsesEachGroupFromFieldZero();
    TestObjectiveGate();
    TestObjectiveMobWithoutTriggerDataIsActivated();
    TestObjectiveFallbackActivatesEnoughDistinctMobDefinitions();
    TestObjectiveSpawnFallbackPreservesScriptedStages();
    TestMissingDungeonPatternDoesNotRefuseEntry();
    TestDuplicateTriggerIDsAndRecursionLimit();
    TestFiftyMobTriggerState();
    TestDragonaRunsEveryMatchingTriggerGroup();
    TestSoftDeleteAndLinkedKillActions();
    TestDungeonFragmentDrops();
    TestChaosArenaBossClearsWavesAndChestDropsTwentyItems();
    TestEstacaoRuinaKeepsFullMap();
    TestDeleteActionCancelsScheduledSpawn();
    return 0;
}
