#pragma once

#include <RuntimeLib/RuntimeLib.h>
#include <string.h>

EXTERN_C_BEGIN

struct _ServerContext;
struct _ClientContext;
struct _Socket;
struct _SocketConnection;

#define GUILD_TREASURE_LIST_MAX_BOXES       64
#define GUILD_TREASURE_BOX_EXPIRE_SECONDS   (48ULL * 3600ULL)
#define GUILD_TREASURE_CREATE_COOLDOWN_MS   2000
#define GUILD_TREASURE_MIN_DAILY_POINTS     20U
#define GUILD_TREASURE_GOLD_BOX_COST        10000U
#define GUILD_TREASURE_MAX_RECEIVE_BATCH    400U
#define GUILD_TREASURE_RESULT_OK            1U
#define GUILD_TREASURE_RESULT_UNAVAILABLE   9U
#define GUILD_TREASURE_RESULT_NO_SPACE      13U

static inline UInt64 GuildTreasureMakeDungeonKey(Int32 DungeonID) {
    return 0x0101ULL | ((UInt64)(UInt16)DungeonID << 16);
}

static inline UInt64 GuildTreasureMakeUpgradeKey(Int32 Type, Int32 Value) {
    return 0x02ULL | (((UInt64)(UInt8)Type) << 8) | (((UInt64)(UInt32)Value) << 16);
}

enum {
    GUILD_TREASURE_UPGRADE_TYPE_NORMAL     = 2,
    GUILD_TREASURE_UPGRADE_TYPE_CHAOS      = 3,
    GUILD_TREASURE_UPGRADE_TYPE_DIVINE     = 4,
    GUILD_TREASURE_UPGRADE_TYPE_FAIL_POINT = 5,
};

static inline Bool GuildTreasureCooldownActive(Timestamp NowMs, Timestamp CooldownUntil) {
    return CooldownUntil > 0 && NowMs < CooldownUntil;
}

typedef struct _GuildTreasureDungeonEntry {
    Int32 DungeonID;
    Int32 RewardIdx;
    UInt32 GoldBoxPoint;
    UInt32 BPUse;
} GuildTreasureDungeonEntry;

typedef struct _GuildTreasureUpgradeEntry {
    Int32 Type;
    Int32 Value;
    UInt32 GoldBoxPoint;
    UInt32 BPUse;
} GuildTreasureUpgradeEntry;

static inline Int32 GuildTreasureBPComputeOfflineRecovery(Int32 SavedBP, Int64 SavedEpoch, Int64 NowEpoch) {
    Int32 Clamped = MAX(0, MIN(RUNTIME_CHARACTER_BP_MAX, SavedBP));
    if (SavedEpoch > 0 && NowEpoch > SavedEpoch) {
        Int64 Gain = (NowEpoch - SavedEpoch) / (RUNTIME_CHARACTER_BP_RECOVERY_INTERVAL_MS / 1000);
        Int64 Total = (Int64)Clamped + Gain;
        if (Total > RUNTIME_CHARACTER_BP_MAX) Total = RUNTIME_CHARACTER_BP_MAX;
        return (Int32)Total;
    }
    return Clamped;
}

static inline UInt32 GuildTreasureBoxRewardRoll(
    UInt32 GuildID,
    UInt32 BoxID,
    Int32 CharacterDatabaseID,
    UInt64 TreasureKey
) {
    UInt64 Z = TreasureKey ^
        ((UInt64)GuildID * 0x9E3779B97F4A7C15ULL) ^
        ((UInt64)BoxID * 0xBF58476D1CE4E5B9ULL) ^
        ((UInt64)(UInt32)CharacterDatabaseID * 0x94D049BB133111EBULL);
    Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBULL;
    Z ^= (Z >> 31);
    return (UInt32)(Z ^ (Z >> 32));
}

Void GuildTreasureRollReward(
    UInt64 TreasureKey,
    Bool IsGoldBox,
    UInt32 Roll,
    UInt64* OutItemID,
    UInt64* OutItemOptions,
    UInt32* OutItemDuration
);
Bool GuildTreasurePlaceItemInInventory(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 PreferredSlot,
    UInt64 ItemID,
    UInt64 ItemOptions,
    UInt32 ItemDuration,
    Bool AllowStack,
    UInt16* OutSlotIndex,
    UInt64* OutWireOptions
);
Bool GuildTreasureBPLoadData(CString ServerDataPath);
const GuildTreasureDungeonEntry* GuildTreasureBPLookupDungeon(Int32 DungeonID);
const GuildTreasureUpgradeEntry* GuildTreasureBPLookupUpgrade(Int32 Type, Int32 Value);
UInt32 GuildTreasureBPLoadDailyPoints(Int32 CharacterDatabaseID);
Void GuildTreasureBPLoadCharacter(RTRuntimeRef Runtime, struct _ClientContext* Client, RTCharacterRef Character);
Bool GuildTreasureBPSaveCharacter(struct _ClientContext* Client, RTCharacterRef Character);
Void GuildTreasureBPUpdateAll(struct _ServerContext* Server);
Void GuildTreasureBPOnDungeonComplete(
    struct _ServerContext* Server,
    struct _Socket* Socket,
    struct _SocketConnection* Connection,
    struct _ClientContext* Client,
    RTCharacterRef Character,
    Int32 DungeonID,
    CString CompletionID
);
Void GuildTreasureBPOnUpgradeEvent(
    struct _Socket* Socket,
    struct _SocketConnection* Connection,
    struct _ClientContext* Client,
    RTCharacterRef Character,
    Int32 Type,
    Int32 Value
);
Void UpgradePointsLoadCharacter(struct _ClientContext* Client);
Bool UpgradePointsSaveCharacter(struct _ClientContext* Client);

EXTERN_C_END
