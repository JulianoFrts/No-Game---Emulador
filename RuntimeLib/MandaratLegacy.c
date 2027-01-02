#include "Runtime.h"
#include "MandaratLegacy.h"
#include "World.h"
#include "Mob.h"
#include "Dungeon.h"
#include <CoreLib/ServerOptions.h>

typedef struct {
    Int32 MinX, MaxX, MinY, MaxY;
    Int32 ArrivalX, ArrivalY;
} MandaratArea;

/* Walkable components of world_113.mcl (flood fill, 8 directions) and the Warp.enc arrival of each one:
   rooms 0..11 are the targets of warps 744..755, the start room is warp 743 and the boss room warp 757. */
static const MandaratArea kEntrance = { 19, 29, 218, 231, 24, 221 };
static const MandaratArea kStart = { 111, 138, 210, 237, 125, 221 };
static const MandaratArea kBoss = { 208, 231, 218, 234, 228, 226 };
static const MandaratArea kRooms[RUNTIME_MANDARAT_ROOM_COUNT] = {
    { 202, 231, 155, 174, 205, 165 },
    {  78, 101, 154, 167,  96, 159 },
    {  12,  37,  33,  49,  25,  36 },
    { 139, 167,  94, 116, 151, 107 },
    {  73, 103, 102, 118,  87, 106 },
    {  82, 105,  29,  50,  91,  39 },
    { 143, 159, 151, 173, 151, 156 },
    { 212, 229, 101, 113, 219, 104 },
    {  21,  39,  98, 116,  30, 102 },
    { 135, 157,  15,  52, 151,  29 },
    {  16,  34, 153, 179,  31, 166 },
    { 196, 229,  24,  51, 207,  31 },
};

/* Hub portal positions for rooms 0..11 around the start arena center (world167 Flow 2 official capture). */
static const RTPosition kHubPortalPositions[RUNTIME_MANDARAT_ROOM_COUNT] = {
    { 124, 236 }, { 131, 235 }, { 135, 231 }, { 136, 224 },
    { 135, 218 }, { 132, 213 }, { 125, 211 }, { 116, 213 },
    { 113, 218 }, { 112, 224 }, { 113, 231 }, { 117, 235 },
};

/* Object positions for NPCs 27–38 and 40 in world_113.mcl. */
static const RTPosition kReturnPortalPositions[RUNTIME_MANDARAT_ROOM_COUNT] = {
    { 225, 164 }, { 84, 167 }, { 27, 45 }, { 159, 114 },
    { 76, 107 }, { 89, 48 }, { 151, 172 }, { 219, 112 },
    { 29, 110 }, { 142, 37 }, { 25, 167 }, { 226, 42 },
};
static const RTPosition kEntranceTriggerPosition = { 120, 211 };
static const RTPosition kGoldenPortalPosition = { 124, 234 };

/* Official EP42 capture (20261126-074532 world167) coordinates for sp=646 mission NPC blockers/triggers. */
static const RTPosition kOfficialHubBlockerPositions[RUNTIME_MANDARAT_ROOM_COUNT] = {
    { 29, 228 }, { 29, 227 }, { 29, 226 }, { 29, 225 },
    { 29, 224 }, { 29, 223 }, { 28, 222 }, { 28, 223 },
    { 28, 224 }, { 28, 225 }, { 28, 226 }, { 28, 227 },
};
static const RTPosition kOfficialReturnBlockerPositions[RUNTIME_MANDARAT_ROOM_COUNT] = {
    { 19, 225 }, { 19, 224 }, { 19, 223 }, { 19, 222 },
    { 19, 221 }, { 19, 220 }, { 20, 219 }, { 20, 220 },
    { 20, 221 }, { 20, 222 }, { 20, 223 }, { 20, 224 },
};
static const RTPosition kOfficialHubTriggerPositions[RUNTIME_MANDARAT_ROOM_COUNT] = {
    { 20, 225 }, { 20, 226 }, { 21, 218 }, { 22, 218 },
    { 23, 218 }, { 24, 218 }, { 21, 219 }, { 22, 219 },
    { 23, 219 }, { 24, 219 }, { 25, 219 }, { 26, 220 },
};
static const RTPosition kOfficialBossBlockerPosition = { 227, 218 };
static const RTPosition kOfficialBossTriggerPosition = { 226, 218 };

/* Nv.1 species. The circular encounter uses this roster at every grade (EP42 Flow 2: 32x 3786 + 32x 3787). */
static const Int32 kExplorationGuards[] = { 3786, 3787 };

/* Lateral encounters use themed groups and a named enemy where one is identified. */
static const struct {
    Int32 Commons[8];
    Int32 Leader;
    Int32 AlternateLeader;
    Int32 Chest;
    Bool ChestOnLeaderDeath;
    Int32 FixedCount;
} kRewardThemes[] = {
    { { 3785 }, 3784, 0, 3859, true, 0 },                                     /* 0: Muki and Mualle */
    { { 3768, 3769, 3791, 3792, 3793, 3794, 3795, 3796 }, 3767, 0, 3855, false, 0 }, /* 1: Parti Kulamun */
    { { 3780, 3781, 3782 }, 3783, 0, 3858, true, 0 },                         /* 2: Forgotten Explorer */
    { { 3772, 3773, 3774, 3775, 3776 }, 3777, 0, 3857, true, 56 },            /* 3: Will of War */
    { { 3770, 3771 }, 3848, 3849, 3856, true, 0 },                            /* 4: Assassins */
    { { 3804, 3805 }, 3806, 3810, 3860, true, 39 },                           /* 5: Priest + poison traps */
    { { 3788, 3790 }, 3789, 0, 0, false, 49 },                                /* 6: Gold Room (after 3814 trigger) */
    { { 3812, 3813 }, 0, 0, 3860, false, 60 },                                /* 7: Coast Room */
    { { 0 }, 3811, 0, 3860, true, 0 },                                        /* 8: Mazel solo + meteor hazards */
};
/* Bosses of other dungeons that may appear in a reward room (their drops follow them). */
static const Int32 kSpecialBosses[] = {
    3819, 3820, 3821, 3822, 3823, 3824, 3825, 3826, 3827, 3828, 3829,
    3830, 3831, 3832, 3833, 3834, 3835, 3836, 3837, 3843, 3850, 3851, 3852,
};
static const Int32 kBossRoomAdds[] = { 3778, 3779 };
enum {
    MANDARAT_SPAWN_RADIUS = 16,
    MANDARAT_LEGENDARY_REWARD_CHEST = 3855,
    MANDARAT_FINAL_BOSS = 3815,
    MANDARAT_DECORATION = 3766,
    MANDARAT_GOLDEN_DECORATION = 3802,
    MANDARAT_POISON_TRAP = 3807,
    MANDARAT_GOLD_TRIGGER = 3814,
    MANDARAT_MAZEL_METEOR = 3853,
    MANDARAT_BOSS_BOMB = 3854,
    MANDARAT_CHEST = 1177,
    /* EP42 sends species 646 for active mission NPC markers and triggers. */
    MANDARAT_MISSION_NPC_MARKER = 646,
    MANDARAT_ENTRANCE_TRIGGER_SLOT = 1,
    MANDARAT_HUB_VISUAL_PORTAL_SLOT = 2,
    MANDARAT_HUB_MOB_FIRST_SLOT = 14,
    MANDARAT_HUB_MOB_COUNT = 64,
    MANDARAT_HUB_PORTAL_BLOCKER_SLOT = 78,
    MANDARAT_RETURN_VISUAL_PORTAL_SLOT = 100,
    MANDARAT_RETURN_PORTAL_SLOT = 112,
    MANDARAT_HUB_TRIGGER_SLOT = 124,
    MANDARAT_GOLDEN_VISUAL_PORTAL_SLOT = 944,
    MANDARAT_FINAL_CHEST_SLOT = 957,
    MANDARAT_BOSS_PORTAL_SLOT = 958,
    MANDARAT_BOSS_TRIGGER_SLOT = 959,
    MANDARAT_ENTRANCE_NPC = 2,
    MANDARAT_FIRST_HUB_NPC = 4,
    MANDARAT_FIRST_RETURN_NPC = 27,
    MANDARAT_NATIVE_RETURN_NPC = 39,
    MANDARAT_BOSS_NPC = 40,
    MANDARAT_NATIVE_BOSS_NPC = 41,
    MANDARAT_FIRST_COMBAT_ENTITY_INDEX = 136,
    MANDARAT_THEME_PRIEST = 5,
    MANDARAT_THEME_GOLD = 6,
    MANDARAT_THEME_COAST = 7,
    MANDARAT_THEME_MAZEL_SOLO = 8,
    MANDARAT_HAZARD_ACTION_MAZEL = 1996,
    MANDARAT_HAZARD_ACTION_BOSS = 1931,
    MANDARAT_HAZARD_FUSE_MS = 3000,
    MANDARAT_HAZARD_WAVE_INTERVAL_MS = 10000,
    MANDARAT_HAZARD_INITIAL_DELAY_MS = 5000,
    MANDARAT_HAZARD_AOE_RADIUS = 3,
    MANDARAT_PRIEST_TRAPS = 8,
    MANDARAT_MAZEL_METEORS = 6,
    MANDARAT_BOSS_BOMBS = 5,
    MANDARAT_MAX_CELLS = 2048,
};

#define MANDARAT_COUNT(Array) ((Int32)(sizeof(Array) / sizeof((Array)[0])))

static Void MandaratDefinePortalMarkers(RTRuntimeRef Runtime, RTWorldRef World);

Bool RTMandaratLegacyIsPortalMarker(RTWorldRef World, RTMobRef Mob) {
    if (!World || !World->Mandarat.Enabled || !Mob || Mob->Spawn.MobSpeciesID != MANDARAT_MISSION_NPC_MARKER) return false;
    Int32 Slot = Mob->ID.EntityIndex;
    return Slot == MANDARAT_ENTRANCE_TRIGGER_SLOT ||
        Slot == MANDARAT_BOSS_PORTAL_SLOT ||
        Slot == MANDARAT_BOSS_TRIGGER_SLOT ||
        (Slot >= MANDARAT_HUB_PORTAL_BLOCKER_SLOT && Slot < MANDARAT_HUB_PORTAL_BLOCKER_SLOT + RUNTIME_MANDARAT_ROOM_COUNT) ||
        (Slot >= MANDARAT_RETURN_PORTAL_SLOT && Slot < MANDARAT_RETURN_PORTAL_SLOT + RUNTIME_MANDARAT_ROOM_COUNT) ||
        (Slot >= MANDARAT_HUB_TRIGGER_SLOT && Slot < MANDARAT_HUB_TRIGGER_SLOT + RUNTIME_MANDARAT_ROOM_COUNT);
}

Bool RTMandaratLegacyIsVisualPortal(RTWorldRef World, RTMobRef Mob) {
    if (!World || !World->Mandarat.Enabled || !Mob) return false;
    Int32 Sp = Mob->Spawn.MobSpeciesID;
    Int32 Normal = RTMandaratLegacySpecies(World->Mandarat.Level, MANDARAT_DECORATION);
    Int32 Golden = RTMandaratLegacySpecies(World->Mandarat.Level, MANDARAT_GOLDEN_DECORATION);
    return Sp == MANDARAT_DECORATION || Sp == Normal || Sp == Golden;
}

Bool RTMandaratLegacyIsHazardMob(RTWorldRef World, RTMobRef Mob) {
    if (!World || !World->Mandarat.Enabled || !Mob) return false;
    Int32 Meteor = RTMandaratLegacySpecies(World->Mandarat.Level, MANDARAT_MAZEL_METEOR);
    return Mob->Spawn.MobSpeciesID == Meteor || Mob->Spawn.MobSpeciesID == MANDARAT_BOSS_BOMB;
}

Bool RTMandaratLegacyIsPoisonTrap(RTWorldRef World, RTMobRef Mob) {
    if (!World || !World->Mandarat.Enabled || !Mob) return false;
    return Mob->Spawn.MobSpeciesID == RTMandaratLegacySpecies(World->Mandarat.Level, MANDARAT_POISON_TRAP);
}

Bool RTMandaratLegacyIsGoldRoomMob(RTWorldRef World, RTMobRef Mob) {
    if (!World || !World->Mandarat.Enabled || !Mob) return false;
    if (World->Mandarat.RoomKind != RUNTIME_MANDARAT_ROOM_REWARD ||
        World->Mandarat.Theme != MANDARAT_THEME_GOLD) return false;
    Int32 Lv = World->Mandarat.Level;
    Int32 Sp = Mob->Spawn.MobSpeciesID;
    return Sp == RTMandaratLegacySpecies(Lv, 3788) ||
        Sp == RTMandaratLegacySpecies(Lv, 3789) ||
        Sp == RTMandaratLegacySpecies(Lv, 3790);
}

Int32 RTMandaratLegacyChestRollCount(RTWorldRef World, RTMobRef Mob) {
    if (!World || !World->Mandarat.Enabled || !Mob || !Mob->Data) return 0;
    Bool IsChest = Mob->Data->IsLootChest || Mob->Spawn.Type == 1 || Mob->Spawn.MobSpeciesID == MANDARAT_CHEST;
    if (!IsChest) return 0;
    if (Mob->Spawn.MobSpeciesID == MANDARAT_CHEST ||
        Mob->Spawn.MobSpeciesID == RTMandaratLegacySpecies(World->Mandarat.Level, MANDARAT_LEGENDARY_REWARD_CHEST)) {
        return 3;
    }
    return 1;
}

Void RTMandaratLegacyOnTriggerEntity(RTRuntimeRef Runtime, RTWorldRef World, RTEntity Entity) {
    if (!Runtime || !World || !World->Mandarat.Enabled) return;
    RTMobRef Mob = RTWorldGetMobByID(Runtime, World, Entity);
    if (!Mob || Mob->Spawn.MobSpeciesID != MANDARAT_MISSION_NPC_MARKER || !RTMobIsAlive(Mob)) return;
    Int32 Slot = Mob->ID.EntityIndex;
    Bool IsTrigger = Slot == MANDARAT_ENTRANCE_TRIGGER_SLOT ||
        Slot == MANDARAT_BOSS_TRIGGER_SLOT ||
        (Slot >= MANDARAT_HUB_TRIGGER_SLOT && Slot < MANDARAT_HUB_TRIGGER_SLOT + RUNTIME_MANDARAT_ROOM_COUNT);
    if (!IsTrigger) return;
    Mob->Spawn.SpawnDefault = 0;
    RTWorldDespawnMob(Runtime, World, Mob);
}

Bool RTMandaratLegacyIsDungeon(Int32 DungeonID) {
    return DungeonID >= RUNTIME_MANDARAT_FIRST_DUNGEON &&
        DungeonID < RUNTIME_MANDARAT_FIRST_DUNGEON + RUNTIME_MANDARAT_LEVEL_COUNT;
}

Int32 RTMandaratLegacySpecies(Int32 Level, Int32 BaseSpecies) {
    if (BaseSpecies <= 0) return 0;
    return BaseSpecies + RUNTIME_MANDARAT_SPECIES_STRIDE * MAX(0, MIN(Level, RUNTIME_MANDARAT_LEVEL_COUNT - 1));
}

Int32 RTMandaratLegacyWaveCount(Int32 TotalMobs) {
    if (TotalMobs <= 0) return 0;
    if (TotalMobs >= 32) return 2;
    return (TotalMobs + 6) / 7;
}

Int32 RTMandaratLegacyWaveSize(Int32 TotalMobs, Int32 WaveIndex) {
    Int32 Waves = RTMandaratLegacyWaveCount(TotalMobs);
    if (WaveIndex < 0 || WaveIndex >= Waves) return 0;
    Int32 Base = TotalMobs / Waves;
    Int32 Remainder = TotalMobs % Waves;
    return Base + (WaveIndex < Remainder ? 1 : 0);
}

static Bool MandaratAreaContains(const MandaratArea* Area, Int32 X, Int32 Y) {
    return X >= Area->MinX && X <= Area->MaxX && Y >= Area->MinY && Y <= Area->MaxY;
}

Int32 RTMandaratLegacyAreaAt(Int32 X, Int32 Y) {
    if (MandaratAreaContains(&kEntrance, X, Y)) return RUNTIME_MANDARAT_AREA_ENTRANCE;
    if (MandaratAreaContains(&kStart, X, Y)) return RUNTIME_MANDARAT_AREA_START;
    if (MandaratAreaContains(&kBoss, X, Y)) return RUNTIME_MANDARAT_AREA_BOSS;
    for (Int32 Index = 0; Index < RUNTIME_MANDARAT_ROOM_COUNT; Index++) {
        if (MandaratAreaContains(&kRooms[Index], X, Y)) return Index;
    }
    return RUNTIME_MANDARAT_AREA_UNKNOWN;
}

Void RTMandaratLegacyReset(RTWorldRef World) {
    memset(&World->Mandarat, 0, sizeof(World->Mandarat));
    World->Mandarat.CurrentRoom = -1;
    World->Mandarat.PendingRewardRoom = -1;
    World->Mandarat.NextCombatEntityIndex = MANDARAT_FIRST_COMBAT_ENTITY_INDEX;
    World->Mandarat.MobFirst = -1;
    World->Mandarat.MobLast = -1;
    World->Mandarat.BossMobIndex = -1;
    World->Mandarat.ChestMobIndex = -1;
    World->Mandarat.RewardChestMobIndex = -1;
}

static Bool MandaratOptionEnabled(Void) {
    return ServerOptionsGet()->MandaratLegacyEnabled != 0;
}

Void RTMandaratLegacyOnStart(RTRuntimeRef Runtime, RTWorldRef World) {
    RTMandaratLegacyReset(World);
    if (!RTMandaratLegacyIsDungeon(World->DungeonID) || !MandaratOptionEnabled()) return;

    World->Mandarat.Enabled = true;
    World->Mandarat.Level = World->DungeonID - RUNTIME_MANDARAT_FIRST_DUNGEON;
    Int32 Decoration = RTMandaratLegacySpecies(World->Mandarat.Level, MANDARAT_DECORATION);
    for (Int32 Index = 0; Index < World->MobTable.Count; Index++) {
        RTMobRef Mob = &World->MobTable.Mobs[Index];
        if (Mob->Spawn.MobSpeciesID == MANDARAT_CHEST) {
            Mob->Spawn.SpawnDefault = 0;
            if (World->Mandarat.ChestMobIndex < 0) {
                World->Mandarat.ChestMobIndex = Index;
                if (Mob->ID.EntityIndex == MANDARAT_ENTRANCE_TRIGGER_SLOT &&
                    !RTWorldGetMob(Runtime, World, MANDARAT_FINAL_CHEST_SLOT)) {
                    Mob->ID.EntityIndex = MANDARAT_FINAL_CHEST_SLOT;
                }
            }
        } else if (Mob->Spawn.MobSpeciesID == MANDARAT_DECORATION || Mob->Spawn.MobSpeciesID == Decoration) {
            Mob->Spawn.SpawnDefault = 0;
        }
    }
    MandaratDefinePortalMarkers(Runtime, World);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Mandarat legacy start: dungeon=%d world=%d level=%d chest=%d",
        World->DungeonID, World->WorldIndex, World->Mandarat.Level + 1, World->Mandarat.ChestMobIndex);
}

static Int32 MandaratCollectCells(RTRuntimeRef Runtime, RTWorldRef World, const MandaratArea* Area, Int32* CellX, Int32* CellY) {
    if (!World->Tiles) return 0;
    UInt32 Mask = RUNTIME_WORLD_TILE_WALL | RUNTIME_WORLD_TILE_TOWN;
    Int32 Count = 0;
    for (Int32 Y = Area->MinY; Y <= Area->MaxY && Count < MANDARAT_MAX_CELLS; Y++) {
        for (Int32 X = Area->MinX; X <= Area->MaxX && Count < MANDARAT_MAX_CELLS; X++) {
            Int32 Distance = ABS(X - Area->ArrivalX) + ABS(Y - Area->ArrivalY);
            if (!Distance || Distance > MANDARAT_SPAWN_RADIUS) continue;
            if (RTWorldIsTileColliding(Runtime, World, X, Y, Mask)) continue;
            /* Client-side target selection is obstructed by room scenery. Keep initial spawns in the
               character-walkable line-of-sight around the portal; do not place them behind rocks/hills. */
            if (!RTWorldTraceMovement(Runtime, World, Area->ArrivalX, Area->ArrivalY, X, Y,
                    NULL, NULL, RUNTIME_WORLD_TILE_WALL, 0)) continue;
            CellX[Count] = X;
            CellY[Count] = Y;
            Count++;
        }
    }
    return Count;
}

static RTEntity MandaratNextCombatEntity(RTRuntimeRef Runtime, RTWorldRef World) {
    /* World166–171 reserve these MMAP slots for portals, encounter messages and scripted objects. */
    static const struct { Int32 First, Last; } Reserved[] = {
        {419, 421}, {700, 704}, {754, 757}, {802, 802}, {809, 942}, {944, 947}, {949, 949}, {952, 952}, {957, 959},
    };
    RTEntity Entity = { .WorldIndex = World->WorldIndex, .EntityType = RUNTIME_ENTITY_TYPE_MOB };
    Int32 Index = MAX(MANDARAT_FIRST_COMBAT_ENTITY_INDEX, World->Mandarat.NextCombatEntityIndex);
    while (Index <= UINT16_MAX) {
        for (Int32 Range = 0; Range < MANDARAT_COUNT(Reserved); Range++) {
            if (Index >= Reserved[Range].First && Index <= Reserved[Range].Last) {
                Index = Reserved[Range].Last + 1;
            }
        }
        Entity.EntityIndex = Index++;
        if (!RTWorldGetMobByID(Runtime, World, Entity)) {
            World->Mandarat.NextCombatEntityIndex = Index;
            return Entity;
        }
    }
    return kEntityNull;
}

static RTMobRef MandaratDefineEntity(RTRuntimeRef Runtime, RTWorldRef World, RTEntity Entity, Int32 Species, Int32 X, Int32 Y) {
    if (Species <= 0 || Species >= RUNTIME_MEMORY_MAX_MOB_DATA_COUNT || Runtime->MobData[Species].Index != Species ||
        World->MobTable.Count >= RUNTIME_MEMORY_MAX_MOB_COUNT) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Mandarat legacy mob skipped: dungeon=%d species=%d mobs=%d",
            World->DungeonID, Species, World->MobTable.Count);
        return NULL;
    }
    if (!Entity.Serial) return NULL;
    RTMobRef Mob = RTMobTableAppend(&World->MobTable);
    Mob->ID = Entity;
    Mob->Spawn.MobSpeciesID = Species;
    Mob->Spawn.AreaX = X;
    Mob->Spawn.AreaY = Y;
    Mob->Spawn.AreaWidth = 1;
    Mob->Spawn.AreaHeight = 1;
    Mob->Spawn.SpawnInterval = INT32_MAX;
    Mob->Spawn.SpawnDefault = 0;
    Mob->Data = &Runtime->MobData[Species];
    Mob->IsInfiniteSpawn = false;
    Mob->IsPermanentDeath = false;
    Mob->RemainingSpawnCount = 0;
    Mob->IsDead = true;
    Mob->IsSpawned = false;
    return Mob;
}

static Int32 MandaratSpawnEntity(RTRuntimeRef Runtime, RTWorldRef World, RTEntity Entity, Int32 Species, Int32 X, Int32 Y) {
    RTMobRef Mob = MandaratDefineEntity(Runtime, World, Entity, Species, X, Y);
    if (!Mob) return -1;
    Int32 Index = World->MobTable.Count - 1;
    RTWorldSpawnMob(Runtime, World, Mob);
    if (!Mob->IsSpawned) {
        World->MobTable.Count--;
        return -1;
    }
    Mob->RemainingFindCount = Mob->Data->FindCount;
    return Index;
}

static Int32 MandaratSpawnOrRespawnSlot(RTRuntimeRef Runtime, RTWorldRef World, Int32 Slot, Int32 Species, Int32 X, Int32 Y) {
    if (Species <= 0 || Species >= RUNTIME_MEMORY_MAX_MOB_DATA_COUNT || Runtime->MobData[Species].Index != Species) {
        return -1;
    }
    RTEntity Entity = { .WorldIndex = World->WorldIndex, .EntityType = RUNTIME_ENTITY_TYPE_MOB, .EntityIndex = Slot };
    RTMobRef Existing = RTWorldGetMobByID(Runtime, World, Entity);
    if (!Existing) {
        return MandaratSpawnEntity(Runtime, World, Entity, Species, X, Y);
    }
    if (RTMandaratLegacyIsPortalMarker(World, Existing) || Existing->Spawn.MobSpeciesID == MANDARAT_CHEST) {
        return -1;
    }
    if (Existing->IsSpawned) {
        RTWorldDespawnMob(Runtime, World, Existing);
    }
    Existing->Spawn.MobSpeciesID = Species;
    Existing->Data = &Runtime->MobData[Species];
    Existing->Spawn.AreaX = X;
    Existing->Spawn.AreaY = Y;
    Existing->Spawn.AreaWidth = 1;
    Existing->Spawn.AreaHeight = 1;
    Existing->Spawn.SpawnInterval = INT32_MAX;
    Existing->Spawn.SpawnDefault = 0;
    Existing->IsInfiniteSpawn = false;
    Existing->IsPermanentDeath = false;
    Existing->IsKilled = false;
    Existing->IsDead = true;
    Existing->IsSpawned = false;
    Existing->RemainingSpawnCount = 0;
    Existing->Aggro.Count = 0;
    Existing->DropOwner = kEntityNull;
    RTWorldSpawnMob(Runtime, World, Existing);
    if (!Existing->IsSpawned) return -1;
    Existing->RemainingFindCount = Existing->Data->FindCount;
    return (Int32)(Existing - World->MobTable.Mobs);
}

static Void MandaratDefineOneMarker(RTRuntimeRef Runtime, RTWorldRef World, Int32 Slot, Int32 X, Int32 Y, Int32* Count) {
    RTEntity Entity = { .WorldIndex = World->WorldIndex, .EntityType = RUNTIME_ENTITY_TYPE_MOB, .EntityIndex = Slot };
    if (RTWorldGetMobByID(Runtime, World, Entity)) return;
    RTMobRef Mob = MandaratDefineEntity(Runtime, World, Entity, MANDARAT_MISSION_NPC_MARKER, X, Y);
    if (!Mob) return;
    Mob->Spawn.SpawnDefault = 1;
    (*Count)++;
}

static Void MandaratDefinePortalMarkers(RTRuntimeRef Runtime, RTWorldRef World) {
    if (!Runtime || Runtime->MobData[MANDARAT_MISSION_NPC_MARKER].Index != MANDARAT_MISSION_NPC_MARKER) return;
    /* Register the native and homologation mission NPC slots (646) before the initial mob update. */
    Int32 Count = 0;
    MandaratDefineOneMarker(Runtime, World, MANDARAT_ENTRANCE_TRIGGER_SLOT,
        kEntranceTriggerPosition.X, kEntranceTriggerPosition.Y, &Count);
    for (Int32 Room = 0; Room < RUNTIME_MANDARAT_ROOM_COUNT; Room++) {
        MandaratDefineOneMarker(Runtime, World, MANDARAT_HUB_PORTAL_BLOCKER_SLOT + Room,
            kOfficialHubBlockerPositions[Room].X, kOfficialHubBlockerPositions[Room].Y, &Count);
        MandaratDefineOneMarker(Runtime, World, MANDARAT_RETURN_PORTAL_SLOT + Room,
            kOfficialReturnBlockerPositions[Room].X, kOfficialReturnBlockerPositions[Room].Y, &Count);
        MandaratDefineOneMarker(Runtime, World, MANDARAT_HUB_TRIGGER_SLOT + Room,
            kOfficialHubTriggerPositions[Room].X, kOfficialHubTriggerPositions[Room].Y, &Count);
    }
    MandaratDefineOneMarker(Runtime, World, MANDARAT_BOSS_PORTAL_SLOT,
        kOfficialBossBlockerPosition.X, kOfficialBossBlockerPosition.Y, &Count);
    MandaratDefineOneMarker(Runtime, World, MANDARAT_BOSS_TRIGGER_SLOT,
        kOfficialBossTriggerPosition.X, kOfficialBossTriggerPosition.Y, &Count);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Mandarat portal markers initialized: dungeon=%d count=%d", World->DungeonID, Count);
}

static Int32 MandaratSpawnMob(RTRuntimeRef Runtime, RTWorldRef World, Int32 Species, Int32 X, Int32 Y) {
    return MandaratSpawnEntity(Runtime, World, MandaratNextCombatEntity(Runtime, World), Species, X, Y);
}

static Void MandaratTrackMob(RTWorldRef World, Int32 Index) {
    if (Index < 0) return;
    if (World->Mandarat.MobFirst < 0 || Index < World->Mandarat.MobFirst) World->Mandarat.MobFirst = Index;
    if (Index > World->Mandarat.MobLast) World->Mandarat.MobLast = Index;
}

static Void MandaratPickCell(RTWorldRef World, const MandaratArea* Area, Int32* CellX, Int32* CellY, Int32* Count,
                             Int32* X, Int32* Y) {
    *X = Area->ArrivalX;
    *Y = Area->ArrivalY;
    if (!Count || *Count <= 0) return;
    /* Draw without replacement so 20-35 mobs do not overlap on the same tiles. */
    Int32 Cell = RandomRange(&World->Seed, 0, *Count - 1);
    *X = CellX[Cell];
    *Y = CellY[Cell];
    (*Count)--;
    CellX[Cell] = CellX[*Count];
    CellY[Cell] = CellY[*Count];
}

static Int32 MandaratRewardCommonSpecies(RTWorldRef World) {
    const Int32* Commons = kRewardThemes[World->Mandarat.Theme].Commons;
    Int32 Size = 0;
    while (Size < MANDARAT_COUNT(kRewardThemes[0].Commons) && Commons[Size]) Size++;
    return RTMandaratLegacySpecies(World->Mandarat.Level, Commons[RandomRange(&World->Seed, 0, Size - 1)]);
}

static Int32 MandaratRandomBetween(RTWorldRef World, Int32 Min, Int32 Max) {
    if (Max < Min) Max = Min;
    return RandomRange(&World->Seed, Min, Max);
}

static Void MandaratScheduleSpawnDelay(RTWorldRef World, Timestamp Now) {
    Int32 MinDelay = (Int32)ServerOptionsGet()->MandaratLegacySpawnDelayMinMs;
    Int32 MaxDelay = (Int32)ServerOptionsGet()->MandaratLegacySpawnDelayMaxMs;
    if (MaxDelay < MinDelay) MaxDelay = MinDelay;
    World->Mandarat.ExplorationNextSpawnAt = Now + (Timestamp)MandaratRandomBetween(World, MinDelay, MaxDelay);
}

static Bool MandaratSpawnOneExplorationMob(RTRuntimeRef Runtime, RTWorldRef World) {
    static Int32 CellX[MANDARAT_MAX_CELLS];
    static Int32 CellY[MANDARAT_MAX_CELLS];
    const MandaratArea* Area = &kStart;
    Int32 CellCount = MandaratCollectCells(Runtime, World, Area, CellX, CellY);

    /* Keep successive spawns off the exact same tile while avoiding already active hub mobs. */
    for (Int32 Cell = 0; Cell < CellCount;) {
        Bool TooClose = false;
        for (Int32 MobIndex = World->Mandarat.MobFirst; MobIndex >= 0 && MobIndex <= World->Mandarat.MobLast &&
             MobIndex < World->MobTable.Count; MobIndex++) {
            RTMobRef Existing = &World->MobTable.Mobs[MobIndex];
            if (!RTMobIsAlive(Existing)) continue;
            if (CellX[Cell] == Existing->Movement.PositionCurrent.X &&
                CellY[Cell] == Existing->Movement.PositionCurrent.Y) {
                TooClose = true;
                break;
            }
        }
        if (TooClose) {
            CellCount--;
            CellX[Cell] = CellX[CellCount];
            CellY[Cell] = CellY[CellCount];
        } else {
            Cell++;
        }
    }

    if (!CellCount) return false;
    Int32 X = 0, Y = 0;
    MandaratPickCell(World, Area, CellX, CellY, &CellCount, &X, &Y);
    Int32 Spawned = World->Mandarat.ExplorationSpawnedMobs - World->Mandarat.ExplorationWaveSpawnRemaining;
    Int32 Variant = (World->Mandarat.ExplorationGuardStart + Spawned) % MANDARAT_COUNT(kExplorationGuards);
    Int32 Species = RTMandaratLegacySpecies(World->Mandarat.Level, kExplorationGuards[Variant]);
    Int32 MobIndex = -1;
    if (World->Mandarat.ExplorationTotalMobs >= 32 && Spawned >= 0 && Spawned < MANDARAT_HUB_MOB_COUNT) {
        MobIndex = MandaratSpawnOrRespawnSlot(Runtime, World,
            MANDARAT_HUB_MOB_FIRST_SLOT + Spawned, Species, X, Y);
    }
    if (MobIndex < 0 && World->Mandarat.ExplorationTotalMobs < 32) {
        MobIndex = MandaratSpawnMob(Runtime, World, Species, X, Y);
    }
    if (MobIndex < 0) return false;
    MandaratTrackMob(World, MobIndex);
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Mandarat legacy staged spawn: dungeon=%d world=%d room=%d entity=%u species=%d pos=(%d,%d) pending=%d",
        World->DungeonID, World->WorldIndex, World->Mandarat.CurrentRoom,
        (UInt32)World->MobTable.Mobs[MobIndex].ID.EntityIndex, Species, X, Y,
        World->Mandarat.ExplorationWaveSpawnRemaining - 1);
    return true;
}

static Void MandaratSpawnExplorationWave(RTRuntimeRef Runtime, RTWorldRef World) {
    (void)Runtime;
    Int32 WaveSize = RTMandaratLegacyWaveSize(World->Mandarat.ExplorationTotalMobs,
        World->Mandarat.ExplorationWaveIndex);
    if (WaveSize <= 0) return;

    if (World->Mandarat.ExplorationWaveIndex == 0) {
        World->Mandarat.MobFirst = -1;
        World->Mandarat.MobLast = -1;
    }
    World->Mandarat.ExplorationWaveSpawnRemaining = WaveSize;
    World->Mandarat.ExplorationSpawnedMobs += WaveSize;
    World->Mandarat.ExplorationWaveIndex++;
    MandaratScheduleSpawnDelay(World, GetMonotonicMilliseconds());
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Mandarat legacy wave queued: dungeon=%d world=%d room=%d wave=%d/%d size=%d total=%d scheduled=%d",
        World->DungeonID, World->WorldIndex, World->Mandarat.CurrentRoom,
        World->Mandarat.ExplorationWaveIndex, World->Mandarat.ExplorationWaveCount,
        WaveSize, World->Mandarat.ExplorationTotalMobs, World->Mandarat.ExplorationSpawnedMobs);
}

static Bool MandaratHazardIndexInUse(RTWorldRef World, Int32 MobIndex) {
    for (Int32 Index = 0; Index < World->Mandarat.HazardCount; Index++) {
        if (World->Mandarat.Hazards[Index].MobIndex == MobIndex) return true;
    }
    return false;
}

static Int32 MandaratSpawnOrRecycleHazard(RTRuntimeRef Runtime, RTWorldRef World, Int32 Species, Int32 X, Int32 Y) {
    if (Species <= 0 || Species >= RUNTIME_MEMORY_MAX_MOB_DATA_COUNT || Runtime->MobData[Species].Index != Species) {
        return -1;
    }
    for (Int32 Index = 0; Index < World->MobTable.Count; Index++) {
        RTMobRef Mob = &World->MobTable.Mobs[Index];
        if (Mob->IsSpawned || Mob->Spawn.MobSpeciesID != Species || MandaratHazardIndexInUse(World, Index)) continue;
        Mob->Data = &Runtime->MobData[Species];
        Mob->Spawn.AreaX = X;
        Mob->Spawn.AreaY = Y;
        Mob->Spawn.AreaWidth = 1;
        Mob->Spawn.AreaHeight = 1;
        Mob->IsPermanentDeath = false;
        Mob->IsKilled = false;
        Mob->IsDead = true;
        Mob->Aggro.Count = 0;
        Mob->DropOwner = kEntityNull;
        RTWorldSpawnMob(Runtime, World, Mob);
        if (!Mob->IsSpawned) return -1;
        return Index;
    }
    return MandaratSpawnMob(Runtime, World, Species, X, Y);
}

static Void MandaratDetonateHazard(RTRuntimeRef Runtime, RTWorldRef World, Int32 HazardSlot, Bool ApplyDamage) {
    Int32 MobIndex = World->Mandarat.Hazards[HazardSlot].MobIndex;
    Int32 X = World->Mandarat.Hazards[HazardSlot].X;
    Int32 Y = World->Mandarat.Hazards[HazardSlot].Y;
    UInt32 ActionID = World->Mandarat.Hazards[HazardSlot].ActionID;
    RTMobRef Hazard = (MobIndex >= 0 && MobIndex < World->MobTable.Count) ? &World->MobTable.Mobs[MobIndex] : NULL;
    RTEntity Source = Hazard ? Hazard->ID : kEntityNull;
    UInt64 MobHP = Hazard ? (UInt64)MAX(0, Hazard->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]) : 0;

    if (ApplyDamage) {
        RTEventData EventData = { 0 };
        EventData.MobHazard.ActionID = ActionID;
        EventData.MobHazard.MobHP = MobHP;
        RTRuntimeBroadcastEventData(Runtime, RUNTIME_EVENT_MOB_HAZARD_DETONATE,
            World, Source, kEntityNull, X, Y, EventData);

        for (Int32 C = 0; C < World->CharacterCount; C++) {
            RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, World->Characters[C]);
            if (!Character || Character->Info.Position.WorldID != World->WorldIndex ||
                !RTCharacterIsAlive(Runtime, Character) || RTCharacterIsGMInvisible(Character)) continue;
            RTMovementUpdateDeadReckoning(Runtime, &Character->Movement);
            Int32 DX = Character->Movement.PositionCurrent.X - X;
            Int32 DY = Character->Movement.PositionCurrent.Y - Y;
            if (DX * DX + DY * DY > MANDARAT_HAZARD_AOE_RADIUS * MANDARAT_HAZARD_AOE_RADIUS) continue;

            /* Juramento da Protecao: leva o dano, com os proprios atributos, quem protege */
            RTCharacterRef Guard = Runtime->OnDamageGuard ? Runtime->OnDamageGuard(Runtime, Character) : NULL;
            RTCharacterRef Victim = Guard ? Guard : Character;
            Int32 Damage = 0;
            if (Hazard && Hazard->Data && Hazard->Data->DefaultSkill.PhysicalAttackMax > 0) {
                Int32 MinAtk = Hazard->Data->DefaultSkill.PhysicalAttackMin;
                Int32 MaxAtk = MAX(MinAtk, Hazard->Data->DefaultSkill.PhysicalAttackMax);
                Hazard->Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK] = RandomRange(&World->Seed, MinAtk, MaxAtk);
                Hazard->Attributes.Values[RUNTIME_ATTRIBUTE_MAGIC_ATTACK] = Hazard->Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK];
                struct _RTBattleResult Result = { 0 };
                struct _RTBattleAttributes Defender = RTBattlePveDefender(&Victim->Attributes);
                RTCalculateNormalAttackResult(Runtime, RUNTIME_BATTLE_SKILL_TYPE_SWORD,
                    Hazard->Data->Level, &Hazard->Attributes,
                    Victim->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level, &Defender, &Result);
                Damage = (Int32)Result.AppliedDamage;
            } else {
                Int64 MaxHP = MAX(1, Victim->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX]);
                Damage = (Int32)MAX(1, (MaxHP * 25) / 100);
            }
            if (Damage > 0) {
                RTCharacterApplyDamage(Runtime, Victim, Source, Damage);
                if (Guard) RTCharacterNotifyData(Runtime, Guard, RUNTIME_CHARACTER_DATA_TYPE_HP);
            }
        }
    }

    if (Hazard && Hazard->IsSpawned) {
        Hazard->IsKilled = true;
        RTWorldDespawnMob(Runtime, World, Hazard);
    }
}

static Void MandaratClearHazards(RTRuntimeRef Runtime, RTWorldRef World) {
    for (Int32 Index = 0; Index < World->Mandarat.HazardCount; Index++) {
        MandaratDetonateHazard(Runtime, World, Index, false);
    }
    World->Mandarat.HazardCount = 0;
    World->Mandarat.NextHazardWaveAt = 0;
}

static Void MandaratDespawnAllVisualPortals(RTRuntimeRef Runtime, RTWorldRef World, Int32 KeepSlot) {
    for (Int32 Index = 0; Index < World->MobTable.Count; Index++) {
        RTMobRef Mob = &World->MobTable.Mobs[Index];
        if (!Mob->IsSpawned || !RTMandaratLegacyIsVisualPortal(World, Mob)) continue;
        if (KeepSlot > 0 && Mob->ID.EntityIndex == KeepSlot) continue;
        Mob->IsKilled = true;
        RTWorldDespawnMob(Runtime, World, Mob);
    }
}

static Void MandaratEnsureHubBlockersLocked(RTRuntimeRef Runtime, RTWorldRef World) {
    for (Int32 Offset = 0; Offset <= RUNTIME_MANDARAT_ROOM_COUNT; Offset++) {
        Int32 Slot = (Offset < RUNTIME_MANDARAT_ROOM_COUNT)
            ? (MANDARAT_HUB_PORTAL_BLOCKER_SLOT + Offset)
            : MANDARAT_BOSS_PORTAL_SLOT;
        RTMobRef Blocker = RTWorldGetMob(Runtime, World, Slot);
        if (!Blocker || !RTMandaratLegacyIsPortalMarker(World, Blocker) || Blocker->IsSpawned) continue;
        Blocker->Spawn.SpawnDefault = 1;
        Blocker->IsPermanentDeath = false;
        Blocker->IsKilled = false;
        Blocker->IsDead = true;
        RTWorldSpawnMob(Runtime, World, Blocker);
    }
}

static Void MandaratClearRoomVisualsAndHazards(RTRuntimeRef Runtime, RTWorldRef World) {
    MandaratClearHazards(Runtime, World);
    MandaratDespawnAllVisualPortals(Runtime, World, 0);
    World->Mandarat.VisualPortalEntityIndex = 0;
    for (Int32 Index = 0; Index < World->MobTable.Count; Index++) {
        RTMobRef Mob = &World->MobTable.Mobs[Index];
        if (Mob->IsSpawned && (RTMandaratLegacyIsPoisonTrap(World, Mob) || RTMandaratLegacyIsHazardMob(World, Mob))) {
            Mob->IsKilled = true;
            RTWorldDespawnMob(Runtime, World, Mob);
        }
    }
}

static Void MandaratUpdateHazards(RTRuntimeRef Runtime, RTWorldRef World, Int32 HazardSpecies, UInt32 ActionID,
                                  Int32 WaveCount, const MandaratArea* Area) {
    Timestamp Now = GetMonotonicMilliseconds();
    for (Int32 Index = 0; Index < World->Mandarat.HazardCount;) {
        if (World->Mandarat.Hazards[Index].DetonateAt <= Now) {
            MandaratDetonateHazard(Runtime, World, Index, true);
            World->Mandarat.HazardCount--;
            World->Mandarat.Hazards[Index] = World->Mandarat.Hazards[World->Mandarat.HazardCount];
        } else {
            Index++;
        }
    }

    if (World->Mandarat.NextHazardWaveAt <= 0 || Now < World->Mandarat.NextHazardWaveAt) return;
    World->Mandarat.NextHazardWaveAt = Now + MANDARAT_HAZARD_WAVE_INTERVAL_MS;
    if (HazardSpecies <= 0 || HazardSpecies >= RUNTIME_MEMORY_MAX_MOB_DATA_COUNT ||
        Runtime->MobData[HazardSpecies].Index != HazardSpecies) return;

    static Int32 CellX[MANDARAT_MAX_CELLS];
    static Int32 CellY[MANDARAT_MAX_CELLS];
    Int32 CellCount = MandaratCollectCells(Runtime, World, Area, CellX, CellY);
    if (!CellCount) return;

    Int32 FreeSlots = RUNTIME_MANDARAT_MAX_HAZARDS - World->Mandarat.HazardCount;
    Int32 Count = MIN(WaveCount, MIN(FreeSlots, CellCount));
    for (Int32 Index = 0; Index < Count; Index++) {
        Int32 X = 0, Y = 0;
        MandaratPickCell(World, Area, CellX, CellY, &CellCount, &X, &Y);
        Int32 MobIndex = MandaratSpawnOrRecycleHazard(Runtime, World, HazardSpecies, X, Y);
        if (MobIndex < 0) break;
        Int32 Slot = World->Mandarat.HazardCount++;
        World->Mandarat.Hazards[Slot].MobIndex = MobIndex;
        World->Mandarat.Hazards[Slot].DetonateAt = Now + MANDARAT_HAZARD_FUSE_MS;
        World->Mandarat.Hazards[Slot].X = X;
        World->Mandarat.Hazards[Slot].Y = Y;
        World->Mandarat.Hazards[Slot].ActionID = ActionID;
        RTEventData Tel = { 0 };
        Tel.MobHazard.ActionID = ActionID;
        RTRuntimeBroadcastEventData(Runtime, RUNTIME_EVENT_MOB_HAZARD_TELEGRAPH,
            World, World->MobTable.Mobs[MobIndex].ID, kEntityNull, X, Y, Tel);
    }
    World->Mandarat.HazardWavesSpawned++;
}

static Bool MandaratSpawnGoldRoomWave(RTRuntimeRef Runtime, RTWorldRef World) {
    if (World->Mandarat.CurrentRoom < 0 || World->Mandarat.CurrentRoom >= RUNTIME_MANDARAT_ROOM_COUNT) return false;
    static Int32 CellX[MANDARAT_MAX_CELLS];
    static Int32 CellY[MANDARAT_MAX_CELLS];
    const MandaratArea* Area = &kRooms[World->Mandarat.CurrentRoom];
    Int32 CellCount = MandaratCollectCells(Runtime, World, Area, CellX, CellY);
    if (!CellCount) return false;

    World->Mandarat.GoldRoomStage = 1;
    World->Mandarat.RewardLeadersSpawned = true;
    Int32 Level = World->Mandarat.Level;
    Int32 X = 0, Y = 0;

    Int32 Leader = RTMandaratLegacySpecies(Level, 3789);
    MandaratPickCell(World, Area, CellX, CellY, &CellCount, &X, &Y);
    MandaratTrackMob(World, MandaratSpawnMob(Runtime, World, Leader, X, Y));

    Int32 Sp3788 = RTMandaratLegacySpecies(Level, 3788);
    Int32 Sp3790 = RTMandaratLegacySpecies(Level, 3790);
    Int32 Half = MIN(24, CellCount);
    for (Int32 Index = 0; Index < Half && CellCount > 0; Index++) {
        MandaratPickCell(World, Area, CellX, CellY, &CellCount, &X, &Y);
        MandaratTrackMob(World, MandaratSpawnMob(Runtime, World, Sp3788, X, Y));
    }
    Half = MIN(24, CellCount);
    for (Int32 Index = 0; Index < Half && CellCount > 0; Index++) {
        MandaratPickCell(World, Area, CellX, CellY, &CellCount, &X, &Y);
        MandaratTrackMob(World, MandaratSpawnMob(Runtime, World, Sp3790, X, Y));
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Mandarat legacy gold wave: dungeon=%d world=%d room=%d mobs=%d..%d",
        World->DungeonID, World->WorldIndex, World->Mandarat.CurrentRoom,
        World->Mandarat.MobFirst, World->Mandarat.MobLast);
    return true;
}

static Void MandaratMaybeSpawnPriestTraps(RTRuntimeRef Runtime, RTWorldRef World) {
    if (World->Mandarat.RoomKind != RUNTIME_MANDARAT_ROOM_REWARD ||
        World->Mandarat.Theme != MANDARAT_THEME_PRIEST ||
        !World->Mandarat.RewardLeadersSpawned ||
        World->Mandarat.PoisonTrapsSpawned ||
        World->Mandarat.CurrentRoom < 0 ||
        World->Mandarat.CurrentRoom >= RUNTIME_MANDARAT_ROOM_COUNT) return;

    Int32 Grade = World->Mandarat.Level;
    Int32 Leader = RTMandaratLegacySpecies(Grade, kRewardThemes[MANDARAT_THEME_PRIEST].Leader);
    Int32 Alternate = RTMandaratLegacySpecies(Grade, kRewardThemes[MANDARAT_THEME_PRIEST].AlternateLeader);
    RTMobRef FallenLeader = NULL;
    for (Int32 Index = World->Mandarat.MobFirst; Index >= 0 && Index <= World->Mandarat.MobLast && Index < World->MobTable.Count; Index++) {
        RTMobRef Mob = &World->MobTable.Mobs[Index];
        if (Mob->IsKilled && (Mob->Spawn.MobSpeciesID == Leader || (Alternate && Mob->Spawn.MobSpeciesID == Alternate))) {
            FallenLeader = Mob;
            break;
        }
    }
    if (!FallenLeader) return;

    World->Mandarat.PoisonTrapsSpawned = true;
    Int32 TrapSpecies = RTMandaratLegacySpecies(Grade, MANDARAT_POISON_TRAP);
    if (Runtime->MobData[TrapSpecies].Index != TrapSpecies) return;

    static Int32 CellX[MANDARAT_MAX_CELLS];
    static Int32 CellY[MANDARAT_MAX_CELLS];
    const MandaratArea* Area = &kRooms[World->Mandarat.CurrentRoom];
    Int32 CellCount = MandaratCollectCells(Runtime, World, Area, CellX, CellY);
    Int32 Count = MIN(MANDARAT_PRIEST_TRAPS, CellCount);
    for (Int32 Index = 0; Index < Count; Index++) {
        Int32 X = 0, Y = 0;
        MandaratPickCell(World, Area, CellX, CellY, &CellCount, &X, &Y);
        MandaratSpawnMob(Runtime, World, TrapSpecies, X, Y);
    }
}

static Bool MandaratSpawnRewardLeaders(RTRuntimeRef Runtime, RTWorldRef World) {
    Int32 Theme = World->Mandarat.Theme;
    Int32 Base = kRewardThemes[Theme].Leader;
    Int32 Alternate = kRewardThemes[Theme].AlternateLeader;
    if (Alternate && RandomRange(&World->Seed, 0, 1)) Base = Alternate;

    static Int32 CellX[MANDARAT_MAX_CELLS];
    static Int32 CellY[MANDARAT_MAX_CELLS];
    const MandaratArea* Area = &kRooms[World->Mandarat.CurrentRoom];
    Int32 CellCount = MandaratCollectCells(Runtime, World, Area, CellX, CellY);
    Int32 X = 0, Y = 0;
    Int32 Leader = RTMandaratLegacySpecies(World->Mandarat.Level, Base);
    if (Leader) {
        if (!CellCount) return false;
        MandaratPickCell(World, Area, CellX, CellY, &CellCount, &X, &Y);
        Int32 Index = MandaratSpawnMob(Runtime, World, Leader, X, Y);
        if (Index < 0) return false;
        MandaratTrackMob(World, Index);
    }
    Int32 Special = 0;
    if (CellCount > 0 && RandomRange(&World->Seed, 0, 99) < (Int32)ServerOptionsGet()->MandaratLegacySpecialBossPercent) {
        MandaratPickCell(World, Area, CellX, CellY, &CellCount, &X, &Y);
        Base = kSpecialBosses[RandomRange(&World->Seed, 0, MANDARAT_COUNT(kSpecialBosses) - 1)];
        Special = RTMandaratLegacySpecies(World->Mandarat.Level, Base);
        MandaratTrackMob(World, MandaratSpawnMob(Runtime, World, Special, X, Y));
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Mandarat legacy reward leaders: dungeon=%d world=%d room=%d theme=%d leader=%d special=%d",
        World->DungeonID, World->WorldIndex, World->Mandarat.CurrentRoom, Theme, Leader, Special);
    return true;
}

static Bool MandaratSpawnRewardChest(RTRuntimeRef Runtime, RTWorldRef World) {
    if (World->Mandarat.RewardChestMobIndex >= 0) return true;
    Int32 Theme = World->Mandarat.Theme;
    Int32 Grade = World->Mandarat.Level;
    Int32 Species = RTMandaratLegacySpecies(Grade, kRewardThemes[Theme].Chest);
    if (!Species) return true;

    Int32 Leader = RTMandaratLegacySpecies(Grade, kRewardThemes[Theme].Leader);
    Int32 Alternate = RTMandaratLegacySpecies(Grade, kRewardThemes[Theme].AlternateLeader);
    RTMobRef FallenLeader = NULL;
    if (Leader > 0 || Alternate > 0) {
        for (Int32 Index = World->Mandarat.MobFirst; Index >= 0 && Index <= World->Mandarat.MobLast && Index < World->MobTable.Count; Index++) {
            RTMobRef Mob = &World->MobTable.Mobs[Index];
            if (Mob->IsKilled && (Mob->Spawn.MobSpeciesID == Leader ||
                (Alternate && Mob->Spawn.MobSpeciesID == Alternate))) {
                FallenLeader = Mob;
                break;
            }
        }
    } else if (World->Mandarat.MobFirst >= 0 && World->Mandarat.MobLast >= World->Mandarat.MobFirst) {
        for (Int32 Index = MIN(World->Mandarat.MobLast, World->MobTable.Count - 1); Index >= World->Mandarat.MobFirst; Index--) {
            RTMobRef Mob = &World->MobTable.Mobs[Index];
            if (RTMandaratLegacyIsPortalMarker(World, Mob) || RTMandaratLegacyIsVisualPortal(World, Mob) ||
                RTMandaratLegacyIsHazardMob(World, Mob) || RTMandaratLegacyIsPoisonTrap(World, Mob)) continue;
            if (Mob->IsKilled) {
                FallenLeader = Mob;
                break;
            }
        }
    }
    if (!FallenLeader) return true;

    RTDungeonDataRef Dungeon = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    if (!Dungeon) return true;
    Bool HasPool = false;
    for (Int32 Index = 0; Index < Dungeon->DropItemCount; Index++) {
        if (Dungeon->DropItems[Index].MobSpeciesID == Species && Dungeon->DropItems[Index].Item.DropRate > 0) {
            HasPool = true;
            break;
        }
    }
    if (!HasPool) return true;

    Int32 FallenSpecies = FallenLeader->Spawn.MobSpeciesID;
    Int32 SpawnX = FallenLeader->Movement.PositionCurrent.X;
    Int32 SpawnY = FallenLeader->Movement.PositionCurrent.Y;
    if (SpawnX <= 0 && SpawnY <= 0 &&
        World->Mandarat.CurrentRoom >= 0 && World->Mandarat.CurrentRoom < RUNTIME_MANDARAT_ROOM_COUNT) {
        SpawnX = kRooms[World->Mandarat.CurrentRoom].ArrivalX;
        SpawnY = kRooms[World->Mandarat.CurrentRoom].ArrivalY;
    }
    Int32 Chest = MandaratSpawnMob(Runtime, World, Species, SpawnX, SpawnY);
    if (Chest < 0) return false;
    World->MobTable.Mobs[Chest].Spawn.Type = 1;
    World->Mandarat.RewardChestMobIndex = Chest;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Mandarat legacy reward chest: dungeon=%d room=%d leader=%d species=%d",
        World->DungeonID, World->Mandarat.CurrentRoom, FallenSpecies, Species);
    return true;
}

static Int32 MandaratPickUnusedTheme(RTWorldRef World) {
    Int32 Free[MANDARAT_COUNT(kRewardThemes)];
    Int32 FreeCount = 0;
    for (Int32 Index = 0; Index < MANDARAT_COUNT(kRewardThemes); Index++) {
        if (!(World->Mandarat.UsedThemes & (1u << Index))) Free[FreeCount++] = Index;
    }
    if (FreeCount == 0) {
        World->Mandarat.UsedThemes = 0;
        for (Int32 Index = 0; Index < MANDARAT_COUNT(kRewardThemes); Index++) Free[FreeCount++] = Index;
    }
    Int32 Theme = Free[RandomRange(&World->Seed, 0, FreeCount - 1)];
    World->Mandarat.UsedThemes |= 1u << Theme;
    return Theme;
}

static Void MandaratPopulate(RTRuntimeRef Runtime, RTWorldRef World, const MandaratArea* Area, Int32 Kind) {
    static Int32 CellX[MANDARAT_MAX_CELLS];
    static Int32 CellY[MANDARAT_MAX_CELLS];
    Int32 CellCount = MandaratCollectCells(Runtime, World, Area, CellX, CellY);
    Int32 Level = World->Mandarat.Level;
    Int32 X = 0, Y = 0;

    World->Mandarat.MobFirst = -1;
    World->Mandarat.MobLast = -1;
    World->Mandarat.RoomCleared = false;
    World->Mandarat.RewardLeadersSpawned = false;
    World->Mandarat.RewardChestMobIndex = -1;
    World->Mandarat.GoldRoomStage = 0;
    World->Mandarat.PoisonTrapsSpawned = false;
    World->Mandarat.NextHazardWaveAt = 0;
    World->Mandarat.HazardWavesSpawned = 0;
    World->Mandarat.HazardCount = 0;
    World->Mandarat.Theme = Kind == RUNTIME_MANDARAT_ROOM_REWARD ?
        MandaratPickUnusedTheme(World) : -1;
    if (Kind != RUNTIME_MANDARAT_ROOM_EXPLORATION && !CellCount) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Mandarat legacy room has no valid spawn cells: dungeon=%d room=%d kind=%d",
            World->DungeonID, World->Mandarat.CurrentRoom, Kind);
        return;
    }
    Int32 Theme = World->Mandarat.Theme;
    Int32 Commons = 0, Bosses = 0;

    if (Kind == RUNTIME_MANDARAT_ROOM_BOSS) {
        Int32 BossX = Area->ArrivalX, BossY = Area->ArrivalY;
        MandaratPickCell(World, Area, CellX, CellY, &CellCount, &BossX, &BossY);
        World->Mandarat.BossMobIndex = MandaratSpawnMob(Runtime, World,
            RTMandaratLegacySpecies(Level, MANDARAT_FINAL_BOSS), BossX, BossY);
        MandaratTrackMob(World, World->Mandarat.BossMobIndex);
        Bosses = World->Mandarat.BossMobIndex >= 0;
        Int32 Adds = (Int32)ServerOptionsGet()->MandaratLegacyBossRoomAdds;
        for (Int32 Index = 0; Index < Adds && CellCount > 0; Index++) {
            MandaratPickCell(World, Area, CellX, CellY, &CellCount, &X, &Y);
            Int32 Base = kBossRoomAdds[RandomRange(&World->Seed, 0, MANDARAT_COUNT(kBossRoomAdds) - 1)];
            MandaratTrackMob(World, MandaratSpawnMob(Runtime, World, RTMandaratLegacySpecies(Level, Base), X, Y));
            Commons++;
        }
        World->Mandarat.NextHazardWaveAt = GetMonotonicMilliseconds() + MANDARAT_HAZARD_INITIAL_DELAY_MS;
    } else if (Kind == RUNTIME_MANDARAT_ROOM_EXPLORATION) {
        Commons = MandaratRandomBetween(World,
            (Int32)ServerOptionsGet()->MandaratLegacyExploreMobsMin,
            (Int32)ServerOptionsGet()->MandaratLegacyExploreMobsMax);
        World->Mandarat.ExplorationTotalMobs = Commons;
        World->Mandarat.ExplorationSpawnedMobs = 0;
        World->Mandarat.ExplorationWaveCount = RTMandaratLegacyWaveCount(Commons);
        World->Mandarat.ExplorationWaveIndex = 0;
        World->Mandarat.ExplorationGuardStart = RandomRange(&World->Seed, 0, MANDARAT_COUNT(kExplorationGuards) - 1);
        MandaratSpawnExplorationWave(Runtime, World);
    } else if (Theme == MANDARAT_THEME_GOLD) {
        Int32 TriggerSpecies = RTMandaratLegacySpecies(Level, MANDARAT_GOLD_TRIGGER);
        if (Runtime->MobData[TriggerSpecies].Index == TriggerSpecies) {
            MandaratPickCell(World, Area, CellX, CellY, &CellCount, &X, &Y);
            MandaratTrackMob(World, MandaratSpawnMob(Runtime, World, TriggerSpecies, X, Y));
            Commons = 1;
        } else {
            World->Mandarat.GoldRoomStage = 1;
            Commons = MIN(kRewardThemes[Theme].FixedCount, CellCount);
            for (Int32 Index = 0; Index < Commons; Index++) {
                MandaratPickCell(World, Area, CellX, CellY, &CellCount, &X, &Y);
                MandaratTrackMob(World, MandaratSpawnMob(Runtime, World, MandaratRewardCommonSpecies(World), X, Y));
            }
        }
    } else if (Theme == MANDARAT_THEME_MAZEL_SOLO) {
        Int32 Leader = RTMandaratLegacySpecies(Level, kRewardThemes[Theme].Leader);
        MandaratPickCell(World, Area, CellX, CellY, &CellCount, &X, &Y);
        MandaratTrackMob(World, MandaratSpawnMob(Runtime, World, Leader, X, Y));
        World->Mandarat.RewardLeadersSpawned = true;
        World->Mandarat.NextHazardWaveAt = GetMonotonicMilliseconds() + MANDARAT_HAZARD_INITIAL_DELAY_MS;
        Bosses = 1;
    } else {
        Int32 Fixed = kRewardThemes[Theme].FixedCount;
        Commons = Fixed > 0 ? Fixed : MandaratRandomBetween(World,
            (Int32)ServerOptionsGet()->MandaratLegacyRewardMobsMin,
            (Int32)ServerOptionsGet()->MandaratLegacyRewardMobsMax);
        Commons = MIN(Commons, CellCount);
        for (Int32 Index = 0; Index < Commons; Index++) {
            MandaratPickCell(World, Area, CellX, CellY, &CellCount, &X, &Y);
            MandaratTrackMob(World, MandaratSpawnMob(Runtime, World, MandaratRewardCommonSpecies(World), X, Y));
        }
    }

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Mandarat legacy room: dungeon=%d world=%d room=%d kind=%d theme=%d commons=%d bosses=%d cells=%d explorations=%d rewards=%d mobs=%d..%d",
        World->DungeonID, World->WorldIndex, World->Mandarat.CurrentRoom, Kind, Theme, Commons, Bosses, CellCount,
        World->Mandarat.ExplorationsCleared, World->Mandarat.RewardsCleared, World->Mandarat.MobFirst, World->Mandarat.MobLast);
}

static Int32 MandaratPickUnusedRoom(RTWorldRef World) {
    Int32 Free[RUNTIME_MANDARAT_ROOM_COUNT];
    Int32 FreeCount = 0;
    for (Int32 Index = 0; Index < RUNTIME_MANDARAT_ROOM_COUNT; Index++) {
        if (!(World->Mandarat.UsedRooms & (1u << Index))) Free[FreeCount++] = Index;
    }
    if (FreeCount == 0) return RandomRange(&World->Seed, 0, RUNTIME_MANDARAT_ROOM_COUNT - 1);
    return Free[RandomRange(&World->Seed, 0, FreeCount - 1)];
}

static Void MandaratPreparePortal(RTRuntimeRef Runtime, RTWorldRef World) {
    Bool Returning = World->Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_REWARD;
    Bool ToBoss = World->Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_EXPLORATION &&
        World->Mandarat.ExplorationsCleared == RUNTIME_MANDARAT_EXPLORATIONS - 1 &&
        World->Mandarat.RewardsCleared == RUNTIME_MANDARAT_REWARDS;
    if (!Returning && !ToBoss) return;
    Int32 Slot = Returning ? MANDARAT_RETURN_PORTAL_SLOT + World->Mandarat.CurrentRoom : MANDARAT_BOSS_PORTAL_SLOT;
    Int32 Npc = Returning ? MANDARAT_FIRST_RETURN_NPC + World->Mandarat.CurrentRoom : MANDARAT_BOSS_NPC;
    RTMobRef Portal = RTWorldGetMob(Runtime, World, Slot);
    if (!Portal || !RTMandaratLegacyIsPortalMarker(World, Portal)) return;
    World->Mandarat.PortalEntityIndex = Slot;
    World->Mandarat.PortalNpcID = Npc;
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Mandarat portal marker prepared: dungeon=%d room=%d entity=%d npc=%d pos=(%d,%d)",
        World->DungeonID, World->Mandarat.CurrentRoom, Slot, Npc, Portal->Spawn.AreaX, Portal->Spawn.AreaY);
}

static Void MandaratDespawnMarkerSlot(RTRuntimeRef Runtime, RTWorldRef World, Int32 Slot) {
    if (Slot <= 0) return;
    RTMobRef Marker = RTWorldGetMob(Runtime, World, Slot);
    if (!Marker || !Marker->IsSpawned) return;
    Marker->Spawn.SpawnDefault = 0;
    Marker->IsKilled = true;
    RTWorldDespawnMob(Runtime, World, Marker);
}

static Void MandaratActivatePortal(RTRuntimeRef Runtime, RTWorldRef World) {
    Int32 Level = World->Mandarat.Level;
    if (World->Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_EXPLORATION) {
        Bool ToBoss = World->Mandarat.ExplorationsCleared == RUNTIME_MANDARAT_EXPLORATIONS &&
            World->Mandarat.RewardsCleared == RUNTIME_MANDARAT_REWARDS;
        if (ToBoss) {
            World->Mandarat.PendingRewardRoom = -1;
            World->Mandarat.PortalEntityIndex = MANDARAT_BOSS_PORTAL_SLOT;
            World->Mandarat.PortalNpcID = MANDARAT_BOSS_NPC;
            MandaratDespawnAllVisualPortals(Runtime, World, MANDARAT_GOLDEN_VISUAL_PORTAL_SLOT);
            MandaratDespawnMarkerSlot(Runtime, World, MANDARAT_BOSS_PORTAL_SLOT);
            Int32 VisualSpecies = RTMandaratLegacySpecies(Level, MANDARAT_GOLDEN_DECORATION);
            MandaratSpawnOrRespawnSlot(Runtime, World, MANDARAT_GOLDEN_VISUAL_PORTAL_SLOT,
                VisualSpecies, kGoldenPortalPosition.X, kGoldenPortalPosition.Y);
            World->Mandarat.VisualPortalEntityIndex = MANDARAT_GOLDEN_VISUAL_PORTAL_SLOT;
        } else {
            Int32 Room = MandaratPickUnusedRoom(World);
            World->Mandarat.PendingRewardRoom = Room;
            World->Mandarat.PortalEntityIndex = MANDARAT_HUB_PORTAL_BLOCKER_SLOT + Room;
            World->Mandarat.PortalNpcID = MANDARAT_FIRST_HUB_NPC + 2 * Room;
            MandaratDespawnAllVisualPortals(Runtime, World, MANDARAT_HUB_VISUAL_PORTAL_SLOT + Room);
            MandaratDespawnMarkerSlot(Runtime, World, MANDARAT_HUB_PORTAL_BLOCKER_SLOT + Room);
            Int32 VisualSpecies = RTMandaratLegacySpecies(Level, MANDARAT_DECORATION);
            MandaratSpawnOrRespawnSlot(Runtime, World, MANDARAT_HUB_VISUAL_PORTAL_SLOT + Room,
                VisualSpecies, kHubPortalPositions[Room].X, kHubPortalPositions[Room].Y);
            World->Mandarat.VisualPortalEntityIndex = MANDARAT_HUB_VISUAL_PORTAL_SLOT + Room;
        }
    } else if (World->Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_REWARD &&
               World->Mandarat.CurrentRoom >= 0 &&
               World->Mandarat.CurrentRoom < RUNTIME_MANDARAT_ROOM_COUNT) {
        Int32 Room = World->Mandarat.CurrentRoom;
        /* Reward clear: despawn room return blocker, despawn spent hub visual and relock hub blocker, spawn return visual. */
        MandaratDespawnMarkerSlot(Runtime, World, MANDARAT_RETURN_PORTAL_SLOT + Room);
        MandaratDespawnAllVisualPortals(Runtime, World, MANDARAT_RETURN_VISUAL_PORTAL_SLOT + Room);
        RTMobRef HubBlocker = RTWorldGetMob(Runtime, World, MANDARAT_HUB_PORTAL_BLOCKER_SLOT + Room);
        if (HubBlocker && RTMandaratLegacyIsPortalMarker(World, HubBlocker) && !HubBlocker->IsSpawned) {
            HubBlocker->Spawn.SpawnDefault = 1;
            HubBlocker->IsPermanentDeath = false;
            HubBlocker->IsKilled = false;
            HubBlocker->IsDead = true;
            RTWorldSpawnMob(Runtime, World, HubBlocker);
        }
        Int32 VisualSpecies = RTMandaratLegacySpecies(Level, MANDARAT_DECORATION);
        MandaratSpawnOrRespawnSlot(Runtime, World, MANDARAT_RETURN_VISUAL_PORTAL_SLOT + Room,
            VisualSpecies, kReturnPortalPositions[Room].X, kReturnPortalPositions[Room].Y);
        World->Mandarat.PortalEntityIndex = MANDARAT_RETURN_PORTAL_SLOT + Room;
        World->Mandarat.PortalNpcID = MANDARAT_FIRST_RETURN_NPC + Room;
        World->Mandarat.VisualPortalEntityIndex = MANDARAT_RETURN_VISUAL_PORTAL_SLOT + Room;
    }

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Mandarat portal activated: dungeon=%d room=%d pending=%d marker=%d visual=%d npc=%d",
        World->DungeonID, World->Mandarat.CurrentRoom, World->Mandarat.PendingRewardRoom,
        World->Mandarat.PortalEntityIndex, World->Mandarat.VisualPortalEntityIndex,
        World->Mandarat.PortalNpcID);
}

static Void MandaratResetPortalSelection(RTWorldRef World) {
    World->Mandarat.PortalEntityIndex = 0;
    World->Mandarat.PortalNpcID = 0;
}

static Void MandaratEnterRoom(RTRuntimeRef Runtime, RTWorldRef World, Int32 Kind, Int32* X, Int32* Y) {
    const MandaratArea* Area = &kBoss;
    MandaratResetPortalSelection(World);
    if (Kind == RUNTIME_MANDARAT_ROOM_BOSS) {
        MandaratClearRoomVisualsAndHazards(Runtime, World);
        World->Mandarat.PendingRewardRoom = -1;
        World->Mandarat.CurrentRoom = RUNTIME_MANDARAT_AREA_BOSS;
    } else {
        /* Keep Hub visual 2+R alive until reward room R clears (or clear hazards only), matching official capture. */
        MandaratClearHazards(Runtime, World);
        Int32 Room = World->Mandarat.PendingRewardRoom;
        if (Room < 0 || Room >= RUNTIME_MANDARAT_ROOM_COUNT) {
            Room = MandaratPickUnusedRoom(World);
        }
        World->Mandarat.PendingRewardRoom = -1;
        World->Mandarat.UsedRooms |= 1u << Room;
        World->Mandarat.CurrentRoom = Room;
        Area = &kRooms[Room];
    }
    World->Mandarat.RoomKind = Kind;
    MandaratPopulate(Runtime, World, Area, Kind);
    MandaratPreparePortal(Runtime, World);
    *X = Area->ArrivalX;
    *Y = Area->ArrivalY;
}

static Void MandaratCurrentArrival(RTWorldRef World, Int32* X, Int32* Y) {
    const MandaratArea* Area = World->Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_BOSS ? &kBoss :
        (World->Mandarat.CurrentRoom == RUNTIME_MANDARAT_AREA_START ? &kStart :
            (World->Mandarat.CurrentRoom >= 0 && World->Mandarat.CurrentRoom < RUNTIME_MANDARAT_ROOM_COUNT
                ? &kRooms[World->Mandarat.CurrentRoom] : &kStart));
    *X = Area->ArrivalX;
    *Y = Area->ArrivalY;
}

static Void MandaratEnterExploration(RTRuntimeRef Runtime, RTWorldRef World, Int32* X, Int32* Y) {
    MandaratResetPortalSelection(World);
    MandaratClearRoomVisualsAndHazards(Runtime, World);
    MandaratEnsureHubBlockersLocked(Runtime, World);
    World->Mandarat.PendingRewardRoom = -1;
    World->Mandarat.CurrentRoom = RUNTIME_MANDARAT_AREA_START;
    World->Mandarat.RoomKind = RUNTIME_MANDARAT_ROOM_EXPLORATION;
    MandaratPopulate(Runtime, World, &kStart, RUNTIME_MANDARAT_ROOM_EXPLORATION);
    MandaratPreparePortal(Runtime, World);
    *X = kStart.ArrivalX;
    *Y = kStart.ArrivalY;
}

Int32 RTMandaratLegacyPortalWarpOffset(RTWorldRef World, RTCharacterRef Character, Int32 NpcID) {
    if (!World || !World->Mandarat.Enabled || World->Closed || !Character || !NpcID) return 0;
    Int32 Area = RTMandaratLegacyAreaAt(Character->Info.Position.X, Character->Info.Position.Y);
    if (Area == RUNTIME_MANDARAT_AREA_ENTRANCE && NpcID == MANDARAT_ENTRANCE_NPC) {
        return 1;
    }
    if (!World->Mandarat.RoomCleared || Area != World->Mandarat.CurrentRoom) return 0;

    if (World->Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_EXPLORATION) {
        Bool ToBoss = World->Mandarat.ExplorationsCleared == RUNTIME_MANDARAT_EXPLORATIONS &&
            World->Mandarat.RewardsCleared == RUNTIME_MANDARAT_REWARDS;
        if (ToBoss) {
            if (NpcID == MANDARAT_BOSS_NPC || NpcID == MANDARAT_NATIVE_BOSS_NPC) {
                return RUNTIME_MANDARAT_ROOM_COUNT + 3;
            }
            return 0;
        }
        Int32 Pending = World->Mandarat.PendingRewardRoom;
        if (Pending >= 0 && Pending < RUNTIME_MANDARAT_ROOM_COUNT &&
            NpcID == MANDARAT_FIRST_HUB_NPC + 2 * Pending) {
            return 2 + Pending;
        }
        return 0;
    }

    if (World->Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_REWARD &&
        World->Mandarat.CurrentRoom >= 0 &&
        World->Mandarat.CurrentRoom < RUNTIME_MANDARAT_ROOM_COUNT) {
        if (NpcID == MANDARAT_NATIVE_RETURN_NPC ||
            NpcID == MANDARAT_FIRST_RETURN_NPC + World->Mandarat.CurrentRoom) {
            return RUNTIME_MANDARAT_ROOM_COUNT + 2;
        }
    }
    return 0;
}

Bool RTMandaratLegacyResolveWarp(RTRuntimeRef Runtime, RTWorldRef World, RTCharacterRef Character, Int32* X, Int32* Y) {
    if (!World || !World->Mandarat.Enabled || !Character) return true;

    Int32 From = RTMandaratLegacyAreaAt(Character->Info.Position.X, Character->Info.Position.Y);
    Int32 Kind = World->Mandarat.RoomKind;
    Bool Allowed = true;

    if (From == RUNTIME_MANDARAT_AREA_UNKNOWN || World->Closed) return false;
    if (From == RUNTIME_MANDARAT_AREA_ENTRANCE) {
        if (Kind == RUNTIME_MANDARAT_ROOM_NONE) {
            MandaratEnterExploration(Runtime, World, X, Y);
        } else {
            MandaratCurrentArrival(World, X, Y);
        }
    } else if (From == RUNTIME_MANDARAT_AREA_START) {
        if (Kind == RUNTIME_MANDARAT_ROOM_NONE) {
            MandaratEnterExploration(Runtime, World, X, Y);
        } else if (Kind == RUNTIME_MANDARAT_ROOM_EXPLORATION &&
                   World->Mandarat.CurrentRoom == RUNTIME_MANDARAT_AREA_START) {
            if (!World->Mandarat.RoomCleared) {
                Allowed = false;
            } else if (World->Mandarat.ExplorationsCleared == RUNTIME_MANDARAT_EXPLORATIONS &&
                       World->Mandarat.RewardsCleared == RUNTIME_MANDARAT_REWARDS) {
                MandaratEnterRoom(Runtime, World, RUNTIME_MANDARAT_ROOM_BOSS, X, Y);
            } else if (World->Mandarat.ExplorationsCleared == World->Mandarat.RewardsCleared + 1 &&
                       World->Mandarat.RewardsCleared < RUNTIME_MANDARAT_REWARDS) {
                MandaratEnterRoom(Runtime, World, RUNTIME_MANDARAT_ROOM_REWARD, X, Y);
            } else {
                Allowed = false;
            }
        } else {
            MandaratCurrentArrival(World, X, Y);
        }
    } else if (From == RUNTIME_MANDARAT_AREA_BOSS) {
        Allowed = false;
    } else if (From != World->Mandarat.CurrentRoom) {
        MandaratCurrentArrival(World, X, Y);
    } else if (!World->Mandarat.RoomCleared) {
        Allowed = false;
    } else if (Kind == RUNTIME_MANDARAT_ROOM_REWARD &&
               World->Mandarat.RewardsCleared == World->Mandarat.ExplorationsCleared) {
        MandaratEnterExploration(Runtime, World, X, Y);
    } else {
        Allowed = false;
    }

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Mandarat legacy warp: dungeon=%d world=%d from=%d room=%d kind=%d cleared=%d allowed=%d target=(%d,%d)",
        World->DungeonID, World->WorldIndex, From, World->Mandarat.CurrentRoom, World->Mandarat.RoomKind,
        World->Mandarat.RoomCleared, Allowed, *X, *Y);
    return Allowed;
}

Void RTMandaratLegacyUpdate(RTRuntimeRef Runtime, RTWorldRef World) {
    if (!World->Mandarat.Enabled || World->Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_NONE) return;

    if (World->Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_BOSS) {
        Int32 BossIndex = World->Mandarat.BossMobIndex;
        if (World->Mandarat.BossKilled || BossIndex < 0 || BossIndex >= World->MobTable.Count) return;
        RTMobRef Boss = &World->MobTable.Mobs[BossIndex];
        if (!Boss->IsKilled && RTMobIsAlive(Boss)) {
            MandaratUpdateHazards(Runtime, World, MANDARAT_BOSS_BOMB,
                MANDARAT_HAZARD_ACTION_BOSS, MANDARAT_BOSS_BOMBS, &kBoss);
            return;
        }
        if (!Boss->IsKilled || RTMobIsAlive(Boss)) return;

        MandaratClearHazards(Runtime, World);
        World->Mandarat.BossKilled = true;
        World->Mandarat.RoomCleared = true;
        Int32 ChestIndex = World->Mandarat.ChestMobIndex;
        if (ChestIndex >= 0 && ChestIndex < World->MobTable.Count) {
            RTMobRef Chest = &World->MobTable.Mobs[ChestIndex];
            Chest->Spawn.AreaX = Boss->Movement.PositionCurrent.X;
            Chest->Spawn.AreaY = Boss->Movement.PositionCurrent.Y;
            Chest->Spawn.AreaWidth = 1;
            Chest->Spawn.AreaHeight = 1;
            Chest->IsPermanentDeath = false;
            Chest->IsKilled = false;
            RTWorldSpawnMob(Runtime, World, Chest);
        }
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Mandarat legacy boss killed: dungeon=%d world=%d chest=%d at=(%d,%d)",
            World->DungeonID, World->WorldIndex, ChestIndex, Boss->Movement.PositionCurrent.X, Boss->Movement.PositionCurrent.Y);
        return;
    }

    if (World->Mandarat.RoomCleared) return;
    Bool Exploration = World->Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_EXPLORATION;
    if (Exploration && World->Mandarat.ExplorationWaveSpawnRemaining > 0) {
        Timestamp Now = GetMonotonicMilliseconds();
        if (World->Mandarat.ExplorationNextSpawnAt && Now < World->Mandarat.ExplorationNextSpawnAt) return;
        Int32 Batch = (World->Mandarat.ExplorationTotalMobs >= 32)
            ? MIN(4, World->Mandarat.ExplorationWaveSpawnRemaining)
            : 1;
        Int32 SpawnedNow = 0;
        for (Int32 Index = 0; Index < Batch; Index++) {
            if (!MandaratSpawnOneExplorationMob(Runtime, World)) break;
            World->Mandarat.ExplorationWaveSpawnRemaining--;
            SpawnedNow++;
        }
        if (!SpawnedNow) {
            MandaratScheduleSpawnDelay(World, Now);
            return;
        }
        if (World->Mandarat.ExplorationWaveSpawnRemaining > 0) {
            MandaratScheduleSpawnDelay(World, Now);
        } else if (World->Mandarat.ExplorationSpawnedMobs < World->Mandarat.ExplorationTotalMobs) {
            /* Continuous spawn flow: queue wave 2 while wave 1 is still active (official EP42 Flow 2). */
            MandaratSpawnExplorationWave(Runtime, World);
        } else {
            World->Mandarat.ExplorationNextSpawnAt = 0;
        }
        return;
    }
    if (Exploration && World->Mandarat.MobFirst < 0) return;

    if (!Exploration && World->Mandarat.Theme == MANDARAT_THEME_MAZEL_SOLO) {
        Bool MazelAlive = false;
        for (Int32 Index = World->Mandarat.MobFirst; Index >= 0 && Index <= World->Mandarat.MobLast && Index < World->MobTable.Count; Index++) {
            RTMobRef Mob = &World->MobTable.Mobs[Index];
            if (RTMandaratLegacyIsPortalMarker(World, Mob) || RTMandaratLegacyIsVisualPortal(World, Mob) ||
                RTMandaratLegacyIsHazardMob(World, Mob) || RTMandaratLegacyIsPoisonTrap(World, Mob)) continue;
            if (RTMobIsAlive(Mob)) {
                MazelAlive = true;
                break;
            }
        }
        if (MazelAlive && World->Mandarat.CurrentRoom >= 0 && World->Mandarat.CurrentRoom < RUNTIME_MANDARAT_ROOM_COUNT) {
            MandaratUpdateHazards(Runtime, World,
                RTMandaratLegacySpecies(World->Mandarat.Level, MANDARAT_MAZEL_METEOR),
                MANDARAT_HAZARD_ACTION_MAZEL, MANDARAT_MAZEL_METEORS, &kRooms[World->Mandarat.CurrentRoom]);
            return;
        }
    }

    MandaratMaybeSpawnPriestTraps(Runtime, World);
    Bool ChestOnLeaderDeath = !Exploration && kRewardThemes[World->Mandarat.Theme].ChestOnLeaderDeath;
    if (ChestOnLeaderDeath && World->Mandarat.RewardLeadersSpawned && !MandaratSpawnRewardChest(Runtime, World)) return;
    for (Int32 Index = World->Mandarat.MobFirst; Index >= 0 && Index <= World->Mandarat.MobLast && Index < World->MobTable.Count; Index++) {
        RTMobRef Mob = &World->MobTable.Mobs[Index];
        if (RTMandaratLegacyIsPortalMarker(World, Mob) || RTMandaratLegacyIsVisualPortal(World, Mob) ||
            RTMandaratLegacyIsHazardMob(World, Mob) || RTMandaratLegacyIsPoisonTrap(World, Mob)) continue;
        if (RTMobIsAlive(Mob)) return;
    }

    if (Exploration && World->Mandarat.ExplorationSpawnedMobs < World->Mandarat.ExplorationTotalMobs) {
        MandaratSpawnExplorationWave(Runtime, World);
        return;
    }
    if (!Exploration && World->Mandarat.Theme == MANDARAT_THEME_GOLD && World->Mandarat.GoldRoomStage == 0) {
        if (MandaratSpawnGoldRoomWave(Runtime, World)) return;
    }
    if (!Exploration && !World->Mandarat.RewardLeadersSpawned) {
        World->Mandarat.RewardLeadersSpawned = MandaratSpawnRewardLeaders(Runtime, World);
        return;
    }
    if (!Exploration && World->Mandarat.Theme == MANDARAT_THEME_MAZEL_SOLO) {
        MandaratClearHazards(Runtime, World);
    }
    if (!Exploration && !ChestOnLeaderDeath && !MandaratSpawnRewardChest(Runtime, World)) return;
    if (!Exploration && World->Mandarat.RewardChestMobIndex >= 0) {
        RTMobRef Chest = &World->MobTable.Mobs[World->Mandarat.RewardChestMobIndex];
        /* The world tick despawns the broken chest and creates the loot before the portal opens. */
        if (!Chest->IsKilled || !Chest->IsDead || Chest->IsSpawned) return;
    }

    World->Mandarat.RoomCleared = true;
    if (World->Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_EXPLORATION) World->Mandarat.ExplorationsCleared++;
    else if (World->Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_REWARD) World->Mandarat.RewardsCleared++;
    MandaratActivatePortal(Runtime, World);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Mandarat legacy room cleared: dungeon=%d world=%d room=%d kind=%d explorations=%d rewards=%d",
        World->DungeonID, World->WorldIndex, World->Mandarat.CurrentRoom, World->Mandarat.RoomKind,
        World->Mandarat.ExplorationsCleared, World->Mandarat.RewardsCleared);
}
