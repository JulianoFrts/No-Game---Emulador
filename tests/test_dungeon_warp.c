#include "RuntimeLib/Runtime.h"
#include "RuntimeLib/Item.h"
#include "OptionsFixture.h"
#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/Notification.h"
#include <assert.h>

static Int32 RespawnPackets;
static Int32 Disconnects;

Void SocketSend(SocketRef Socket, SocketConnectionRef Connection, Void* Packet) {
    (void)Socket;
    (void)Connection;
    const S2C_DATA_WARP* Warp = Packet;
    assert(RespawnPackets == 0 && Warp->Command == S2C_WARP && Warp->Result == 1);
    RespawnPackets++;
}

Void SocketDisconnect(SocketRef Socket, SocketConnectionRef Connection) {
    (void)Socket;
    (void)Connection;
    Disconnects++;
}

Void ServerBroadcastMobListToClient(ServerContextRef Server, ClientContextRef Client) {
    assert(RespawnPackets == 1 && !Client->DeferDungeonRespawnMobs);
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);
    assert(World);
    if (World->Type == RUNTIME_WORLD_TYPE_GLOBAL) assert(World->MobTable.Count == 0);
    else assert(World->MobTable.Count == 1 && World->MobTable.Mobs[0].IsSpawned);
    RespawnPackets++;
}

Void MercenaryRelocateAll(ServerContextRef Server, RTCharacterRef Owner, RTWorldRef World) {
    (void)Server;
    (void)Owner;
    (void)World;
}

static void TestClientGpsFallback(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    Runtime->ClientGPSPointCount = 742;
    Runtime->ClientGPSPoints[741] = (struct _RTWarpIndex){
        .Index = 741, .WorldID = 166, .Target = { { 24, 221 } },
    };
    Runtime->WorldCount = 1;
    Runtime->Worlds[0].WorldIndex = 166;
    Runtime->Worlds[0].Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;

    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 4378;
    Data->WorldID = 166;
    Data->EntryWarpID = 742;

    RTWarpIndexRef Point = NULL;
    RTWorldRef Destination = NULL;
    assert(RTRuntimeGetDungeonEntryWarp(Runtime, Data, &Point, &Destination));
    assert(Point == &Runtime->ClientGPSPoints[741]);
    assert(Destination == &Runtime->Worlds[0]);
    assert(Point->Target[0].X == 24 && Point->Target[0].Y == 221);
    assert(RTRuntimeGetWarpIndexByID(Runtime, 742) == Point);

    RTRuntimeDestroy(Runtime);
}

static void TestIdenticalMapRemapAndMismatchRefusal(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    UInt32* MapA = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    UInt32* MapB = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    UInt32* TownA = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    UInt32* TownB = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    assert(MapA && MapB && TownA && TownB);
    Runtime->WorldCount = 2;
    Runtime->Worlds[0].WorldIndex = 55;
    Runtime->Worlds[0].Type = RUNTIME_WORLD_TYPE_GLOBAL;
    Runtime->Worlds[0].Tiles = MapA;
    Runtime->Worlds[0].TownTiles = TownA;
    Runtime->Worlds[1].WorldIndex = 59;
    Runtime->Worlds[1].Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    Runtime->Worlds[1].Tiles = MapB;
    Runtime->Worlds[1].TownTiles = TownB;
    Runtime->WarpIndexCount = 340;
    Runtime->WarpIndices[339] = (struct _RTWarpIndex){
        .Index = 339, .WorldID = 55, .Target = { { 144, 173 } },
    };

    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 4120;
    Data->WorldID = 59;
    Data->EntryWarpID = 340;

    RTWarpIndexRef Point = NULL;
    RTWorldRef Destination = NULL;
    assert(RTRuntimeGetDungeonEntryWarp(Runtime, Data, &Point, &Destination));
    assert(Point == &Runtime->WarpIndices[339]);
    assert(Destination == &Runtime->Worlds[1]);

    MapB[100] = 1;
    assert(!RTRuntimeGetDungeonEntryWarp(Runtime, Data, &Point, &Destination));
    assert(Point == NULL && Destination == NULL);

    RTRuntimeDestroy(Runtime);
}

static void TestUnavailableExitFallsBackToGlobalWarp(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    Runtime->WorldCount = 1;
    Runtime->Worlds[0].WorldIndex = 2;
    Runtime->Worlds[0].Type = RUNTIME_WORLD_TYPE_GLOBAL;
    Runtime->ClientGPSPointCount = 869;
    Runtime->ClientGPSPoints[868] = (struct _RTWarpIndex){
        .Index = 868, .WorldID = 177, .Target = { { 80, 108 } },
    };
    Runtime->ClientGPSPoints[11] = (struct _RTWarpIndex){
        .Index = 11, .WorldID = 2, .Target = { { 69, 247 } },
    };

    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 4388;
    Data->SuccessWarpNpcID = 869;
    Data->FailWarpNpcID = 869;
    Data->DeadWarpID = 869;
    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->WorldIndex = 176;
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = Data->DungeonID;
    World->DeadWarpIndex = 869;
    World->ReturnWarpIndex = 869;

    RTWarpIndexRef Exit = RTRuntimeGetSafeDungeonExitWarp(
        Runtime, Data, World, RUNTIME_DUNGEON_EXIT_SUCCESS);
    assert(Exit == &Runtime->ClientGPSPoints[11]);
    assert(Exit->WorldID == 2 && Exit->Target[0].X == 69 && Exit->Target[0].Y == 247);
    assert(RTRuntimeGetSafeDungeonExitWarp(Runtime, Data, World, RUNTIME_DUNGEON_EXIT_DEAD) == Exit);

    RTRuntimeDestroy(Runtime);
}

static void TestReentrySelectsTheAttachedInstance(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTCharacterRef Character = RTRuntimeCreateCharacter(Runtime);
    Character->Info.Position.WorldID = 14;
    Runtime->DungeonInstanceCount = 2;
    RTWorldRef Previous = &Runtime->Dungeons[0];
    RTWorldRef Current = &Runtime->Dungeons[1];
    Previous->WorldIndex = Current->WorldIndex = 14;
    Previous->Owner = Current->Owner = Character->ID;
    Previous->Closed = true;
    Current->CharacterCount = 1;
    Current->Characters[0] = Character->ID;
    assert(RTRuntimeGetWorldByCharacter(Runtime, Character) == Current);
    Current->Closed = true;
    assert(RTRuntimeGetWorldByCharacter(Runtime, Character) == Current);
    Current->CharacterCount = 0;
    assert(!RTRuntimeGetWorldByCharacter(Runtime, Character));
    RTRuntimeDestroy(Runtime);
}

static void TestEternalArenaPortalVersion(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    Runtime->WorldCount = 3;
    Runtime->Worlds[0].WorldIndex = 1;
    Runtime->Worlds[0].Type = RUNTIME_WORLD_TYPE_GLOBAL;
    Runtime->Worlds[1].WorldIndex = 101;
    Runtime->Worlds[1].Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    Runtime->Worlds[2].WorldIndex = 181;
    Runtime->Worlds[2].Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    Runtime->NpcCount = 1;
    Runtime->Npcs[0].WorldID = 1;
    Runtime->Npcs[0].ID = 36;
    Runtime->WarpCount = 1;
    Runtime->Warps[0] = (struct _RTWarp){
        .WorldID = 1, .NpcID = 36, .Index = 1, .ClientIndex = 1, .ClientIndexKnown = true,
        .Type = RUNTIME_WARP_TYPE_DUNGEON, .TargetID = 4276, .Ep42TargetDungeonID = 4389, .Level = 130,
    };
    Runtime->WarpIndexCount = 551;
    Runtime->WarpIndices[550] = (struct _RTWarpIndex){ .WorldID = 101, .Target = {{144, 173}} };
    Runtime->ClientGPSPointCount = 878;
    Runtime->ClientGPSPoints[877] = (struct _RTWarpIndex){ .WorldID = 181, .Target = {{127, 208}} };
    Runtime->DungeonDataCount = 2;
    Runtime->DungeonData[0] = (struct _RTDungeonData){ .DungeonID = 4276, .WorldID = 101, .EntryWarpID = 551 };
    Runtime->DungeonData[1] = (struct _RTDungeonData){
        .DungeonID = 4389, .WorldID = 181, .EntryWarpID = 878, .EntryConditionLevel = 130,
        .EntryConditionClass = { 0, 11 },
        .RemoveItem = 1, .EntryItem = { .ID = 67108975 },
    };
    Runtime->Worlds[2].ImmuneLinkCount = 1;
    Runtime->Worlds[2].ImmuneLinks[0].GuardIndex = 23;
    Runtime->Worlds[2].ImmuneLinks[0].TargetIndex = 32;
    RTDungeonDataRef Dungeon = &Runtime->DungeonData[1];
    Dungeon->GateControls = calloc(1, sizeof(*Dungeon->GateControls));
    assert(Dungeon->GateControls);
    Dungeon->GateControlCount = 1;
    Dungeon->GateControls[0].MobIndex = 54;
    Dungeon->GateControls[0].GuardMobIndexPlusOne = 24;

    RTCharacterRef Character = RTRuntimeCreateCharacter(Runtime);
    Character->ClientVersion = 681;
    Character->Info.Position.WorldID = 1;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 130;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 1;
    RTWorldSpawnCharacter(Runtime, &Runtime->Worlds[0], Character->ID);
    assert(!RTRuntimeWarpCharacter(Runtime, Character->ID, 36, 1, 0));
    Character->InventoryInfo.Count = 1;
    Character->InventoryInfo.Slots[0] = (struct _RTItemSlot){ .SlotIndex = 0, .Item = { .ID = 67108975 } };
    Character->Info.Style.BattleRank = 10;
    assert(!RTRuntimeWarpCharacter(Runtime, Character->ID, 36, 1, 0));
    assert(RTRuntimeGetWorldByCharacter(Runtime, Character) == &Runtime->Worlds[0]);
    Character->Info.Style.BattleRank = 11;
    UInt32* Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(*Tiles));
    assert(Tiles);
    Runtime->Worlds[2].Tiles = Tiles;
    for (Int32 Y = 203; Y <= 213; Y++) {
        for (Int32 X = 122; X <= 132; X++) {
            Tiles[X + Y * RUNTIME_WORLD_SIZE] = RUNTIME_WORLD_TILE_WALL;
        }
    }
    Runtime->Warps[0].Fee = 100;
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 100;
    Character->DungeonEntryItemSlotIndex = -1;
    assert(!RTRuntimeWarpCharacter(Runtime, Character->ID, 36, 1, 0));
    assert(RTRuntimeGetWorldByCharacter(Runtime, Character) == &Runtime->Worlds[0]);
    assert(Runtime->DungeonInstanceCount == 0);
    assert(Character->DungeonEntryItemSlotIndex == -1);
    assert(Character->InventoryInfo.Count == 1);
    assert(Character->InventoryInfo.Slots[0].Item.ID == 67108975);
    assert(Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 100);
    Runtime->Warps[0].Fee = 0;
    Tiles[127 + 208 * RUNTIME_WORLD_SIZE] = 0;
    assert(RTRuntimeWarpCharacter(Runtime, Character->ID, 36, 1, 0));
    assert(Character->Info.Position.WorldID == 181);
    assert(Character->Info.Position.X == 127 && Character->Info.Position.Y == 208);
    RTWorldRef Instance = RTRuntimeGetWorldByCharacter(Runtime, Character);
    assert(Instance->DungeonID == 4389);
    assert(Instance->ImmuneLinkCount == 1);
    assert(Instance->ImmuneLinks[0].GuardIndex == 23 && Instance->ImmuneLinks[0].TargetIndex == 54);
    assert(Character->DungeonEntryItemSlotIndex == 0);

    RTWorldDespawnCharacter(Runtime, RTRuntimeGetWorldByCharacter(Runtime, Character), Character->ID);
    Character->ClientVersion = 596;
    Character->Info.Position.WorldID = 1;
    RTWorldSpawnCharacter(Runtime, &Runtime->Worlds[0], Character->ID);
    assert(RTRuntimeWarpCharacter(Runtime, Character->ID, 36, 1, 0));
    assert(Character->Info.Position.WorldID == 101);
    assert(Character->Info.Position.X == 144 && Character->Info.Position.Y == 173);
    assert(RTRuntimeGetWorldByCharacter(Runtime, Character)->DungeonID == 4276);
    assert(RTRuntimeFindDungeonEntrance(Runtime, 4389) == &Runtime->Warps[0]);
    RTRuntimeDestroy(Runtime);
}

static void TestQuestDungeonTicketAuthorizesEntryWithoutQuestLink(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    Runtime->WorldCount = 2;
    Runtime->Worlds[0].WorldIndex = 8;
    Runtime->Worlds[0].Type = RUNTIME_WORLD_TYPE_GLOBAL;
    Runtime->Worlds[1].WorldIndex = 166;
    Runtime->Worlds[1].Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    Runtime->Worlds[1].Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    assert(Runtime->Worlds[1].Tiles);

    Runtime->NpcCount = 1;
    Runtime->Npcs[0] = (struct _RTNpc){ .ID = 23, .WorldID = 8, .X = 227, .Y = 34 };
    Runtime->WarpCount = 1;
    Runtime->Warps[0] = (struct _RTWarp){
        .WorldID = 8, .NpcID = 23, .Index = 1, .ClientIndex = 1, .ClientIndexKnown = true,
        .Type = RUNTIME_WARP_TYPE_QUEST_DUNGEON, .TargetID = 4378,
    };
    Runtime->ClientGPSPointCount = 742;
    Runtime->ClientGPSPoints[741] = (struct _RTWarpIndex){
        .Index = 741, .WorldID = 166, .Target = { { 24, 221 } },
    };
    Runtime->DungeonDataCount = 1;
    Runtime->DungeonData[0] = (struct _RTDungeonData){
        .DungeonID = 4378, .WorldID = 166, .EntryWarpID = 742, .EntryConditionLevel = 155,
        .RemoveItem = 1, .EntryItem = { .ID = 67109013 },
    };

    RTCharacterRef Character = RTRuntimeCreateCharacter(Runtime);
    Character->ClientVersion = 681;
    Character->Nation = 1;
    Character->Info.Position.WorldID = 8;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 200;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 100;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 100;
    assert(Character->QuestSlotInfo.Count == 0);
    RTWorldSpawnCharacter(Runtime, &Runtime->Worlds[0], Character->ID);
    assert(!RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 511));
    assert(RTDungeonMeetsEntryRequirements(Character, &Runtime->DungeonData[0]));
    RTWarpIndexRef EntryIndex = NULL;
    RTWorldRef EntryWorld = NULL;
    assert(RTRuntimeGetDungeonEntryWarp(Runtime, &Runtime->DungeonData[0], &EntryIndex, &EntryWorld));
    assert(EntryIndex == &Runtime->ClientGPSPoints[741] && EntryWorld == &Runtime->Worlds[1]);

    assert(!RTRuntimeWarpCharacter(Runtime, Character->ID, 23, 1, 0));
    Character->InventoryInfo.Count = 1;
    Character->InventoryInfo.Slots[0] = (struct _RTItemSlot){
        .SlotIndex = 511, .Item = { .ID = 67109013 },
    };
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 511));
    assert(RTRuntimeGetWorldByCharacter(Runtime, Character) == &Runtime->Worlds[0]);
    assert(RTRuntimeGetWarpByWorldNpcID(Runtime, 8, 23, 1) == &Runtime->Warps[0]);
    assert(!RTCharacterHasQuestDungeon(Runtime, Character, 4378));
    assert(RTRuntimeWarpCharacter(Runtime, Character->ID, 23, 1, 511));
    RTWorldRef Instance = RTRuntimeGetWorldByCharacter(Runtime, Character);
    assert(Instance && Instance->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON && Instance->DungeonID == 4378);
    assert(Character->DungeonEntryItemSlotIndex == 511);
    assert(Character->InventoryInfo.Count == 1 && Character->InventoryInfo.Slots[0].Item.ID == 67109013);

    RTRuntimeDestroy(Runtime);
}

static void TestNationSpecificWarps(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    Runtime->WorldCount = 2;
    Runtime->Worlds[0].WorldIndex = 1;
    Runtime->Worlds[0].Type = RUNTIME_WORLD_TYPE_GLOBAL;
    Runtime->Worlds[1].WorldIndex = 22;
    Runtime->Worlds[1].Type = RUNTIME_WORLD_TYPE_GLOBAL;

    /* Senillinea-style warp point: Position (-1,-1), nation1 Capella, nation2 Procyon, nation3 neutral */
    Runtime->WarpIndexCount = 1;
    Runtime->WarpIndices[0] = (struct _RTWarpIndex){
        .Index = 0,
        .WorldID = 22,
        .GPSMode = 1,
        .Position = { -1, -1 },
        .Target = { { 12, 34 }, { 56, 78 }, { 117, 138 } },
    };
    Runtime->ClientGPSPointCount = 1;
    Runtime->ClientGPSPoints[0] = Runtime->WarpIndices[0];

    RTCharacterRef Char = RTRuntimeCreateCharacter(Runtime);
    Char->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 190;
    Char->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 1;
    Char->Info.Position.WorldID = 1;

    Char->Nation = 0; /* neutral / sem nacao -> Target[2] (117,138) */
    RTPositionRef Pos0 = RTWarpResolveTargetPosition(&Runtime->ClientGPSPoints[0], Char->Nation);
    assert(Pos0 && Pos0->X == 117 && Pos0->Y == 138);

    Char->Nation = 1; /* Capella -> Target[0] (12,34) */
    RTPositionRef Pos1 = RTWarpResolveTargetPosition(&Runtime->ClientGPSPoints[0], Char->Nation);
    assert(Pos1 && Pos1->X == 12 && Pos1->Y == 34);

    Char->Nation = 2; /* Procyon -> Target[1] (56,78) */
    RTPositionRef Pos2 = RTWarpResolveTargetPosition(&Runtime->ClientGPSPoints[0], Char->Nation);
    assert(Pos2 && Pos2->X == 56 && Pos2->Y == 78);

    Char->Nation = 3; /* GM -> Target[2] (117,138) */
    RTPositionRef Pos3 = RTWarpResolveTargetPosition(&Runtime->ClientGPSPoints[0], Char->Nation);
    assert(Pos3 && Pos3->X == 117 && Pos3->Y == 138);

    /* Non-nation map with valid Position and -1,-1 nations still works for Nation 1 and 0 */
    struct _RTWarpIndex Standard = {
        .WorldID = 1, .GPSMode = 1, .Position = { 90, 95 },
        .Target = { { -1, -1 }, { -1, -1 }, { -1, -1 } },
    };
    assert(RTWarpResolveTargetPosition(&Standard, 1)->X == 90);
    assert(RTWarpResolveTargetPosition(&Standard, 0)->X == 90);

    RTRuntimeDestroy(Runtime);
}

static void TestGateWarpUsesClientGpsPoints(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    assert(Runtime);

    Runtime->WarpIndexCount = 741;
    Runtime->ClientGPSPointCount = 868;
    Runtime->ClientGPSPoints[867] = (struct _RTWarpIndex){
        .Index = 868, .WorldID = 177, .GPSMode = 1, .Position = { 190, 52 },
        .Target = { { -1, -1 }, { -1, -1 }, { -1, -1 } },
    };

    Runtime->WorldCount = 2;
    Runtime->Worlds[0].WorldIndex = 1;
    Runtime->Worlds[0].Type = RUNTIME_WORLD_TYPE_GLOBAL;
    Runtime->Worlds[0].Tiles = calloc((size_t)RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    Runtime->Worlds[0].TownTiles = calloc((size_t)RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    Runtime->Worlds[1].WorldIndex = 177;
    Runtime->Worlds[1].Type = RUNTIME_WORLD_TYPE_GLOBAL;
    Runtime->Worlds[1].Tiles = calloc((size_t)RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    Runtime->Worlds[1].TownTiles = calloc((size_t)RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));

    Runtime->NpcCount = 1;
    Runtime->Npcs[0] = (struct _RTNpc){ .ID = 85, .WorldID = 1, .X = 180, .Y = 60 };

    Runtime->WarpCount = 2;
    Runtime->Warps[0] = (struct _RTWarp){
        .WorldID = 1, .NpcID = 85, .Index = 0, .ClientIndex = 0, .ClientIndexKnown = true,
        .Type = RUNTIME_WARP_TYPE_GATE, .TargetID = 868, .Level = 1,
    };
    Runtime->Warps[1] = (struct _RTWarp){
        .WorldID = 1, .NpcID = 85, .Index = 1, .ClientIndex = 1, .ClientIndexKnown = true,
        .Type = RUNTIME_WARP_TYPE_GATE, .TargetID = 999, .Level = 1,
    };

    RTCharacterRef Character = RTRuntimeCreateCharacter(Runtime);
    assert(Character);
    Character->ClientVersion = 681;
    Character->Nation = 1;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 200;
    Character->Info.Position.WorldID = 1;
    Character->Info.Position.X = 180;
    Character->Info.Position.Y = 60;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 1;
    RTWorldSpawnCharacter(Runtime, &Runtime->Worlds[0], Character->ID);

    assert(RTRuntimeWarpCharacter(Runtime, Character->ID, 85, 0, 0));
    assert(Character->Info.Position.WorldID == 177);
    assert(Character->Info.Position.X == 190 && Character->Info.Position.Y == 52);

    // Move back cleanly to World 1 before verifying missing warp target fails without asserting.
    RTWorldDespawnCharacter(Runtime, &Runtime->Worlds[1], Character->ID);
    Character->Info.Position.WorldID = 1;
    Character->Info.Position.X = 180;
    Character->Info.Position.Y = 60;
    RTWorldSpawnCharacter(Runtime, &Runtime->Worlds[0], Character->ID);
    assert(!RTRuntimeWarpCharacter(Runtime, Character->ID, 85, 1, 0));

    RTRuntimeDestroy(Runtime);
}

static void TestDungeonResurrection(
    Int32 DungeonID, Int32 WorldID, Int32 EntryWarpID, Int32 ExitWarpID,
    RTPosition Entry, Int32 NpcID, Bool FailOnDeath
) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    Runtime->WorldCount = 2;
    RTWorldRef Outside = &Runtime->Worlds[0];
    Outside->WorldIndex = 5;
    Outside->DeadWarpIndex = RUNTIME_SAFE_DUNGEON_EXIT_WARP_ID;
    RTWorldRef Template = &Runtime->Worlds[1];
    Template->WorldIndex = WorldID;
    Template->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    Template->DeadWarpIndex = 1; // Another dungeon can share this map.
    Runtime->WarpIndexCount = EntryWarpID;
    Runtime->WarpIndices[0] = (struct _RTWarpIndex){ .WorldID = WorldID, .Position = { 50, 60 } };
    Runtime->WarpIndices[EntryWarpID - 1] = (struct _RTWarpIndex){ .WorldID = WorldID, .Position = Entry };
    Runtime->WarpIndices[ExitWarpID - 1] = (struct _RTWarpIndex){ .WorldID = 5, .Position = { 80, 90 } };
    Runtime->WarpIndices[RUNTIME_SAFE_DUNGEON_EXIT_WARP_ID - 1] =
        (struct _RTWarpIndex){ .WorldID = 5, .Position = { 25, 30 } };

    Runtime->DungeonDataCount = 1;
    RTDungeonDataRef Dungeon = &Runtime->DungeonData[0];
    *Dungeon = (struct _RTDungeonData){
        .DungeonID = DungeonID, .WorldID = WorldID, .EntryWarpID = EntryWarpID,
        .DeadWarpID = EntryWarpID, .FailWarpNpcID = ExitWarpID, .SuccessWarpNpcID = ExitWarpID,
    };
    RTCharacterRef Character = RTRuntimeCreateCharacter(Runtime);
    Character->ClientVersion = 681;
    Character->Info.Position.WorldID = 5;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 100;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] = 80;
    RTWorldRef Instance = RTRuntimeOpenDungeon(Runtime, Character, Template, DungeonID);
    assert(Instance);
    Instance->Active = true;
    Instance->Mandarat.Enabled = FailOnDeath;
    Instance->PatternPartIndex = 2;
    Instance->DungeonDeadline = GetMonotonicMilliseconds() + 60000;
    Timestamp Deadline = Instance->DungeonDeadline;
    RTMobRef Mob = RTMobTableAppend(&Instance->MobTable);
    Mob->IsSpawned = true;
    Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 42;
    Character->Info.Position.WorldID = WorldID;
    Character->Info.Position.X = 100;
    Character->Info.Position.Y = 100;
    Character->Info.Resource.DiffHP = 100;
    Character->Info.Resource.DiffMP = 80;
    RTMovementInitialize(Runtime, &Character->Movement, 100, 100, RUNTIME_MOVEMENT_SPEED_BASE, RUNTIME_WORLD_TILE_WALL);
    RTWorldSpawnCharacter(Runtime, Instance, Character->ID);

    if (FailOnDeath) {
        Character->Info.Resource.DiffHP = 0;
        Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 100;
        RTCharacterApplyDamage(Runtime, Character, kEntityNull, 100);
        assert(Instance->Closed);
        struct _RTItemSlot ResurrectionItem = { .ItemOptions = 2 };
        struct _RTItemData ItemData = { 0 };
        assert(!RTItemResurrection(Runtime, Character, &ResurrectionItem, &ItemData, NULL));
        assert(ResurrectionItem.ItemOptions == 2 && !RTCharacterIsAlive(Runtime, Character));
    }

    ServerContextRef Server = calloc(1, sizeof(*Server));
    SocketConnectionRef Connection = calloc(1, sizeof(*Connection));
    assert(Server && Connection);
    Server->Runtime = Runtime;
    struct _ClientContext Client = { .CharacterEntity = Character->ID, .ClientVersion = 681 };
    C2S_DATA_WARP Request = { .NpcID = NpcID };
    Request.Signature.Length = sizeof(Request);
    RespawnPackets = Disconnects = 0;
    PROC_WARP(Server, NULL, &Client, Connection, Runtime, Character, &Request);
    assert(RespawnPackets == 2 && Disconnects == 0);
    free(Connection);
    free(Server);
    if (FailOnDeath) {
        assert(RTRuntimeGetWorldByCharacter(Runtime, Character) == Outside);
        assert(Instance->Closed && Instance->CharacterCount == 0 && Outside->CharacterCount == 1);
        assert(Character->Info.Position.X == 80 && Character->Info.Position.Y == 90);
        assert(RTCharacterIsAlive(Runtime, Character));
        RTRuntimeDestroy(Runtime);
        return;
    }
    assert(RTRuntimeGetWorldByCharacter(Runtime, Character) == Instance);
    assert(Instance->CharacterCount == 1 && Outside->CharacterCount == 0);
    assert(Character->Info.Position.WorldID == WorldID);
    assert(Character->Info.Position.X == Entry.X && Character->Info.Position.Y == Entry.Y);
    assert(Character->Movement.PositionCurrent.X == Entry.X && Character->Movement.PositionCurrent.Y == Entry.Y);
    assert(Character->Info.Resource.DiffHP == 0 && Character->Info.Resource.DiffMP == 0);
    assert(RTCharacterIsAlive(Runtime, Character));
    assert(Instance->PatternPartIndex == 2 && Instance->DungeonDeadline == Deadline);
    assert(Instance->MobTable.Count == 1 && Mob->IsSpawned);
    assert(Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 42);

    // When the instance defines a different internal return point, it takes precedence over entry.
    const Int32 ReturnID = EntryWarpID - 1;
    Runtime->WarpIndices[ReturnID - 1] = (struct _RTWarpIndex){ .WorldID = WorldID, .Position = { 51, 61 } };
    Instance->DeadWarpIndex = ReturnID;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 0;
    assert(RTRuntimeWarpCharacter(Runtime, Character->ID, NpcID, 0, 0));
    assert(RTRuntimeGetWorldByCharacter(Runtime, Character) == Instance);
    assert(Character->Info.Position.X == 51 && Character->Info.Position.Y == 61);

    // An unavailable death warp falls back to the validated entry of the same instance.
    Runtime->WarpIndices[ReturnID - 1].WorldID = 200;
    Dungeon->DeadWarpID = ReturnID;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 0;
    assert(RTRuntimeWarpCharacter(Runtime, Character->ID, NpcID, 0, 0));
    assert(RTRuntimeGetWorldByCharacter(Runtime, Character) == Instance);
    assert(Character->Info.Position.X == Entry.X && Character->Info.Position.Y == Entry.Y);

    // After expiration, the return point is outside the instance.
    Instance->Closed = true;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 0;
    assert(RTRuntimeWarpCharacter(Runtime, Character->ID, NpcID, 0, 0));
    assert(Instance->CharacterCount == 0 && Outside->CharacterCount == 1);
    assert(Character->Info.Position.X == 80 && Character->Info.Position.Y == 90);

    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 0;
    assert(!RTRuntimeWarpCharacter(Runtime, Character->ID, RUNTIME_NPC_ID_QUEST_DUNGEON_EXIT, 0, 0));
    assert(RTRuntimeWarpCharacter(Runtime, Character->ID, RUNTIME_NPC_ID_DEAD, 0, 0));
    assert(Outside->CharacterCount == 1);
    assert(Character->Info.Position.X == 25 && Character->Info.Position.Y == 30);
    RTRuntimeDestroy(Runtime);
}

static void TestHoliaExediumWingRequirement(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTCharacterRef Character = RTRuntimeCreateCharacter(Runtime);
    RTDungeonDataRef Dungeon = &Runtime->DungeonData[0];
    Dungeon->DungeonID = 4385;
    Dungeon->EntryConditionLevel = 190;
    Dungeon->EntryConditionClass[1] = 11;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 190;
    Character->Info.Style.BattleRank = 11;
    Character->ForceWingInfo.Info.Grade = 4;
    Character->ForceWingInfo.Info.Level = 99;
    assert(!RTDungeonMeetsEntryRequirements(Character, Dungeon));
    Character->ForceWingInfo.Info.Level = 100;
    assert(RTDungeonMeetsEntryRequirements(Character, Dungeon));
    Character->ForceWingInfo.Info.Grade = 5;
    Character->ForceWingInfo.Info.Level = 1;
    assert(RTDungeonMeetsEntryRequirements(Character, Dungeon));
    RTRuntimeDestroy(Runtime);
}

static Int32 IntraWarpDespawnCount;
static Bool LastDespawnIntraDungeon;

static Void OnIntraWarpEvent(RTRuntimeRef Runtime, RTEventRef Event, Void* UserData) {
    (void)UserData;
    if (Event->Type == RUNTIME_EVENT_CHARACTER_DESPAWN) {
        RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Event->TargetID);
        assert(Character);
        LastDespawnIntraDungeon = Character->IntraDungeonWarp;
        IntraWarpDespawnCount++;
    }
}

static void TestIntraDungeonWarpPreservesMercenaryFlag(Bool Mandarat) {
    if (Mandarat) LoadOptionsFixture("[MandaratLegacy]\nEnabled=1\n");
    Int32 WorldID = Mandarat ? 166 : 163;
    Int32 DungeonID = Mandarat ? 4378 : 4375;
    RTPosition Entry = Mandarat ? (RTPosition){ 24, 221 } : (RTPosition){ 20, 20 };
    RTPosition Arrival = Mandarat ? (RTPosition){ 125, 221 } : (RTPosition){ 80, 90 };
    RTRuntimeRef Runtime = RTRuntimeCreate(OnIntraWarpEvent, NULL);
    Runtime->WorldCount = 2;
    RTWorldRef Outside = &Runtime->Worlds[0];
    Outside->WorldIndex = 10;
    RTWorldRef Template = &Runtime->Worlds[1];
    Template->WorldIndex = WorldID;
    Template->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;

    Runtime->WarpIndexCount = Mandarat ? 20 : 3;
    Runtime->WarpIndices[0] = (struct _RTWarpIndex){ .WorldID = WorldID, .Position = Entry };
    Runtime->WarpIndices[1] = (struct _RTWarpIndex){ .WorldID = WorldID, .Position = Arrival };
    Runtime->WarpIndices[Mandarat ? 19 : 2] = (struct _RTWarpIndex){ .WorldID = 10, .Position = { 40, 40 } };

    Runtime->DungeonDataCount = 1;
    Runtime->DungeonData[0] = (struct _RTDungeonData){
        .DungeonID = DungeonID, .WorldID = WorldID, .EntryWarpID = 1,
        .FailWarpNpcID = Mandarat ? 20 : 3, .SuccessWarpNpcID = Mandarat ? 20 : 3,
    };

    RTCharacterRef Character = RTRuntimeCreateCharacter(Runtime);
    Character->Info.Position.WorldID = 10;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 100;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 100;
    RTWorldRef Instance = RTRuntimeOpenDungeon(Runtime, Character, Template, DungeonID);
    assert(Instance);
    Instance->Active = true;
    Instance->Mandarat.Enabled = Mandarat;
    if (Mandarat) {
        Instance->Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(*Instance->Tiles));
        assert(Instance->Tiles);
        Runtime->MobData[646] = (struct _RTMobData){ .Index = 646, .HP = 1 };
        RTMandaratLegacyOnStart(Runtime, Instance);
        RTWorldUpdate(Runtime, Instance);
    }
    Character->Info.Position.WorldID = WorldID;
    Character->Info.Position.X = Entry.X;
    Character->Info.Position.Y = Entry.Y;
    RTMovementInitialize(Runtime, &Character->Movement, Entry.X, Entry.Y, RUNTIME_MOVEMENT_SPEED_BASE, RUNTIME_WORLD_TILE_WALL);
    RTWorldSpawnCharacter(Runtime, Instance, Character->ID);

    IntraWarpDespawnCount = 0;
    LastDespawnIntraDungeon = false;
    if (Mandarat) {
        assert(!RTRuntimeWarpCharacter(Runtime, Character->ID, RUNTIME_NPC_ID_QUEST_DUNGEON_WARP, 1, 0));
        assert(!RTRuntimeWarpCharacter(Runtime, Character->ID, RUNTIME_NPC_ID_QUEST_DUNGEON_WARP, 3, 0));
    }
    assert(RTRuntimeWarpCharacter(Runtime, Character->ID, RUNTIME_NPC_ID_QUEST_DUNGEON_WARP, 2, 0));
    assert(IntraWarpDespawnCount == 1 && LastDespawnIntraDungeon == true && !Character->IntraDungeonWarp);
    assert(RTRuntimeGetWorldByCharacter(Runtime, Character) == Instance);
    assert(Character->Info.Position.X == Arrival.X && Character->Info.Position.Y == Arrival.Y);
    if (Mandarat) {
        assert(Instance->Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_EXPLORATION);
        assert(Instance->Mandarat.ExplorationWaveSpawnRemaining > 0);
        assert(!RTRuntimeWarpCharacter(Runtime, Character->ID, RUNTIME_NPC_ID_QUEST_DUNGEON_WARP, 2, 0));

        Runtime->WarpIndexCount = 20;
        for (Int32 Room = 0; Room < RUNTIME_MANDARAT_ROOM_COUNT; Room++) {
            Runtime->WarpIndices[2 + Room] = (struct _RTWarpIndex){ .WorldID = WorldID, .Position = { 205, 165 } };
        }
        Runtime->WarpIndices[14] = (struct _RTWarpIndex){ .WorldID = WorldID, .Position = Arrival };
        Runtime->WarpIndices[15] = (struct _RTWarpIndex){ .WorldID = WorldID, .Position = { 228, 226 } };
        Runtime->WarpIndices[19] = (struct _RTWarpIndex){ .WorldID = 10, .Position = { 40, 40 } };
        Instance->Mandarat.ExplorationWaveSpawnRemaining = 0;
        Instance->Mandarat.ExplorationSpawnedMobs = Instance->Mandarat.ExplorationTotalMobs;
        Instance->Mandarat.MobFirst = 0;
        RTMandaratLegacyUpdate(Runtime, Instance);
        Int32 Pending = Instance->Mandarat.PendingRewardRoom;
        assert(Pending >= 0 && Pending < RUNTIME_MANDARAT_ROOM_COUNT);
        Int32 ActiveHubNpc = 4 + 2 * Pending;
        Int32 WrongHubNpc = 4 + 2 * ((Pending + 1) % RUNTIME_MANDARAT_ROOM_COUNT);
        Runtime->NpcCount = 4;
        Runtime->Npcs[0] = (struct _RTNpc){ .WorldID = WorldID, .ID = ActiveHubNpc };
        Runtime->Npcs[1] = (struct _RTNpc){ .WorldID = WorldID, .ID = 41 };
        Runtime->Npcs[2] = (struct _RTNpc){ .WorldID = WorldID, .ID = 39 };
        Runtime->Npcs[3] = (struct _RTNpc){ .WorldID = WorldID, .ID = WrongHubNpc };
        Runtime->WarpCount = 4;
        Runtime->Warps[0] = (struct _RTWarp){
            .WorldID = WorldID, .NpcID = ActiveHubNpc, .Index = 0, .Type = RUNTIME_WARP_TYPE_GATE, .TargetID = 3 + Pending,
        };
        Runtime->Warps[1] = (struct _RTWarp){
            .WorldID = WorldID, .NpcID = 41, .Index = 0, .Type = RUNTIME_WARP_TYPE_GATE, .TargetID = 16,
        };
        Runtime->Warps[2] = (struct _RTWarp){
            .WorldID = WorldID, .NpcID = 39, .Index = 0, .Type = RUNTIME_WARP_TYPE_GATE, .TargetID = 15,
        };
        Runtime->Warps[3] = (struct _RTWarp){
            .WorldID = WorldID, .NpcID = WrongHubNpc, .Index = 0, .Type = RUNTIME_WARP_TYPE_GATE, .TargetID = 3 + ((Pending + 1) % RUNTIME_MANDARAT_ROOM_COUNT),
        };
        assert(Instance->Mandarat.RoomCleared && Instance->Mandarat.PortalEntityIndex == 78 + Pending);
        assert(!RTRuntimeWarpCharacter(Runtime, Character->ID, WrongHubNpc, 0, 0));
        assert(!RTRuntimeWarpCharacter(Runtime, Character->ID, 41, 0, 0));
        assert(RTRuntimeWarpCharacter(Runtime, Character->ID, ActiveHubNpc, 0, 0));
        assert(Instance->Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_REWARD);
        Int32 RewardRoom = Instance->Mandarat.CurrentRoom;
        Int32 ReturnNpc = 27 + RewardRoom;
        RTEntity ReturnPortal = { .WorldIndex = WorldID, .EntityType = RUNTIME_ENTITY_TYPE_MOB,
            .EntityIndex = 112 + RewardRoom };
        RTMobRef Marker = RTWorldGetMobByID(Runtime, Instance, ReturnPortal);
        assert(Marker && Marker->IsSpawned && Marker->Spawn.MobSpeciesID == 646);
        assert(RTWorldMobIsImmune(Runtime, Instance, Marker));
        Instance->Mandarat.ExplorationsCleared = 5;
        Instance->Mandarat.RewardsCleared = 4;
        Instance->Mandarat.RewardLeadersSpawned = true;
        Instance->Mandarat.MobFirst = -1;
        Instance->Mandarat.MobLast = -1;
        assert(!RTRuntimeWarpCharacter(Runtime, Character->ID, ReturnNpc, 0, 0));
        assert(!RTRuntimeWarpCharacter(Runtime, Character->ID, 39, 0, 0));
        RTMandaratLegacyUpdate(Runtime, Instance);
        Marker = RTWorldGetMobByID(Runtime, Instance, ReturnPortal);
        assert(Marker && !Marker->IsSpawned && Marker->IsKilled);
        RTMobUpdate(Runtime, Instance, Marker);
        assert(!Marker->IsSpawned);
        assert(!RTRuntimeWarpCharacter(Runtime, Character->ID, RUNTIME_NPC_ID_QUEST_DUNGEON_WARP, 4, 0));
        assert(RTRuntimeWarpCharacter(Runtime, Character->ID, 39, 0, 0));
        assert(Character->Info.Position.X == Arrival.X && Character->Info.Position.Y == Arrival.Y);
        assert(!RTWorldGetMobByID(Runtime, Instance, ReturnPortal)->IsSpawned);
        RTEntity BossPortal = { .WorldIndex = WorldID, .EntityType = RUNTIME_ENTITY_TYPE_MOB, .EntityIndex = 958 };
        Marker = RTWorldGetMobByID(Runtime, Instance, BossPortal);
        assert(Marker && Marker->IsSpawned && Marker->Spawn.MobSpeciesID == 646);
        Instance->Mandarat.ExplorationWaveSpawnRemaining = 0;
        Instance->Mandarat.ExplorationSpawnedMobs = Instance->Mandarat.ExplorationTotalMobs;
        Instance->Mandarat.MobFirst = Instance->Mandarat.MobLast = 0;
        RTMandaratLegacyUpdate(Runtime, Instance);
        Marker = RTWorldGetMobByID(Runtime, Instance, BossPortal);
        assert(Marker && !Marker->IsSpawned && Marker->IsKilled);
        assert(!RTRuntimeWarpCharacter(Runtime, Character->ID, ActiveHubNpc, 0, 0));
        assert(RTRuntimeWarpCharacter(Runtime, Character->ID, 41, 0, 0));
        assert(Character->Info.Position.X == 228 && Character->Info.Position.Y == 226);
        assert(Instance->Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_BOSS);
    }

    assert(RTRuntimeWarpCharacter(Runtime, Character->ID, RUNTIME_NPC_ID_QUEST_DUNGEON_EXIT, 0, 0));
    assert(IntraWarpDespawnCount == (Mandarat ? 5 : 2) && LastDespawnIntraDungeon == false && !Character->IntraDungeonWarp);
    assert(RTRuntimeGetWorldByCharacter(Runtime, Character) == Outside);
    RTRuntimeDestroy(Runtime);
}

int main(void) {
    TestDungeonResurrection(4342, 127, 625, 241, (RTPosition){ 15, 246 }, RUNTIME_NPC_ID_QUEST_DUNGEON_EXIT, false);
    TestDungeonResurrection(245, 14, 201, 168, (RTPosition){ 46, 44 }, RUNTIME_NPC_ID_DEAD, false);
    TestDungeonResurrection(4378, 166, 742, 675, (RTPosition){ 24, 221 }, RUNTIME_NPC_ID_QUEST_DUNGEON_EXIT, true);
    TestNationSpecificWarps();
    TestEternalArenaPortalVersion();
    TestQuestDungeonTicketAuthorizesEntryWithoutQuestLink();
    TestHoliaExediumWingRequirement();
    TestIntraDungeonWarpPreservesMercenaryFlag(false);
    TestIntraDungeonWarpPreservesMercenaryFlag(true);
    TestReentrySelectsTheAttachedInstance();
    TestClientGpsFallback();
    TestIdenticalMapRemapAndMismatchRefusal();
    TestUnavailableExitFallsBackToGlobalWarp();
    TestGateWarpUsesClientGpsPoints();
    return 0;
}
