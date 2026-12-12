#pragma once

#include "Base.h"
#include "Constants.h"
#include "Character.h"
#include "Mob.h"

EXTERN_C_BEGIN

struct _RTDropItem {
    RTItem ItemID;
    UInt64 ItemOptions;
    Int32 DropRate;
    Int32 OptionPoolIndex;
    Int32 DurationIndex;
    /* Chance oficial do item por morte, em milionesimos (DropRate do .xml em % x 10000). DropRate acima e so o peso relativo. */
    Int32 AbsoluteRate;
};

struct _RTWorldDropItem {
    struct _RTDropItem Item;
    Int32 MinMobLevel;
    Int32 MaxMobLevel;
};

struct _RTMobDropItem {
    struct _RTDropItem Item;
    Int32 MobSpeciesID;
};

struct _RTQuestDropItem {
    struct _RTDropItem Item;
    Int32 MobSpeciesID;
};

struct _RTDropTable {
    Int32 WorldItemCount;
    Int32 MobItemCount;
    Int32 QuestItemCount;
    struct _RTWorldDropItem WorldItems[RUNTIME_MEMORY_MAX_WORLD_DROP_ITEM_COUNT];
    struct _RTMobDropItem MobItems[RUNTIME_MEMORY_MAX_MOB_DROP_ITEM_COUNT];
    struct _RTQuestDropItem QuestItems[RUNTIME_MEMORY_MAX_QUEST_DROP_ITEM_COUNT];
};

struct _RTDropResult {
    RTItem ItemID;
    UInt64 ItemOptions;
    RTItemDuration Duration;
    Int32 DropCount; // quantos itens iguais e separados vao ao chao (0 ou 1 = um)
};

// Chance oficial de o mob dropar algum item, em milionesimos (ver Drop.c)
Int64 RTCalculateItemDropChance(RTWorldRef World, RTMobRef Mob);

Bool RTCalculateDrop(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobRef Mob,
    RTCharacterRef Character,
    RTDropResultRef Result
);

Bool RTDungeonHasDropPoolForMob(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobRef Mob
);

Bool RTCalculateDungeonDrop(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobRef Mob,
    UInt32 BonusPercent,
    RTDropResultRef Result
);

Bool RTCalculateGuaranteedDungeonDrop(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobRef Mob,
    RTDropResultRef Result
);

/* Active dungeon party quest item mission for this item: quest id, units held by the instance's characters, goal. */
Bool RTWorldPartyQuestItemProgress(RTRuntimeRef Runtime, RTWorldRef World, RTItem Item, UInt64 ItemOptions,
    UInt16* QuestID, Int32* Held, Int32* Goal);

Bool RTCalculateQuestDrop(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobRef Mob,
    RTCharacterRef Character,
    RTDropResultRef Result
);

EXTERN_C_END
