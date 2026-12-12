#include "RuntimeLib/Runtime.h"
#include "RuntimeLib/EventLog.h"
#include "RuntimeLib/DungeonPlanDump.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char* ReadAll(const char* Path, long* Size) {
    FILE* File = fopen(Path, "rb");
    if (!File) return NULL;
    fseek(File, 0, SEEK_END);
    *Size = ftell(File);
    fseek(File, 0, SEEK_SET);
    char* Data = calloc(1, (size_t)*Size + 1);
    assert(fread(Data, 1, (size_t)*Size, File) == (size_t)*Size);
    fclose(File);
    return Data;
}

static RTWorldRef PrepareWorld(RTRuntimeRef Runtime) {
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 800;
    static struct _RTDungeonTriggerData Trigger = { .DungeonID = 800, .TriggerID = 12, .ActionGroupID = 3 };
    static struct _RTDungeonTriggerActionData Action = { .DungeonID = 800, .ActionGroupID = 3, .ActionType = 2, .TargetID = 4 };
    static struct _RTDungeonGateControl Gate = { .DungeonID = 800, .MobIndex = 4, .CellCount = 1, .Cells = { { 10, 20 } } };
    Data->TriggerCount = 1;
    Data->TriggerData = &Trigger;
    Data->TriggerActionCount = 1;
    Data->TriggerActionData = &Action;
    Data->GateControlCount = 1;
    Data->GateControls = &Gate;

    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->TelemetryEnabled = true;
    World->DungeonID = 800;
    World->WorldIndex = 43;
    World->Owner.Serial = 16777219;

    static struct _RTMobData GateData = { 0 };
    static struct _RTMobData BossData = { 0 };
    BossData.Boss = 1;
    RTMobRef GateMob = RTMobTableAppend(&World->MobTable);
    GateMob->ID.EntityIndex = 4;
    GateMob->Data = &GateData;
    GateMob->Spawn.MobSpeciesID = 1362;
    GateMob->Spawn.MissionGate = 1;
    RTMobRef BossMob = RTMobTableAppend(&World->MobTable);
    BossMob->ID.EntityIndex = 30;
    BossMob->Data = &BossData;
    BossMob->Spawn.MobSpeciesID = 1366;
    BossMob->Spawn.AreaX = 44;
    BossMob->Spawn.AreaY = 150;
    BossMob->Spawn.KillTriggerID = 12;
    return World;
}

static void TestPlanListsGatesAndBosses(void) {
    char Path[160];
    snprintf(Path, sizeof(Path), "/tmp/cabal-plan-%ld.jsonl", (long)getpid());
    unlink(Path);
    assert(RTEventLogOpen(Path));
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTWorldRef World = PrepareWorld(Runtime);

    RTDungeonDumpPlan(Runtime, World);

    long Size = 0;
    char* Text = ReadAll(Path, &Size);
    assert(Text);
    assert(strstr(Text, "\"type\":\"dungeon_plan\""));
    assert(strstr(Text, "\"triggers\":[{\"trigger\":12,\"group\":3}]"));
    assert(strstr(Text, "\"gates\":[4]"));
    assert(strstr(Text, "\"bosses\":[30]"));
    assert(strstr(Text, "{\"idx\":30,\"species\":1366,\"x\":44,\"y\":150,\"boss\":1,\"gate\":0"));
    assert(strstr(Text, "\"world\":43"));
    assert(strstr(Text, "\"owner\":16777219"));
    assert(strstr(Text, "\"tiles\":\"tiles/800-0.bin\""));
    free(Text);
    RTEventLogClose();
    unlink(Path);
}

static void TestTilesRoundTrip(void) {
    char Path[160];
    snprintf(Path, sizeof(Path), "/tmp/cabal-tiles-%ld.bin", (long)getpid());
    struct _RTWorld World = { 0 };
    World.Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    World.Tiles[1 + 2 * RUNTIME_WORLD_SIZE] = RUNTIME_WORLD_TILE_WALL;
    World.Tiles[3 + 2 * RUNTIME_WORLD_SIZE] = RUNTIME_WORLD_TILE_TOWN;

    assert(RTDungeonDumpTiles(&World, Path));

    long Size = 0;
    char* Data = ReadAll(Path, &Size);
    assert(Data && Size == 8 + RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE);
    UInt32 Width = 0, Height = 0;
    memcpy(&Width, Data, 4);
    memcpy(&Height, Data + 4, 4);
    assert(Width == RUNTIME_WORLD_SIZE && Height == RUNTIME_WORLD_SIZE);
    assert(Data[8 + 1 + 2 * RUNTIME_WORLD_SIZE] == 1);
    assert(Data[8 + 3 + 2 * RUNTIME_WORLD_SIZE] == 0);
    assert(Data[8 + 0] == 0);
    free(Data);
    free(World.Tiles);
    unlink(Path);
}

static void TestPlanListsQuestsNpcsAndNpcTriggers(void) {
    char Path[160];
    snprintf(Path, sizeof(Path), "/tmp/cabal-plan-quests-%ld.jsonl", (long)getpid());
    unlink(Path);
    assert(RTEventLogOpen(Path));
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTWorldRef World = PrepareWorld(Runtime);
    RTDungeonDataRef Data = RTRuntimeGetDungeonDataByID(Runtime, 800);
    static struct _RTDungeonTriggerData Triggers[2] = {
        { .DungeonID = 800, .TriggerID = 12, .ActionGroupID = 3 },
        { .DungeonID = 800, .TriggerID = 13, .TriggerType = 3, .TriggerNpcID = 7, .ActionGroupID = 4 } };
    Data->TriggerCount = 2;
    Data->TriggerData = Triggers;

    Runtime->Npcs[0] = (struct _RTNpc){ .ID = 7, .WorldID = 43, .X = 50, .Y = 70 };
    Runtime->Npcs[1] = (struct _RTNpc){ .ID = 9, .WorldID = 12, .X = 1, .Y = 1 };
    Runtime->NpcCount = 2;

    RTQuestDataRef Party = &Runtime->QuestData[Runtime->QuestDataCount++];
    Party->ID = 1128;
    Party->QuestBeginNpcIndex = -1;
    Party->Party = 1;
    Party->MissionMobCount = 1;
    Party->MissionMobs[0].Value[0] = 1366;
    Party->MissionMobs[0].Value[1] = 5;
    RTQuestDataRef Personal = &Runtime->QuestData[Runtime->QuestDataCount++];
    Personal->ID = 2001;
    Personal->DungeonEntryCount = 1;
    Personal->DungeonEntries[0] = 800;
    Personal->QuestBeginNpcIndex = 0;
    Personal->NpcSet.ID = 55;
    Personal->NpcSet.Count = 2;
    Personal->NpcSet.Npcs[0] = (struct _RTQuestNpcData){ .WorldID = 43, .NpcID = 7, .NpcActionOrder = 0 };
    Personal->NpcSet.Npcs[1] = (struct _RTQuestNpcData){ .WorldID = 43, .NpcID = 8, .NpcActionOrder = 1, .ActionType = 2 };
    Personal->MissionItemCount = 1;
    Personal->MissionItems[0].Value[0] = 3150;
    Personal->MissionItems[0].Value[2] = 4;
    RTQuestDataRef Partial = &Runtime->QuestData[Runtime->QuestDataCount++];
    Partial->ID = 1031;
    Partial->Party = 1;
    Partial->MissionMobCount = 2;
    Partial->MissionMobs[0].Value[0] = 1366;
    Partial->MissionMobs[1].Value[0] = 615;
    RTQuestDataRef Unrelated = &Runtime->QuestData[Runtime->QuestDataCount++];
    Unrelated->ID = 3000;
    Unrelated->Party = 1;
    Unrelated->MissionMobCount = 1;
    Unrelated->MissionMobs[0].Value[0] = 9999;

    RTDungeonDumpPlan(Runtime, World);

    long Size = 0;
    char* Text = ReadAll(Path, &Size);
    assert(Text);
    assert(strstr(Text, "{\"trigger\":13,\"group\":4,\"kind\":3,\"npc\":7}"));
    assert(strstr(Text, "\"npcs\":[{\"id\":7,\"x\":50,\"y\":70}]"));
    assert(strstr(Text, "{\"id\":1128,\"party\":1,\"begin_npc\":-1,\"npc_set\":0,\"npcs\":[],\"mobs\":[{\"species\":1366,\"count\":5}],\"items\":[]}"));
    assert(strstr(Text, "{\"id\":2001,\"party\":0,\"begin_npc\":7,\"npc_set\":55,\"npcs\":[{\"world\":43,\"npc\":7,\"order\":0,\"action\":0},{\"world\":43,\"npc\":8,\"order\":1,\"action\":2}],\"mobs\":[],\"items\":[{\"item\":3150,\"option\":0,\"count\":4}]}"));
    assert(!strstr(Text, "\"id\":3000"));
    assert(!strstr(Text, "\"id\":1031"));
    free(Text);
    RTEventLogClose();
    unlink(Path);
}

static void TestSummariesListLoadedCountsAndNormalizedObjectives(void) {
    char Path[160];
    snprintf(Path, sizeof(Path), "/tmp/cabal-summary-%ld.jsonl", (long)getpid());
    unlink(Path);
    assert(RTEventLogOpen(Path));
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 39;
    Data->PatternPartCount = 2;
    Data->PatternPartIndices[0] = 326;
    Data->PatternPartIndices[1] = 327;
    Data->TriggerCount = 4;
    Data->TriggerActionCount = 9;
    Data->GateControlCount = 1;

    RTMissionDungeonPatternPartDataRef First = &Runtime->MissionDungeonPatternPartData[Runtime->MissionDungeonPatternPartDataCount++];
    First->ID = 326;
    First->MissionMobCount = 1;
    First->MissionMobs[0] = (struct _RTQuestUnitMobData){ .MobID = 55, .Count = 2, .MaxCount = 0 }; /* legado species:required */
    RTMobTableAppend(&First->MobTable);
    RTMobTableAppend(&First->MobTable);
    RTMobTableAppend(&First->MobTable);
    RTMissionDungeonPatternPartDataRef Second = &Runtime->MissionDungeonPatternPartData[Runtime->MissionDungeonPatternPartDataCount++];
    Second->ID = 327;
    Second->MissionNpcID = 3;

    RTDungeonDumpSummaries(Runtime);

    long Size = 0;
    char* Text = ReadAll(Path, &Size);
    assert(Text);
    assert(strstr(Text, "\"type\":\"dungeon_summary\",\"dungeon\":39,\"inst\":-1,\"mobs\":3,\"triggers\":4,\"actions\":9,\"gates\":1,"
        "\"parts\":\"326:m55x2|327:n3\""));
    free(Text);
    RTEventLogClose();
    unlink(Path);
}

static void TestQuestSummariesListObjectives(void) {
    char Path[160];
    snprintf(Path, sizeof(Path), "/tmp/cabal-quests-%ld.jsonl", (long)getpid());
    unlink(Path);
    assert(RTEventLogOpen(Path));
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTQuestDataRef Quest = &Runtime->QuestData[Runtime->QuestDataCount++];
    Quest->ID = 1250;
    Quest->Type = 2;
    Quest->Party = 1;
    Quest->Condition.Level = 95;
    Quest->MissionMobCount = 2;
    Quest->MissionMobs[0].Value[0] = 646;
    Quest->MissionMobs[0].Value[1] = 3;
    Quest->MissionMobs[1].Value[0] = 647;
    Quest->MissionMobs[1].Value[1] = 1;
    Quest->MissionItemCount = 1;
    Quest->MissionItems[0].Value[0] = 2181;
    Quest->MissionItems[0].Value[1] = 0;
    Quest->MissionItems[0].Value[2] = 5;
    Quest->MissionDungeonCount = 1;
    Quest->MissionDungeons[0].Value[0] = 4104;
    Quest->MissionDungeons[0].Value[1] = 1;
    Quest->DungeonEntryCount = 2;
    Quest->DungeonEntries[0] = 4104;
    Quest->DungeonEntries[1] = 4105;
    Quest->NpcSet.Count = 4;

    RTQuestDumpSummaries(Runtime);

    long Size = 0;
    char* Text = ReadAll(Path, &Size);
    assert(Text);
    assert(strstr(Text, "\"type\":\"quest_summary\",\"dungeon\":0,\"inst\":-1,\"quest\":1250,\"qtype\":2,\"party\":1,\"level\":95,"
        "\"mobs\":\"646:3,647:1\",\"items\":\"2181:0:5\",\"dungeons\":\"4104:1\",\"entries\":\"4104,4105\",\"npcs\":4"));
    free(Text);
    RTEventLogClose();
    unlink(Path);
}

static void TestEntriesListed(void) {
    char Path[160];
    snprintf(Path, sizeof(Path), "/tmp/cabal-entries-%ld.jsonl", (long)getpid());
    unlink(Path);
    assert(RTEventLogOpen(Path));
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    Runtime->Warps[0] = (struct _RTWarp){ .Index = 7, .ClientIndex = 2, .ClientIndexKnown = true,
        .Type = RUNTIME_WARP_TYPE_QUEST_DUNGEON, .WorldID = 40, .NpcID = 41, .TargetID = 4104 };
    Runtime->Warps[1] = (struct _RTWarp){ .Index = 8, .Type = RUNTIME_WARP_TYPE_GATE, .WorldID = 40, .NpcID = 41, .TargetID = 3 };
    Runtime->Warps[2] = (struct _RTWarp){ .Index = 9, .Type = RUNTIME_WARP_TYPE_DUNGEON, .WorldID = 12, .NpcID = 5, .TargetID = 245 };
    Runtime->WarpCount = 3;

    RTDungeonDataRef Data4104 = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data4104->DungeonID = 4104;
    Data4104->WorldID = 43;
    Data4104->EntryConditionLevel = 110;
    Data4104->EntryItem.ID = 2181;
    RTDungeonDataRef Data245 = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data245->DungeonID = 245;
    Data245->WorldID = 29;
    Data245->EntryConditionLevel = 70;
    Data245->EntryItem.ID = 0;

    RTDungeonDumpEntries(Runtime);

    long Size = 0;
    char* Text = ReadAll(Path, &Size);
    assert(Text);
    assert(strstr(Text, "\"type\":\"dungeon_entry\",\"dungeon\":4104,\"inst\":-1,\"entry_world\":40,\"npc\":41,\"order\":2,\"warp\":7,\"warp_type\":1,"
        "\"dungeon_world\":43,\"level\":110,\"entry_item\":2181"));
    assert(strstr(Text, "\"dungeon\":245,\"inst\":-1,\"entry_world\":12,\"npc\":5,\"order\":9,\"warp\":9,\"warp_type\":2,"
        "\"dungeon_world\":29,\"level\":70,\"entry_item\":0"));
    assert(!strstr(Text, "\"dungeon\":3,"));
    free(Text);
    RTEventLogClose();
    unlink(Path);
}

int main(void) {
    TestEntriesListed();
    TestSummariesListLoadedCountsAndNormalizedObjectives();
    TestQuestSummariesListObjectives();
    TestPlanListsQuestsNpcsAndNpcTriggers();
    TestPlanListsGatesAndBosses();
    TestTilesRoundTrip();
    return 0;
}
