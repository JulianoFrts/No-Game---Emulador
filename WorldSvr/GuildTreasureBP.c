#include "GuildTreasureBP.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "DatabaseConnection.h"
#include "GuildState.h"
#include "Notification.h"
#include "Server.h"
#include "EventPass.h"
#include <CoreLib/Archive.h>
#include <CoreLib/ParsePrimitives.h>
#include <CoreLib/ServerDataArchive.h>
#include <CoreLib/ServerOptions.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

_Static_assert(sizeof(C2S_DATA_GUILD_TREASURE_RECEIVE) == 16, "C2S 2825 must be 16 bytes");
_Static_assert(sizeof(S2C_DATA_GUILD_TREASURE_RECEIVE) == 29, "S2C 2825 must be 29 bytes");
_Static_assert(sizeof(C2S_DATA_GUILD_TREASURE_RECEIVE_ALL_ENTRY) == 26, "C2S 2826 entry must be 26 bytes");
_Static_assert(sizeof(C2S_DATA_GUILD_TREASURE_RECEIVE_ALL) == 18, "C2S 2826 header must be 18 bytes");
_Static_assert(sizeof(S2C_DATA_GUILD_TREASURE_RECEIVE_ALL) == 11, "S2C 2826 header must be 11 bytes");
_Static_assert(sizeof(C2S_DATA_GUILD_TREASURE_RECEIVE_GOLD) == 14, "C2S 2827 must be 14 bytes");
_Static_assert(sizeof(S2C_DATA_GUILD_TREASURE_RECEIVE_GOLD) == 27, "S2C 2827 must be 27 bytes");

typedef struct {
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt32 ItemDuration;
    UInt32 Weight;
} GuildTreasureRewardEntry;

/* Todos os ItemIDs conferidos em ServerData/server_lottery_item_pool.xml e SpecialBoxRules.h */
static const GuildTreasureRewardEntry kNormalBoxRewards[] = {
    { 10ULL,        0ULL, 0U, 20U }, /* Nucleo de Aprimoramento (Medio) */
    { 1ULL,         0ULL, 0U, 24U }, /* Nucleo de Aprimoramento (Alto) */
    { 583ULL,       0ULL, 0U, 20U }, /* Nucleo Arcano (Medio) */
    { 2ULL,         0ULL, 0U, 24U }, /* Nucleo Arcano (Alto) */
    { 1214ULL,      0ULL, 0U,  5U }, /* Nucleo de Aprimoramento (Altissimo) */
    { 1215ULL,      0ULL, 0U,  5U }, /* Nucleo Arcano (Altissimo) */
    { 33556422ULL,  0ULL, 0U,  1U }, /* Nucleo do Caos */
    { 33556421ULL,  0ULL, 0U,  1U }, /* Pedra Divina */
};

static const GuildTreasureRewardEntry kHighBoxRewards[] = {
    { 1ULL,         0ULL, 0U, 22U }, /* Nucleo de Aprimoramento (Alto) */
    { 2ULL,         0ULL, 0U, 22U }, /* Nucleo Arcano (Alto) */
    { 1214ULL,      0ULL, 0U, 20U }, /* Nucleo de Aprimoramento (Altissimo) */
    { 1215ULL,      0ULL, 0U, 20U }, /* Nucleo Arcano (Altissimo) */
    { 33556422ULL,  0ULL, 0U,  6U }, /* Nucleo do Caos */
    { 33556421ULL,  0ULL, 0U,  6U }, /* Pedra Divina */
    { 1216ULL,      0ULL, 0U,  2U }, /* Nucleo de Aprimoramento (Supremo) */
    { 584ULL,       0ULL, 0U,  2U }, /* Nucleo Arcano (Supremo) */
};

static const GuildTreasureRewardEntry kGoldBoxRewards[] = {
    { 1214ULL,      0ULL, 0U, 25U }, /* Nucleo de Aprimoramento (Altissimo) */
    { 1215ULL,      0ULL, 0U, 25U }, /* Nucleo Arcano (Altissimo) */
    { 33556422ULL,  0ULL, 0U, 15U }, /* Nucleo do Caos */
    { 33556421ULL,  0ULL, 0U, 15U }, /* Pedra Divina */
    { 637ULL,       0ULL, 0U,  6U }, /* Enhancer */
    { 638ULL,       0ULL, 0U,  4U }, /* Enhancer */
    { 639ULL,       0ULL, 0U,  2U }, /* Enhancer */
    { 1216ULL,      0ULL, 0U,  3U }, /* Nucleo de Aprimoramento (Supremo) */
    { 584ULL,       0ULL, 0U,  2U }, /* Nucleo Arcano (Supremo) */
    { 437ULL,       0ULL, 0U,  2U }, /* Extensor de Slot (Alto) */
    { 439ULL,       0ULL, 0U,  1U }, /* Extensor de Slot (Altissimo) */
};

#define GUILD_TREASURE_MAX_GRADE    30
#define GUILD_TREASURE_MAX_DUNGEONS 128
#define GUILD_TREASURE_MAX_UPGRADES 128

static UInt64 kGradeRequiredExp[GUILD_TREASURE_MAX_GRADE + 1] = {
    0ULL,
    20000ULL, 21000ULL, 22000ULL, 24000ULL, 25000ULL,
    27000ULL, 29000ULL, 32000ULL, 35000ULL, 39000ULL,
    43000ULL, 48000ULL, 54000ULL, 62000ULL, 70000ULL,
    80000ULL, 93000ULL, 108000ULL, 126000ULL, 148000ULL,
    175000ULL, 208000ULL, 250000ULL, 301000ULL, 365000ULL,
    446000ULL, 547000ULL, 677000ULL, 842000ULL, 10000000ULL
};

static GuildTreasureDungeonEntry kDungeons[GUILD_TREASURE_MAX_DUNGEONS];
static Int32 kDungeonCount = 0;
static GuildTreasureUpgradeEntry kUpgrades[GUILD_TREASURE_MAX_UPGRADES];
static Int32 kUpgradeCount = 0;

Bool GuildTreasureBPLoadData(CString ServerDataPath) {
    if (!ServerDataPath || !ServerDataPath[0]) return false;

    Char FilePath[MAX_PATH] = { 0 };
    PathCombine(ServerDataPath, "guild_treasure.xml", FilePath);
    if (!ServerDataArchiveExists(FilePath)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "GuildTreasureBP file missing: %s", FilePath);
        return false;
    }

    Archive Arch = { 0 };
    if (!ServerDataLoadArchive(&Arch, FilePath, false)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "GuildTreasureBP failed to parse: %s", FilePath);
        return false;
    }

    Int32 LoadedGrades = 0;
    Int32 GradesNode = ArchiveNodeGetChildByPath(&Arch, -1, "guild_treasure.grades");
    if (GradesNode >= 0) {
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(&Arch, GradesNode, "grade");
             It;
             It = ArchiveQueryNodeIteratorNext(&Arch, It)) {
            Int32 Grade = 0;
            UInt64 ReqExp = 0;
            if (ParseAttributeInt32(&Arch, It->Index, "grade", &Grade) &&
                ParseAttributeUInt64(&Arch, It->Index, "required_exp", &ReqExp) &&
                Grade >= 1 && Grade <= GUILD_TREASURE_MAX_GRADE && ReqExp > 0) {
                kGradeRequiredExp[Grade] = ReqExp;
                LoadedGrades++;
            }
        }
    }

    kDungeonCount = 0;
    Int32 DungeonsNode = ArchiveNodeGetChildByPath(&Arch, -1, "guild_treasure.dungeons");
    if (DungeonsNode >= 0) {
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(&Arch, DungeonsNode, "dungeon");
             It;
             It = ArchiveQueryNodeIteratorNext(&Arch, It)) {
            if (kDungeonCount >= GUILD_TREASURE_MAX_DUNGEONS) break;
            GuildTreasureDungeonEntry Entry = { 0 };
            if (ParseAttributeInt32(&Arch, It->Index, "id", &Entry.DungeonID) &&
                ParseAttributeInt32(&Arch, It->Index, "reward_idx", &Entry.RewardIdx) &&
                ParseAttributeUInt32(&Arch, It->Index, "gold_box_point", &Entry.GoldBoxPoint) &&
                ParseAttributeUInt32(&Arch, It->Index, "bp_use", &Entry.BPUse) &&
                Entry.DungeonID > 0) {
                kDungeons[kDungeonCount++] = Entry;
            }
        }
    }

    kUpgradeCount = 0;
    Int32 UpgradesNode = ArchiveNodeGetChildByPath(&Arch, -1, "guild_treasure.upgrades");
    if (UpgradesNode >= 0) {
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(&Arch, UpgradesNode, "upgrade");
             It;
             It = ArchiveQueryNodeIteratorNext(&Arch, It)) {
            if (kUpgradeCount >= GUILD_TREASURE_MAX_UPGRADES) break;
            GuildTreasureUpgradeEntry Entry = { 0 };
            if (ParseAttributeInt32(&Arch, It->Index, "type", &Entry.Type) &&
                ParseAttributeInt32(&Arch, It->Index, "value", &Entry.Value) &&
                ParseAttributeUInt32(&Arch, It->Index, "gold_box_point", &Entry.GoldBoxPoint) &&
                ParseAttributeUInt32(&Arch, It->Index, "bp_use", &Entry.BPUse) &&
                Entry.Type > 0) {
                kUpgrades[kUpgradeCount++] = Entry;
            }
        }
    }

    ArchiveUnload(&Arch);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "GuildTreasureBP loaded: grades=%d dungeons=%d upgrades=%d",
        LoadedGrades, kDungeonCount, kUpgradeCount);
    return kDungeonCount > 0;
}

const GuildTreasureDungeonEntry* GuildTreasureBPLookupDungeon(Int32 DungeonID) {
    for (Int32 Index = 0; Index < kDungeonCount; Index++) {
        if (kDungeons[Index].DungeonID == DungeonID) return &kDungeons[Index];
    }
    return NULL;
}

const GuildTreasureUpgradeEntry* GuildTreasureBPLookupUpgrade(Int32 Type, Int32 Value) {
    for (Int32 Index = 0; Index < kUpgradeCount; Index++) {
        if (kUpgrades[Index].Type == Type && kUpgrades[Index].Value == Value) {
            return &kUpgrades[Index];
        }
    }
    return NULL;
}

static Bool GuildTreasureKeyIsHighTier(UInt64 TreasureKey) {
    UInt8 Kind = (UInt8)(TreasureKey & 0xFFU);
    if (Kind == 0x01U) {
        Int32 DungeonID = (Int32)((TreasureKey >> 16) & 0xFFFFU);
        const GuildTreasureDungeonEntry* Entry = GuildTreasureBPLookupDungeon(DungeonID);
        if (Entry) return Entry->RewardIdx >= 6 || Entry->GoldBoxPoint >= 4;
        return false;
    }
    if (Kind == 0x02U) {
        Int32 Type = (Int32)((TreasureKey >> 8) & 0xFFU);
        Int32 Value = (Int32)((TreasureKey >> 16) & 0xFFFFFFFFU);
        const GuildTreasureUpgradeEntry* Entry = GuildTreasureBPLookupUpgrade(Type, Value);
        if (Entry) return Entry->GoldBoxPoint >= 4;
        if (Type == GUILD_TREASURE_UPGRADE_TYPE_NORMAL ||
            Type == GUILD_TREASURE_UPGRADE_TYPE_CHAOS ||
            Type == GUILD_TREASURE_UPGRADE_TYPE_DIVINE) {
            return true;
        }
        return Type == GUILD_TREASURE_UPGRADE_TYPE_FAIL_POINT && Value >= 4500;
    }
    return false;
}

Void GuildTreasureRollReward(
    UInt64 TreasureKey,
    Bool IsGoldBox,
    UInt32 Roll,
    UInt64* OutItemID,
    UInt64* OutItemOptions,
    UInt32* OutItemDuration
) {
    const GuildTreasureRewardEntry* Table = kNormalBoxRewards;
    Int32 Count = (Int32)(sizeof(kNormalBoxRewards) / sizeof(kNormalBoxRewards[0]));
    if (IsGoldBox) {
        Table = kGoldBoxRewards;
        Count = (Int32)(sizeof(kGoldBoxRewards) / sizeof(kGoldBoxRewards[0]));
    } else if (GuildTreasureKeyIsHighTier(TreasureKey)) {
        Table = kHighBoxRewards;
        Count = (Int32)(sizeof(kHighBoxRewards) / sizeof(kHighBoxRewards[0]));
    }

    UInt32 TotalWeight = 0;
    for (Int32 Index = 0; Index < Count; Index++) {
        TotalWeight += Table[Index].Weight;
    }

    Int32 Chosen = Count - 1;
    if (TotalWeight > 0) {
        UInt32 Ticket = Roll % TotalWeight;
        for (Int32 Index = 0; Index < Count; Index++) {
            if (Ticket < Table[Index].Weight) {
                Chosen = Index;
                break;
            }
            Ticket -= Table[Index].Weight;
        }
    }

    if (OutItemID) *OutItemID = Table[Chosen].ItemID;
    if (OutItemOptions) *OutItemOptions = Table[Chosen].ItemOptions;
    if (OutItemDuration) *OutItemDuration = Table[Chosen].ItemDuration;
}

static Int32 GuildTreasureInventoryLimit(Void) {
    Int32 Pages = (Int32)ServerOptionsGet()->InventoryPages;
    if (Pages < 1 || Pages > RUNTIME_INVENTORY_PAGE_COUNT) Pages = 2;
    Int32 Limit = Pages * RUNTIME_INVENTORY_PAGE_SIZE;
    if (Limit > RUNTIME_INVENTORY_TOTAL_SIZE) Limit = RUNTIME_INVENTORY_TOTAL_SIZE;
    return Limit;
}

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
) {
    if (!Runtime || !Character || !OutSlotIndex || !OutWireOptions) return false;

    Int32 MaxSlots = GuildTreasureInventoryLimit();
    RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, (Int32)(UInt32)(ItemID & RUNTIME_ITEM_MASK_INDEX));
    if (!ItemData) return false;

    Int32 ClientMaxStack = RTItemClientMaxStackSize(ItemData);
    UInt64 Mask = RTItemStackCountMask(ItemData->ItemType);
    Bool Stackable = ClientMaxStack >= 2;
    UInt64 MaxStack = Stackable ? MIN((UInt64)ClientMaxStack, Mask) : 1ULL;

    UInt64 EffectiveOptions = ItemOptions;
    if (Stackable) {
        UInt64 BaseCount = EffectiveOptions & Mask;
        if (BaseCount < 1) BaseCount = 1;
        if (BaseCount > MaxStack) BaseCount = MaxStack;
        EffectiveOptions = (EffectiveOptions & ~Mask) | BaseCount;
    }

    if (PreferredSlot < (UInt16)MaxSlots) {
        RTItemSlotRef Existing = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, PreferredSlot);
        if (!Existing) {
            struct _RTItemSlot NewSlot = { 0 };
            NewSlot.Item.Serial = ItemID;
            NewSlot.ItemOptions = EffectiveOptions;
            NewSlot.SlotIndex = PreferredSlot;
            NewSlot.ItemDuration.Serial = ItemDuration;
            if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &NewSlot)) return false;
            *OutSlotIndex = PreferredSlot;
            *OutWireOptions = NewSlot.ItemOptions;
            return true;
        }
        if (AllowStack && Stackable &&
            Existing->Item.Serial == ItemID &&
            Existing->ItemDuration.Serial == ItemDuration &&
            (Existing->ItemOptions & ~Mask) == (EffectiveOptions & ~Mask)) {
            UInt64 CurCount = MAX(1ULL, Existing->ItemOptions & Mask);
            UInt64 AddCount = MAX(1ULL, EffectiveOptions & Mask);
            if (CurCount + AddCount <= MaxStack) {
                Existing->ItemOptions = (Existing->ItemOptions & ~Mask) | (CurCount + AddCount);
                *OutSlotIndex = PreferredSlot;
                *OutWireOptions = EffectiveOptions;
                return true;
            }
        }
    }

    if (AllowStack && Stackable) {
        UInt64 AddCount = MAX(1ULL, EffectiveOptions & Mask);
        for (Int32 SlotIdx = 0; SlotIdx < MaxSlots; SlotIdx++) {
            RTItemSlotRef Existing = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIdx);
            if (!Existing) continue;
            if (Existing->Item.Serial != ItemID ||
                Existing->ItemDuration.Serial != ItemDuration ||
                (Existing->ItemOptions & ~Mask) != (EffectiveOptions & ~Mask)) {
                continue;
            }
            UInt64 CurCount = MAX(1ULL, Existing->ItemOptions & Mask);
            if (CurCount + AddCount <= MaxStack) {
                Existing->ItemOptions = (Existing->ItemOptions & ~Mask) | (CurCount + AddCount);
                *OutSlotIndex = (UInt16)SlotIdx;
                *OutWireOptions = EffectiveOptions;
                return true;
            }
        }
    }

    for (Int32 SlotIdx = 0; SlotIdx < MaxSlots; SlotIdx++) {
        if (!RTInventoryIsSlotEmpty(Runtime, &Character->InventoryInfo, SlotIdx)) continue;
        struct _RTItemSlot NewSlot = { 0 };
        NewSlot.Item.Serial = ItemID;
        NewSlot.ItemOptions = EffectiveOptions;
        NewSlot.SlotIndex = (UInt16)SlotIdx;
        NewSlot.ItemDuration.Serial = ItemDuration;
        if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &NewSlot)) return false;
        *OutSlotIndex = (UInt16)SlotIdx;
        *OutWireOptions = NewSlot.ItemOptions;
        return true;
    }

    return false;
}

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* BPConn = NULL;
static PGconn* BPListenConn = NULL;
static Timestamp NextListenRetryMs = 0;
static Bool ClaimsTableChecked = false;
static Bool ClaimsTableAvailable = false;

static Bool BPConnReady(Void) {
    if (BPConn && PQstatus(BPConn) == CONNECTION_OK) return true;
    if (BPConn) {
        PQfinish(BPConn);
        BPConn = NULL;
    }
    ClaimsTableChecked = false;
    ClaimsTableAvailable = false;
    BPConn = ServerOptionsConnectDatabase("cabal-guild-treasure-bp");
    if (!BPConn || PQstatus(BPConn) != CONNECTION_OK) {
        if (BPConn) {
            PQfinish(BPConn);
            BPConn = NULL;
        }
        return false;
    }
    return true;
}

static Bool GuildTreasureEnsureClaimsTable(Void) {
    if (!BPConnReady()) return false;
    if (ClaimsTableChecked) return ClaimsTableAvailable;

    PGresult* Check = PQexec(BPConn,
        "SELECT 1 FROM information_schema.tables "
        "WHERE table_schema = 'public' AND table_name = 'guild_treasure_claims' LIMIT 1");
    if (Check && PQresultStatus(Check) == PGRES_TUPLES_OK && PQntuples(Check) == 1) {
        PQclear(Check);
        ClaimsTableChecked = true;
        ClaimsTableAvailable = true;
        return true;
    }
    if (Check) PQclear(Check);

    PGresult* Create = PQexec(BPConn,
        "CREATE TABLE IF NOT EXISTS public.guild_treasure_claims ("
        "guild_id integer NOT NULL REFERENCES public.guilds(id) ON DELETE CASCADE,"
        "box_id bigint NOT NULL,"
        "character_id integer NOT NULL REFERENCES public.characters(id) ON DELETE CASCADE,"
        "claimed_at bigint NOT NULL DEFAULT floor(extract(epoch FROM statement_timestamp()))::bigint,"
        "PRIMARY KEY (guild_id, box_id, character_id))");
    if (Create && PQresultStatus(Create) == PGRES_COMMAND_OK) {
        PQclear(Create);
        ClaimsTableChecked = true;
        ClaimsTableAvailable = true;
        return true;
    }
    if (Create) PQclear(Create);
    ClaimsTableChecked = true;
    ClaimsTableAvailable = false;
    return false;
}

static Bool GuildTreasureTryClaimBox(
    UInt32 GuildID,
    UInt32 BoxID,
    Int32 CharacterDatabaseID,
    UInt64* OutTreasureKey
) {
    if (!GuildTreasureEnsureClaimsTable()) return false;

    Char ParamGuild[16], ParamBox[16], ParamCid[16];
    snprintf(ParamGuild, sizeof(ParamGuild), "%u", GuildID);
    snprintf(ParamBox, sizeof(ParamBox), "%u", BoxID);
    snprintf(ParamCid, sizeof(ParamCid), "%d", CharacterDatabaseID);
    const Char* Params[] = { ParamGuild, ParamBox, ParamCid };
    PGresult* Rows = PQexecParams(BPConn,
        "WITH valid_box AS ("
        "  SELECT box_id, treasure_key FROM guild_treasure_boxes"
        "  WHERE guild_id = $1::int AND box_id = $2::bigint"
        "    AND expire_time > floor(extract(epoch FROM statement_timestamp()))::bigint"
        "),"
        "inserted AS ("
        "  INSERT INTO guild_treasure_claims (guild_id, box_id, character_id)"
        "  SELECT $1::int, v.box_id, $3::int FROM valid_box v"
        "  ON CONFLICT (guild_id, box_id, character_id) DO NOTHING"
        "  RETURNING box_id"
        ") "
        "SELECT v.treasure_key FROM inserted i JOIN valid_box v ON v.box_id = i.box_id",
        3, NULL, Params, NULL, NULL, 0);
    Bool Claimed = false;
    if (Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1) {
        if (OutTreasureKey) *OutTreasureKey = strtoull(PQgetvalue(Rows, 0, 0), NULL, 10);
        Claimed = true;
    } else if (!Rows) {
        PQfinish(BPConn);
        BPConn = NULL;
    }
    if (Rows) PQclear(Rows);
    return Claimed;
}

static Void GuildTreasureReleaseClaim(UInt32 GuildID, UInt32 BoxID, Int32 CharacterDatabaseID) {
    if (!BPConnReady()) return;
    Char ParamGuild[16], ParamBox[16], ParamCid[16];
    snprintf(ParamGuild, sizeof(ParamGuild), "%u", GuildID);
    snprintf(ParamBox, sizeof(ParamBox), "%u", BoxID);
    snprintf(ParamCid, sizeof(ParamCid), "%d", CharacterDatabaseID);
    const Char* Params[] = { ParamGuild, ParamBox, ParamCid };
    PGresult* Res = PQexecParams(BPConn,
        "DELETE FROM guild_treasure_claims WHERE guild_id = $1::int AND box_id = $2::bigint AND character_id = $3::int",
        3, NULL, Params, NULL, NULL, 0);
    if (Res) PQclear(Res);
}

static Bool GuildTreasureConsumeGoldPoints(UInt32 GuildID, UInt32 Cost) {
    if (!BPConnReady()) return false;
    Char ParamGuild[16], ParamCost[16];
    snprintf(ParamGuild, sizeof(ParamGuild), "%u", GuildID);
    snprintf(ParamCost, sizeof(ParamCost), "%u", Cost);
    const Char* Params[] = { ParamGuild, ParamCost };
    PGresult* Rows = PQexecParams(BPConn,
        "UPDATE guild_treasure_state "
        "SET gold_box_points = gold_box_points - $2::int, updated_at = now() "
        "WHERE guild_id = $1::int AND gold_box_points >= $2::int "
        "RETURNING gold_box_points",
        2, NULL, Params, NULL, NULL, 0);
    Bool Ok = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1;
    if (!Rows) {
        PQfinish(BPConn);
        BPConn = NULL;
    }
    if (Rows) PQclear(Rows);
    return Ok;
}

static Void GuildTreasureRefundGoldPoints(UInt32 GuildID, UInt32 Amount) {
    if (!BPConnReady()) return;
    Char ParamGuild[16], ParamAmount[16];
    snprintf(ParamGuild, sizeof(ParamGuild), "%u", GuildID);
    snprintf(ParamAmount, sizeof(ParamAmount), "%u", Amount);
    const Char* Params[] = { ParamGuild, ParamAmount };
    PGresult* Res = PQexecParams(BPConn,
        "UPDATE guild_treasure_state "
        "SET gold_box_points = gold_box_points + $2::int, updated_at = now() "
        "WHERE guild_id = $1::int",
        2, NULL, Params, NULL, NULL, 0);
    if (Res) PQclear(Res);
}

static Void GuildTreasureNotifyChanged(UInt32 GuildID) {
    if (GuildID == 0 || !BPConnReady()) return;
    Char ParamGuild[16];
    snprintf(ParamGuild, sizeof(ParamGuild), "%u", GuildID);
    const Char* Params[] = { ParamGuild };
    PGresult* Res = PQexecParams(BPConn,
        "SELECT pg_notify('guild_treasure_changed', $1::text)",
        1, NULL, Params, NULL, NULL, 0);
    if (Res) PQclear(Res);
}

static Bool BPListenConnReady(Timestamp NowMs) {
    if (BPListenConn && PQstatus(BPListenConn) == CONNECTION_OK) return true;
    if (BPListenConn) {
        PQfinish(BPListenConn);
        BPListenConn = NULL;
    }
    if (NowMs < NextListenRetryMs) return false;
    NextListenRetryMs = NowMs + 5000;

    /* Propria: fica escutando avisos (LISTEN) e e lida com PQconsumeInput */
    BPListenConn = ServerOptionsConnectDedicated("cabal-guild-rep-listen");
    if (!BPListenConn || PQstatus(BPListenConn) != CONNECTION_OK) {
        if (BPListenConn) {
            PQfinish(BPListenConn);
            BPListenConn = NULL;
        }
        return false;
    }

    PGresult* Res = PQexec(BPListenConn, "LISTEN guild_rep_changed; LISTEN guild_treasure_changed");
    Bool Ok = Res && PQresultStatus(Res) == PGRES_COMMAND_OK;
    if (Res) PQclear(Res);
    if (!Ok) {
        PQfinish(BPListenConn);
        BPListenConn = NULL;
        return false;
    }
    return true;
}
#endif

static Void GuildTreasureBPReloadCharacter(
    RTRuntimeRef Runtime,
    ClientContextRef Client,
    RTCharacterRef Character,
    Bool NotifyClient
) {
    if (!Client || !Character) return;

    Character->IsGuildRepresentative = false;
    Character->GuildRepresentativeCharIndex = 0;
    Character->NextBPRecoveryTimestamp = 0;
    Character->LastBPSavedEpoch = 0;
    Character->GuildTreasureBPRevision = 0;
    Character->LastBPSavedValue = 0;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (Client->Account.AccountID <= 0 || !BPConnReady()) {
        RTCharacterSetBP(Runtime, Character, 0, false, NotifyClient);
        return;
    }

    Char ParamAid[16];
    snprintf(ParamAid, sizeof(ParamAid), "%d", Client->Account.AccountID);
    const Char* Params[] = { ParamAid };
    PGresult* Res = PQexecParams(
        BPConn,
        "SELECT r.character_id, r.guild_id, r.current_bp, r.bp_updated_at, c.\"index\", r.bp_revision "
        "FROM account_guild_representative r "
        "JOIN characters c ON c.id = r.character_id "
        "WHERE r.account_id = $1::int LIMIT 1",
        1, NULL, Params, NULL, NULL, 0
    );

    if (!Res || PQresultStatus(Res) != PGRES_TUPLES_OK) {
        if (Res) PQclear(Res);
        PQfinish(BPConn);
        BPConn = NULL;
        RTCharacterSetBP(Runtime, Character, 0, false, NotifyClient);
        return;
    }

    if (PQntuples(Res) == 1) {
        Int32 RepCharID = atoi(PQgetvalue(Res, 0, 0));
        UInt32 RepGuildID = (UInt32)strtoul(PQgetvalue(Res, 0, 1), NULL, 10);
        Int32 RawSavedBP = atoi(PQgetvalue(Res, 0, 2));
        Int32 SavedBP = MAX(0, MIN(RUNTIME_CHARACTER_BP_MAX, RawSavedBP));
        Int64 SavedEpoch = strtoll(PQgetvalue(Res, 0, 3), NULL, 10);
        UInt32 RepSlot = (UInt32)atoi(PQgetvalue(Res, 0, 4));
        Int64 Revision = strtoll(PQgetvalue(Res, 0, 5), NULL, 10);
        PQclear(Res);

        UInt32 RepCharIndex = (UInt32)RepCharID * (UInt32)MAX_CHARACTER_COUNT + (RepSlot & 0xFU);
        if (RepCharID == Client->CharacterDatabaseID &&
            (Character->GuildID == 0 || RepGuildID != Character->GuildID)) {
            Character->GuildRepresentativeCharIndex = 0;
            RTCharacterSetBP(Runtime, Character, 0, false, NotifyClient);
            return;
        }

        Character->GuildRepresentativeCharIndex = RepCharIndex;

        if (RepCharID == Client->CharacterDatabaseID && Character->GuildID > 0 && RepGuildID == Character->GuildID) {
            Character->IsGuildRepresentative = true;
            Int64 NowEpoch = (Int64)time(NULL);
            Int32 RecoveredBP = GuildTreasureBPComputeOfflineRecovery(SavedBP, SavedEpoch, NowEpoch);
            RTCharacterSetBP(Runtime, Character, RecoveredBP, false, NotifyClient);
            Character->NextBPRecoveryTimestamp = GetMonotonicMilliseconds() + RUNTIME_CHARACTER_BP_RECOVERY_INTERVAL_MS;
            Character->LastBPSavedEpoch = NowEpoch;
            Character->LastBPSavedValue = RecoveredBP;
            Character->GuildTreasureBPRevision = Revision;
            if (RecoveredBP != RawSavedBP) {
                GuildTreasureBPSaveCharacter(Client, Character);
            }
            return;
        }
    } else {
        PQclear(Res);
    }
#endif

    RTCharacterSetBP(Runtime, Character, 0, false, NotifyClient);
}

Void GuildTreasureBPLoadCharacter(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character) {
    GuildTreasureBPReloadCharacter(Runtime, Client, Character, false);
}

Bool GuildTreasureBPSaveCharacter(ClientContextRef Client, RTCharacterRef Character) {
    if (!Client || !Character || !Character->IsGuildRepresentative) return false;
    if (Client->Account.AccountID <= 0 || Client->CharacterDatabaseID <= 0) return false;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!BPConnReady()) return false;

    Int32 CurBP = (Int32)MAX(0, MIN(RUNTIME_CHARACTER_BP_MAX, Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT]));
    Int64 NowEpoch = (Int64)time(NULL);

    Char ParamAid[16], ParamBP[16], ParamNow[32], ParamCid[16], ParamRevision[32];
    snprintf(ParamAid, sizeof(ParamAid), "%d", Client->Account.AccountID);
    snprintf(ParamBP, sizeof(ParamBP), "%d", CurBP);
    snprintf(ParamNow, sizeof(ParamNow), "%lld", (long long)NowEpoch);
    snprintf(ParamCid, sizeof(ParamCid), "%d", Client->CharacterDatabaseID);
    snprintf(ParamRevision, sizeof(ParamRevision), "%lld", (long long)Character->GuildTreasureBPRevision);

    const Char* Params[] = { ParamAid, ParamBP, ParamNow, ParamCid, ParamRevision };
    PGresult* Res = PQexecParams(
        BPConn,
        "UPDATE account_guild_representative "
        "SET current_bp = GREATEST(0, LEAST(10000, $2::int)), bp_updated_at = $3::bigint, updated_at = now() "
        "WHERE account_id = $1::int AND character_id = $4::int AND bp_revision = $5::bigint",
        5, NULL, Params, NULL, NULL, 0
    );

    Bool Ok = Res && PQresultStatus(Res) == PGRES_COMMAND_OK;
    if (!Ok) {
        LogMessageFormat(LOG_LEVEL_ERROR, "GuildTreasureBP save failed: account=%d char=%d %s",
            Client->Account.AccountID, Client->CharacterDatabaseID, Res ? PQresultErrorMessage(Res) : "");
        if (!Res) {
            PQfinish(BPConn);
            BPConn = NULL;
        }
    } else if (strcmp(PQcmdTuples(Res), "1") == 0) {
        Character->LastBPSavedEpoch = NowEpoch;
        Character->LastBPSavedValue = CurBP;
    } else {
        Character->LastBPSavedEpoch = NowEpoch;
        Ok = false;
    }
    if (Res) PQclear(Res);
    return Ok;
#else
    return false;
#endif
}

UInt32 GuildTreasureBPLoadDailyPoints(Int32 CharacterDatabaseID) {
    if (CharacterDatabaseID <= 0) return 0;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!BPConnReady()) return 0;

    Char ParamCid[16];
    snprintf(ParamCid, sizeof(ParamCid), "%d", CharacterDatabaseID);
    const Char* Params[] = { ParamCid };
    PGresult* Rows = PQexecParams(BPConn,
        "SELECT COALESCE(SUM(gold_box_points), 0)::bigint "
        "FROM guild_treasure_boxes "
        "WHERE creator_character_id = $1::int "
        "  AND created_time >= floor(extract(epoch FROM date_trunc('day', statement_timestamp())))::bigint",
        1, NULL, Params, NULL, NULL, 0);
    UInt32 Total = 0;
    if (Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1) {
        UInt64 Raw = strtoull(PQgetvalue(Rows, 0, 0), NULL, 10);
        Total = Raw > (UInt64)UINT32_MAX ? UINT32_MAX : (UInt32)Raw;
    }
    if (Rows) PQclear(Rows);
    return Total;
#else
    return 0;
#endif
}

static Void GuildTreasureSendStatus(
    SocketRef Socket,
    SocketConnectionRef Connection,
    UInt32 GuildID,
    Int32 CharacterDatabaseID
) {
    if (!Socket || !Connection) return;
    S2C_DATA_GUILD_TREASURE_STATUS* Response = PacketInit(S2C_DATA_GUILD_TREASURE_STATUS);
    Response->Command = S2C_GUILD_TREASURE_STATUS;

    if (GuildID == 0 || CharacterDatabaseID <= 0) {
        Response->Result = 5;
        SocketSend(Socket, Connection, Response);
        return;
    }
#ifdef CABAL_DATABASE_POSTGRESQL
    if (BPConnReady()) {
        Char Guild[16], Cid[16];
        snprintf(Guild, sizeof(Guild), "%u", GuildID);
        snprintf(Cid, sizeof(Cid), "%d", CharacterDatabaseID);
        const Char* Params[] = { Guild, Cid };
        PGresult* Rows = PQexecParams(BPConn,
            "SELECT COALESCE(SUM(gold_box_points), 0)::bigint, "
            "count(*) FILTER (WHERE mod(treasure_key,256)=0), "
            "count(*) FILTER (WHERE mod(treasure_key,256) NOT IN (0,2,3)), "
            "count(*) FILTER (WHERE mod(treasure_key,256)=2), "
            "count(*) FILTER (WHERE mod(treasure_key,256)=3) "
            "FROM guild_treasure_boxes "
            "WHERE guild_id=$1::int AND creator_character_id=$2::int "
            "  AND created_time>=floor(extract(epoch FROM date_trunc('week', statement_timestamp() - interval '30 minutes') + interval '30 minutes'))::bigint",
            2, NULL, Params, NULL, NULL, 0);
        if (Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1) {
            UInt64 RawPoints = strtoull(PQgetvalue(Rows, 0, 0), NULL, 10);
            Response->GoldBoxPoint = RawPoints > (UInt64)UINT32_MAX ? UINT32_MAX : (UInt32)RawPoints;
            for (Int32 Index = 0; Index < 4; Index++) {
                Response->BoxCounts[Index] = (UInt32)strtoul(PQgetvalue(Rows, 0, Index + 1), NULL, 10);
            }
            Response->Result = 1;
        }
        if (Rows) PQclear(Rows);
    }
#endif
    SocketSend(Socket, Connection, Response);
}

static Void GuildTreasureSendList(
    SocketRef Socket,
    SocketConnectionRef Connection,
    UInt32 GuildID,
    Int32 CharacterDatabaseID,
    UInt32 LastBoxID
) {
    if (!Socket || !Connection) return;
    S2C_DATA_GUILD_TREASURE_LIST* Response = PacketInit(S2C_DATA_GUILD_TREASURE_LIST);
    Response->Command = S2C_GUILD_TREASURE_LIST;
    Response->LastBoxID = LastBoxID;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (GuildID > 0 && BPConnReady()) {
        Char Guild[16], LastID[16], Limit[16], Cid[16];
        snprintf(Guild, sizeof(Guild), "%u", GuildID);
        snprintf(LastID, sizeof(LastID), "%u", LastBoxID);
        snprintf(Limit, sizeof(Limit), "%d", GUILD_TREASURE_LIST_MAX_BOXES + 1);
        snprintf(Cid, sizeof(Cid), "%d", CharacterDatabaseID);
        PGresult* Rows = NULL;
        if (CharacterDatabaseID > 0 && GuildTreasureEnsureClaimsTable()) {
            const Char* Params[] = { Guild, LastID, Limit, Cid };
            Rows = PQexecParams(BPConn,
                "SELECT b.box_id, b.treasure_key, b.expire_time FROM guild_treasure_boxes b "
                "WHERE b.guild_id=$1::int AND b.box_id>$2::bigint "
                "  AND b.expire_time>extract(epoch FROM statement_timestamp()) "
                "  AND NOT EXISTS ("
                "      SELECT 1 FROM guild_treasure_claims c "
                "      WHERE c.guild_id = b.guild_id AND c.box_id = b.box_id AND c.character_id = $4::int"
                "  ) "
                "ORDER BY b.box_id DESC LIMIT $3::int",
                4, NULL, Params, NULL, NULL, 0);
        } else {
            const Char* Params[] = { Guild, LastID, Limit };
            Rows = PQexecParams(BPConn,
                "SELECT box_id, treasure_key, expire_time FROM guild_treasure_boxes "
                "WHERE guild_id=$1::int AND box_id>$2::bigint AND expire_time>extract(epoch FROM statement_timestamp()) "
                "ORDER BY box_id DESC LIMIT $3::int",
                3, NULL, Params, NULL, NULL, 0);
        }
        if (Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK) {
            Int32 Count = MIN(PQntuples(Rows), GUILD_TREASURE_LIST_MAX_BOXES);
            for (Int32 Index = 0; Index < Count; Index++) {
                S2C_DATA_GUILD_TREASURE_BOX_ENTRY* Wire = PacketAppendStruct(S2C_DATA_GUILD_TREASURE_BOX_ENTRY);
                Wire->BoxID = (UInt32)strtoul(PQgetvalue(Rows, Index, 0), NULL, 10);
                Wire->TreasureKey = strtoull(PQgetvalue(Rows, Index, 1), NULL, 10);
                Wire->ExpireTime = strtoull(PQgetvalue(Rows, Index, 2), NULL, 10);

                UInt64 ItemID = 0, ItemOptions = 0;
                UInt32 ItemDuration = 0;
                UInt32 Roll = GuildTreasureBoxRewardRoll(GuildID, Wire->BoxID, CharacterDatabaseID, Wire->TreasureKey);
                GuildTreasureRollReward(Wire->TreasureKey, false, Roll, &ItemID, &ItemOptions, &ItemDuration);
                Wire->ItemKind = (UInt32)(ItemID & 0xFFFFFFFFULL);
                Wire->ItemFlags = (UInt32)(ItemID >> 32);
                Wire->ItemOption = ItemOptions;
                Wire->Reserved = ItemDuration;
            }
            Response->Result = 1;
            Response->Count = (UInt32)Count;
            Response->HasMore = PQntuples(Rows) > Count;
        }
        if (Rows) PQclear(Rows);
    }
#else
    (void)CharacterDatabaseID;
#endif
    SocketSend(Socket, Connection, Response);
}

static Void GuildTreasureBroadcastGuild(ServerContextRef Server, UInt32 GuildID) {
    if (!Server || !Server->ClientSocket || GuildID == 0) return;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client || !Client->Connection || Client->CharacterEntity.Serial == 0 || Client->CharacterDatabaseID <= 0) continue;
        if (Client->ReturnToSelectionPending || Client->ChannelTransferNotified) continue;
        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
        if (!Character || Character->GuildID != GuildID) continue;
        GuildTreasureSendStatus(Server->ClientSocket, Connection, GuildID, Client->CharacterDatabaseID);
        GuildTreasureSendList(Server->ClientSocket, Connection, GuildID, Client->CharacterDatabaseID, 0);
    }
}

Void GuildTreasureBPUpdateAll(ServerContextRef Server) {
    if (!Server || !Server->ClientSocket) return;
    Timestamp NowMs = GetMonotonicMilliseconds();

#ifdef CABAL_DATABASE_POSTGRESQL
    if (BPListenConnReady(NowMs)) {
        if (!PQconsumeInput(BPListenConn) || PQstatus(BPListenConn) != CONNECTION_OK) {
            PQfinish(BPListenConn);
            BPListenConn = NULL;
        } else {
            enum { GUILD_TREASURE_NOTIFY_BATCH = 32 };
            UInt32 PendingGuilds[GUILD_TREASURE_NOTIFY_BATCH];
            Int32 PendingGuildCount = 0;
            PGnotify* Notify = NULL;
            while ((Notify = PQnotifies(BPListenConn)) != NULL) {
                if (Notify->relname && strcmp(Notify->relname, "guild_treasure_changed") == 0) {
                    UInt32 GuildID = Notify->extra ? (UInt32)strtoul(Notify->extra, NULL, 10) : 0;
                    PQfreemem(Notify);
                    if (GuildID > 0) {
                        Bool Seen = false;
                        for (Int32 Index = 0; Index < PendingGuildCount && !Seen; Index++) {
                            Seen = PendingGuilds[Index] == GuildID;
                        }
                        if (!Seen && PendingGuildCount < GUILD_TREASURE_NOTIFY_BATCH) {
                            PendingGuilds[PendingGuildCount++] = GuildID;
                        }
                    }
                    continue;
                }
                Int32 AccountID = Notify->extra ? atoi(Notify->extra) : 0;
                PQfreemem(Notify);
                if (AccountID <= 0) continue;

                for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
                    SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
                    ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
                    if (!Client || !Client->Connection || Client->Account.AccountID != AccountID) continue;
                    if (Client->CharacterEntity.Serial == 0 || Client->CharacterDatabaseID <= 0) continue;
                    if (Client->ReturnToSelectionPending || Client->ChannelTransferNotified) continue;
                    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
                    if (!Character) continue;

                    ServerLoadCharacterGuild(Client->CharacterDatabaseID, &Character->GuildID, Character->GuildName, sizeof(Character->GuildName));
                    Client->GuildID = Character->GuildID;
                    strncpy(Client->GuildName, Character->GuildName, sizeof(Client->GuildName) - 1);
                    Client->GuildName[sizeof(Client->GuildName) - 1] = 0;
                    GuildTreasureBPReloadCharacter(Server->Runtime, Client, Character, true);
                    ServerBroadcastGuildUpdate323(Server, Character);
                }
            }
            for (Int32 Index = 0; Index < PendingGuildCount; Index++) {
                GuildTreasureBroadcastGuild(Server, PendingGuilds[Index]);
            }
        }

        static Timestamp LastGuildCheck = 0;
        if (NowMs - LastGuildCheck >= 3000) {
            LastGuildCheck = NowMs;
            for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
                SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
                ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
                if (!Client || !Client->Connection || Client->CharacterEntity.Serial == 0 || Client->CharacterDatabaseID <= 0) continue;
                if (Client->ReturnToSelectionPending || Client->ChannelTransferNotified) continue;
                RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
                if (!Character || Character->GuildID > 0) continue;

                UInt32 NewGid = 0;
                Char NewName[MAX_GUILD_NAME_LENGTH + 1] = { 0 };
                if (ServerLoadCharacterGuild(Client->CharacterDatabaseID, &NewGid, NewName, sizeof(NewName)) && NewGid > 0) {
                    Character->GuildID = NewGid;
                    Client->GuildID = NewGid;
                    strncpy(Character->GuildName, NewName, sizeof(Character->GuildName) - 1);
                    Character->GuildName[sizeof(Character->GuildName) - 1] = 0;
                    strncpy(Client->GuildName, NewName, sizeof(Client->GuildName) - 1);
                    Client->GuildName[sizeof(Client->GuildName) - 1] = 0;
                    GuildTreasureBPReloadCharacter(Server->Runtime, Client, Character, true);
                    ServerBroadcastGuildUpdate323(Server, Character);
                }
            }
        }
    }
#endif

    Int64 NowEpoch = (Int64)time(NULL);
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client || !Client->Connection || Client->CharacterEntity.Serial == 0 || Client->CharacterDatabaseID <= 0) continue;
        if (Client->ReturnToSelectionPending || Client->ChannelTransferNotified) continue;

        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
        if (!Character || !Character->IsGuildRepresentative) continue;

        if (Character->NextBPRecoveryTimestamp == 0) {
            Character->NextBPRecoveryTimestamp = NowMs + RUNTIME_CHARACTER_BP_RECOVERY_INTERVAL_MS;
        } else if (NowMs >= Character->NextBPRecoveryTimestamp) {
            if (NowMs - Character->NextBPRecoveryTimestamp > 60000) {
                Character->NextBPRecoveryTimestamp = NowMs + RUNTIME_CHARACTER_BP_RECOVERY_INTERVAL_MS;
                if (Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT] < RUNTIME_CHARACTER_BP_MAX) {
                    RTCharacterAddBP(Server->Runtime, Character, RUNTIME_CHARACTER_BP_RECOVERY_AMOUNT, true);
                }
            } else {
                while (NowMs >= Character->NextBPRecoveryTimestamp) {
                    Character->NextBPRecoveryTimestamp += RUNTIME_CHARACTER_BP_RECOVERY_INTERVAL_MS;
                    if (Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT] < RUNTIME_CHARACTER_BP_MAX) {
                        RTCharacterAddBP(Server->Runtime, Character, RUNTIME_CHARACTER_BP_RECOVERY_AMOUNT, true);
                    }
                }
            }
        }

        Int32 CurBP = (Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT];
        if (NowEpoch - Character->LastBPSavedEpoch >= 60 && CurBP != Character->LastBPSavedValue) {
            GuildTreasureBPSaveCharacter(Client, Character);
        }
    }
}

Void GuildTreasureBPOnDungeonComplete(
    ServerContextRef Server,
    SocketRef Socket,
    SocketConnectionRef Connection,
    ClientContextRef Client,
    RTCharacterRef Character,
    Int32 DungeonID,
    CString CompletionID
) {
    (void)Server;
    if (!Socket || !Connection || !Client || !Character || !CompletionID || !CompletionID[0]) return;
    if (!Character->IsGuildRepresentative || Character->GuildID == 0) return;

    const GuildTreasureDungeonEntry* Entry = GuildTreasureBPLookupDungeon(DungeonID);
    if (!Entry || Entry->BPUse == 0) return;

    UInt64 Key = GuildTreasureMakeDungeonKey(DungeonID);
    Character->GuildTreasurePendingKey = Key;
    snprintf(Character->GuildTreasurePendingCompletionID, sizeof(Character->GuildTreasurePendingCompletionID), "%s", CompletionID);
    Character->GuildTreasurePendingDungeonID = DungeonID;
    Character->GuildTreasurePendingBPUse = Entry->BPUse;
    Character->GuildTreasurePendingGoldBoxPoint = Entry->GoldBoxPoint;

    S2C_DATA_NFY_GUILD_TREASURE_OPEN* Notification = PacketInit(S2C_DATA_NFY_GUILD_TREASURE_OPEN);
    Notification->Command = S2C_NFY_GUILD_TREASURE_OPEN;
    Notification->TreasureKey = Key;
    Notification->GoldBoxPoint = Entry->GoldBoxPoint;
    Notification->BPUse = Entry->BPUse;
    SocketSend(Socket, Connection, Notification);
}

Void GuildTreasureBPOnUpgradeEvent(
    SocketRef Socket,
    SocketConnectionRef Connection,
    ClientContextRef Client,
    RTCharacterRef Character,
    Int32 Type,
    Int32 Value
) {
    if (!Socket || !Connection || !Client || !Character) return;
    if (!Character->IsGuildRepresentative || Character->GuildID == 0) return;

    const GuildTreasureUpgradeEntry* Entry = GuildTreasureBPLookupUpgrade(Type, Value);
    if (!Entry || Entry->BPUse == 0) return;

    static UInt32 sUpgradeUuidSeq = 0;
    UInt32 Seq = ++sUpgradeUuidSeq;
    UInt64 Key = GuildTreasureMakeUpgradeKey(Type, Value);
    UInt64 Now = (UInt64)GetMonotonicMilliseconds();
    UInt32 R1 = (UInt32)(Now ^ ((UInt64)Seq * 2654435761ULL) ^ (UInt64)Client->CharacterDatabaseID);
    UInt32 R2 = (UInt32)((Now >> 16) ^ ((UInt64)Seq * 2246822519ULL) ^ Key);
    UInt16 R2Hi = (UInt16)((R2 >> 16) & 0xFFFFU);
    UInt16 R2Lo = (UInt16)((R2 & 0x0FFFU) | 0x4000U);
    UInt16 R3 = (UInt16)((((UInt32)time(NULL) ^ Seq) & 0x3FFFU) | 0x8000U);
    UInt64 R4 = ((Now * 6364136223846793005ULL) ^ ((UInt64)Seq << 32) ^ Key) & 0xFFFFFFFFFFFFULL;

    Character->GuildTreasurePendingKey = Key;
    snprintf(Character->GuildTreasurePendingCompletionID, sizeof(Character->GuildTreasurePendingCompletionID),
        "%08x-%04x-%04x-%04x-%012llx", R1, R2Hi, R2Lo, R3, (unsigned long long)R4);
    Character->GuildTreasurePendingDungeonID = 0;
    Character->GuildTreasurePendingBPUse = Entry->BPUse;
    Character->GuildTreasurePendingGoldBoxPoint = Entry->GoldBoxPoint;

    S2C_DATA_NFY_GUILD_TREASURE_OPEN* Notification = PacketInit(S2C_DATA_NFY_GUILD_TREASURE_OPEN);
    Notification->Command = S2C_NFY_GUILD_TREASURE_OPEN;
    Notification->TreasureKey = Key;
    Notification->GoldBoxPoint = Entry->GoldBoxPoint;
    Notification->BPUse = Entry->BPUse;
    SocketSend(Socket, Connection, Notification);
}

Void UpgradePointsLoadCharacter(ClientContextRef Client) {
    if (!Client) return;
    Client->UpgradePoint = 0;
    Client->UpgradePointExpiresAt = 0;
    Client->UpgradeCumulativeFailPoints = 0;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (Client->CharacterDatabaseID <= 0 || !BPConnReady()) return;

    Char ParamCid[16];
    snprintf(ParamCid, sizeof(ParamCid), "%d", Client->CharacterDatabaseID);
    const Char* Params[] = { ParamCid };
    PGresult* Res = PQexecParams(
        BPConn,
        "SELECT upgrade_point, expires_at, cumulative_fail_points "
        "FROM character_upgrade_points WHERE character_id = $1::int LIMIT 1",
        1, NULL, Params, NULL, NULL, 0
    );
    if (!Res || PQresultStatus(Res) != PGRES_TUPLES_OK) {
        if (Res) PQclear(Res);
        return;
    }

    if (PQntuples(Res) == 1) {
        Int32 Points = MAX(0, atoi(PQgetvalue(Res, 0, 0)));
        Int64 ExpiresAt = strtoll(PQgetvalue(Res, 0, 1), NULL, 10);
        Int32 CumFail = MAX(0, atoi(PQgetvalue(Res, 0, 2)));
        PQclear(Res);

        Timestamp NowEpoch = GetTimestamp();
        if (Points > 0 && ExpiresAt > 0 && NowEpoch >= (Timestamp)ExpiresAt) {
            Client->UpgradePoint = 0;
            Client->UpgradePointExpiresAt = 0;
            Client->UpgradeCumulativeFailPoints = CumFail;
            UpgradePointsSaveCharacter(Client);
        } else {
            Client->UpgradePoint = Points;
            Client->UpgradePointExpiresAt = ExpiresAt > 0 ? (Timestamp)ExpiresAt : 0;
            Client->UpgradeCumulativeFailPoints = CumFail;
        }
        return;
    }
    PQclear(Res);
#endif
}

Bool UpgradePointsSaveCharacter(ClientContextRef Client) {
    if (!Client || Client->CharacterDatabaseID <= 0) return false;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!BPConnReady()) return false;

    Char ParamCid[16], ParamPoints[16], ParamExpires[32], ParamCumFail[16];
    snprintf(ParamCid, sizeof(ParamCid), "%d", Client->CharacterDatabaseID);
    snprintf(ParamPoints, sizeof(ParamPoints), "%d", MAX(0, Client->UpgradePoint));
    snprintf(ParamExpires, sizeof(ParamExpires), "%llu", (unsigned long long)Client->UpgradePointExpiresAt);
    snprintf(ParamCumFail, sizeof(ParamCumFail), "%d", MAX(0, Client->UpgradeCumulativeFailPoints));

    const Char* Params[] = { ParamCid, ParamPoints, ParamExpires, ParamCumFail };
    PGresult* Res = PQexecParams(
        BPConn,
        "INSERT INTO character_upgrade_points (character_id, upgrade_point, expires_at, cumulative_fail_points, updated_at) "
        "VALUES ($1::int, $2::int, $3::bigint, $4::int, now()) "
        "ON CONFLICT (character_id) DO UPDATE SET "
        "upgrade_point = EXCLUDED.upgrade_point, "
        "expires_at = EXCLUDED.expires_at, "
        "cumulative_fail_points = EXCLUDED.cumulative_fail_points, "
        "updated_at = now()",
        4, NULL, Params, NULL, NULL, 0
    );
    Bool Ok = Res && PQresultStatus(Res) == PGRES_COMMAND_OK;
    if (!Ok) {
        LogMessageFormat(LOG_LEVEL_ERROR, "UpgradePoints save failed: char=%d %s",
            Client->CharacterDatabaseID, Res ? PQresultErrorMessage(Res) : "");
    }
    if (Res) PQclear(Res);
    return Ok;
#else
    return false;
#endif
}

#ifdef CABAL_DATABASE_POSTGRESQL
static Int32 GuildTreasureCreateBox(ClientContextRef Client, RTCharacterRef Character,
                                  Int32* BP, Int64* Epoch, Int64* Revision, UInt32* BoxID) {
    if (!BPConnReady()) return 0;
    Char Account[16], CharacterID[16], Guild[16], Key[24], Cost[16], Points[16], Lifetime[16];
    Char GradeExp[2 + GUILD_TREASURE_MAX_GRADE * 21 + 1];
    snprintf(Account, sizeof(Account), "%d", Client->Account.AccountID);
    snprintf(CharacterID, sizeof(CharacterID), "%d", Client->CharacterDatabaseID);
    snprintf(Guild, sizeof(Guild), "%u", Character->GuildID);
    snprintf(Key, sizeof(Key), "%llu", (unsigned long long)Character->GuildTreasurePendingKey);
    snprintf(Cost, sizeof(Cost), "%u", Character->GuildTreasurePendingBPUse);
    snprintf(Points, sizeof(Points), "%u", Character->GuildTreasurePendingGoldBoxPoint);
    snprintf(Lifetime, sizeof(Lifetime), "%u", (UInt32)GUILD_TREASURE_BOX_EXPIRE_SECONDS);
    size_t Length = 0;
    for (Int32 Grade = 1; Grade <= GUILD_TREASURE_MAX_GRADE; Grade++) {
        Length += (size_t)snprintf(GradeExp + Length, sizeof(GradeExp) - Length, "%c%llu",
            Grade == 1 ? '{' : ',', (unsigned long long)kGradeRequiredExp[Grade]);
    }
    snprintf(GradeExp + Length, sizeof(GradeExp) - Length, "}");

    const Char* Params[] = { Account, CharacterID, Guild, Character->GuildTreasurePendingCompletionID,
        Key, Cost, Points, GradeExp, Lifetime };
    PGresult* Rows = PQexecParams(BPConn,
        "SELECT result,current_bp,saved_epoch,revision,box_id "
        "FROM guild_treasure_create_box($1::int,$2::int,$3::int,$4::uuid,$5::numeric,$6::int,$7::int,$8::bigint[],$9::int)",
        9, NULL, Params, NULL, NULL, 0);
    Int32 Result = 0;
    if (Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1) {
        Result = atoi(PQgetvalue(Rows, 0, 0));
        *BP = atoi(PQgetvalue(Rows, 0, 1));
        *Epoch = strtoll(PQgetvalue(Rows, 0, 2), NULL, 10);
        *Revision = strtoll(PQgetvalue(Rows, 0, 3), NULL, 10);
        *BoxID = (UInt32)strtoul(PQgetvalue(Rows, 0, 4), NULL, 10);
    } else {
        LogMessageFormat(LOG_LEVEL_ERROR, "GuildTreasure create failed: guild=%u character=%d: %s",
            Character->GuildID, Client->CharacterDatabaseID, Rows ? PQresultErrorMessage(Rows) : "");
    }
    PQclear(Rows);
    return Result;
}
#endif

CLIENT_PROCEDURE_BINDING(GUILD_TREASURE_CREATE) {
    S2C_DATA_GUILD_TREASURE_CREATE* Response = PacketInit(S2C_DATA_GUILD_TREASURE_CREATE);
    Response->Command = S2C_GUILD_TREASURE_CREATE;
    Response->TreasureKey = Packet->TreasureKey;

    Timestamp NowMs = GetMonotonicMilliseconds();
    if (!Client || !Character || !Character->IsGuildRepresentative || Character->GuildID == 0 ||
        GuildTreasureCooldownActive(NowMs, Character->GuildTreasureCreateCooldownUntil) ||
        !Character->GuildTreasurePendingCompletionID[0] || Character->GuildTreasurePendingKey == 0 ||
        Packet->TreasureKey != Character->GuildTreasurePendingKey || Character->GuildTreasurePendingBPUse == 0) {
        Response->Result = 0;
        return SocketSend(Socket, Connection, Response);
    }

    Int32 PrevBP = (Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT];
    Int32 BP = 0, Result = 0;
    Int64 Epoch = 0, Revision = 0;
    UInt32 BoxID = 0;
#ifdef CABAL_DATABASE_POSTGRESQL
    Result = GuildTreasureCreateBox(Client, Character, &BP, &Epoch, &Revision, &BoxID);
#endif
    Response->Result = (UInt8)Result;
    if (Result == 0) return SocketSend(Socket, Connection, Response);

    Int32 ExpectedBP = PrevBP;
    if (Result == 1) {
        ExpectedBP -= (Int32)Character->GuildTreasurePendingBPUse;
        Response->AddedGoldBoxPoint = Character->GuildTreasurePendingGoldBoxPoint;
        Character->GuildTreasurePendingKey = 0;
        Character->GuildTreasurePendingCompletionID[0] = 0;
        Character->GuildTreasurePendingDungeonID = 0;
        Character->GuildTreasurePendingBPUse = 0;
        Character->GuildTreasurePendingGoldBoxPoint = 0;
        Character->GuildTreasureCreateCooldownUntil = NowMs + GUILD_TREASURE_CREATE_COOLDOWN_MS;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "GuildTreasure box saved: guild=%u character=%d box=%u",
            Character->GuildID, Client->CharacterDatabaseID, BoxID);
    }
    Character->LastBPSavedEpoch = Epoch;
    Character->LastBPSavedValue = BP;
    Character->GuildTreasureBPRevision = Revision;
    UInt32 CreatedGuildID = Character->GuildID;
    SocketSend(Socket, Connection, Response);
    RTCharacterSetBP(Runtime, Character, BP, false, BP != ExpectedBP);
    if (Result == 1) {
        EventPassCount(Server, Client, EVENT_PASS_MISSION_GUILD_TREASURE, 0, 1);
        GuildTreasureBroadcastGuild(Server, CreatedGuildID);
    }
}

static UInt32 GuildTreasureNextRoll(Void) {
    static UInt32 sRollSeq = 0;
    sRollSeq++;
    UInt64 Now = (UInt64)GetMonotonicMilliseconds();
    UInt32 R = ((UInt32)rand() << 16) ^ (UInt32)rand();
    return R ^ (UInt32)(Now ^ (Now >> 17)) ^ (sRollSeq * 2654435761U);
}

CLIENT_PROCEDURE_BINDING(GUILD_TREASURE_RECEIVE) {
    S2C_DATA_GUILD_TREASURE_RECEIVE* Response = PacketInit(S2C_DATA_GUILD_TREASURE_RECEIVE);
    Response->Command = S2C_GUILD_TREASURE_RECEIVE;
    Response->Result = GUILD_TREASURE_RESULT_UNAVAILABLE;

    if (!Runtime || !Client || !Character || Character->GuildID == 0 || Client->CharacterDatabaseID <= 0) {
        return SocketSend(Socket, Connection, Response);
    }
    if (!Packet || Packet->Signature.Length < sizeof(C2S_DATA_GUILD_TREASURE_RECEIVE)) {
        return SocketSend(Socket, Connection, Response);
    }

    if (GuildTreasureBPLoadDailyPoints(Client->CharacterDatabaseID) < GUILD_TREASURE_MIN_DAILY_POINTS) {
        Response->Result = GUILD_TREASURE_RESULT_UNAVAILABLE;
        return SocketSend(Socket, Connection, Response);
    }

    Int32 MaxSlots = GuildTreasureInventoryLimit();
    UInt16 TargetSlot = Packet->InventorySlotIndex;
    if (TargetSlot >= (UInt16)MaxSlots || !RTInventoryIsSlotEmpty(Runtime, &Character->InventoryInfo, TargetSlot)) {
        Response->Result = GUILD_TREASURE_RESULT_NO_SPACE;
        return SocketSend(Socket, Connection, Response);
    }

#ifdef CABAL_DATABASE_POSTGRESQL
    UInt64 TreasureKey = 0;
    if (!GuildTreasureTryClaimBox(Character->GuildID, Packet->BoxID, Client->CharacterDatabaseID, &TreasureKey)) {
        Response->Result = GUILD_TREASURE_RESULT_UNAVAILABLE;
        return SocketSend(Socket, Connection, Response);
    }

    UInt64 ItemID = 0, ItemOptions = 0, WireOptions = 0;
    UInt32 ItemDuration = 0;
    UInt16 PlacedSlot = TargetSlot;
    UInt32 Roll = GuildTreasureBoxRewardRoll(Character->GuildID, Packet->BoxID, Client->CharacterDatabaseID, TreasureKey);
    GuildTreasureRollReward(TreasureKey, false, Roll, &ItemID, &ItemOptions, &ItemDuration);
    if (!GuildTreasurePlaceItemInInventory(Runtime, Character, TargetSlot, ItemID, ItemOptions, ItemDuration, false, &PlacedSlot, &WireOptions)) {
        GuildTreasureReleaseClaim(Character->GuildID, Packet->BoxID, Client->CharacterDatabaseID);
        Response->Result = GUILD_TREASURE_RESULT_NO_SPACE;
        return SocketSend(Socket, Connection, Response);
    }

    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    Response->Result = GUILD_TREASURE_RESULT_OK;
    Response->ItemID = ItemID;
    Response->ItemOptions = WireOptions;
    Response->InventorySlotIndex = PlacedSlot;
    Response->ItemDuration = ItemDuration;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "GuildTreasure receive: guild=%u character=%d box=%u item=%llu slot=%u opts=%llu",
        Character->GuildID, Client->CharacterDatabaseID, Packet->BoxID,
        (unsigned long long)ItemID, (UInt32)PlacedSlot, (unsigned long long)WireOptions);
    return SocketSend(Socket, Connection, Response);
#else
    (void)TargetSlot;
    return SocketSend(Socket, Connection, Response);
#endif
}

CLIENT_PROCEDURE_BINDING(GUILD_TREASURE_RECEIVE_ALL) {
    S2C_DATA_GUILD_TREASURE_RECEIVE_ALL* Response = PacketInit(S2C_DATA_GUILD_TREASURE_RECEIVE_ALL);
    Response->Command = S2C_GUILD_TREASURE_RECEIVE_ALL;
    Response->Result = GUILD_TREASURE_RESULT_UNAVAILABLE;
    Response->ItemCount = 0;

    if (!Runtime || !Client || !Character || Character->GuildID == 0 || Client->CharacterDatabaseID <= 0) {
        return SocketSend(Socket, Connection, Response);
    }
    if (!Packet || Packet->Signature.Length < sizeof(C2S_DATA_GUILD_TREASURE_RECEIVE_ALL)) {
        return SocketSend(Socket, Connection, Response);
    }

    UInt32 EntryCount = Packet->EntryCount;
    if (EntryCount == 0 || EntryCount > GUILD_TREASURE_MAX_RECEIVE_BATCH ||
        Packet->Signature.Length < sizeof(C2S_DATA_GUILD_TREASURE_RECEIVE_ALL) + (size_t)EntryCount * sizeof(C2S_DATA_GUILD_TREASURE_RECEIVE_ALL_ENTRY)) {
        return SocketSend(Socket, Connection, Response);
    }

    if (GuildTreasureBPLoadDailyPoints(Client->CharacterDatabaseID) < GUILD_TREASURE_MIN_DAILY_POINTS) {
        Response->Result = GUILD_TREASURE_RESULT_UNAVAILABLE;
        return SocketSend(Socket, Connection, Response);
    }

    Bool StoppedFull = false;
#ifdef CABAL_DATABASE_POSTGRESQL
    for (UInt32 Index = 0; Index < EntryCount; Index++) {
        UInt32 BoxID = Packet->Entries[Index].BoxID;
        UInt16 PreferredSlot = Packet->Entries[Index].InventorySlotIndex;
        UInt64 TreasureKey = 0;
        if (!GuildTreasureTryClaimBox(Character->GuildID, BoxID, Client->CharacterDatabaseID, &TreasureKey)) {
            continue;
        }

        UInt64 ItemID = 0, ItemOptions = 0, WireOptions = 0;
        UInt32 ItemDuration = 0;
        UInt16 PlacedSlot = PreferredSlot;
        UInt32 Roll = GuildTreasureBoxRewardRoll(Character->GuildID, BoxID, Client->CharacterDatabaseID, TreasureKey);
        GuildTreasureRollReward(TreasureKey, false, Roll, &ItemID, &ItemOptions, &ItemDuration);
        if (!GuildTreasurePlaceItemInInventory(Runtime, Character, PreferredSlot, ItemID, ItemOptions, ItemDuration, true, &PlacedSlot, &WireOptions)) {
            GuildTreasureReleaseClaim(Character->GuildID, BoxID, Client->CharacterDatabaseID);
            StoppedFull = true;
            break;
        }

        S2C_NFY_CREATE_ITEM_SLOT* Wire = PacketAppendStruct(S2C_NFY_CREATE_ITEM_SLOT);
        Wire->ItemID = ItemID;
        Wire->ItemOptions = WireOptions;
        Wire->InventorySlotIndex = PlacedSlot;
        Wire->ItemDuration = ItemDuration;
        Response->ItemCount++;
    }
#endif

    UInt32 Delivered = Response->ItemCount;
    if (Delivered > 0) {
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
        Response->Result = GUILD_TREASURE_RESULT_OK;
    } else {
        Response->Result = StoppedFull ? GUILD_TREASURE_RESULT_NO_SPACE : GUILD_TREASURE_RESULT_UNAVAILABLE;
    }

    LogMessageFormat(LOG_LEVEL_CONNECTION, "GuildTreasure receive all: guild=%u character=%d requested=%u delivered=%u result=%u",
        Character->GuildID, Client->CharacterDatabaseID, EntryCount, Delivered, (UInt32)Response->Result);
    SocketSend(Socket, Connection, Response);

    if (Delivered > 0 && (StoppedFull || Delivered < EntryCount)) {
        GuildTreasureSendList(Socket, Connection, Character->GuildID, Client->CharacterDatabaseID, 0);
    }
}

CLIENT_PROCEDURE_BINDING(GUILD_TREASURE_RECEIVE_GOLD) {
    S2C_DATA_GUILD_TREASURE_RECEIVE_GOLD* Response = PacketInit(S2C_DATA_GUILD_TREASURE_RECEIVE_GOLD);
    Response->Command = S2C_GUILD_TREASURE_RECEIVE_GOLD;
    Response->Result = GUILD_TREASURE_RESULT_UNAVAILABLE;

    if (!Runtime || !Client || !Character || Character->GuildID == 0 || Client->CharacterDatabaseID <= 0) {
        return SocketSend(Socket, Connection, Response);
    }
    if (!Packet || Packet->Signature.Length < sizeof(C2S_DATA_GUILD_TREASURE_RECEIVE_GOLD)) {
        return SocketSend(Socket, Connection, Response);
    }

    if (GuildTreasureBPLoadDailyPoints(Client->CharacterDatabaseID) < GUILD_TREASURE_MIN_DAILY_POINTS) {
        Response->Result = GUILD_TREASURE_RESULT_UNAVAILABLE;
        return SocketSend(Socket, Connection, Response);
    }

    Int32 MaxSlots = GuildTreasureInventoryLimit();
    UInt32 RawSlot = Packet->InventorySlotIndex;
    if (RawSlot >= (UInt32)MaxSlots || !RTInventoryIsSlotEmpty(Runtime, &Character->InventoryInfo, (Int32)RawSlot)) {
        Response->Result = GUILD_TREASURE_RESULT_NO_SPACE;
        return SocketSend(Socket, Connection, Response);
    }

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!GuildTreasureConsumeGoldPoints(Character->GuildID, GUILD_TREASURE_GOLD_BOX_COST)) {
        Response->Result = GUILD_TREASURE_RESULT_UNAVAILABLE;
        return SocketSend(Socket, Connection, Response);
    }

    UInt64 ItemID = 0, ItemOptions = 0, WireOptions = 0;
    UInt32 ItemDuration = 0;
    UInt16 PlacedSlot = (UInt16)RawSlot;
    GuildTreasureRollReward(0ULL, true, GuildTreasureNextRoll(), &ItemID, &ItemOptions, &ItemDuration);
    if (!GuildTreasurePlaceItemInInventory(Runtime, Character, (UInt16)RawSlot, ItemID, ItemOptions, ItemDuration, false, &PlacedSlot, &WireOptions)) {
        GuildTreasureRefundGoldPoints(Character->GuildID, GUILD_TREASURE_GOLD_BOX_COST);
        Response->Result = GUILD_TREASURE_RESULT_NO_SPACE;
        return SocketSend(Socket, Connection, Response);
    }

    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    Response->Result = GUILD_TREASURE_RESULT_OK;
    Response->ItemID = ItemID;
    Response->ItemOptions = WireOptions;
    Response->ItemDuration = ItemDuration;
    UInt32 GuildID = Character->GuildID;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "GuildTreasure receive gold: guild=%u character=%d item=%llu slot=%u opts=%llu",
        GuildID, Client->CharacterDatabaseID, (unsigned long long)ItemID, (UInt32)PlacedSlot, (unsigned long long)WireOptions);
    SocketSend(Socket, Connection, Response);
    GuildTreasureNotifyChanged(GuildID);
#else
    return SocketSend(Socket, Connection, Response);
#endif
}

CLIENT_PROCEDURE_BINDING(GUILD_TREASURE_STATUS) {
    (void)Packet;
    (void)Runtime;
    GuildTreasureSendStatus(
        Socket,
        Connection,
        Character ? Character->GuildID : 0,
        Client ? Client->CharacterDatabaseID : 0
    );
}

CLIENT_PROCEDURE_BINDING(GUILD_TREASURE_LIST) {
    (void)Runtime;
    GuildTreasureSendList(
        Socket,
        Connection,
        Character ? Character->GuildID : 0,
        Client ? Client->CharacterDatabaseID : 0,
        Packet ? Packet->LastBoxID : 0
    );
}

CLIENT_PROCEDURE_BINDING(GET_UNKNOWN_2808) {
    (void)Packet;
    (void)Runtime;
    (void)Character;
    (void)Client;
    S2C_DATA_GET_UNKNOWN_2808* Response = PacketInit(S2C_DATA_GET_UNKNOWN_2808);
    Response->Command = S2C_GET_UNKNOWN_2808;
    return SocketSend(Socket, Connection, Response);
}
