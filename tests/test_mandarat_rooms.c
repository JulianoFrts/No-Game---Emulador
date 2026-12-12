#include "RuntimeLib/Runtime.h"
#include "RuntimeLib/World.h"
#include "RuntimeLib/MandaratLegacy.h"
#include "RuntimeLib/Mob.h"
#include "OptionsFixture.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_species_and_areas(void) {
    assert(RTMandaratLegacyIsDungeon(4378) && RTMandaratLegacyIsDungeon(4383));
    assert(!RTMandaratLegacyIsDungeon(4377) && !RTMandaratLegacyIsDungeon(4384));
    /* Guardiao Madarat: 3818 at Nv.1, 4293 at Nv.6 (mobserver.dat) */
    assert(RTMandaratLegacySpecies(0, 3818) == 3818);
    assert(RTMandaratLegacySpecies(5, 3818) == 4293);
    assert(RTMandaratLegacySpecies(5, 3815) == 4290);

    for (Int32 Total = 20; Total <= 31; Total++) {
        Int32 Waves = RTMandaratLegacyWaveCount(Total);
        Int32 Sum = 0;
        assert(Waves >= 3 && Waves <= 5);
        for (Int32 Wave = 0; Wave < Waves; Wave++) {
            Int32 Count = RTMandaratLegacyWaveSize(Total, Wave);
            assert(Count >= 5 && Count <= 7);
            Sum += Count;
        }
        assert(Sum == Total);
        assert(RTMandaratLegacyWaveSize(Total, Waves) == 0);
    }
    assert(RTMandaratLegacyWaveCount(64) == 2);
    assert(RTMandaratLegacyWaveSize(64, 0) == 32 && RTMandaratLegacyWaveSize(64, 1) == 32);

    assert(RTMandaratLegacyAreaAt(24, 221) == RUNTIME_MANDARAT_AREA_ENTRANCE);
    assert(RTMandaratLegacyAreaAt(125, 221) == RUNTIME_MANDARAT_AREA_START);
    assert(RTMandaratLegacyAreaAt(228, 226) == RUNTIME_MANDARAT_AREA_BOSS);
    /* Warp.enc targets 744..755 fall in rooms 0..11 */
    const int Targets[12][2] = { {205,165}, {96,159}, {25,36}, {151,107}, {87,106}, {91,39},
                                 {151,156}, {219,104}, {30,102}, {151,29}, {31,166}, {207,31} };
    for (int Index = 0; Index < 12; Index++) assert(RTMandaratLegacyAreaAt(Targets[Index][0], Targets[Index][1]) == Index);
    assert(RTMandaratLegacyAreaAt(0, 0) == RUNTIME_MANDARAT_AREA_UNKNOWN);
    printf("test_species_and_areas: PASSED\n");
}

static void clear_encounter(RTRuntimeRef Runtime, RTWorldRef World) {
    for (Int32 Update = 0; Update < 64 && !World->Mandarat.RoomCleared; Update++) {
        World->Mandarat.ExplorationNextSpawnAt = 0;
        RTMandaratLegacyUpdate(Runtime, World);
        for (Int32 Index = World->Mandarat.MobFirst; Index >= 0 && Index <= World->Mandarat.MobLast; Index++) {
            RTMobRef Mob = &World->MobTable.Mobs[Index];
            if (RTMobIsAlive(Mob)) RTMobApplyDamage(Runtime, World, Mob, kEntityNull, Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
        }
    }
    assert(World->Mandarat.RoomCleared);
}

static void test_native_portal_markers_are_in_the_initial_population(void) {
    LoadOptionsFixture("[MandaratLegacy]\nEnabled=1\n");
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    Runtime->MobData[646] = (struct _RTMobData){ .Index = 646, .HP = 1 };
    for (Int32 Grade = 0; Grade < RUNTIME_MANDARAT_LEVEL_COUNT; Grade++) {
        struct _RTWorld World = { .DungeonID = 4378 + Grade, .WorldIndex = 166 + Grade };
        RTMandaratLegacyOnStart(Runtime, &World);
        assert(RTWorldGetMob(Runtime, &World, 958));
        RTWorldUpdate(Runtime, &World);
        RTMobRef Entrance = RTWorldGetMob(Runtime, &World, 1);
        assert(Entrance && Entrance->Spawn.AreaX == 120 && Entrance->Spawn.AreaY == 211);
        RTMobRef HubBlocker = RTWorldGetMob(Runtime, &World, 78);
        assert(HubBlocker && HubBlocker->Spawn.AreaX == 29 && HubBlocker->Spawn.AreaY == 228);
        RTMobRef Return = RTWorldGetMob(Runtime, &World, 115);
        assert(Return && Return->Spawn.AreaX == 19 && Return->Spawn.AreaY == 222);
        RTMobRef HubTrigger = RTWorldGetMob(Runtime, &World, 124);
        assert(HubTrigger && HubTrigger->Spawn.AreaX == 20 && HubTrigger->Spawn.AreaY == 225);
        RTMobRef Guardian = RTWorldGetMob(Runtime, &World, 958);
        assert(Guardian && Guardian->Spawn.AreaX == 227 && Guardian->Spawn.AreaY == 218);
        RTMobRef BossTrigger = RTWorldGetMob(Runtime, &World, 959);
        assert(BossTrigger && BossTrigger->Spawn.AreaX == 226 && BossTrigger->Spawn.AreaY == 218);
        for (Int32 Slot = 112; Slot <= 124; Slot++) {
            RTMobRef Marker = RTWorldGetMob(Runtime, &World, Slot == 124 ? 958 : Slot);
            assert(Marker && RTMobIsAlive(Marker) && Marker->Spawn.MobSpeciesID == 646);
            assert(RTWorldMobIsImmune(Runtime, &World, Marker));
            RTMobApplyDamage(Runtime, &World, Marker, kEntityNull, 1);
            assert(RTMobIsAlive(Marker));
        }
        free(World.MobTable.Mobs);
    }
    RTRuntimeDestroy(Runtime);
}

static void test_circular_room_uses_legacy_guards_at_every_grade(void) {
    LoadOptionsFixture("[MandaratLegacy]\nEnabled=1\nExploreMobsMin=12\nExploreMobsMax=12\n");
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    for (Int32 Species = 3766; Species <= 4335; Species++) {
        Runtime->MobData[Species].Index = Species;
        Runtime->MobData[Species].HP = 1000;
    }
    static struct _RTCharacter Character;
    Character.Info.Position.X = 24;
    Character.Info.Position.Y = 221;

    for (Int32 Grade = 0; Grade < RUNTIME_MANDARAT_LEVEL_COUNT; Grade++) {
        struct _RTWorld World = { 0 };
        World.DungeonID = RUNTIME_MANDARAT_FIRST_DUNGEON + Grade;
        World.WorldIndex = 166 + Grade;
        World.Seed = 12345 + Grade;
        World.Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(*World.Tiles));
        assert(World.Tiles);
        RTMandaratLegacyOnStart(Runtime, &World);
        Int32 X = 0, Y = 0;
        Timestamp BeforeWarp = GetMonotonicMilliseconds();
        assert(RTMandaratLegacyResolveWarp(Runtime, &World, &Character, &X, &Y));
        Timestamp AfterWarp = GetMonotonicMilliseconds();
        assert(World.Mandarat.ExplorationNextSpawnAt >= BeforeWarp + 80);
        assert(World.Mandarat.ExplorationNextSpawnAt <= AfterWarp + 150);
        clear_encounter(Runtime, &World);

        Int32 FirstSpecies = 3786 + 95 * Grade;
        Int32 Counts[2] = { 0 };
        assert(World.Mandarat.MobLast - World.Mandarat.MobFirst + 1 == 12);
        for (Int32 Index = World.Mandarat.MobFirst; Index <= World.Mandarat.MobLast; Index++) {
            Int32 Variant = World.MobTable.Mobs[Index].Spawn.MobSpeciesID - FirstSpecies;
            assert(Variant >= 0 && Variant < 2);
            Counts[Variant]++;
        }
        assert(Counts[0] == 6 && Counts[1] == 6);
        free(World.MobTable.Mobs);
        free(World.Tiles);
    }
    RTRuntimeDestroy(Runtime);
}

static void test_exploration_and_reward_cycle(void) {
    LoadOptionsFixture("[MandaratLegacy]\nEnabled=1\nExploreMobsMin=5\nExploreMobsMax=5\nRewardMobsMin=3\nRewardMobsMax=3\nSpecialBossPercent=0\nBossRoomAdds=0\n");
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    for (Int32 Species = 3766; Species <= 3860; Species++) {
        Runtime->MobData[Species].Index = Species;
        Runtime->MobData[Species].Level = 180;
        Runtime->MobData[Species].HP = 1000;
        Runtime->MobData[Species].MoveSpeed = 1.0f;
        Runtime->MobData[Species].CanMove = 0;
        Runtime->MobData[Species].CanAttack = 1;
    }
    static struct _RTWorld World;
    static struct _RTCharacter Character;
    memset(&World, 0, sizeof(World));
    World.DungeonID = 4378;
    World.Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    assert(World.Tiles);
    Runtime->MobData[1177].Index = 1177;
    Runtime->MobData[1177].HP = 1;
    RTMobRef Chest = RTMobTableAppend(&World.MobTable);
    Chest->ID = (RTEntity){ .EntityIndex = 1, .EntityType = RUNTIME_ENTITY_TYPE_MOB };
    Chest->Spawn.MobSpeciesID = 1177;
    Chest->Data = &Runtime->MobData[1177];
    Chest->IsDead = true;
    Runtime->MobData[3815].HP = 50000000;
    RTMandaratLegacyOnStart(Runtime, &World);
    assert(World.MobTable.Mobs[World.Mandarat.ChestMobIndex].ID.EntityIndex == 957);
    Int32 X = 0, Y = 0;

    /* Ticket entrance remains empty until the internal portal sends the character to the hub. */
    Character.Info.Position.X = 24; Character.Info.Position.Y = 221;
    assert(RTMandaratLegacyResolveWarp(Runtime, &World, &Character, &X, &Y));
    assert(X == 125 && Y == 221);
    assert(World.Mandarat.CurrentRoom == RUNTIME_MANDARAT_AREA_START);
    assert(World.Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_EXPLORATION);
    UInt32 Visited = 0;
    UInt32 VisitedThemes = 0;
    for (Int32 Round = 1; Round <= RUNTIME_MANDARAT_EXPLORATIONS; Round++) {
        Character.Info.Position.X = X; Character.Info.Position.Y = Y;
        assert(World.Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_EXPLORATION);
        assert(!RTMandaratLegacyResolveWarp(Runtime, &World, &Character, &X, &Y));
        Int32 BeforeExploration = World.MobTable.Count;
        clear_encounter(Runtime, &World);
        assert(World.Mandarat.MobLast - BeforeExploration + 1 == 5);
        assert(World.Mandarat.ExplorationsCleared == Round);
        Int32 BeforeReward = World.MobTable.Count;
        assert(RTMandaratLegacyResolveWarp(Runtime, &World, &Character, &X, &Y));
        if (Round == RUNTIME_MANDARAT_EXPLORATIONS) break;

        Int32 RewardRoom = RTMandaratLegacyAreaAt(X, Y);
        assert(World.Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_REWARD);
        assert(RewardRoom >= 0 && RewardRoom < RUNTIME_MANDARAT_ROOM_COUNT);
        assert(!(Visited & (1u << RewardRoom)));
        Visited |= 1u << RewardRoom;
        Int32 Theme = World.Mandarat.Theme;
        const Int32 ExpectedInitial[9] = { 3, 3, 3, 56, 3, 39, 1, 60, 1 };
        assert(Theme >= 0 && Theme < 9);
        assert(!(VisitedThemes & (1u << Theme)));
        VisitedThemes |= 1u << Theme;
        assert(World.MobTable.Count - BeforeReward == ExpectedInitial[Theme]);
        for (Int32 Index = BeforeReward; Index < World.MobTable.Count; Index++) {
            Int32 Species = World.MobTable.Mobs[Index].Spawn.MobSpeciesID;
            assert(Species != 3786 && Species != 3787);
        }
        Character.Info.Position.X = X; Character.Info.Position.Y = Y;
        assert(!RTMandaratLegacyResolveWarp(Runtime, &World, &Character, &X, &Y));
        RTMandaratLegacyUpdate(Runtime, &World);
        assert(Theme == 8 || !World.Mandarat.RewardLeadersSpawned);
        clear_encounter(Runtime, &World);
        const Int32 ExpectedLeaders[] = { 3784, 3767, 3783, 3777, 3848, 3806, 3789, 0, 3811 };
        Int32 Leader = ExpectedLeaders[Theme];
        if (Theme == 6) {
            assert(World.Mandarat.RewardLeadersSpawned && World.Mandarat.MobLast - BeforeReward + 1 == 50);
            assert(World.MobTable.Mobs[BeforeReward + 1].Spawn.MobSpeciesID == 3789);
        } else if (Theme == 8) {
            assert(World.Mandarat.RewardLeadersSpawned && World.Mandarat.MobLast - BeforeReward + 1 == 1);
            assert(World.MobTable.Mobs[BeforeReward].Spawn.MobSpeciesID == 3811);
        } else {
            assert(World.Mandarat.RewardLeadersSpawned &&
                World.Mandarat.MobLast - BeforeReward + 1 == ExpectedInitial[Theme] + (Leader != 0));
            if (Leader) {
                Int32 Species = World.MobTable.Mobs[World.Mandarat.MobLast].Spawn.MobSpeciesID;
                assert(Species == Leader || (Theme == 4 && Species == 3849) || (Theme == 5 && Species == 3810));
            }
        }
        assert(World.Mandarat.RewardsCleared == Round);
        assert(RTMandaratLegacyResolveWarp(Runtime, &World, &Character, &X, &Y));
        assert(X == 125 && Y == 221);
    }
    assert(World.Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_BOSS);
    assert(World.Mandarat.RewardsCleared == 5 && X == 228 && Y == 226);

    Character.Info.Position.X = 228; Character.Info.Position.Y = 226;
    assert(!RTMandaratLegacyResolveWarp(Runtime, &World, &Character, &X, &Y));
    RTMobRef Boss = &World.MobTable.Mobs[World.Mandarat.BossMobIndex];
    Chest = &World.MobTable.Mobs[World.Mandarat.ChestMobIndex];
    assert(Boss->HPTriggerThreshold == 15000000 && !RTMobIsAlive(Chest));
    Boss->IsSpawned = false;
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(!World.Mandarat.BossKilled && !RTMobIsAlive(Chest));
    Boss->IsSpawned = true;
    RTMobApplyDamage(Runtime, &World, Boss, kEntityNull, Boss->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(World.Mandarat.BossKilled && RTMobIsAlive(Chest));
    free(World.MobTable.Mobs);
    free(World.Tiles);
    RTRuntimeDestroy(Runtime);
    printf("test_exploration_and_reward_cycle: PASSED\n");
}

static void test_parti_chest_requires_a_defeated_leader_and_a_pool(void) {
    LoadOptionsFixture("[MandaratLegacy]\nEnabled=1\n");
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    Runtime->MobData[3855] = (struct _RTMobData){ .Index = 3855, .HP = 3, .IsLootChest = true };
    Runtime->DungeonDataCount = 1;
    RTDungeonDataRef Dungeon = &Runtime->DungeonData[0];
    Dungeon->DungeonID = 4378;
    Dungeon->DropItems = calloc(1, sizeof(*Dungeon->DropItems));
    assert(Dungeon->DropItems);
    Dungeon->DropItemCount = 1;
    Dungeon->DropItems[0].MobSpeciesID = 3855;
    Dungeon->DropItems[0].Item.DropRate = INT32_MAX;

    struct _RTWorld World = { .DungeonID = 4378, .WorldIndex = 166 };
    World.Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(*World.Tiles));
    assert(World.Tiles);
    RTMandaratLegacyOnStart(Runtime, &World);
    World.Mandarat.RoomKind = RUNTIME_MANDARAT_ROOM_REWARD;
    World.Mandarat.CurrentRoom = 1;
    World.Mandarat.Theme = 1;
    World.Mandarat.RewardLeadersSpawned = true;
    World.Mandarat.MobFirst = 0;
    World.Mandarat.MobLast = 0;
    RTMobRef Leader = RTMobTableAppend(&World.MobTable);
    Leader->Spawn.MobSpeciesID = 3767;
    Leader->Movement.PositionCurrent.X = 96;
    Leader->Movement.PositionCurrent.Y = 159;
    Leader->IsDead = true;
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(World.MobTable.Count == 1);

    World.Mandarat.RoomCleared = false;
    Leader->IsKilled = true;
    Dungeon->DropItems[0].MobSpeciesID = 1177;
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(World.MobTable.Count == 1);

    World.Mandarat.RoomCleared = false;
    Dungeon->DropItems[0].MobSpeciesID = 3855;
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(!World.Mandarat.RoomCleared && World.MobTable.Count == 2);
    RTMobRef Chest = &World.MobTable.Mobs[1];
    assert(Chest->Spawn.MobSpeciesID == 3855 && RTMobIsAlive(Chest));
    assert(Chest->Spawn.AreaX == 96 && Chest->Spawn.AreaY == 159);
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(!World.Mandarat.RoomCleared && World.MobTable.Count == 2);
    Chest->IsSpawned = false;
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(!World.Mandarat.RoomCleared);
    Chest->IsSpawned = true;
    RTMobApplyDamage(Runtime, &World, Chest, kEntityNull, Chest->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(!World.Mandarat.RoomCleared);
    RTMobUpdate(Runtime, &World, Chest);
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(World.Mandarat.RoomCleared && World.MobTable.Count == 2);
    free(World.MobTable.Mobs);
    free(World.Tiles);
    RTRuntimeDestroy(Runtime);
}

static void test_explorer_acquires_a_nearby_player_without_being_hit(void) {
    LoadOptionsFixture("[MandaratLegacy]\nEnabled=1\nSpecialBossPercent=0\n");
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    Runtime->MobData[4258] = (struct _RTMobData){
        .Index = 4258, .Level = 215, .HP = 1277931, .FindCount = 1111222272,
        .AlertRange = 15, .AggressiveType = 1, .CanAttack = true, .AttackRate = 100,
        .DefaultSkill = { .PhysicalAttackMin = 20, .PhysicalAttackMax = 20, .Distance = 16, .Interval = 2990 }
    };
    struct _RTWorld World = { .DungeonID = 4383, .WorldIndex = 171 };
    World.Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(*World.Tiles));
    assert(World.Tiles);
    RTMandaratLegacyOnStart(Runtime, &World);
    World.Mandarat.RoomKind = RUNTIME_MANDARAT_ROOM_REWARD;
    World.Mandarat.CurrentRoom = 5;
    World.Mandarat.Theme = 2;

    RTCharacterRef Character = RTRuntimeCreateCharacter(Runtime);
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 215;
    Character->Info.Position.WorldID = 171;
    Character->Movement.PositionCurrent = (RTPosition){ 91, 39 };
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 100;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 100;
    World.Characters[World.CharacterCount++] = Character->ID;

    RTMandaratLegacyUpdate(Runtime, &World);
    assert(World.Mandarat.RewardLeadersSpawned && World.MobTable.Count == 1);
    RTMobRef Leader = &World.MobTable.Mobs[0];
    RTMobUpdate(Runtime, &World, Leader);
    assert(Leader->Aggro.Count == 1 && Leader->Aggro.Entities[0].Serial == Character->ID.Serial);
    RTMobUpdate(Runtime, &World, Leader);
    assert(Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] < 100);

    free(World.MobTable.Mobs);
    free(World.Tiles);
    RTRuntimeDestroy(Runtime);
}

static void test_reward_chest_appears_before_the_special_boss_dies(Int32 Theme, Int32 BaseLeader, Int32 BaseChest) {
    LoadOptionsFixture("[MandaratLegacy]\nEnabled=1\n");
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    Runtime->DungeonDataCount = 1;
    static struct _RTMobData MarkerData = { .Index = 646, .HP = 1 };
    RTDungeonDataRef Dungeon = &Runtime->DungeonData[0];
    Dungeon->DropItems = calloc(1, sizeof(*Dungeon->DropItems));
    assert(Dungeon->DropItems);
    Dungeon->DropItemCount = 1;
    Dungeon->DropItems[0].Item.DropRate = INT32_MAX;

    for (Int32 Grade = 0; Grade < RUNTIME_MANDARAT_LEVEL_COUNT; Grade++) {
        Int32 Species = BaseChest + 95 * Grade;
        Runtime->MobData[Species] = (struct _RTMobData){ .Index = Species, .HP = 3, .IsLootChest = true };
        Dungeon->DungeonID = 4378 + Grade;
        Dungeon->DropItems[0].MobSpeciesID = Species;
        struct _RTWorld World = { .DungeonID = 4378 + Grade, .WorldIndex = 166 + Grade };
        World.Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(*World.Tiles));
        assert(World.Tiles);
        RTMandaratLegacyOnStart(Runtime, &World);
        World.Mandarat.RoomKind = RUNTIME_MANDARAT_ROOM_REWARD;
        World.Mandarat.CurrentRoom = 5;
        World.Mandarat.Theme = Theme;
        World.Mandarat.RewardLeadersSpawned = true;
        World.Mandarat.MobFirst = 0;
        World.Mandarat.MobLast = 2;
        World.Mandarat.PortalEntityIndex = 117;

        RTMobRef Marker = RTMobTableAppend(&World.MobTable);
        Marker->ID = (RTEntity){ .WorldIndex = World.WorldIndex, .EntityType = RUNTIME_ENTITY_TYPE_MOB, .EntityIndex = 117 };
        Marker->Data = &MarkerData;
        Marker->Spawn.MobSpeciesID = 646;
        Marker->IsSpawned = true;
        Marker->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 1;
        RTMobRef Leader = RTMobTableAppend(&World.MobTable);
        Leader->Spawn.MobSpeciesID = BaseLeader + 95 * Grade;
        Leader->Movement.PositionCurrent = (RTPosition){ 91, 39 };
        Leader->IsDead = true;
        RTMobRef Special = RTMobTableAppend(&World.MobTable);
        Special->IsSpawned = true;
        Special->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 100;
        RTMandaratLegacyUpdate(Runtime, &World);
        assert(World.MobTable.Count == 3);
        World.MobTable.Mobs[1].IsKilled = true;
        RTMandaratLegacyUpdate(Runtime, &World);
        assert(!World.Mandarat.RoomCleared && World.MobTable.Count == 4);
        assert(World.MobTable.Mobs[3].Spawn.MobSpeciesID == Species && RTMobIsAlive(&World.MobTable.Mobs[3]));
        assert(World.MobTable.Mobs[3].Spawn.AreaX == 91 && World.MobTable.Mobs[3].Spawn.AreaY == 39);
        RTMandaratLegacyUpdate(Runtime, &World);
        assert(World.MobTable.Count == 4);
        if (Grade % 2) {
            RTMobApplyDamage(Runtime, &World, &World.MobTable.Mobs[3], kEntityNull, 3);
            RTMobUpdate(Runtime, &World, &World.MobTable.Mobs[3]);
        } else {
            RTMobApplyDamage(Runtime, &World, &World.MobTable.Mobs[2], kEntityNull, 100);
        }
        RTMandaratLegacyUpdate(Runtime, &World);
        assert(!World.Mandarat.RoomCleared && World.MobTable.Count == 4);
        if (Grade % 2) {
            RTMobApplyDamage(Runtime, &World, &World.MobTable.Mobs[2], kEntityNull, 100);
        } else {
            RTMobApplyDamage(Runtime, &World, &World.MobTable.Mobs[3], kEntityNull, 3);
            RTMobUpdate(Runtime, &World, &World.MobTable.Mobs[3]);
        }
        RTMandaratLegacyUpdate(Runtime, &World);
        assert(World.Mandarat.RoomCleared && World.MobTable.Count == 4);
        assert(World.MobTable.Mobs[0].IsKilled && !World.MobTable.Mobs[0].IsSpawned);
        free(World.MobTable.Mobs);
        free(World.Tiles);
    }
    RTRuntimeDestroy(Runtime);
}

static void test_exploration_waves_and_reserved_entity_ids(void) {
    LoadOptionsFixture("[MandaratLegacy]\nEnabled=1\nExploreMobsMin=20\nExploreMobsMax=35\nMiniBossMin=1\nMiniBossMax=1\nRewardMobsMin=15\nRewardMobsMax=25\nSpecialBossPercent=20\nBossRoomAdds=0\n");
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    for (Int32 Species = 3766; Species <= 3860; Species++) {
        Runtime->MobData[Species].Index = Species;
        Runtime->MobData[Species].Level = 180;
        Runtime->MobData[Species].HP = 1000;
        Runtime->MobData[Species].MoveSpeed = 1.0f;
        Runtime->MobData[Species].CanMove = 0;
        Runtime->MobData[Species].CanAttack = 1;
    }
    struct _RTWorld World = { 0 };
    World.WorldIndex = 166;
    World.Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World.DungeonID = 4378;
    World.Seed = 12345;
    World.Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    World.MobTable.Count = 8;
    World.MobTable.Capacity = 8;
    World.MobTable.Mobs = calloc(World.MobTable.Count, sizeof(struct _RTMob));
    assert(World.Tiles && World.MobTable.Mobs);
    for (Int32 Index = 0; Index < World.MobTable.Count; Index++) {
        World.MobTable.Mobs[Index].ID.EntityIndex = Index + 1;
        World.MobTable.Mobs[Index].ID.WorldIndex = World.WorldIndex;
        World.MobTable.Mobs[Index].ID.EntityType = RUNTIME_ENTITY_TYPE_MOB;
        World.MobTable.Mobs[Index].IsDead = true;
    }
    /* A template entity can already own the next otherwise available combat slot. */
    World.MobTable.Mobs[0].ID.EntityIndex = 136;
    World.Mandarat.Enabled = true;
    World.Mandarat.Level = 0;
    World.Mandarat.CurrentRoom = RUNTIME_MANDARAT_AREA_START;
    World.Mandarat.RoomKind = RUNTIME_MANDARAT_ROOM_EXPLORATION;
    World.Mandarat.Theme = 1;
    World.Mandarat.ExplorationTotalMobs = 12; /* test fixture: two balanced waves of six */
    World.Mandarat.ExplorationSpawnedMobs = 6;
    World.Mandarat.ExplorationWaveCount = 2;
    World.Mandarat.ExplorationWaveIndex = 1;
    World.Mandarat.MobFirst = 2;
    World.Mandarat.MobLast = 7;

    /* Dead first wave schedules the next 6-mob wave, then each mob appears on a timer. */
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(World.Mandarat.ExplorationWaveSpawnRemaining == 6);
    for (Int32 Tile = 0; Tile < RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE; Tile++) {
        World.Tiles[Tile] = RUNTIME_WORLD_TILE_WALL;
    }
    World.Mandarat.ExplorationNextSpawnAt = 0;
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(World.Mandarat.ExplorationWaveSpawnRemaining == 6);
    assert(World.MobTable.Count == 8);
    memset(World.Tiles, 0, RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE * sizeof(*World.Tiles));
    for (Int32 Spawn = 0; Spawn < 6; Spawn++) {
        if (Spawn == 5) World.Mandarat.NextCombatEntityIndex = 419;
        World.Mandarat.ExplorationNextSpawnAt = 0;
        RTMandaratLegacyUpdate(Runtime, &World);
        RTMobRef Mob = &World.MobTable.Mobs[8 + Spawn];
        assert(Mob->ID.EntityIndex == (Spawn == 5 ? 422 : 137 + Spawn));
        assert(RTWorldGetMobByID(Runtime, &World, Mob->ID) == Mob);
        assert(RTMobIsAlive(Mob));
        assert(Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 1000);
    }
    assert(World.Mandarat.ExplorationSpawnedMobs == 12);
    assert(World.Mandarat.ExplorationWaveIndex == 2);
    assert(World.Mandarat.MobFirst == 2 && World.Mandarat.MobLast == 13);
    assert(!World.Mandarat.RoomCleared);

    for (Int32 Index = 2; Index <= World.Mandarat.MobLast; Index++) {
        World.MobTable.Mobs[Index].IsSpawned = false;
        World.MobTable.Mobs[Index].IsDead = true;
        World.MobTable.Mobs[Index].Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 0;
    }
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(World.Mandarat.RoomCleared && World.Mandarat.ExplorationsCleared == 1);
    Int32 VisSlot = 2 + World.Mandarat.PendingRewardRoom;
    assert(World.MobTable.Count == (VisSlot <= 8 ? 14 : 15));
    assert(RTWorldGetMob(Runtime, &World, VisSlot)->Spawn.MobSpeciesID == 3766);
    assert(World.Mandarat.MobLast == 13);

    free(World.MobTable.Mobs);
    free(World.Tiles);
    RTRuntimeDestroy(Runtime);
    printf("test_exploration_waves_and_reserved_entity_ids: PASSED\n");
}

static void test_template_decoration_disabled_at_every_level(void) {
    LoadOptionsFixture("[MandaratLegacy]\nEnabled=1\n");
    struct _RTWorld World = { 0 };
    struct _RTMob Mobs[2] = { 0 };
    World.MobTable.Mobs = Mobs;
    World.MobTable.Count = 2;
    Mobs[0].Spawn.MobSpeciesID = 1177;
    Mobs[1].Spawn.MobSpeciesID = 3766;

    for (Int32 Grade = 0; Grade < RUNTIME_MANDARAT_LEVEL_COUNT; Grade++) {
        World.DungeonID = RUNTIME_MANDARAT_FIRST_DUNGEON + Grade;
        Mobs[0].Spawn.SpawnDefault = true;
        Mobs[1].Spawn.SpawnDefault = true;
        RTMandaratLegacyOnStart(NULL, &World);
        assert(World.Mandarat.ChestMobIndex == 0);
        assert(!Mobs[0].Spawn.SpawnDefault && !Mobs[1].Spawn.SpawnDefault);
    }
}

static void test_official_hub_64_burst_and_dual_portals(void) {
    LoadOptionsFixture("[MandaratLegacy]\nEnabled=1\nExploreMobsMin=64\nExploreMobsMax=64\nBossRoomAdds=0\n");
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    for (Int32 Species = 3766; Species <= 4335; Species++) {
        Runtime->MobData[Species].Index = Species;
        Runtime->MobData[Species].HP = 1000;
        Runtime->MobData[Species].Level = 190;
    }
    Runtime->MobData[646] = (struct _RTMobData){ .Index = 646, .HP = 1 };
    struct _RTWorld World = { .DungeonID = 4379, .WorldIndex = 167, .Seed = 777 };
    World.Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(*World.Tiles));
    assert(World.Tiles);

    RTCharacterRef Character = RTRuntimeCreateCharacter(Runtime);
    Character->Info.Position.WorldID = 167;
    Character->Info.Position.X = 24;
    Character->Info.Position.Y = 221;
    World.Characters[World.CharacterCount++] = Character->ID;

    RTMandaratLegacyOnStart(Runtime, &World);
    RTWorldUpdate(Runtime, &World);

    /* Initial markers: 1, 78..89, 112..123, 124..135, 958, 959 must be alive sp=646. */
    assert(RTWorldGetMob(Runtime, &World, 1) && RTMobIsAlive(RTWorldGetMob(Runtime, &World, 1)));
    assert(RTWorldGetMob(Runtime, &World, 78) && RTMobIsAlive(RTWorldGetMob(Runtime, &World, 78)));
    assert(RTWorldGetMob(Runtime, &World, 124) && RTMobIsAlive(RTWorldGetMob(Runtime, &World, 124)));
    assert(RTWorldGetMob(Runtime, &World, 959) && RTMobIsAlive(RTWorldGetMob(Runtime, &World, 959)));

    /* Trigger C2S 321 cannot despawn blockers (78, 112, 958), only triggers (1, 124, 959). */
    RTMandaratLegacyOnTriggerEntity(Runtime, &World, RTWorldGetMob(Runtime, &World, 78)->ID);
    assert(RTMobIsAlive(RTWorldGetMob(Runtime, &World, 78)));
    RTMandaratLegacyOnTriggerEntity(Runtime, &World, RTWorldGetMob(Runtime, &World, 1)->ID);
    assert(!RTMobIsAlive(RTWorldGetMob(Runtime, &World, 1)));

    assert(RTMandaratLegacyPortalWarpOffset(&World, Character, 2) == 1);
    Int32 X = 0, Y = 0;
    assert(RTMandaratLegacyResolveWarp(Runtime, &World, Character, &X, &Y));
    Character->Info.Position.X = X;
    Character->Info.Position.Y = Y;

    /* Hub round 1: 64 mobs in 2 waves of 32 spawned in 4-mob pulses occupying slots 14..77. */
    clear_encounter(Runtime, &World);
    assert(World.Mandarat.ExplorationsCleared == 1);
    assert(World.Mandarat.MobLast - World.Mandarat.MobFirst + 1 == 64);
    for (Int32 Slot = 14; Slot <= 77; Slot++) {
        RTMobRef Mob = RTWorldGetMob(Runtime, &World, Slot);
        assert(Mob && (Mob->Spawn.MobSpeciesID == 3881 || Mob->Spawn.MobSpeciesID == 3882));
    }
    Int32 Pending = World.Mandarat.PendingRewardRoom;
    assert(Pending >= 0 && Pending < RUNTIME_MANDARAT_ROOM_COUNT);
    assert(!RTMobIsAlive(RTWorldGetMob(Runtime, &World, 78 + Pending)));
    RTMobRef HubVisual = RTWorldGetMob(Runtime, &World, 2 + Pending);
    assert(HubVisual && RTMobIsAlive(HubVisual) && HubVisual->Spawn.MobSpeciesID == 3861);
    assert(RTMandaratLegacyPortalWarpOffset(&World, Character, 4 + 2 * Pending) == 2 + Pending);

    /* Warp into reward room and clear it -> hub visual 2+R despawns, 78+R respawns, 100+R spawns, both NPC 39 and 27+R warp. */
    assert(RTMandaratLegacyResolveWarp(Runtime, &World, Character, &X, &Y));
    Character->Info.Position.X = X;
    Character->Info.Position.Y = Y;
    clear_encounter(Runtime, &World);
    assert(!RTMobIsAlive(RTWorldGetMob(Runtime, &World, 112 + Pending)));
    assert(!RTMobIsAlive(RTWorldGetMob(Runtime, &World, 2 + Pending)));
    assert(RTMobIsAlive(RTWorldGetMob(Runtime, &World, 78 + Pending)));
    RTMobRef RetVisual = RTWorldGetMob(Runtime, &World, 100 + Pending);
    assert(RetVisual && RTMobIsAlive(RetVisual) && RetVisual->Spawn.MobSpeciesID == 3861);
    assert(RTMandaratLegacyPortalWarpOffset(&World, Character, 39) == 14);
    assert(RTMandaratLegacyPortalWarpOffset(&World, Character, 27 + Pending) == 14);

    /* Return to Hub Round 2: return visual 100+R despawns, all hub blockers 78..89 & 958 are locked, slots 14..77 are reused. */
    assert(RTMandaratLegacyResolveWarp(Runtime, &World, Character, &X, &Y));
    assert(!RTMobIsAlive(RTWorldGetMob(Runtime, &World, 100 + Pending)));
    for (Int32 Slot = 78; Slot <= 89; Slot++) {
        assert(RTMobIsAlive(RTWorldGetMob(Runtime, &World, Slot)));
    }
    assert(RTMobIsAlive(RTWorldGetMob(Runtime, &World, 958)));
    Character->Info.Position.X = X;
    Character->Info.Position.Y = Y;
    Int32 CountBeforeRound2 = World.MobTable.Count;
    clear_encounter(Runtime, &World);
    assert(World.Mandarat.ExplorationsCleared == 2);
    assert(World.MobTable.Count == CountBeforeRound2 + 1);
    Int32 Pending2 = World.Mandarat.PendingRewardRoom;
    assert(Pending2 >= 0 && Pending2 != Pending);
    assert(!RTMobIsAlive(RTWorldGetMob(Runtime, &World, 2 + Pending)));
    assert(RTMobIsAlive(RTWorldGetMob(Runtime, &World, 2 + Pending2)));
    for (Int32 Slot = 78; Slot <= 89; Slot++) {
        assert(RTMobIsAlive(RTWorldGetMob(Runtime, &World, Slot)) == (Slot != 78 + Pending2));
    }

    /* Simulate Exploration 6 / Rewards 5 clear -> golden portal 944 (sp=3897 at 124,234), 958 cleared, previous hub visual despawned. */
    World.Mandarat.RoomCleared = false;
    World.Mandarat.ExplorationsCleared = 5;
    World.Mandarat.RewardsCleared = 5;
    World.Mandarat.RoomKind = RUNTIME_MANDARAT_ROOM_EXPLORATION;
    World.Mandarat.CurrentRoom = RUNTIME_MANDARAT_AREA_START;
    for (Int32 Index = World.Mandarat.MobFirst; Index <= World.Mandarat.MobLast; Index++) {
        World.MobTable.Mobs[Index].IsKilled = true;
        World.MobTable.Mobs[Index].IsSpawned = false;
        World.MobTable.Mobs[Index].IsDead = true;
    }
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(World.Mandarat.RoomCleared && World.Mandarat.ExplorationsCleared == 6);
    assert(!RTMobIsAlive(RTWorldGetMob(Runtime, &World, 2 + Pending2)));
    assert(!RTMobIsAlive(RTWorldGetMob(Runtime, &World, 958)));
    RTMobRef Golden = RTWorldGetMob(Runtime, &World, 944);
    assert(Golden && RTMobIsAlive(Golden) && Golden->Spawn.MobSpeciesID == 3897);
    assert(Golden->Spawn.AreaX == 124 && Golden->Spawn.AreaY == 234);
    assert(RTMandaratLegacyPortalWarpOffset(&World, Character, 40) == 15);
    assert(RTMandaratLegacyPortalWarpOffset(&World, Character, 41) == 15);

    free(World.MobTable.Mobs);
    free(World.Tiles);
    RTRuntimeDestroy(Runtime);
    printf("test_official_hub_64_burst_and_dual_portals: PASSED\n");
}

static void test_gold_mazel_priest_traps_and_boss_hazards(void) {
    LoadOptionsFixture("[MandaratLegacy]\nEnabled=1\nExploreMobsMin=64\nExploreMobsMax=64\nBossRoomAdds=0\nSpecialBossPercent=0\n");
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    for (Int32 Species = 3766; Species <= 4335; Species++) {
        Runtime->MobData[Species].Index = Species;
        Runtime->MobData[Species].HP = 1000;
        Runtime->MobData[Species].Level = 195;
    }
    Runtime->MobData[3854].HP = 700000;
    Runtime->MobData[3948].HP = 924000;
    Runtime->MobData[3910].HP = 1444132;
    Runtime->MobData[646] = (struct _RTMobData){ .Index = 646, .HP = 1 };

    struct _RTWorld World = { .DungeonID = 4379, .WorldIndex = 167, .Seed = 1 };
    World.Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(*World.Tiles));
    assert(World.Tiles);

    RTCharacterRef Character = RTRuntimeCreateCharacter(Runtime);
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 200;
    Character->Info.Position.WorldID = 167;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 10000;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 10000;
    World.Characters[World.CharacterCount++] = Character->ID;

    RTMandaratLegacyOnStart(Runtime, &World);

    /* 1) Boss room: single 3910 (3815+95) and fixed 3854 bomb wave with AoE detonation damage. */
    World.Mandarat.ExplorationsCleared = 6;
    World.Mandarat.RewardsCleared = 5;
    World.Mandarat.BossKilled = false;
    Int32 BX = 0, BY = 0;
    World.Mandarat.RoomKind = RUNTIME_MANDARAT_ROOM_EXPLORATION;
    World.Mandarat.CurrentRoom = RUNTIME_MANDARAT_AREA_START;
    World.Mandarat.RoomCleared = true;
    Character->Info.Position.X = 125;
    Character->Info.Position.Y = 221;
    assert(RTMandaratLegacyResolveWarp(Runtime, &World, Character, &BX, &BY));
    assert(World.Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_BOSS);
    assert(World.Mandarat.MobLast - World.Mandarat.MobFirst + 1 == 1);
    RTMobRef Boss = &World.MobTable.Mobs[World.Mandarat.BossMobIndex];
    assert(Boss->Spawn.MobSpeciesID == 3910);

    World.Mandarat.NextHazardWaveAt = GetMonotonicMilliseconds() - 1;
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(World.Mandarat.HazardCount == 5);
    assert(World.MobTable.Mobs[World.Mandarat.Hazards[0].MobIndex].Spawn.MobSpeciesID == 3854);
    assert(RTMandaratLegacyIsHazardMob(&World, &World.MobTable.Mobs[World.Mandarat.Hazards[0].MobIndex]));
    Character->Movement.PositionCurrent.X = World.Mandarat.Hazards[0].X;
    Character->Movement.PositionCurrent.Y = World.Mandarat.Hazards[0].Y;
    World.Mandarat.Hazards[0].DetonateAt = GetMonotonicMilliseconds() - 1;
    Int32 BombIdx = World.Mandarat.Hazards[0].MobIndex;
    assert(RTWorldMobIsImmune(Runtime, &World, &World.MobTable.Mobs[BombIdx]));
    assert(!RTWorldMobIsImmune(Runtime, &World, Boss));
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] < 10000);
    assert(World.Mandarat.HazardCount == 4);
    assert(!RTMobIsAlive(&World.MobTable.Mobs[BombIdx]));
    RTMobApplyDamage(Runtime, &World, Boss, kEntityNull, Boss->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(World.Mandarat.BossKilled && World.Mandarat.HazardCount == 0);

    /* 2) Mazel room (Theme 8): 3906 (3811+95) + 3948 (3853+95) meteor wave. */
    World.Mandarat.BossKilled = false;
    World.Mandarat.RoomCleared = false;
    World.Mandarat.RoomKind = RUNTIME_MANDARAT_ROOM_REWARD;
    World.Mandarat.CurrentRoom = 11;
    World.Mandarat.Theme = 8;
    World.Mandarat.MobFirst = World.MobTable.Count;
    RTMobRef Mazel = RTMobTableAppend(&World.MobTable);
    Mazel->ID = (RTEntity){ .WorldIndex = 167, .EntityType = RUNTIME_ENTITY_TYPE_MOB, .EntityIndex = 942 };
    Mazel->Spawn.MobSpeciesID = 3906;
    Mazel->Data = &Runtime->MobData[3906];
    Mazel->IsDead = true;
    RTWorldSpawnMob(Runtime, &World, Mazel);
    World.Mandarat.MobLast = World.MobTable.Count - 1;
    World.Mandarat.RewardLeadersSpawned = true;
    World.Mandarat.NextHazardWaveAt = GetMonotonicMilliseconds() - 1;
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(World.Mandarat.HazardCount == 6);
    assert(World.MobTable.Mobs[World.Mandarat.Hazards[0].MobIndex].Spawn.MobSpeciesID == 3948);
    assert(RTWorldMobIsImmune(Runtime, &World, &World.MobTable.Mobs[World.Mandarat.Hazards[0].MobIndex]));

    /* 3) Gold Room mob helper check at Grade 1 (3883, 3884, 3885) */
    World.Mandarat.Theme = 6;
    RTMobRef GoldMob = RTMobTableAppend(&World.MobTable);
    GoldMob->Spawn.MobSpeciesID = 3883;
    assert(RTMandaratLegacyIsGoldRoomMob(&World, GoldMob));
    GoldMob->Spawn.MobSpeciesID = 3884;
    assert(RTMandaratLegacyIsGoldRoomMob(&World, GoldMob));
    GoldMob->Spawn.MobSpeciesID = 3885;
    assert(RTMandaratLegacyIsGoldRoomMob(&World, GoldMob));
    GoldMob->Spawn.MobSpeciesID = 3909;
    assert(!RTMandaratLegacyIsGoldRoomMob(&World, GoldMob));

    /* 4) Priest room (Theme 5): traps 3902 (3807+95) spawn on leader death and do not block clear. */
    World.Mandarat.RoomCleared = false;
    World.Mandarat.Theme = 5;
    World.Mandarat.RewardLeadersSpawned = true;
    World.Mandarat.PoisonTrapsSpawned = false;
    World.Mandarat.HazardCount = 0;
    World.Mandarat.MobFirst = World.MobTable.Count;
    RTMobRef PriestLeader = RTMobTableAppend(&World.MobTable);
    PriestLeader->ID = (RTEntity){ .WorldIndex = 167, .EntityType = RUNTIME_ENTITY_TYPE_MOB, .EntityIndex = 802 };
    PriestLeader->Spawn.MobSpeciesID = 3901;
    PriestLeader->Data = &Runtime->MobData[3901];
    PriestLeader->IsDead = true;
    PriestLeader->IsKilled = true;
    World.Mandarat.MobLast = World.MobTable.Count - 1;
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(World.Mandarat.PoisonTrapsSpawned);
    assert(World.Mandarat.RoomCleared);
    Int32 TrapCount = 0;
    for (Int32 I = 0; I < World.MobTable.Count; I++) {
        if (RTMandaratLegacyIsPoisonTrap(&World, &World.MobTable.Mobs[I]) && RTMobIsAlive(&World.MobTable.Mobs[I])) {
            assert(RTWorldMobIsImmune(Runtime, &World, &World.MobTable.Mobs[I]));
            RTMobApplyDamage(Runtime, &World, &World.MobTable.Mobs[I], kEntityNull, 99999);
            assert(RTMobIsAlive(&World.MobTable.Mobs[I]));
            TrapCount++;
        }
    }
    assert(TrapCount == 8);

    if (World.MobTable.Count > 2) {
        struct _RTMob ProbeMob = { 0 };
        ProbeMob.Spawn.MobSpeciesID = RTMandaratLegacySpecies(World.Mandarat.Level, 3766);
        assert(RTMandaratLegacyIsVisualPortal(&World, &ProbeMob));
        assert(RTWorldMobIsImmune(Runtime, &World, &ProbeMob));
    }

    free(World.MobTable.Mobs);
    free(World.Tiles);
    RTRuntimeDestroy(Runtime);
    printf("test_gold_mazel_priest_traps_and_boss_hazards: PASSED\n");
}

static void test_final_chest_slot_957_and_clear_condition(void) {
    LoadOptionsFixture("[MandaratLegacy]\nEnabled=1\nBossRoomAdds=0\n");
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    Runtime->MobData[646] = (struct _RTMobData){ .Index = 646, .HP = 1 };
    Runtime->MobData[1177] = (struct _RTMobData){ .Index = 1177, .HP = 1, .IsLootChest = true };
    Runtime->MobData[4290] = (struct _RTMobData){ .Index = 4290, .HP = 1000, .Level = 215 };
    Runtime->DungeonDataCount = 1;
    RTDungeonDataRef Dungeon = &Runtime->DungeonData[0];
    Dungeon->DungeonID = 4383;
    Dungeon->ClearConditionMobCount = 1;
    Dungeon->ClearConditionMobIndices[0] = 1;
    Dungeon->ClearConditionRequiresKill = true;

    struct _RTWorld World = { .DungeonID = 4383, .WorldIndex = 171, .Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON };
    World.Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(*World.Tiles));
    assert(World.Tiles);

    RTMobRef Chest = RTMobTableAppend(&World.MobTable);
    Chest->ID = (RTEntity){ .WorldIndex = 171, .EntityType = RUNTIME_ENTITY_TYPE_MOB, .EntityIndex = 1 };
    Chest->Spawn.MobSpeciesID = 1177;
    Chest->Data = &Runtime->MobData[1177];
    Chest->IsDead = true;

    RTMandaratLegacyOnStart(Runtime, &World);
    RTWorldUpdate(Runtime, &World);

    RTMobRef Entrance = RTWorldGetMob(Runtime, &World, 1);
    assert(Entrance && Entrance->Spawn.MobSpeciesID == 646 && RTMobIsAlive(Entrance));
    RTMobRef MovedChest = RTWorldGetMob(Runtime, &World, 957);
    assert(MovedChest == &World.MobTable.Mobs[World.Mandarat.ChestMobIndex]);
    assert(MovedChest->Spawn.MobSpeciesID == 1177 && !MovedChest->IsSpawned);
    assert(!RTDungeonClearConditionMet(Runtime, &World, Dungeon));

    /* Simulate Boss Room clear -> final chest spawns at 957; dungeon cannot end until it is broken. */
    World.Mandarat.RoomKind = RUNTIME_MANDARAT_ROOM_EXPLORATION;
    World.Mandarat.CurrentRoom = RUNTIME_MANDARAT_AREA_START;
    World.Mandarat.RoomCleared = true;
    World.Mandarat.ExplorationsCleared = 6;
    World.Mandarat.RewardsCleared = 5;
    static struct _RTCharacter Character;
    Character.Info.Position.WorldID = 171;
    Character.Info.Position.X = 125;
    Character.Info.Position.Y = 221;
    Int32 BX = 0, BY = 0;
    assert(RTMandaratLegacyResolveWarp(Runtime, &World, &Character, &BX, &BY));
    RTMobRef Boss = &World.MobTable.Mobs[World.Mandarat.BossMobIndex];
    RTMobApplyDamage(Runtime, &World, Boss, kEntityNull, Boss->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(World.Mandarat.BossKilled && RTMobIsAlive(MovedChest));
    assert(!RTDungeonClearConditionMet(Runtime, &World, Dungeon));

    RTMobApplyDamage(Runtime, &World, MovedChest, kEntityNull, MovedChest->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
    RTMobUpdate(Runtime, &World, MovedChest);
    assert(MovedChest->IsDead && MovedChest->IsKilled);
    assert(RTDungeonClearConditionMet(Runtime, &World, Dungeon));

    free(World.MobTable.Mobs);
    free(World.Tiles);
    RTRuntimeDestroy(Runtime);
    printf("test_final_chest_slot_957_and_clear_condition: PASSED\n");
}

static void test_coast_room_spawns_legacy_chest_and_roll_counts(void) {
    LoadOptionsFixture("[MandaratLegacy]\nEnabled=1\nSpecialBossPercent=0\n");
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    for (Int32 Grade = 0; Grade < RUNTIME_MANDARAT_LEVEL_COUNT; Grade++) {
        for (Int32 Base = 3766; Base <= 3860; Base++) {
            Int32 Sp = Base + 95 * Grade;
            Runtime->MobData[Sp] = (struct _RTMobData){
                .Index = Sp, .Level = 180 + Grade * 5, .HP = 100,
                .IsLootChest = (Base >= 3855 && Base <= 3860)
            };
        }
    }
    Runtime->MobData[1177] = (struct _RTMobData){ .Index = 1177, .HP = 1, .IsLootChest = true };
    Runtime->DungeonDataCount = 1;
    RTDungeonDataRef Dungeon = &Runtime->DungeonData[0];
    Dungeon->DungeonID = 4383;
    Dungeon->DropItems = calloc(1, sizeof(*Dungeon->DropItems));
    assert(Dungeon->DropItems);
    Dungeon->DropItemCount = 1;
    Dungeon->DropItems[0].MobSpeciesID = 4335; /* 3860 + 95*5 */
    Dungeon->DropItems[0].Item.DropRate = INT32_MAX;

    struct _RTWorld World = { .DungeonID = 4383, .WorldIndex = 171, .Seed = 42 };
    World.Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(*World.Tiles));
    assert(World.Tiles);

    /* Verify chest roll count policy at every Mandarat grade + non-Mandarat behavior. */
    struct _RTMobData MobDataCopy = Runtime->MobData[1177];
    struct _RTMob ProbeMob = { 0 };
    ProbeMob.Data = &MobDataCopy;
    World.Mandarat.Enabled = false;
    assert(RTMandaratLegacyChestRollCount(&World, &ProbeMob) == 0);

    RTMandaratLegacyOnStart(Runtime, &World);
    for (Int32 Grade = 0; Grade < RUNTIME_MANDARAT_LEVEL_COUNT; Grade++) {
        World.Mandarat.Level = Grade;
        ProbeMob.Spawn.MobSpeciesID = 1177;
        ProbeMob.Data = &Runtime->MobData[1177];
        assert(RTMandaratLegacyChestRollCount(&World, &ProbeMob) == 3);

        ProbeMob.Spawn.MobSpeciesID = 3855 + 95 * Grade;
        ProbeMob.Data = &Runtime->MobData[ProbeMob.Spawn.MobSpeciesID];
        assert(RTMandaratLegacyChestRollCount(&World, &ProbeMob) == 3);

        for (Int32 Base = 3856; Base <= 3860; Base++) {
            ProbeMob.Spawn.MobSpeciesID = Base + 95 * Grade;
            ProbeMob.Data = &Runtime->MobData[ProbeMob.Spawn.MobSpeciesID];
            assert(RTMandaratLegacyChestRollCount(&World, &ProbeMob) == 1);
        }

        ProbeMob.Spawn.MobSpeciesID = 3812 + 95 * Grade;
        ProbeMob.Data = &Runtime->MobData[ProbeMob.Spawn.MobSpeciesID];
        ProbeMob.Spawn.Type = 0;
        assert(RTMandaratLegacyChestRollCount(&World, &ProbeMob) == 0);
    }

    /* Populate Coast Room (Theme 7) at Grade 5 (4383) and verify Caixa Legado 4335 spawns on clear. */
    World.Mandarat.UsedThemes = ~(1u << 7);
    World.Mandarat.PendingRewardRoom = 3;
    World.Mandarat.RoomKind = RUNTIME_MANDARAT_ROOM_EXPLORATION;
    World.Mandarat.CurrentRoom = RUNTIME_MANDARAT_AREA_START;
    World.Mandarat.RoomCleared = true;
    World.Mandarat.ExplorationsCleared = 1;
    World.Mandarat.RewardsCleared = 0;
    static struct _RTCharacter Character;
    Character.Info.Position.WorldID = 171;
    Character.Info.Position.X = 125;
    Character.Info.Position.Y = 221;
    Int32 RX = 0, RY = 0;
    assert(RTMandaratLegacyResolveWarp(Runtime, &World, &Character, &RX, &RY));
    assert(World.Mandarat.Theme == 7);
    assert(World.Mandarat.MobLast - World.Mandarat.MobFirst + 1 == 60);

    for (Int32 Index = World.Mandarat.MobFirst; Index <= World.Mandarat.MobLast; Index++) {
        RTMobRef Mob = &World.MobTable.Mobs[Index];
        assert(Mob->Spawn.MobSpeciesID == 4287 || Mob->Spawn.MobSpeciesID == 4288);
        RTMobApplyDamage(Runtime, &World, Mob, kEntityNull, Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
    }
    RTMandaratLegacyUpdate(Runtime, &World); /* RewardLeadersSpawned -> true */
    RTMandaratLegacyUpdate(Runtime, &World); /* Spawns 4335 chest, blocks clear */
    assert(!World.Mandarat.RoomCleared);
    assert(World.Mandarat.RewardChestMobIndex >= 0);
    RTMobRef CoastChest = &World.MobTable.Mobs[World.Mandarat.RewardChestMobIndex];
    assert(CoastChest->Spawn.MobSpeciesID == 4335 && RTMobIsAlive(CoastChest));
    assert(RTMandaratLegacyChestRollCount(&World, CoastChest) == 1);

    RTMobApplyDamage(Runtime, &World, CoastChest, kEntityNull, CoastChest->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
    RTMobUpdate(Runtime, &World, CoastChest);
    RTMandaratLegacyUpdate(Runtime, &World);
    assert(World.Mandarat.RoomCleared);

    free(World.MobTable.Mobs);
    free(World.Tiles);
    RTRuntimeDestroy(Runtime);
    printf("test_coast_room_spawns_legacy_chest_and_roll_counts: PASSED\n");
}

static void test_no_duplicate_themes_across_multiple_seeds(void) {
    LoadOptionsFixture("[MandaratLegacy]\nEnabled=1\nExploreMobsMin=1\nExploreMobsMax=1\nRewardMobsMin=1\nRewardMobsMax=1\nSpecialBossPercent=0\n");
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    for (Int32 Species = 3766; Species <= 3860; Species++) {
        Runtime->MobData[Species].Index = Species;
        Runtime->MobData[Species].HP = 100;
    }
    static struct _RTCharacter Character;
    Character.Info.Position.WorldID = 166;
    for (Int32 Seed = 1; Seed <= 20; Seed++) {
        struct _RTWorld World = { .DungeonID = 4378, .WorldIndex = 166, .Seed = (UInt32)(Seed * 7919) };
        World.Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(*World.Tiles));
        assert(World.Tiles);
        RTMandaratLegacyOnStart(Runtime, &World);
        UInt32 SeenThemes = 0;
        Int32 Distinct = 0;
        Int32 X = 0, Y = 0;
        Character.Info.Position.X = 24;
        Character.Info.Position.Y = 221;
        assert(RTMandaratLegacyResolveWarp(Runtime, &World, &Character, &X, &Y));
        for (Int32 Round = 1; Round <= RUNTIME_MANDARAT_REWARDS; Round++) {
            World.Mandarat.RoomCleared = true;
            World.Mandarat.ExplorationsCleared = Round;
            Character.Info.Position.X = 125;
            Character.Info.Position.Y = 221;
            assert(RTMandaratLegacyResolveWarp(Runtime, &World, &Character, &X, &Y));
            Int32 Theme = World.Mandarat.Theme;
            assert(Theme >= 0 && Theme < 9);
            assert(!(SeenThemes & (1u << Theme)));
            SeenThemes |= 1u << Theme;
            Distinct++;

            World.Mandarat.RoomCleared = true;
            World.Mandarat.RewardsCleared = Round;
            Character.Info.Position.X = X;
            Character.Info.Position.Y = Y;
            assert(RTMandaratLegacyResolveWarp(Runtime, &World, &Character, &X, &Y));
        }
        assert(Distinct == 5 && World.Mandarat.UsedThemes == SeenThemes);
        free(World.MobTable.Mobs);
        free(World.Tiles);
    }
    RTRuntimeDestroy(Runtime);
    printf("test_no_duplicate_themes_across_multiple_seeds: PASSED\n");
}

int main(void) {
    test_native_portal_markers_are_in_the_initial_population();
    test_species_and_areas();
    test_circular_room_uses_legacy_guards_at_every_grade();
    test_exploration_and_reward_cycle();
    test_parti_chest_requires_a_defeated_leader_and_a_pool();
    test_explorer_acquires_a_nearby_player_without_being_hit();
    test_reward_chest_appears_before_the_special_boss_dies(2, 3783, 3858);
    test_reward_chest_appears_before_the_special_boss_dies(0, 3784, 3859);
    test_reward_chest_appears_before_the_special_boss_dies(3, 3777, 3857);
    test_reward_chest_appears_before_the_special_boss_dies(4, 3848, 3856);
    test_reward_chest_appears_before_the_special_boss_dies(4, 3849, 3856);
    test_reward_chest_appears_before_the_special_boss_dies(5, 3806, 3860);
    test_reward_chest_appears_before_the_special_boss_dies(5, 3810, 3860);
    test_exploration_waves_and_reserved_entity_ids();
    test_template_decoration_disabled_at_every_level();
    test_official_hub_64_burst_and_dual_portals();
    test_gold_mazel_priest_traps_and_boss_hazards();
    test_final_chest_slot_957_and_clear_condition();
    test_coast_room_spawns_legacy_chest_and_roll_counts();
    test_no_duplicate_themes_across_multiple_seeds();
    return 0;
}
