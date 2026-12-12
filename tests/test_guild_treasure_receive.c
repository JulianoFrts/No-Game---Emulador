#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <CoreLib/ServerOptions.h>
#include <RuntimeLib/RuntimeLib.h>
#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/ClientProtocol.h"
#include "WorldSvr/GuildTreasureBP.h"

_Static_assert(sizeof(S2C_DATA_GUILD_TREASURE_BOX_ENTRY) == 40, "S2C 2821 entry size");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_BOX_ENTRY, ItemKind) == 12, "S2C 2821 entry ItemKind offset");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_BOX_ENTRY, ItemFlags) == 16, "S2C 2821 entry ItemFlags offset");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_BOX_ENTRY, ItemOption) == 20, "S2C 2821 entry ItemOption offset");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_BOX_ENTRY, Reserved) == 28, "S2C 2821 entry Reserved offset");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_BOX_ENTRY, ExpireTime) == 32, "S2C 2821 entry ExpireTime offset");

_Static_assert(sizeof(C2S_DATA_GUILD_TREASURE_RECEIVE) == 16, "C2S 2825 size");
_Static_assert(offsetof(C2S_DATA_GUILD_TREASURE_RECEIVE, BoxID) == 10, "C2S 2825 BoxID offset");
_Static_assert(offsetof(C2S_DATA_GUILD_TREASURE_RECEIVE, InventorySlotIndex) == 14, "C2S 2825 slot offset");

_Static_assert(sizeof(S2C_DATA_GUILD_TREASURE_RECEIVE) == 29, "S2C 2825 size");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_RECEIVE, Result) == 6, "S2C 2825 Result offset");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_RECEIVE, ItemID) == 7, "S2C 2825 ItemID offset");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_RECEIVE, ItemOptions) == 15, "S2C 2825 ItemOptions offset");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_RECEIVE, InventorySlotIndex) == 23, "S2C 2825 slot offset");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_RECEIVE, ItemDuration) == 25, "S2C 2825 duration offset");

_Static_assert(sizeof(C2S_DATA_GUILD_TREASURE_RECEIVE_ALL_ENTRY) == 26, "C2S 2826 entry size");
_Static_assert(offsetof(C2S_DATA_GUILD_TREASURE_RECEIVE_ALL_ENTRY, BoxID) == 0, "C2S 2826 entry BoxID");
_Static_assert(offsetof(C2S_DATA_GUILD_TREASURE_RECEIVE_ALL_ENTRY, InventorySlotIndex) == 4, "C2S 2826 entry slot");
_Static_assert(sizeof(C2S_DATA_GUILD_TREASURE_RECEIVE_ALL) == 18, "C2S 2826 header size");
_Static_assert(offsetof(C2S_DATA_GUILD_TREASURE_RECEIVE_ALL, BoxID) == 10, "C2S 2826 BoxID");
_Static_assert(offsetof(C2S_DATA_GUILD_TREASURE_RECEIVE_ALL, EntryCount) == 14, "C2S 2826 EntryCount");

_Static_assert(sizeof(S2C_DATA_GUILD_TREASURE_RECEIVE_ALL) == 11, "S2C 2826 header size");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_RECEIVE_ALL, Result) == 6, "S2C 2826 Result");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_RECEIVE_ALL, ItemCount) == 7, "S2C 2826 ItemCount");

_Static_assert(sizeof(C2S_DATA_GUILD_TREASURE_RECEIVE_GOLD) == 14, "C2S 2827 size");
_Static_assert(offsetof(C2S_DATA_GUILD_TREASURE_RECEIVE_GOLD, InventorySlotIndex) == 10, "C2S 2827 slot");

_Static_assert(sizeof(S2C_DATA_GUILD_TREASURE_RECEIVE_GOLD) == 27, "S2C 2827 size");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_RECEIVE_GOLD, Result) == 6, "S2C 2827 Result");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_RECEIVE_GOLD, ItemID) == 7, "S2C 2827 ItemID");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_RECEIVE_GOLD, ItemOptions) == 15, "S2C 2827 ItemOptions");
_Static_assert(offsetof(S2C_DATA_GUILD_TREASURE_RECEIVE_GOLD, ItemDuration) == 23, "S2C 2827 ItemDuration");

static UInt16 gLastCommand = 0;
static UInt8 gLastPacket[256];
static UInt16 gLastLength = 0;

Void SocketSend(SocketRef Socket, SocketConnectionRef Connection, Void* Packet) {
    (void)Socket;
    (void)Connection;
    const S2C_DATA_GUILD_TREASURE_RECEIVE_ALL* Pkt = Packet;
    gLastCommand = Pkt->Command;
    gLastLength = Pkt->Signature.Length;
    assert(gLastLength <= sizeof(gLastPacket));
    memcpy(gLastPacket, Packet, gLastLength);
}

static void RegisterItem(RTRuntimeRef Runtime, UInt32 ItemID, Int32 MaxStack) {
    assert(Runtime->ItemDataCount < RUNTIME_MEMORY_MAX_ITEM_DATA_COUNT);
    RTItemDataRef Data = &Runtime->ItemData[Runtime->ItemDataCount++];
    memset(Data, 0, sizeof(*Data));
    Data->ItemID = ItemID;
    Data->MaxStackSize = MaxStack;
}

static RTRuntimeRef CreateTestRuntime(void) {
    RTRuntimeRef Runtime = calloc(1, sizeof(struct _RTRuntime));
    assert(Runtime);
    UInt32 NonStack[] = { 1, 2, 9, 10, 582, 583, 584, 637, 638, 639, 1214, 1215, 1216, 437, 439, 33556421, 33556422 };
    for (size_t i = 0; i < sizeof(NonStack) / sizeof(NonStack[0]); i++) {
        RegisterItem(Runtime, NonStack[i], 1);
    }
    RegisterItem(Runtime, 3106, 100); /* stackable test potion */
    return Runtime;
}

static void test_reward_rolls_produce_valid_items(void) {
    RTRuntimeRef Runtime = CreateTestRuntime();
    UInt64 NormalKey = GuildTreasureMakeDungeonKey(245);
    UInt64 HighKey = GuildTreasureMakeUpgradeKey(GUILD_TREASURE_UPGRADE_TYPE_NORMAL, 15);

    Bool SawGoldUnique = false;
    for (UInt32 Roll = 0; Roll < 250; Roll++) {
        UInt64 ItemID = 0, Options = 0;
        UInt32 Duration = 0;

        GuildTreasureRollReward(NormalKey, false, Roll, &ItemID, &Options, &Duration);
        assert(RTRuntimeGetItemDataByIndex(Runtime, (Int32)ItemID) != NULL);

        GuildTreasureRollReward(HighKey, false, Roll, &ItemID, &Options, &Duration);
        assert(RTRuntimeGetItemDataByIndex(Runtime, (Int32)ItemID) != NULL);

        GuildTreasureRollReward(0ULL, true, Roll, &ItemID, &Options, &Duration);
        assert(RTRuntimeGetItemDataByIndex(Runtime, (Int32)ItemID) != NULL);
        if (ItemID == 437ULL || ItemID == 439ULL || ItemID == 637ULL) SawGoldUnique = true;
    }
    assert(SawGoldUnique);
    free(Runtime);
    printf("[PASS] reward rolls return valid EP42 items across normal, high and gold tiers\n");
}

static void test_box_roll_is_deterministic_per_character(void) {
    RTRuntimeRef Runtime = CreateTestRuntime();
    UInt64 Key = GuildTreasureMakeUpgradeKey(GUILD_TREASURE_UPGRADE_TYPE_FAIL_POINT, 1500);
    UInt32 RollA1 = GuildTreasureBoxRewardRoll(1, 7, 1, Key);
    UInt32 RollA2 = GuildTreasureBoxRewardRoll(1, 7, 1, Key);
    assert(RollA1 == RollA2);

    UInt64 ItemA1 = 0, OptsA1 = 0, ItemA2 = 0, OptsA2 = 0;
    UInt32 DurA1 = 0, DurA2 = 0;
    GuildTreasureRollReward(Key, false, RollA1, &ItemA1, &OptsA1, &DurA1);
    GuildTreasureRollReward(Key, false, RollA2, &ItemA2, &OptsA2, &DurA2);
    assert(ItemA1 > 0 && ItemA1 == ItemA2 && OptsA1 == OptsA2 && DurA1 == DurA2);
    assert(RTRuntimeGetItemDataByIndex(Runtime, (Int32)ItemA1) != NULL);

    Bool SawDifferent = false;
    for (Int32 CharID = 2; CharID <= 30; CharID++) {
        UInt32 RollOther = GuildTreasureBoxRewardRoll(1, 7, CharID, Key);
        UInt64 ItemOther = 0, OptsOther = 0;
        UInt32 DurOther = 0;
        GuildTreasureRollReward(Key, false, RollOther, &ItemOther, &OptsOther, &DurOther);
        if (ItemOther != ItemA1) {
            SawDifferent = true;
            break;
        }
    }
    assert(SawDifferent);
    free(Runtime);
    printf("[PASS] box reward roll is deterministic per character and varies across members\n");
}

static void test_inventory_placement_fallback_stack_and_full(void) {
    RTRuntimeRef Runtime = CreateTestRuntime();
    struct _RTCharacter* Ch = calloc(1, sizeof(struct _RTCharacter));
    assert(Ch);

    /* 1. Slot preferido livre (nao empilhavel) */
    UInt16 PlacedSlot = 0;
    UInt64 WireOpts = 999;
    assert(GuildTreasurePlaceItemInInventory(Runtime, Ch, 7, 1214ULL, 0ULL, 0U, false, &PlacedSlot, &WireOpts));
    assert(PlacedSlot == 7 && WireOpts == 0);
    assert(RTInventoryGetSlot(Runtime, &Ch->InventoryInfo, 7)->Item.Serial == 1214ULL);

    /* 2. Slot preferido ocupado (nao empilhavel) -> cai no primeiro slot livre (slot 0) */
    assert(GuildTreasurePlaceItemInInventory(Runtime, Ch, 7, 1215ULL, 0ULL, 0U, false, &PlacedSlot, &WireOpts));
    assert(PlacedSlot == 0 && WireOpts == 0);
    assert(RTInventoryGetSlot(Runtime, &Ch->InventoryInfo, 0)->Item.Serial == 1215ULL);

    /* 3. Empilhamento quando AllowStack = true (2826): soma no slot e retorna quantidade adicionada */
    struct _RTItemSlot PotSlot = { 0 };
    PotSlot.Item.Serial = 3106ULL;
    PotSlot.ItemOptions = 20ULL;
    PotSlot.SlotIndex = 12;
    assert(RTInventorySetSlot(Runtime, &Ch->InventoryInfo, &PotSlot));

    assert(GuildTreasurePlaceItemInInventory(Runtime, Ch, 12, 3106ULL, 1ULL, 0U, true, &PlacedSlot, &WireOpts));
    assert(PlacedSlot == 12);
    assert(WireOpts == 1ULL);
    assert(RTInventoryGetSlot(Runtime, &Ch->InventoryInfo, 12)->ItemOptions == 21ULL);

    /* 4. Inventario cheio (todas as 128 posicoes das 2 paginas ocupadas) -> recusa sem alterar */
    Int32 MaxSlots = (Int32)(ServerOptionsGet()->InventoryPages * RUNTIME_INVENTORY_PAGE_SIZE);
    if (MaxSlots <= 0) MaxSlots = 2 * RUNTIME_INVENTORY_PAGE_SIZE;
    for (Int32 s = 0; s < MaxSlots; s++) {
        if (RTInventoryIsSlotEmpty(Runtime, &Ch->InventoryInfo, s)) {
            struct _RTItemSlot Fill = { 0 };
            Fill.Item.Serial = 9ULL;
            Fill.SlotIndex = (UInt16)s;
            assert(RTInventorySetSlot(Runtime, &Ch->InventoryInfo, &Fill));
        }
    }
    Int32 CountBefore = Ch->InventoryInfo.Count;
    assert(!GuildTreasurePlaceItemInInventory(Runtime, Ch, 0, 1214ULL, 0ULL, 0U, false, &PlacedSlot, &WireOpts));
    assert(Ch->InventoryInfo.Count == CountBefore);

    free(Ch);
    free(Runtime);
    printf("[PASS] inventory placement handles preferred slot, fallback, stacking and full refusal\n");
}

static void test_receive_all_always_replies_to_clear_client_lock(void) {
    RTRuntimeRef Runtime = CreateTestRuntime();
    C2S_DATA_GUILD_TREASURE_RECEIVE_ALL Req = { 0 };
    Req.Signature.Magic = 0xB7E2;
    Req.Signature.Length = sizeof(Req);
    Req.Command = C2S_GUILD_TREASURE_RECEIVE_ALL;
    Req.EntryCount = 0;

    gLastCommand = 0;
    PROC_GUILD_TREASURE_RECEIVE_ALL(NULL, (SocketRef)1, NULL, (SocketConnectionRef)1, Runtime, NULL, &Req);
    assert(gLastCommand == S2C_GUILD_TREASURE_RECEIVE_ALL);
    assert(gLastLength == sizeof(S2C_DATA_GUILD_TREASURE_RECEIVE_ALL));
    const S2C_DATA_GUILD_TREASURE_RECEIVE_ALL* Resp = (const void*)gLastPacket;
    assert(Resp->Result == GUILD_TREASURE_RESULT_UNAVAILABLE);
    assert(Resp->ItemCount == 0);

    free(Runtime);
    printf("[PASS] receive all always sends S2C 2826 even on refusal (unblocks g_ItemActionLock)\n");
}

int main(void) {
    test_reward_rolls_produce_valid_items();
    test_box_roll_is_deterministic_per_character();
    test_inventory_placement_fallback_stack_and_full();
    test_receive_all_always_replies_to_clear_client_lock();
    return 0;
}
