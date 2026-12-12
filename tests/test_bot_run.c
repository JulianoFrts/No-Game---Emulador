#include "Tools/DungeonBot/BotRun.h"
#include "WorldSvr/ClientProtocol.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Scripted fake server: answers the bot's requests and feeds packets and events from queues. */
typedef struct {
    UInt8 Packets[64][512];
    Int32 PacketLengths[64];
    Int32 PacketHead, PacketTail;
    Char Events[64][1024];
    Int32 EventHead, EventTail;
    UInt64 Clock;
    Int32 Scenario;
    Bool Disconnect;
    Int32 Attacks, Moves, EndRequests;
    Int32 PartyOpens, PartyActions, PartyCloses, Loots;
    UInt16 OpenNpc;
    UInt16 LootSlot;
    UInt16 WarpNpc[8];
    UInt16 WarpSlot[8];
    Int32 WarpCount;
} FakeServer;

static Void QueuePacket(FakeServer* Fake, const Void* Packet, Int32 Length) {
    memcpy(Fake->Packets[Fake->PacketTail % 64], Packet, (size_t)Length);
    Fake->PacketLengths[Fake->PacketTail % 64] = Length;
    Fake->PacketTail++;
}

static Void QueueEvent(FakeServer* Fake, const char* Line) {
    snprintf(Fake->Events[Fake->EventTail % 64], 1024, "%s", Line);
    Fake->EventTail++;
}

#define S2C_INIT(Var, Type, Cmd) Type Var; memset(&Var, 0, sizeof(Var)); Var.Signature.Magic = 0xB7E2; \
    Var.Signature.Length = sizeof(Var); Var.Command = (Cmd)

static Void QueueMob(FakeServer* Fake, UInt16 Index, UInt16 X, UInt16 Y) {
    UInt8 Buffer[256] = { 0 };
    S2C_DATA_MOBS_SPAWN* Spawn = (S2C_DATA_MOBS_SPAWN*)Buffer;
    Spawn->Signature.Magic = 0xB7E2;
    Spawn->Command = S2C_MOBS_SPAWN;
    Spawn->Count = 1;
    Spawn->Data[0].Entity.EntityIndex = Index;
    Spawn->Data[0].Entity.WorldIndex = 43;
    Spawn->Data[0].Entity.EntityType = 2;
    Spawn->Data[0].PositionEnd.X = X;
    Spawn->Data[0].PositionEnd.Y = Y;
    Spawn->Data[0].MobSpeciesID = 1368;
    Spawn->Data[0].CurrentHP = 10;
    Spawn->Signature.Length = (UInt16)(sizeof(*Spawn) + sizeof(Spawn->Data[0]));
    QueuePacket(Fake, Buffer, Spawn->Signature.Length);
}

static Bool FakeSend(Void* Context, const Void* Packet) {
    FakeServer* Fake = Context;
    UInt16 Command = 0;
    memcpy(&Command, (const UInt8*)Packet + 8, 2);
    if (Command == C2S_WARP) {
        const C2S_DATA_WARP* Request = Packet;
        if (Fake->WarpCount < 8) {
            Fake->WarpNpc[Fake->WarpCount] = Request->NpcID;
            Fake->WarpSlot[Fake->WarpCount] = Request->SlotIndex;
        }
        Fake->WarpCount++;
        S2C_INIT(Warp, S2C_DATA_WARP, S2C_WARP);
        Warp.Position.X = 40;
        Warp.Position.Y = 60;
        UInt8 TargetNpc = ((const C2S_DATA_WARP*)Packet)->NpcID;
        if (Fake->Scenario == 5 && TargetNpc == 7) Warp.Position.X = 55;
        if (Fake->Scenario == 6 && TargetNpc == 2) Warp.Position.X = 55;
        QueuePacket(Fake, &Warp, sizeof(Warp));
        if ((Fake->Scenario == 5 || Fake->Scenario == 6) && Warp.Position.X == 55) QueueMob(Fake, 21, 56, 60);
    } else if (Command == C2S_QUEST_DUNGEON_START) {
        S2C_INIT(Start, S2C_DATA_QUEST_DUNGEON_START, S2C_QUEST_DUNGEON_START);
        QueuePacket(Fake, &Start, sizeof(Start));
    } else if (Command == C2S_QUEST_DUNGEON_SPAWN) {
        S2C_INIT(Spawn, S2C_DATA_QUEST_DUNGEON_SPAWN, S2C_QUEST_DUNGEON_SPAWN);
        QueuePacket(Fake, &Spawn, sizeof(Spawn));
        if (Fake->Scenario == 3) {
            QueueEvent(Fake, "{\"ts\":1,\"type\":\"dungeon_plan\",\"dungeon\":4096,\"inst\":0,\"world\":45,\"owner\":99,"
                "\"tiles\":\"tiles/4096-0.bin\",\"triggers\":[{\"trigger\":13,\"group\":4,\"kind\":3,\"npc\":7}],"
                "\"npcs\":[{\"id\":7,\"x\":44,\"y\":62}],"
                "\"quests\":[{\"id\":1128,\"party\":1,\"begin_npc\":-1,\"npc_set\":0,\"npcs\":[],\"mobs\":[],"
                "\"items\":[{\"item\":3150,\"option\":0,\"count\":1}]}],"
                "\"free_slots\":[90,91],\"free_quest_slots\":[0],\"active_quests\":[],\"done_quests\":[]}");
            UInt8 Item[128] = { 0 };
            S2C_DATA_NFY_SPAWN_ITEM* Drop = (S2C_DATA_NFY_SPAWN_ITEM*)Item;
            Drop->Signature.Magic = 0xB7E2;
            Drop->Command = S2C_NFY_SPAWN_ITEM;
            Drop->Count = 1;
            Drop->Data[0].Entity.Serial = 0x03000010;
            Drop->Data[0].ItemID = 3150;
            Drop->Data[0].UniqueKey = 5;
            Drop->Data[0].X = 41;
            Drop->Data[0].Y = 60;
            Drop->Signature.Length = (UInt16)(sizeof(*Drop) + sizeof(Drop->Data[0]));
            QueuePacket(Fake, Item, Drop->Signature.Length);
        } else if (Fake->Scenario == 5) {
            QueueEvent(Fake, "{\"type\":\"dungeon_plan\",\"dungeon\":4104,\"inst\":0,\"world\":43,\"owner\":99,"
                "\"tiles\":\"tiles/4104-0.bin\",\"portals\":[{\"npc\":7,\"order\":0,\"x\":42,\"y\":60}],\"mobs\":[]}");
        } else if (Fake->Scenario == 6) {
            QueueEvent(Fake, "{\"type\":\"dungeon_plan\",\"dungeon\":4375,\"inst\":0,\"world\":163,\"owner\":99,"
                "\"tiles\":\"tiles/4375-0.bin\","
                "\"npcs\":[{\"id\":1,\"x\":43,\"y\":60},{\"id\":2,\"x\":55,\"y\":60}],"
                "\"portals\":[{\"npc\":2,\"order\":0,\"x\":55,\"y\":60}],\"mobs\":[]}");
        } else if (Fake->Scenario == 7) {
            QueueEvent(Fake, "{\"type\":\"dungeon_plan\",\"dungeon\":4263,\"inst\":0,\"world\":100,\"owner\":99,"
                "\"tiles\":\"tiles/4263-0.bin\","
                "\"triggers\":[{\"trigger\":13,\"group\":4,\"kind\":3,\"npc\":7}],"
                "\"npcs\":[{\"id\":7,\"x\":40,\"y\":60}],\"quests\":[],\"mobs\":[]}");
        } else if (Fake->Scenario == 4) {
            QueueEvent(Fake, "{\"ts\":1,\"type\":\"dungeon_plan\",\"dungeon\":4104,\"inst\":0,\"world\":43,\"owner\":99,"
                "\"tiles\":\"tiles/4104-0.bin\",\"triggers\":[],\"gates\":[],\"bosses\":[30],"
                "\"mobs\":[{\"idx\":30,\"species\":1366,\"x\":40,\"y\":90,\"boss\":1,\"gate\":0,\"default\":0,\"kill_trigger\":0}]}");
        } else {
            QueueEvent(Fake, "{\"ts\":1,\"type\":\"dungeon_plan\",\"dungeon\":4104,\"inst\":0,\"world\":43,\"owner\":99,"
                "\"tiles\":\"tiles/4104-0.bin\",\"triggers\":[],\"gates\":[4],\"bosses\":[21],\"mobs\":[]}");
        }
        if (Fake->Scenario == 1) QueueMob(Fake, 21, 41, 61);
        if (Fake->Scenario == 2) QueueMob(Fake, 21, 50, 60);
    } else if (Command == C2S_ATTACK_TO_MOB) {
        Fake->Attacks++;
        S2C_INIT(Attack, S2C_DATA_ATTACK_TO_MOB, S2C_ATTACK_TO_MOB);
        QueuePacket(Fake, &Attack, sizeof(Attack));
        S2C_INIT(Despawn, S2C_DATA_MOBS_DESPAWN, S2C_MOBS_DESPAWN);
        Despawn.Entity.EntityIndex = 21;
        Despawn.Entity.WorldIndex = 43;
        Despawn.Entity.EntityType = 2;
        QueuePacket(Fake, &Despawn, sizeof(Despawn));
        QueueEvent(Fake, "{\"ts\":2,\"type\":\"mob_kill\",\"dungeon\":4104,\"inst\":0,\"mob\":21,\"species\":1368,\"boss\":1}");
    } else if (Command == C2S_MOVEMENT_BEGIN || Command == C2S_MOVEMENT_END) {
        Fake->Moves++;
        const C2S_DATA_MOVEMENT_END* End = (const C2S_DATA_MOVEMENT_END*)Packet;
        if (Fake->Scenario == 4 && Command == C2S_MOVEMENT_END && End->Position.Y >= 84 && !Fake->Attacks && !Fake->PartyOpens) {
            Fake->PartyOpens = 1; /* spawned once */
            QueueMob(Fake, 21, 40, 90);
        }
    } else if (Command == C2S_LOOT_INVENTORY_ITEM) {
        Fake->Loots++;
        Fake->LootSlot = ((const C2S_DATA_LOOT_INVENTORY_ITEM*)Packet)->InventorySlotIndex;
        S2C_INIT(Loot, S2C_DATA_LOOT_INVENTORY_ITEM, S2C_LOOT_INVENTORY_ITEM);
        Loot.Result = 0x60;
        QueuePacket(Fake, &Loot, sizeof(Loot));
        S2C_INIT(Gone, S2C_DATA_ITEM_DESPAWN, S2C_ITEM_DESPAWN);
        Gone.Entity.Serial = 0x03000010;
        QueuePacket(Fake, &Gone, sizeof(Gone));
        QueueEvent(Fake, "{\"ts\":2,\"type\":\"quest_item_loot\",\"dungeon\":4096,\"inst\":0,\"item\":3150,\"quest\":1128}");
    } else if (Command == C2S_PARTY_QUEST_OPEN) {
        Fake->PartyOpens++;
        Fake->OpenNpc = ((const C2S_DATA_PARTY_QUEST_OPEN*)Packet)->SlotIndex;
        S2C_INIT(Open, S2C_DATA_PARTY_QUEST_OPEN, S2C_PARTY_QUEST_OPEN);
        QueuePacket(Fake, &Open, sizeof(Open));
        QueueEvent(Fake, "{\"ts\":3,\"type\":\"party_quest_open\",\"dungeon\":4096,\"inst\":0,\"quest\":1128}");
        QueueEvent(Fake, "{\"ts\":3,\"type\":\"trigger_fired\",\"dungeon\":4096,\"inst\":0,\"trigger\":13,\"group\":4}");
    } else if (Command == C2S_PARTY_QUEST_ACTION) {
        Fake->PartyActions++;
        S2C_INIT(Action, S2C_DATA_PARTY_QUEST_ACTION, S2C_PARTY_QUEST_ACTION);
        QueuePacket(Fake, &Action, sizeof(Action));
    } else if (Command == C2S_PARTY_QUEST_CLOSE) {
        Fake->PartyCloses++;
        S2C_INIT(Close, S2C_DATA_PARTY_QUEST_CLOSE, S2C_PARTY_QUEST_CLOSE);
        QueuePacket(Fake, &Close, sizeof(Close));
        QueueEvent(Fake, "{\"ts\":4,\"type\":\"party_quest_close\",\"dungeon\":4096,\"inst\":0,\"quest\":1128}");
    } else if (Command == C2S_QUEST_DUNGEON_END) {
        Fake->EndRequests++;
        S2C_INIT(End, S2C_DATA_QUEST_DUNGEON_END, S2C_QUEST_DUNGEON_END);
        End.Result = Fake->Attacks > 0 || (Fake->PartyCloses > 0 && Fake->Loots > 0);
        QueuePacket(Fake, &End, sizeof(End));
        /* The real server broadcasts S2C_NFY_QUEST_DUNGEON_END (294) after every end request,
           successful or refused, with Result reflecting which (WorldSvr/OnDungeon.c). */
        S2C_INIT(Notify, S2C_DATA_NFY_QUEST_DUNGEON_END, S2C_NFY_QUEST_DUNGEON_END);
        Notify.Result = End.Result;
        QueuePacket(Fake, &Notify, sizeof(Notify));
        if (End.Result) QueueEvent(Fake, "{\"ts\":3,\"type\":\"dungeon_end\",\"dungeon\":4104,\"inst\":0,\"result\":1}");
    }
    return true;
}

static Int32 FakePoll(Void* Context, Int32 TimeoutMs, UInt8** Packet) {
    FakeServer* Fake = Context;
    if (Fake->Disconnect) return -1;
    if (Fake->PacketHead == Fake->PacketTail) {
        Fake->Clock += (UInt64)TimeoutMs;
        return 0;
    }
    Int32 Slot = Fake->PacketHead++ % 64;
    *Packet = Fake->Packets[Slot];
    return Fake->PacketLengths[Slot];
}

static Bool FakePollEvent(Void* Context, BotEvent* Event) {
    FakeServer* Fake = Context;
    if (Fake->EventHead == Fake->EventTail) return false;
    const char* Line = Fake->Events[Fake->EventHead++ % 64];
    memset(Event, 0, sizeof(*Event));
    const char* Type = strstr(Line, "\"type\":\"") + 8;
    snprintf(Event->Type, sizeof(Event->Type), "%.*s", (int)(strchr(Type, '"') - Type), Type);
    Event->DungeonID = 4104;
    Event->Line = Line;
    return true;
}

static Bool FakeLoadGrid(Void* Context, CString Relative, BotGrid* Grid) {
    FakeServer* Fake = Context;
    (void)Relative;
    if (Fake->Scenario == 8) return false;
    if (!BotGridInit(Grid, 256, 256)) return false;
    if (Fake->Scenario == 2) for (Int32 Y = 0; Y < 256; Y++) BotGridSetBlocked(Grid, 45, Y, true);
    if (Fake->Scenario == 6) for (Int32 Y = 0; Y < 256; Y++) BotGridSetBlocked(Grid, 48, Y, true);
    return true;
}

static UInt64 FakeNow(Void* Context) { return ((FakeServer*)Context)->Clock; }
static Void FakeSleep(Void* Context, Int32 Ms) { ((FakeServer*)Context)->Clock += (UInt64)Ms; }

static BotRunResult* Run(FakeServer* Fake, BotRunResult* Result) {
    BotIO IO = { Fake, FakeSend, FakePoll, FakePollEvent, FakeLoadGrid, FakeNow, FakeSleep };
    BotRunOptions Options = { .StallMs = 60000, .MapID = 5, .X = 40, .Y = 175, .EntryItemSlot = 17 };
    BotEntry Entry = { .DungeonID = 4104, .EntryWorld = 40, .NpcID = 41, .Order = 2, .EntryItemID = 67109013 };
    BotRunDungeon(&IO, &Options, &Entry, Result);
    return Result;
}

static void TestCompleteRunKillsBossAndEnds(void) {
    static FakeServer Fake;
    memset(&Fake, 0, sizeof(Fake));
    Fake.Scenario = 1;
    static BotRunResult Result;
    Run(&Fake, &Result);
    assert(Result.Reason == BOT_RUN_COMPLETED);
    assert(Fake.Attacks >= 1 && Fake.EndRequests >= 1);
    assert(Fake.WarpCount == 2);
    assert(Fake.WarpNpc[0] == 206 && Fake.WarpSlot[0] == 17);
    assert(Fake.WarpNpc[1] == 41 && Fake.WarpSlot[1] == 17);
    assert(Result.Plan && strstr(Result.Plan, "\"bosses\":[21]"));
    assert(BotRunResultHasEvent(&Result, "mob_kill") && BotRunResultHasEvent(&Result, "dungeon_end"));
    BotRunResultFree(&Result);
}

static void TestUnreachableMobStallsAfterTimeout(void) {
    static FakeServer Fake;
    memset(&Fake, 0, sizeof(Fake));
    Fake.Scenario = 2;
    Fake.EndRequests = 0;
    static BotRunResult Result;
    Run(&Fake, &Result);
    assert(Result.Reason == BOT_RUN_STALLED);
    assert(Fake.Attacks == 0);
    assert(Fake.Clock >= 60000 && Fake.Clock < 200000);
    BotRunResultFree(&Result);
}

static void TestTalksToNpcRunsPartyQuestAndLootsQuestItem(void) {
    static FakeServer Fake;
    memset(&Fake, 0, sizeof(Fake));
    Fake.Scenario = 3;
    static BotRunResult Result;
    Run(&Fake, &Result);
    assert(Result.Reason == BOT_RUN_COMPLETED);
    assert(Fake.Loots == 1 && Fake.LootSlot == 90);
    assert(Fake.PartyOpens == 1 && Fake.OpenNpc == 7);
    assert(Fake.PartyActions == 1 && Fake.PartyCloses == 1);
    assert(BotRunResultHasEvent(&Result, "quest_item_loot") && BotRunResultHasEvent(&Result, "party_quest_close"));
    assert(strstr(Result.QuestSummary, "1128=concluida"));
    BotRunResultFree(&Result);
}

static void TestExploresPlanBeforeEnding(void) {
    static FakeServer Fake;
    memset(&Fake, 0, sizeof(Fake));
    Fake.Scenario = 4;
    static BotRunResult Result;
    Run(&Fake, &Result);
    assert(Result.Reason == BOT_RUN_COMPLETED);
    assert(Fake.Attacks >= 1);
    BotRunResultFree(&Result);
}

static void TestDisconnectIsReported(void) {
    static FakeServer Fake;
    memset(&Fake, 0, sizeof(Fake));
    Fake.Disconnect = true;
    static BotRunResult Result;
    Run(&Fake, &Result);
    assert(Result.Reason == BOT_RUN_DISCONNECTED);
    BotRunResultFree(&Result);
}

static void TestMissingEntryIsNotImplemented(void) {
    static FakeServer Fake;
    memset(&Fake, 0, sizeof(Fake));
    BotIO IO = { &Fake, FakeSend, FakePoll, FakePollEvent, FakeLoadGrid, FakeNow, FakeSleep };
    BotRunOptions Options = { .StallMs = 60000 };
    static BotRunResult Result;
    BotRunDungeon(&IO, &Options, NULL, &Result);
    assert(Result.Reason == BOT_RUN_NO_ENTRY);
    BotRunResultFree(&Result);
}

static void TestMissingPlanTilesStopsBeforeCombat(void) {
    static FakeServer Fake;
    memset(&Fake, 0, sizeof(Fake));
    Fake.Scenario = 8;
    static BotRunResult Result;
    Run(&Fake, &Result);
    assert(Result.Reason == BOT_RUN_NO_GRID);
    assert(Result.Plan && Fake.Attacks == 0);
    assert(strstr(Result.Detail, "tile ausente"));
    BotRunResultFree(&Result);
}

static void TestPairedPortalNpcFallbackCompletes(void) {
    static FakeServer Fake;
    memset(&Fake, 0, sizeof(Fake));
    Fake.Scenario = 6;
    static BotRunResult Result;
    Run(&Fake, &Result);
    assert(Result.Reason == BOT_RUN_COMPLETED);
    assert(BotRunResultHasEvent(&Result, "bot_portal") && Fake.Attacks > 0);
    BotRunResultFree(&Result);
}

static void TestNpcTriggerWithoutQuestStallsCleanly(void) {
    static FakeServer Fake;
    memset(&Fake, 0, sizeof(Fake));
    Fake.Scenario = 7;
    static BotRunResult Result;
    Run(&Fake, &Result);
    assert(Result.Reason == BOT_RUN_STALLED);
    assert(Fake.PartyOpens == 0);
    assert(Fake.Clock >= 60000 && Fake.Clock < 200000);
    BotRunResultFree(&Result);
}

int main(void) {
    TestCompleteRunKillsBossAndEnds();
    TestUnreachableMobStallsAfterTimeout();
    TestTalksToNpcRunsPartyQuestAndLootsQuestItem();
    TestExploresPlanBeforeEnding();
    TestDisconnectIsReported();
    TestMissingEntryIsNotImplemented();
    TestMissingPlanTilesStopsBeforeCombat();
    static FakeServer Fake;
    memset(&Fake, 0, sizeof(Fake));
    static BotRunResult Result;
    Fake.Scenario = 5;
    Run(&Fake, &Result);
    assert(Result.Reason == BOT_RUN_COMPLETED);
    assert(BotRunResultHasEvent(&Result, "bot_portal") && Fake.Attacks > 0);
    BotRunResultFree(&Result);
    TestPairedPortalNpcFallbackCompletes();
    TestNpcTriggerWithoutQuestStallsCleanly();
    return 0;
}
