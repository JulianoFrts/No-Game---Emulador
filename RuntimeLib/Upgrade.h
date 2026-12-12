#pragma once

#include "Base.h"
#include "Constants.h"

EXTERN_C_BEGIN

#pragma pack(push, 1)

enum {
    RUNTIME_UPGRADE_RESULT_ERROR        = 0,
    RUNTIME_UPGRADE_RESULT_UPGRADE_1    = 1,
    RUNTIME_UPGRADE_RESULT_UPGRADE_2    = 2,
    RUNTIME_UPGRADE_RESULT_DOWNGRADE_0  = 3,
    RUNTIME_UPGRADE_RESULT_DOWNGRADE_1  = 4,
    RUNTIME_UPGRADE_RESULT_DOWNGRADE_2  = 5,
    RUNTIME_UPGRADE_RESULT_DESTROYED    = 6,
    RUNTIME_UPGRADE_RESULT_FAIL         = 7,
    RUNTIME_UPGRADE_RESULT_DOWNGRADE_3  = 8,
    RUNTIME_UPGRADE_RESULT_CANNOT       = 9,
};

/* Core variants inside Tab 1 (Item Especial - Normal/Enchant/Superior/Perfect) */
enum {
    RUNTIME_UPGRADE_CORE_KIND_NONE     = -1,
    RUNTIME_UPGRADE_CORE_KIND_NORMAL   = 0, /* Upgrade Core / Upgrade Core Set */
    RUNTIME_UPGRADE_CORE_KIND_ENHANCED = 1, /* Core Enhancer */
    RUNTIME_UPGRADE_CORE_KIND_SUPERIOR = 2, /* Core Superior */
    RUNTIME_UPGRADE_CORE_KIND_PERFECT  = 3, /* Perfect Core */
};

/* Client Enchant.enc outcome slot indices (`<enchant_result>` / `result="..."`) */
enum {
    RUNTIME_UPGRADE_OUTCOME_BIT_UPGRADE_2  = 1 << 0, /* slot 0: +2 */
    RUNTIME_UPGRADE_OUTCOME_BIT_UPGRADE_1  = 1 << 1, /* slot 1: +1 */
    RUNTIME_UPGRADE_OUTCOME_BIT_KEEP       = 1 << 2, /* slot 2: 0 */
    RUNTIME_UPGRADE_OUTCOME_BIT_DOWN_1     = 1 << 3, /* slot 3: -1 */
    RUNTIME_UPGRADE_OUTCOME_BIT_DOWN_2     = 1 << 4, /* slot 4: -2 */
    RUNTIME_UPGRADE_OUTCOME_BIT_DOWN_3     = 1 << 5, /* slot 5: -3 */
    RUNTIME_UPGRADE_OUTCOME_BIT_DESTROY    = 1 << 6, /* slot 6: destroy / reset */
};

enum {
    RUNTIME_UPGRADE_TYPE_LEVEL_NORMAL,
    RUNTIME_UPGRADE_TYPE_LEVEL_ENCHANT,
    RUNTIME_UPGRADE_TYPE_LEVEL_SUPERIOR,
    RUNTIME_UPGRADE_TYPE_LEVEL_PERFECT,

    RUNTIME_UPGRADE_TYPE_COUNT,
};

enum {
    RUNTIME_UPGRADE_RATE_TYPE_UPGRADE_1,
    RUNTIME_UPGRADE_RATE_TYPE_UPGRADE_2,
    RUNTIME_UPGRADE_RATE_TYPE_DOWNGRADE_0,
    RUNTIME_UPGRADE_RATE_TYPE_DOWNGRADE_1,
    RUNTIME_UPGRADE_RATE_TYPE_DOWNGRADE_2,
    RUNTIME_UPGRADE_RATE_TYPE_DOWNGRADE_RESET,

    RUNTIME_UPGRADE_RATE_TYPE_COUNT,
};

#define RUNTIME_UPGRADE_MAX_ITEM_GRADE_LIMIT      16
#define RUNTIME_UPGRADE_MAX_CHAOS_ITEMS           512
#define RUNTIME_UPGRADE_MAX_CHAOS_GROUPS          64
#define RUNTIME_UPGRADE_MAX_CHAOS_BUFFER_ITEMS    64
#define RUNTIME_UPGRADE_MAX_DIVINE_ITEMS          512
#define RUNTIME_UPGRADE_MAX_DIVINE_GROUPS         64
#define RUNTIME_UPGRADE_MAX_DIVINE_LEVEL_COUNT    16

/* S2C 2534 Chaos Upgrade Result codes (sub_1408C7FF4) */
enum {
    RUNTIME_CHAOS_UPGRADE_RESULT_UPGRADE_1    = 0,
    RUNTIME_CHAOS_UPGRADE_RESULT_UPGRADE_2    = 1,
    RUNTIME_CHAOS_UPGRADE_RESULT_DOWNGRADE_1  = 2,
    RUNTIME_CHAOS_UPGRADE_RESULT_DOWNGRADE_2  = 3,
    RUNTIME_CHAOS_UPGRADE_RESULT_DOWNGRADE_0  = 4,
    RUNTIME_CHAOS_UPGRADE_RESULT_DESTROYED    = 5,
    RUNTIME_CHAOS_UPGRADE_RESULT_DOWNGRADE_3  = 6,
    RUNTIME_CHAOS_UPGRADE_RESULT_SEAL_DESTROY = 7,
    RUNTIME_CHAOS_UPGRADE_RESULT_ERROR        = 8,
};

/* S2C 2765 Divine Upgrade Result codes (sub_1408CA744) */
enum {
    RUNTIME_DIVINE_UPGRADE_RESULT_UPGRADE      = 0,
    RUNTIME_DIVINE_UPGRADE_RESULT_DOWNGRADE    = 1,
    RUNTIME_DIVINE_UPGRADE_RESULT_RESET_ZERO   = 2,
    RUNTIME_DIVINE_UPGRADE_RESULT_KEEP         = 3,
    RUNTIME_DIVINE_UPGRADE_RESULT_ERROR        = 4,
};

struct _RTUpgradeLevelData {
    Int32 Level;
    Int32 Rates[RUNTIME_UPGRADE_RATE_TYPE_COUNT];
    Int32 CoreCount;
    Int32 SafeCount;
};

struct _RTUpgradeData {
    Int32 Count;
    struct _RTUpgradeLevelData Levels[RUNTIME_UPGRADE_MAX_LEVEL_COUNT];
};

struct _RTUpgradeEnchantLevelEntry {
    Bool Valid;
    Int32 PerfectCoreNeed;
    Int32 UpgradeCoreNeed;
    Int32 EnhancedCoreNeed;
    Int32 SuperiorCoreNeed;
    Int32 EnchantPoint;

    UInt32 UpgradeResultMask;
    UInt32 EnhancedResultMask;
    UInt32 SuperiorResultMask;

    Int32 UpgradeBufferNeed;
    Int32 EnhancedBufferNeed;
    Int32 SuperiorBufferNeed;

    Int32 Level1UpRate;
    Int32 Level2UpRate;
    Int32 EnhancedLevel1UpRate;
    Int32 EnhancedLevel2UpRate;
    Int32 SuperiorLevel1UpRate;
    Int32 SuperiorLevel2UpRate;

    Bool TokenValid;
    Int32 TokenUpgradeNeed;
    Int32 TokenEnhancedNeed;
    Int32 TokenSuperiorNeed;
    Int32 TokenLevel1UpRate;
    Int32 TokenLevel2UpRate;
    Int32 TokenEnhancedLevel1UpRate;
    Int32 TokenEnhancedLevel2UpRate;
    Int32 TokenSuperiorLevel1UpRate;
    Int32 TokenSuperiorLevel2UpRate;
};

struct _RTUpgradeEnchantTable {
    Bool Loaded;
    Int32 LimitLevelByGrade[RUNTIME_UPGRADE_MAX_ITEM_GRADE_LIMIT];
    struct _RTUpgradeEnchantLevelEntry Levels[RUNTIME_UPGRADE_MAX_LEVEL_COUNT];
};

struct _RTUpgradeChaosItemEntry {
    Int32 ItemID;
    Int32 GroupID;
    Int32 ColorType;
    Int32 MaxGrade;
    Int32 LevelCheck;
};

struct _RTUpgradeChaosBufferItemEntry {
    Int32 ItemID;
    Int32 BufferKind;
    UInt32 GroupMask; /* bit (GroupID + 1) for GroupID in [-1..30] */
};

struct _RTUpgradeChaosLevelEntry {
    Bool Valid;
    Int32 NeedsCore;
    Int32 NeedsBuffer;
    UInt32 ResultMask;
    Int32 Rate;
    Int32 EnchantPoint;
};

struct _RTUpgradeChaosGroupEntry {
    Int32 GroupID;
    struct _RTUpgradeChaosLevelEntry Levels[RUNTIME_UPGRADE_MAX_LEVEL_COUNT];
};

struct _RTUpgradeChaosTable {
    Bool Loaded;
    Int32 ItemCount;
    struct _RTUpgradeChaosItemEntry Items[RUNTIME_UPGRADE_MAX_CHAOS_ITEMS];
    Int32 BufferItemCount;
    struct _RTUpgradeChaosBufferItemEntry BufferItems[RUNTIME_UPGRADE_MAX_CHAOS_BUFFER_ITEMS];
    Int32 GroupCount;
    struct _RTUpgradeChaosGroupEntry Groups[RUNTIME_UPGRADE_MAX_CHAOS_GROUPS];
};

struct _RTUpgradeDivineMapEntry {
    Int32 GroupID;
    Int32 Grade;
    Int32 ItemType;
};

struct _RTUpgradeDivineLevelEntry {
    Bool Valid;
    Int32 NeedsCore;
    Int32 NeedsBuffer;
    UInt32 ResultMask;
    Int32 Rate;
};

struct _RTUpgradeDivineGroupEntry {
    Int32 GroupID;
    struct _RTUpgradeDivineLevelEntry Levels[RUNTIME_UPGRADE_MAX_DIVINE_LEVEL_COUNT];
};

struct _RTUpgradeDivineTable {
    Bool Loaded;
    Int32 MapCount;
    struct _RTUpgradeDivineMapEntry Maps[RUNTIME_UPGRADE_MAX_DIVINE_ITEMS];
    Int32 GroupCount;
    struct _RTUpgradeDivineGroupEntry Groups[RUNTIME_UPGRADE_MAX_DIVINE_GROUPS];
};

Int32 RTUpgradeLevelNormalGetCoreCount(
    RTRuntimeRef Runtime,
    RTItemSlotRef Item
);

Int32 RTUpgradePointGetBonusPerMille(
    Int32 CoreKind,
    Int32 UpgradePoint
);

Int32 RTUpgradeLevelNormal(
    RTRuntimeRef Runtime,
    RTItemSlotRef Item,
    Int32* UpgradePoint,
    Int32* Seed
);

UInt8 RTUpgradeInventoryItemLevel(
    RTRuntimeRef Runtime,
    RTCharacterInventoryInfoRef Inventory,
    UInt16 TargetSlotIndex,
    Int32* UpgradePoint,
    Int32* Seed,
    RTItemSlotRef UpgradedItem
);

UInt8 RTUpgradeInventoryItemLevelEP42(
    RTRuntimeRef Runtime,
    RTCharacterInventoryInfoRef Inventory,
    UInt16 TargetSlotIndex,
    UInt8 CoreSlotCount,
    const UInt16* CoreSlotIndices,
    UInt16 SafeguardSlotCount,
    const UInt16* SafeguardSlotIndices,
    Int32* UpgradePoint,
    Int32* OutFailPointsAdded,
    Int32* Seed,
    RTItemSlotRef OutItem,
    UInt32* OutRemainingLastCoreSlotCount,
    UInt8* OutConsumedSafeguardCount
);

UInt8 RTUpgradeInventoryChaosLevelEP42(
    RTRuntimeRef Runtime,
    RTCharacterInventoryInfoRef Inventory,
    UInt16 TargetSlotIndex,
    UInt16 CoreSlotCount,
    const UInt16* CoreSlotIndices,
    UInt16 SafeguardSlotCount,
    const UInt16* SafeguardSlotIndices,
    Int32* UpgradePoint,
    Int32* OutFailPointsAdded,
    Int32* Seed,
    RTItemSlotRef OutItem,
    UInt32* OutRemainingLastCoreSlotCount,
    UInt8* OutConsumedSafeguardCount
);

UInt8 RTUpgradeInventoryDivineLevelEP42(
    RTRuntimeRef Runtime,
    RTCharacterInventoryInfoRef Inventory,
    UInt16 TargetSlotIndex,
    UInt16 CoreSlotCount,
    const UInt16* CoreSlotIndices,
    UInt16 SafeguardSlotCount,
    const UInt16* SafeguardSlotIndices,
    Int32* Seed,
    RTItemSlotRef OutItem,
    UInt8* OutDelta,
    UInt32* OutRemainingLastCoreSlotCount,
    UInt8* OutConsumedSafeguardCount
);

#pragma pack(pop)

EXTERN_C_END
