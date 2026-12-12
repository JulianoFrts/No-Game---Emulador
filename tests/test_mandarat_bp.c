#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <CoreLib/Archive.h>
#include <CoreLib/ParsePrimitives.h>
#include <CoreLib/ServerDataArchive.h>
#include "RuntimeLib/RuntimeLib.h"
#include "WorldSvr/ClientProtocol.h"
#include "WorldSvr/DailyDungeon.h"
#include "WorldSvr/GuildTreasureBP.h"
#include "WorldSvr/LegacyTicket.h"

_Static_assert(sizeof(struct _RTLegacyTicketSlot) == 9, "LegacyTicket slot size must be 9");
_Static_assert(sizeof(S2C_DATA_DUNGEON_REWARD_ITEM) == 23, "S2C 2520 reward item size must be 23");
_Static_assert(sizeof(S2C_DATA_DUNGEON_REWARD_DP) == 11, "S2C 2520 reward dp size must be 11");
_Static_assert(sizeof(S2C_DATA_GET_DUNGEON_REWARD_LIST_ENTRY) == 9, "S2C 2520 entry header size must be 9");
_Static_assert(sizeof(S2C_DATA_GET_DUNGEON_REWARD_LIST) == 18, "S2C 2520 header size must be 18");
_Static_assert(sizeof(S2C_DATA_DUNGEON_DAILY_CLEAR_COUNT) == 8, "S2C 2522 clear count size must be 8");
_Static_assert(sizeof(S2C_DATA_DUNGEON_DAILY_MILESTONE) == 9, "S2C 2522 milestone size must be 9");
_Static_assert(sizeof(S2C_DATA_GET_UNKNOWN_2522) == 22, "S2C 2522 header size must be 22");
_Static_assert(sizeof(S2C_DATA_GET_UNKNOWN_2808) == 36, "S2C 2808 size must be 36");
_Static_assert(sizeof(C2S_DATA_GUILD_TREASURE_LIST) == 14, "C2S 2821 size must be 14");
_Static_assert(sizeof(S2C_DATA_GUILD_TREASURE_LIST) == 16, "S2C 2821 header size must be 16");
_Static_assert(sizeof(S2C_DATA_GUILD_TREASURE_BOX_ENTRY) == 40, "S2C 2821 entry size must be 40");
_Static_assert(sizeof(S2C_DATA_GUILD_TREASURE_BOX_ENTRY) == 40, "Guild Treasure box entry size must be 40");
_Static_assert(sizeof(S2C_DATA_NFY_GUILD_TREASURE_OPEN) == 22, "S2C 2822 size must be 22");
_Static_assert(sizeof(C2S_DATA_GUILD_TREASURE_CREATE) == 18, "C2S 2823 size must be 18");
_Static_assert(sizeof(S2C_DATA_GUILD_TREASURE_CREATE) == 19, "S2C 2823 size must be 19");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_CREATE, TreasureKey) == 7, "S2C 2823 TreasureKey offset must be 7");
_Static_assert(sizeof(C2S_DATA_GUILD_TREASURE_STATUS) == 10, "C2S 2828 size must be 10");
_Static_assert(sizeof(S2C_DATA_GUILD_TREASURE_STATUS) == 27, "S2C 2828 size must be 27");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_STATUS, GoldBoxPoint) == 23, "S2C 2828 GoldBoxPoint offset must be 23");
_Static_assert(sizeof(C2S_DATA_LEGACY_TICKET_RECEIVE_REWARD) == 18, "C2S 3025 size must be 18");
_Static_assert(sizeof(S2C_DATA_LEGACY_TICKET_RECEIVE_REWARD) == 40, "S2C 3025 size must be 40");
_Static_assert(sizeof(C2S_DATA_LEGACY_TICKET_CLAIM_POINTS) == 10, "C2S 3026 size must be 10");
_Static_assert(sizeof(S2C_DATA_LEGACY_TICKET_CLAIM_POINTS) == 26, "S2C 3026 size must be 26");
_Static_assert(offsetof(S2C_DATA_LEGACY_TICKET_CLAIM_POINTS, UnlockedGrade) == 22, "S2C 3026 UnlockedGrade offset must be 22");
_Static_assert(sizeof(S2C_DATA_NFY_LEGACY_TICKET_RESET) == 14, "S2C 3027 size must be 14");
_Static_assert(offsetof(S2C_DATA_NFY_CHARACTER_DATA, BP) == 41, "S2C 287 BP field offset must be 41");

static void test_bp_offline_recovery_and_clamping(void) {
    assert(GuildTreasureBPComputeOfflineRecovery(5000, 1000, 1004) == 5001);
    assert(GuildTreasureBPComputeOfflineRecovery(5000, 1000, 1003) == 5000);
    assert(GuildTreasureBPComputeOfflineRecovery(9990, 1000, 1000 + 400) == 10000);
    assert(GuildTreasureBPComputeOfflineRecovery(5000, 2000, 1000) == 5000);
    assert(GuildTreasureBPComputeOfflineRecovery(-100, 0, 1000) == 0);
    assert(GuildTreasureBPComputeOfflineRecovery(-319, 0, 1000) == 0);
    assert(GuildTreasureBPComputeOfflineRecovery(20000, 0, 1000) == 10000);

    struct _RTCharacter Ch = { 0 };
    Ch.IsGuildRepresentative = true;

    RTCharacterSetBP(NULL, &Ch, 5000, false, false);
    assert(Ch.Attributes.Values[RUNTIME_ATTRIBUTE_BP_MAX] == RUNTIME_CHARACTER_BP_MAX);
    assert(Ch.Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT] == 5000);
    assert(Ch.Info.Resource.DiffBP == 5000);

    RTCharacterSetBP(NULL, &Ch, 15000, false, false);
    assert(Ch.Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT] == RUNTIME_CHARACTER_BP_MAX);
    assert(Ch.Info.Resource.DiffBP == 0);

    RTCharacterSetBP(NULL, &Ch, -50, false, false);
    assert(Ch.Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT] == 0);
    assert(Ch.Info.Resource.DiffBP == RUNTIME_CHARACTER_BP_MAX);

    RTCharacterSetBP(NULL, &Ch, 3131 - 3450, false, false);
    assert(Ch.Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT] == 0);
    assert(Ch.Info.Resource.DiffBP == RUNTIME_CHARACTER_BP_MAX);

    assert(GuildTreasureMakeDungeonKey(4282) == 0x0000000010BA0101ULL);
    assert(GuildTreasureMakeDungeonKey(4277) == 0x0000000010B50101ULL);
    assert(GuildTreasureCooldownActive(1000, 3000) == true);
    assert(GuildTreasureCooldownActive(3000, 3000) == false);
    assert(GuildTreasureCooldownActive(1000, 0) == false);

    RTCharacterAddBP(NULL, &Ch, 2500, true);
    assert(Ch.Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT] == 2500);
    assert(Ch.Info.Resource.DiffBP == 7500);

    RTCharacterAddBP(NULL, &Ch, -3000, false);
    assert(Ch.Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT] == 0);
    assert(Ch.Info.Resource.DiffBP == RUNTIME_CHARACTER_BP_MAX);

    printf("test_bp_offline_recovery_and_clamping: PASSED\n");
}

static void test_legacy_ticket_reset_and_grades(void) {
    /* 1970-01-07 00:00:00 UTC is Wednesday (518400).
     * In UTC-3 local time, Wed 1970-01-07 10:00:00 is 518400 + 13*3600 = 565200 UTC.
     * Next Wednesday 1970-01-14 10:00:00 UTC-3 is 565200 + 7*86400 = 1170000 UTC. */
    assert(LegacyTicketComputeNextReset(565199, -3, 3, 10) == 565200ULL);
    assert(LegacyTicketComputeNextReset(565200, -3, 3, 10) == 1170000ULL);
    assert(LegacyTicketComputeNextReset(565200 - 11 * 3600, -3, 3, 10) == 565200ULL);
    assert(LegacyTicketComputeNextReset(565200 + 15 * 3600, -3, 3, 10) == 1170000ULL);
    /* Monday 00:00 UTC-3: Mon 1970-01-12 00:00 local = 950400 + 3*3600 = 961200 UTC. */
    assert(LegacyTicketComputeNextReset(565200, -3, 1, 0) == 961200ULL);
    assert(LegacyTicketComputeNextReset(961199, -3, 1, 0) == 961200ULL);
    assert(LegacyTicketComputeNextReset(961200, -3, 1, 0) == 961200ULL + 7 * 86400);

    assert(LegacyTicketComputeGrade(0) == 1);
    assert(LegacyTicketComputeGrade(149) == 1);
    assert(LegacyTicketComputeGrade(150) == 2);
    assert(LegacyTicketComputeGrade(299) == 2);
    assert(LegacyTicketComputeGrade(300) == 3);
    assert(LegacyTicketComputeGrade(449) == 3);
    assert(LegacyTicketComputeGrade(450) == 4);
    assert(LegacyTicketComputeGrade(599) == 4);
    assert(LegacyTicketComputeGrade(600) == 5);
    assert(LegacyTicketComputeGrade(749) == 5);
    assert(LegacyTicketComputeGrade(750) == 6);
    assert(LegacyTicketComputeGrade(1100) == 6);

    printf("test_legacy_ticket_reset_and_grades: PASSED\n");
}

static void test_legacy_ticket_initialize_wire_and_duration(void) {
    UInt8 Frame[65536] = { 0 };
    UInt32 BaseLength = 0x34c3U;
    UInt16 InitLen = (UInt16)BaseLength;
    memcpy(Frame + 2, &InitLen, sizeof(InitLen));
    memset(Frame + 0x304a, 0xA5, 16); /* Sentinel in AnimaMastery header offsets */

    struct _RTCharacterLegacyTicketState State = { 0 };
    State.NextResetAt = 1170000ULL;
    State.CurrentPoints = 480;
    State.CurrentRunCount = 7;
    State.RewardSlotCount = 2;
    State.Slots[0].SlotIndex = 0;
    State.Slots[0].Grade = 3;
    State.Slots[0].Received = 1;
    State.Slots[1].SlotIndex = 1;
    State.Slots[1].Grade = 5;
    State.Slots[1].Received = 0;
    State.Loaded = true;

    UInt32 NewLen = LegacyTicketWriteInitialize(&State, Frame, BaseLength, sizeof(Frame));
    assert(NewLen == BaseLength + 2 * 9U);

    UInt16 WireLen = 0;
    memcpy(&WireLen, Frame + 2, sizeof(WireLen));
    assert(WireLen == (UInt16)(BaseLength + 18U));

    UInt64 OutReset = 0;
    UInt32 OutPoints = 0, OutRuns = 0, OutSlots = 0;
    memcpy(&OutReset, Frame + 0x3036, sizeof(OutReset));
    memcpy(&OutPoints, Frame + 0x303e, sizeof(OutPoints));
    memcpy(&OutRuns, Frame + 0x3042, sizeof(OutRuns));
    memcpy(&OutSlots, Frame + 0x3046, sizeof(OutSlots));
    assert(OutReset == 1170000ULL);
    assert(OutPoints == 480U);
    assert(OutRuns == 7U);
    assert(OutSlots == 2U);

    for (size_t i = 0; i < 16; i++) {
        assert(Frame[0x304a + i] == 0xA5);
    }

    struct _RTLegacyTicketSlot Slot0 = { 0 }, Slot1 = { 0 };
    memcpy(&Slot0, Frame + BaseLength, 9);
    memcpy(&Slot1, Frame + BaseLength + 9, 9);
    assert(Slot0.SlotIndex == 0 && Slot0.Grade == 3 && Slot0.Received == 1);
    assert(Slot1.SlotIndex == 1 && Slot1.Grade == 5 && Slot1.Received == 0);

    RTItemDuration Dur = { 0 };
    Dur.Serial = RTItemDurationWord(14, 0);
    assert(Dur.DurationIndex == 14);
    assert(Dur.Year > 0);
    assert(Dur.Month >= 1 && Dur.Month <= 12);
    assert(Dur.Day >= 1 && Dur.Day <= 31);

    printf("test_legacy_ticket_initialize_wire_and_duration: PASSED\n");
}

static void test_guild_treasure_4282_data(void) {
    S2C_DATA_LEGACY_TICKET_CLAIM_POINTS Claim = { 0 };
    Claim.UnlockedSlotIndex = -1;
    Claim.UnlockedGrade = -1;
    assert((UInt32)Claim.UnlockedGrade == 0xFFFFFFFFU);

    CString Candidates[] = {
        "ServerData/guild_treasure.xml",
        "../ServerData/guild_treasure.xml",
        "../../ServerData/guild_treasure.xml"
    };
    CString XmlPath = NULL;
    for (size_t i = 0; i < sizeof(Candidates) / sizeof(Candidates[0]); i++) {
        if (ServerDataArchiveExists(Candidates[i])) {
            XmlPath = Candidates[i];
            break;
        }
    }
    assert(XmlPath != NULL);
    Archive Arch = { 0 };
    assert(ServerDataLoadArchive(&Arch, XmlPath, false));
    Int32 DungeonsNode = ArchiveNodeGetChildByPath(&Arch, -1, "guild_treasure.dungeons");
    assert(DungeonsNode >= 0);
    Bool Found4282 = false;
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(&Arch, DungeonsNode, "dungeon");
         It;
         It = ArchiveQueryNodeIteratorNext(&Arch, It)) {
        Int32 Id = 0;
        UInt32 Gold = 0, Bp = 0;
        if (ParseAttributeInt32(&Arch, It->Index, "id", &Id) && Id == 4282) {
            assert(ParseAttributeUInt32(&Arch, It->Index, "gold_box_point", &Gold));
            assert(ParseAttributeUInt32(&Arch, It->Index, "bp_use", &Bp));
            assert(Gold == 6);
            assert(Bp == 3550);
            Found4282 = true;
            break;
        }
    }
    ArchiveUnload(&Arch);
    assert(Found4282);

    printf("test_guild_treasure_4282_data: PASSED\n");
}

static void test_dungeon_daily_rewards_data_and_rules(void) {
    CString Candidates[] = {
        "ServerData/dungeon_daily_rewards.xml",
        "../ServerData/dungeon_daily_rewards.xml",
        "../../ServerData/dungeon_daily_rewards.xml"
    };
    CString XmlPath = NULL;
    for (size_t i = 0; i < sizeof(Candidates) / sizeof(Candidates[0]); i++) {
        if (ServerDataArchiveExists(Candidates[i])) {
            XmlPath = Candidates[i];
            break;
        }
    }
    assert(XmlPath != NULL);

    Archive Arch = { 0 };
    assert(ServerDataLoadArchive(&Arch, XmlPath, false));
    Int32 RootNode = ArchiveNodeGetChildByPath(&Arch, -1, "dungeon_daily_rewards");
    assert(RootNode >= 0);
    UInt64 OptionCubeID = 0;
    assert(ParseAttributeUInt64(&Arch, RootNode, "option_cube_id", &OptionCubeID));
    assert(OptionCubeID == 33554588ULL);

    Int32 TotalDungeons = 0;
    DungeonDailyRewardEntry E194 = { 0 }, E4277 = { 0 }, E4279 = { 0 }, E4282 = { 0 }, E4384 = { 0 };
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(&Arch, RootNode, "dungeon");
         It;
         It = ArchiveQueryNodeIteratorNext(&Arch, It)) {
        DungeonDailyRewardEntry Entry = { 0 };
        assert(ParseAttributeInt32(&Arch, It->Index, "id", &Entry.DungeonID));
        Char Name[128];
        assert(ParseAttributeString(&Arch, It->Index, "name", Name, sizeof(Name)) && Name[0]);
        if (Entry.DungeonID == 4280) assert(strcmp(Name, "Catacumba Gélida (Desperto)") == 0);
        ParseAttributeUInt64(&Arch, It->Index, "entry_item", &Entry.EntryItemID);
        ParseAttributeUInt64(&Arch, It->Index, "entry_option", &Entry.EntryItemOption);
        ParseAttributeUInt64(&Arch, It->Index, "cube_item", &Entry.CubeItemID);
        Entry.OptionCubeItemID = OptionCubeID;
        assert(Entry.DungeonID < 4378 || Entry.DungeonID > 4383);
        TotalDungeons++;
        if (Entry.DungeonID == 194) E194 = Entry;
        if (Entry.DungeonID == 4277) E4277 = Entry;
        if (Entry.DungeonID == 4279) E4279 = Entry;
        if (Entry.DungeonID == 4282) E4282 = Entry;
        if (Entry.DungeonID == 4384) E4384 = Entry;
    }
    ArchiveUnload(&Arch);

    assert(TotalDungeons == 66);
    assert(E194.DungeonID == 194 && E194.EntryItemID == 67108941ULL && E194.CubeItemID == 0);
    assert(E4277.DungeonID == 4277 && E4277.EntryItemID == 67108977ULL && E4277.EntryItemOption == 1 && E4277.CubeItemID == 33555125ULL);
    assert(E4279.DungeonID == 4279 && E4279.EntryItemID == 67108976ULL && E4279.EntryItemOption == 1 && E4279.CubeItemID == 33555122ULL);
    assert(E4282.DungeonID == 4282 && E4282.EntryItemID == 67108980ULL && E4282.EntryItemOption == 1 && E4282.CubeItemID == 33555169ULL);
    assert(E4384.DungeonID == 4384 && E4384.EntryItemID == 67109019ULL && E4384.EntryItemOption == 1 && E4384.CubeItemID == 33558398ULL);

    Int32 Dur7d = RTItemDurationIndexForDays(7);
    assert(Dur7d > 9 && Dur7d != 31);

    struct _RTItemSlot Slots[4];
    const DungeonDailyRewardEntry Cases[2] = { E4282, E4277 };
    for (Int32 c = 0; c < 2; c++) {
        const DungeonDailyRewardEntry* E = &Cases[c];

        for (Int32 M = 1; M <= 3; M += 2) {
            Int32 N = DungeonDailyRewardBuildItemsForCount(E, 3, M, Slots, 4);
            assert(N == 1);
            assert(Slots[0].Item.Serial == (E->EntryItemID | RUNTIME_ITEM_MASK_CHARACTER_BINDING));
            assert(Slots[0].Item.IsCharacterBinding == 1);
            assert(Slots[0].ItemOptions == 1);
            assert(Slots[0].ItemDuration.DurationIndex == (UInt32)Dur7d);
            assert(Slots[0].ItemDuration.DurationIndex != 9);
        }
        assert(DungeonDailyRewardBuildItemsForCount(E, 3, 2, Slots, 4) == 0);
        assert(DungeonDailyRewardBuildItemsForCount(E, 3, 4, Slots, 4) == 0);

        Int32 N5 = DungeonDailyRewardBuildItemsForCount(E, 3, 5, Slots, 4);
        assert(N5 == 1);
        assert(Slots[0].Item.Serial == (E->CubeItemID | RUNTIME_ITEM_MASK_CHARACTER_BINDING | RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER));
        assert(Slots[0].Item.IsCharacterBinding == 1);
        assert(Slots[0].ItemOptions == 0);
        assert(Slots[0].ItemDuration.DurationIndex == 31);

        Int32 N10 = DungeonDailyRewardBuildItemsForCount(E, 3, 10, Slots, 4);
        assert(N10 == 1);
        assert(Slots[0].Item.Serial == (33554588ULL | RUNTIME_ITEM_MASK_CHARACTER_BINDING | RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER));
        assert(Slots[0].Item.IsCharacterBinding == 1);
        assert(Slots[0].ItemDuration.DurationIndex == 31);

        assert(DungeonDailyRewardBuildItemsForCount(E, 3, 15, Slots, 4) == 0);
        Int32 WeekendDays[2] = { 0, 6 };
        for (Int32 w = 0; w < 2; w++) {
            Int32 N15 = DungeonDailyRewardBuildItemsForCount(E, WeekendDays[w], 15, Slots, 4);
            assert(N15 == 2);
            assert(Slots[0].Item.Serial == (E->CubeItemID | RUNTIME_ITEM_MASK_CHARACTER_BINDING | RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER));
            assert(Slots[0].ItemDuration.DurationIndex == 31);
            assert(Slots[1].Item.Serial == (33554588ULL | RUNTIME_ITEM_MASK_CHARACTER_BINDING | RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER));
            assert(Slots[1].ItemDuration.DurationIndex == 31);
        }
    }

    assert(DungeonDailyRewardBuildItemsForCount(&E194, 0, 1, Slots, 4) == 1);
    assert(Slots[0].ItemDuration.DurationIndex == (UInt32)Dur7d);
    assert(DungeonDailyRewardBuildItemsForCount(&E194, 0, 5, Slots, 4) == 0);
    assert(DungeonDailyRewardBuildItemsForCount(&E194, 0, 10, Slots, 4) == 0);
    assert(DungeonDailyRewardBuildItemsForCount(&E194, 0, 15, Slots, 4) == 0);

    UInt32 Ms[8] = { 0 };
    assert(DungeonDailyRewardCollectMilestones(&E4282, 3, 0, Ms, 8) == 0);
    assert(DungeonDailyRewardCollectMilestones(&E4282, 3, 2, Ms, 8) == 1 && Ms[0] == 1);
    assert(DungeonDailyRewardCollectMilestones(&E4282, 3, 4, Ms, 8) == 2 && Ms[0] == 1 && Ms[1] == 3);
    assert(DungeonDailyRewardCollectMilestones(&E4282, 3, 7, Ms, 8) == 3 && Ms[2] == 5);
    assert(DungeonDailyRewardCollectMilestones(&E4282, 3, 15, Ms, 8) == 4 && Ms[3] == 10);
    assert(DungeonDailyRewardCollectMilestones(&E4282, 0, 15, Ms, 8) == 5 && Ms[4] == 15);
    assert(DungeonDailyRewardCollectMilestones(&E4282, 6, 15, Ms, 8) == 5 && Ms[4] == 15);

    printf("test_dungeon_daily_rewards_data_and_rules: PASSED\n");
}

static void test_resync_around_corner_and_closed_gate(void) {
    RTWorldRef World = (RTWorldRef)calloc(1, sizeof(struct _RTWorld));
    assert(World != NULL);
    World->Tiles = (UInt32*)calloc((size_t)RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    assert(World->Tiles != NULL);

    /* Corner wall blocking straight line from (203,122) to (182,141), leaving L corridor open around it. */
    for (Int32 x = 188; x <= 198; x++) {
        for (Int32 y = 128; y <= 136; y++) {
            World->Tiles[x + y * RUNTIME_WORLD_SIZE] |= RUNTIME_WORLD_TILE_WALL;
        }
    }

    assert(!RTWorldTraceMovement(NULL, World, 203, 122, 182, 141, NULL, NULL, RUNTIME_WORLD_TILE_WALL, 0));
    assert(RTWorldHasWalkablePath(NULL, World, 203, 122, 182, 141, RUNTIME_WORLD_TILE_WALL, 0));
    assert(RTWorldHasWalkablePath(NULL, World, 203, 122, 203, 122, RUNTIME_WORLD_TILE_WALL, 0));
    assert(!RTWorldHasWalkablePath(NULL, World, 203, 122, 192, 132, RUNTIME_WORLD_TILE_WALL, 0));

    /* Simulate a closed gate completely isolating the target chamber around (182,141). */
    for (Int32 x = 178; x <= 186; x++) {
        World->Tiles[x + 137 * RUNTIME_WORLD_SIZE] |= RUNTIME_WORLD_TILE_WALL;
        World->Tiles[x + 145 * RUNTIME_WORLD_SIZE] |= RUNTIME_WORLD_TILE_WALL;
    }
    for (Int32 y = 137; y <= 145; y++) {
        World->Tiles[178 + y * RUNTIME_WORLD_SIZE] |= RUNTIME_WORLD_TILE_WALL;
        World->Tiles[186 + y * RUNTIME_WORLD_SIZE] |= RUNTIME_WORLD_TILE_WALL;
    }

    assert(!RTWorldHasWalkablePath(NULL, World, 203, 122, 182, 141, RUNTIME_WORLD_TILE_WALL, 0));

    free(World->Tiles);
    free(World);
    printf("test_resync_around_corner_and_closed_gate: PASSED\n");
}

int main(void) {
    test_bp_offline_recovery_and_clamping();
    test_legacy_ticket_reset_and_grades();
    test_legacy_ticket_initialize_wire_and_duration();
    test_guild_treasure_4282_data();
    test_dungeon_daily_rewards_data_and_rules();
    test_resync_around_corner_and_closed_gate();
    printf("All Mandarat & BP unit tests PASSED.\n");
    return 0;
}
