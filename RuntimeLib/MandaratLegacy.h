#pragma once

#include "Base.h"

EXTERN_C_BEGIN

/* The circular room hosts six exploration rounds, with five reward rooms and a final boss. */

enum {
    RUNTIME_MANDARAT_FIRST_DUNGEON = 4378,
    RUNTIME_MANDARAT_LEVEL_COUNT = 6,
    RUNTIME_MANDARAT_SPECIES_STRIDE = 95,
    RUNTIME_MANDARAT_ROOM_COUNT = 12,
    RUNTIME_MANDARAT_EXPLORATIONS = 6,
    RUNTIME_MANDARAT_REWARDS = RUNTIME_MANDARAT_EXPLORATIONS - 1,
    RUNTIME_MANDARAT_MAX_HAZARDS = 24,
};

enum {
    RUNTIME_MANDARAT_AREA_UNKNOWN = -4,
    RUNTIME_MANDARAT_AREA_ENTRANCE = -3,
    RUNTIME_MANDARAT_AREA_START = -2,
    RUNTIME_MANDARAT_AREA_BOSS = -1,
    /* 0..11: the rooms */
};

enum {
    RUNTIME_MANDARAT_ROOM_NONE = 0,
    RUNTIME_MANDARAT_ROOM_EXPLORATION = 1,
    RUNTIME_MANDARAT_ROOM_REWARD = 2,
    RUNTIME_MANDARAT_ROOM_BOSS = 3,
};

struct _RTMandaratLegacyState {
    Bool Enabled;
    Int32 Level;
    Int32 CurrentRoom;
    Int32 RoomKind;
    Int32 Theme;
    Bool RoomCleared;
    Int32 ExplorationsCleared;
    Int32 RewardsCleared;
    Int32 ExplorationTotalMobs;
    Int32 ExplorationSpawnedMobs;
    Int32 ExplorationWaveCount;
    Int32 ExplorationWaveIndex;
    Int32 ExplorationWaveSpawnRemaining;
    Int32 ExplorationGuardStart;
    Timestamp ExplorationNextSpawnAt;
    Bool RewardLeadersSpawned;
    Int32 RewardChestMobIndex;
    Int32 PortalEntityIndex;
    Int32 PortalNpcID;
    Int32 PendingRewardRoom;
    Int32 VisualPortalEntityIndex;
    Int32 GoldRoomStage;
    Bool PoisonTrapsSpawned;
    Timestamp NextHazardWaveAt;
    Int32 HazardWavesSpawned;
    struct {
        Int32 MobIndex;
        Timestamp DetonateAt;
        Int32 X;
        Int32 Y;
        UInt32 ActionID;
    } Hazards[RUNTIME_MANDARAT_MAX_HAZARDS];
    Int32 HazardCount;
    UInt32 UsedRooms;
    UInt32 UsedThemes;
    Int32 NextCombatEntityIndex;
    Int32 MobFirst;
    Int32 MobLast;
    Int32 BossMobIndex;
    Int32 ChestMobIndex;
    Bool BossKilled;
};

Bool RTMandaratLegacyIsDungeon(Int32 DungeonID);
Bool RTMandaratLegacyIsPortalMarker(RTWorldRef World, RTMobRef Mob);
Bool RTMandaratLegacyIsVisualPortal(RTWorldRef World, RTMobRef Mob);
Bool RTMandaratLegacyIsHazardMob(RTWorldRef World, RTMobRef Mob);
Bool RTMandaratLegacyIsPoisonTrap(RTWorldRef World, RTMobRef Mob);
Bool RTMandaratLegacyIsGoldRoomMob(RTWorldRef World, RTMobRef Mob);
Int32 RTMandaratLegacyChestRollCount(RTWorldRef World, RTMobRef Mob);
Void RTMandaratLegacyOnTriggerEntity(RTRuntimeRef Runtime, RTWorldRef World, RTEntity Entity);

/* Species of the level block: the Nv.1 species plus 95 per level. */
Int32 RTMandaratLegacySpecies(Int32 Level, Int32 BaseSpecies);

/* Divide a 20-35 mob exploration total into 5-7 mob waves (last wave balanced, never undersized). */
Int32 RTMandaratLegacyWaveCount(Int32 TotalMobs);
Int32 RTMandaratLegacyWaveSize(Int32 TotalMobs, Int32 WaveIndex);

/* Area of a tile: entrance, start room, boss room or room 0..11 (bounding boxes of the walkable components of world_113.mcl). */
Int32 RTMandaratLegacyAreaAt(Int32 X, Int32 Y);

Void RTMandaratLegacyReset(RTWorldRef World);

/* After the pattern part is loaded: hides the chest and the decoration mob until the final boss dies. */
Void RTMandaratLegacyOnStart(RTRuntimeRef Runtime, RTWorldRef World);

/* Portal inside the instance. Returns false to refuse (room not cleared); otherwise may move the destination. */
Bool RTMandaratLegacyResolveWarp(RTRuntimeRef Runtime, RTWorldRef World, RTCharacterRef Character, Int32* X, Int32* Y);

/* Destination offset from EntryWarpID for the currently displayed mission NPC. */
Int32 RTMandaratLegacyPortalWarpOffset(RTWorldRef World, RTCharacterRef Character, Int32 NpcID);

Void RTMandaratLegacyUpdate(RTRuntimeRef Runtime, RTWorldRef World);

EXTERN_C_END
