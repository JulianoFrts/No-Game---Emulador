#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "RuntimeLib/RuntimeLib.h"
#include "WorldSvr/ClientProtocol.h"
#include "WorldSvr/MythRebirth.h"
#include "WorldSvr/ItemLotto.h"

#define FRAGMENT_ID 33557993U
#define FRAGMENT_KIND 70368777739753ULL /* Myth.enc RepeatReward: FRAGMENT_ID | 0x1000 | (1 << 46) */

static struct _RTCharacterInventoryInfo Inventory, Temporary;
static struct _MythRebirthReward Reward;

static RTRuntimeRef CreateRuntime(Int32 MaxStack) {
    RTRuntimeRef Runtime = calloc(1, sizeof(struct _RTRuntime));
    assert(Runtime);
    Runtime->Context = RTRuntimeDataContextCreate();
    assert(Runtime->Context);
    Runtime->Context->MythRepeatRewardCount = 1;
    Runtime->Context->MythRepeatRewardList[0].Kind = FRAGMENT_KIND;
    Runtime->Context->MythRepeatRewardList[0].Count = 30;
    Runtime->ItemDataCount = 2;
    Runtime->ItemData[0].ItemID = FRAGMENT_ID;
    Runtime->ItemData[0].MaxStackSize = MaxStack;
    Runtime->ItemData[1].ItemID = 1; /* item qualquer para ocupar slots */
    Runtime->ItemData[1].MaxStackSize = 1;
    return Runtime;
}

static Void Reset(Void) {
    memset(&Inventory, 0, sizeof(Inventory));
    memset(&Temporary, 0, sizeof(Temporary));
}

static Void Occupy(RTRuntimeRef Runtime, RTCharacterInventoryInfoRef Target, Int32 SlotIndex, UInt64 Serial, UInt64 Options) {
    struct _RTItemSlot Slot = { 0 };
    Slot.Item.Serial = Serial;
    Slot.ItemOptions = Options;
    Slot.SlotIndex = (UInt16)SlotIndex;
    assert(RTInventorySetSlot(Runtime, Target, &Slot));
}

static Void TestEmptyInventory(Void) {
    RTRuntimeRef Runtime = CreateRuntime(999);
    Reset();
    assert(MythRebirthPrepareReward(Runtime, 128, &Inventory, &Temporary, &Reward));
    assert(Reward.ItemKind == FRAGMENT_KIND && Reward.Count == 30);
    assert(Reward.InventoryUnits == 30 && Reward.TemporaryUnits == 0);
    assert(Inventory.Count == 1 && Inventory.Slots[0].SlotIndex == 0);
    assert(Inventory.Slots[0].Item.Serial == FRAGMENT_KIND && Inventory.Slots[0].ItemOptions == 30);
    assert(Reward.ChangedCount == 1 && Reward.Changed[0].Item.Serial == FRAGMENT_KIND && Reward.Changed[0].ItemOptions == 30);
    printf("[PASS] rebirth reward: 30 bound fragments in one stack (bit 46 + account binding kept)\n");
}

static Void TestMergesExistingStack(Void) {
    RTRuntimeRef Runtime = CreateRuntime(999);
    Reset();
    Occupy(Runtime, &Inventory, 0, FRAGMENT_ID, 50);     /* mesmo item sem vinculo: nao mistura */
    Occupy(Runtime, &Inventory, 1, FRAGMENT_KIND, 990);  /* pilha vinculada quase cheia */
    assert(MythRebirthPrepareReward(Runtime, 128, &Inventory, &Temporary, &Reward));
    assert(RTInventoryGetSlot(Runtime, &Inventory, 0)->ItemOptions == 50);
    assert(RTInventoryGetSlot(Runtime, &Inventory, 1)->ItemOptions == 999);
    RTItemSlotRef Rest = RTInventoryGetSlot(Runtime, &Inventory, 2);
    assert(Rest && Rest->Item.Serial == FRAGMENT_KIND && Rest->ItemOptions == 21);
    assert(Reward.InventoryUnits == 30 && Reward.ChangedCount == 2);
    assert(Reward.Changed[0].SlotIndex == 1 && Reward.Changed[0].ItemOptions == 999);
    assert(Reward.Changed[1].SlotIndex == 2 && Reward.Changed[1].ItemOptions == 21);
    printf("[PASS] rebirth reward: fills the bound stack, keeps the unbound one, rest in a free slot\n");
}

static Void TestFullInventoryGoesToTemporary(Void) {
    RTRuntimeRef Runtime = CreateRuntime(999);
    Reset();
    for (Int32 Index = 0; Index < 4; Index++) Occupy(Runtime, &Inventory, Index, 1, 0);
    Occupy(Runtime, &Inventory, 10, 1, 0); /* fora do limite das abas: nao conta como espaco */
    assert(MythRebirthPrepareReward(Runtime, 4, &Inventory, &Temporary, &Reward));
    assert(Reward.InventoryUnits == 0 && Reward.TemporaryUnits == 30 && Reward.ChangedCount == 0);
    assert(Inventory.Count == 5 && Temporary.Count == 1 && Temporary.Slots[0].ItemOptions == 30);
    assert(Temporary.Slots[0].SlotIndex < ITEM_LOTTO_TEMPORARY_FIRST ||
        Temporary.Slots[0].SlotIndex >= ITEM_LOTTO_TEMPORARY_FIRST + ITEM_LOTTO_TEMPORARY_SLOT_COUNT);
    printf("[PASS] rebirth reward: full inventory -> temporary inventory (outside the mystery box window)\n");
}

static Void TestNonStackableSplitsAndRefusesWithoutSpace(Void) {
    RTRuntimeRef Runtime = CreateRuntime(1);
    Reset();
    assert(MythRebirthPrepareReward(Runtime, 10, &Inventory, &Temporary, &Reward));
    assert(Reward.InventoryUnits == 10 && Reward.TemporaryUnits == 20 && Reward.ChangedCount == 10);
    for (Int32 Index = 0; Index < (Int32)Inventory.Count; Index++) assert(Inventory.Slots[Index].ItemOptions == 0);

    /* Sem espaco nem no temporario: recusa (o handler nao cobra nem grava as copias) */
    Reset();
    for (Int32 Index = 0; Index < RUNTIME_INVENTORY_TOTAL_SIZE; Index++) Occupy(Runtime, &Temporary, Index, 1, 0);
    for (Int32 Index = 0; Index < 10; Index++) Occupy(Runtime, &Inventory, Index, 1, 0);
    assert(!MythRebirthPrepareReward(Runtime, 10, &Inventory, &Temporary, &Reward));
    printf("[PASS] rebirth reward: non-stackable one per slot; refused when nothing fits\n");
}

static Void TestMissingData(Void) {
    RTRuntimeRef Runtime = CreateRuntime(999);
    Reset();
    Runtime->Context->MythRepeatRewardCount = 0;
    assert(MythRebirthPrepareReward(Runtime, 128, &Inventory, &Temporary, &Reward));
    assert(Reward.InventoryUnits == 0 && Inventory.Count == 0);

    Runtime->Context->MythRepeatRewardCount = 1;
    Runtime->ItemDataCount = 0; /* item fora do item.enc: recusa */
    assert(!MythRebirthPrepareReward(Runtime, 128, &Inventory, &Temporary, &Reward));
    printf("[PASS] rebirth reward: no RepeatReward = nothing; unknown item = refused\n");
}

static Void TestProtocol2964Layout(Void) {
    assert(S2C_NFY_MYTH_REBIRTH_REWARD == 2964);
    assert(sizeof(S2C_DATA_NFY_MYTH_REBIRTH_REWARD) == 10);
    assert(offsetof(S2C_DATA_NFY_MYTH_REBIRTH_REWARD, ItemCount) == 6);
    assert(offsetof(S2C_DATA_NFY_MYTH_REBIRTH_REWARD, Items) == 10);
    assert(sizeof(S2C_NFY_CREATE_ITEM_SLOT) == 22);
    printf("[PASS] rebirth reward wire: S2C 2964 header 10B + 22B slot entries\n");
}

int main(void) {
    TestProtocol2964Layout();
    TestEmptyInventory();
    TestMergesExistingStack();
    TestFullInventoryGoesToTemporary();
    TestNonStackableSplitsAndRefusesWithoutSpace();
    TestMissingData();
    printf("ALL MYTH REBIRTH REWARD TESTS PASSED\n");
    return 0;
}
