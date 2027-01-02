#pragma once

#include "Base.h"
#include "Constants.h"
#include "Character.h"
#include "Dungeon.h"
#include "Drop.h"
#include "Mob.h"
#include "MandaratLegacy.h"

EXTERN_C_BEGIN

enum {
    RUNTIME_WORLD_TYPE_GLOBAL,
    RUNTIME_WORLD_TYPE_DUNGEON,
    RUNTIME_WORLD_TYPE_QUEST_DUNGEON,
};

enum {
    RUNTIME_WORLD_TILE_NONE = 0b0000,
    RUNTIME_WORLD_TILE_WALL = 0b0001,
    RUNTIME_WORLD_TILE_TOWN = 0b0110,
};

enum {
    RUNTIME_WORLD_FLAGS_HAS_MAPCODE = 1 << 0,
    RUNTIME_WORLD_FLAGS_WAR_ALLOWED = 1 << 1,
    RUNTIME_WORLD_FLAGS_WAR_CONTROL = 1 << 2,
};

struct _RTWorldItem {
    RTEntity ID;
    UInt16 EntityKey;
    Bool IsQuestDrop;
    Int32 Index;
    RTItem Item;
    UInt64 ItemOptions;
    Int32 DurationIndex;
    Int32 X;
    Int32 Y;
    Timestamp Timestamp;
    RTEntity Owner;
    UInt32 CharacterIndex;
    UInt32 PartyID;
    Timestamp OwnershipExpiration;
    UInt8 ReservedNation; /* Bau do Legado: so esta nacao pega; 0 = qualquer um */
};

static inline Bool RTWorldItemCanBeLootedBy(RTWorldItemRef Item, RTCharacterRef Character, Timestamp Now) {
    if (Item->ReservedNation && Item->ReservedNation != Character->Nation) return false;
    Bool IsOwner = Item->CharacterIndex ? Item->CharacterIndex == Character->CharacterIndex :
        Item->Owner.Serial == Character->ID.Serial;
    return !Item->Owner.Serial || IsOwner ||
        (Item->PartyID && Item->PartyID == Character->PartyID) ||
        (Item->OwnershipExpiration && Now >= Item->OwnershipExpiration);
}

/* cabal.enc <mission_immune id target>: the target takes no hit while the guard is alive. */
#define RUNTIME_WORLD_MAX_IMMUNE_LINK_COUNT 32

#define RUNTIME_DUNGEON_MAX_MEMBER_COUNT 32

struct _RTDungeonMember {
    UInt32 CharacterIndex;
    Bool Finished;
    Char CompletionID[37];
};

struct _RTWorld {
    Int32 WorldIndex;
    Int32 Type;
    RTEntity Owner;
    Bool TelemetryEnabled; /* Runtime only; set from the owner's explicit test-account allowlist. */
    Int32 DeadWarpIndex;
    Int32 ReturnWarpIndex;
    Int32 MapCodeIndex;
    UInt32 Flags;
    Int32 Seed;

    Int32 CharacterCount;
    RTEntity Characters[RUNTIME_MEMORY_MAX_CHARACTER_COUNT];

    struct _RTMobTable MobTable;

    Int32 ItemCount;
    struct _RTWorldItem Items[RUNTIME_MEMORY_MAX_ITEM_COUNT];
    struct _RTDropTable DropTable;

    Bool Active;
    Bool Closed;
    Int32 DungeonID;
    Timestamp DungeonDeadline;
    Timestamp DungeonStartedAt;
    /* Pausar Calabouco (C2S/S2C 2137/2138, captura oficial 20261121-194604): congela a instancia; a retomada empurra os prazos */
    Bool DungeonPaused;
    Timestamp DungeonPausedAt;
    Timestamp DungeonResumedAt;
    /* Instancia guardada (capturas oficiais 20261121): logout/troca de canal solo deixa a instancia 10 min para o dono voltar,
       com o tempo correndo. HoldKey = id do personagem no banco (RTCharacter.DungeonHoldKey), 0 = nao guardada. */
    Int32 HoldKey;
    Timestamp HoldUntil;
    Int32 HoldX; /* onde o dono estava ao sair: a volta o poe no mesmo lugar */
    Int32 HoldY;
    UInt64 DungeonAppliedTimeControls[RUNTIME_MEMORY_MAX_DUNGEON_TIME_CONTROL_COUNT / 64];
    /* Dungeon em grupo: a instancia e do grupo que a abriu. Entram na lista os jogadores que ja pagaram a entrada; cada um conclui
       uma vez, com o proprio codigo no banco (dungeon_daily_completions.run_id e unico). */
    UInt32 PartyID;
    Bool DungeonCompleted;
    Timestamp DungeonCompletedAt;
    Int32 DungeonMemberCount;
    struct _RTDungeonMember DungeonMembers[RUNTIME_DUNGEON_MAX_MEMBER_COUNT];
    Int32 DungeonActionCount;
    Int32 DungeonTriggerDepth;
    Int32 DungeonBoostStep;
    Int32 ImmuneLinkCount;
    struct { Int32 GuardIndex; Int32 TargetIndex; } ImmuneLinks[RUNTIME_WORLD_MAX_IMMUNE_LINK_COUNT];
    Int32 TimerIndex;
    Int32 TimerItemCount;
    Int32 WaveNext;
    Int32 WaveGroup;
    Bool WaveSeenAlive;
    Bool WaveFinished;
    Timestamp WaveStartedAt;
    struct _RTDungeonPendingAction* DungeonActions;
    Int32 PatternPartIndex;
    Int32 MissionItemCount;
    Int32 MissionMobCount;
    struct _RTQuestUnitItemData MissionItems[RUNTIME_MAX_QUEST_COUNTER_COUNT];
    struct _RTQuestUnitMobData MissionMobs[RUNTIME_MAX_QUEST_COUNTER_COUNT];

#define RUNTIME_DUNGEON_MAX_PARTY_QUESTS 8

    Int32 PartyQuestCount;
    struct {
        UInt16 QuestIndex;
        UInt8 QuestSlotIndex;
        UInt8 ObjectiveCount;
        struct {
            UInt16 MobSpeciesID;
            UInt16 Count;
            UInt16 MaxCount;
        } Objectives[RUNTIME_MAX_QUEST_COUNTER_COUNT];
        Bool Completed;
        Bool Active;
    } PartyQuests[RUNTIME_DUNGEON_MAX_PARTY_QUESTS];

    /* Shared party quest item inventory (EP36 OnCSCPartyQuestItemLooting, C2S/S2C 374, NFY 378): the 8 slots shown
       under the party quest in the client quest window. */
#define RUNTIME_DUNGEON_MAX_PARTY_QUEST_ITEMS 8
    struct {
        RTItem Item;
        UInt64 ItemOptions;
        Bool Used;
    } PartyQuestItems[RUNTIME_DUNGEON_MAX_PARTY_QUEST_ITEMS];

    /* Mandarat's Legacy room cycle (MandaratLegacy.c); reset when the instance starts. */
    struct _RTMandaratLegacyState Mandarat;

    UInt32* Tiles;
    UInt32* TownTiles;
};

Bool RTWorldIsTownTile(
    RTWorldRef World,
    Int32 X,
    Int32 Y
);

Void RTWorldUpdate(
    RTRuntimeRef Runtime,
    RTWorldRef World
);

Void RTWorldSpawnCharacter(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTEntity Entity
);

Void RTWorldDespawnCharacter(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTEntity Entity
);

Void RTWorldSpawnMob(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobRef Mob
);

RTMobRef RTWorldGetMobByID(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTEntity Entity
);

Bool RTWorldMobIsImmune(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob);
/* Guarda vivo que deixa o mob imune (mission_immune do mapa), ou NULL: diagnostico do "Miss" no chefe */
RTMobRef RTWorldMobImmuneGuard(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob);

RTMobRef RTWorldGetMob(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    UInt32 MobIndex
);

Void RTWorldDespawnMob(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobRef Mob
);

RTWorldItemRef RTWorldSpawnItem(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTEntity Source,
    RTItem ItemID,
    UInt64 ItemOptions,
    Int32 X,
    Int32 Y
);

RTWorldItemRef RTWorldGetItem(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTEntity Entity,
    UInt32 EntityKey
);

RTWorldItemRef RTWorldGetItemByEntity(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTEntity Entity
);

Void RTWorldDespawnLootedItem(RTRuntimeRef Runtime, RTWorldRef World, RTWorldItemRef Item, RTEntity Collector);

Void RTWorldDespawnItem(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTWorldItemRef Item
);

Bool RTWorldIsTileColliding(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    Int32 X,
    Int32 Y,
    UInt32 CollisionMask
);

Bool RTWorldTraceMovement(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    Int32 StartX,
    Int32 StartY,
    Int32 EndX,
    Int32 EndY,
    Int32* ResultX,
    Int32* ResultY,
    UInt32 CollisionMask,
    UInt32 IgnoreMask
);

Bool RTWorldHasWalkablePath(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    Int32 StartX,
    Int32 StartY,
    Int32 EndX,
    Int32 EndY,
    UInt32 CollisionMask,
    UInt32 IgnoreMask
);

Void RTWorldIncrementQuestMobCounter(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    UInt32 MobSpeciesID
);

Void RTWorldOpenPartyQuest(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    UInt16 QuestIndex,
    UInt8 QuestSlotIndex
);

Bool RTWorldIncrementPartyQuestMobCounter(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    UInt32 MobSpeciesID,
    UInt16* OutQuestIndex,
    Bool* OutJustCompleted
);

Void RTWorldClosePartyQuest(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    UInt16 QuestIndex
);

Void RTWorldSetMobTable(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobTableRef MobTable
);

EXTERN_C_END
