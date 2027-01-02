#include "TestBot.h"
#include "CoreLib/ServerOptions.h"
#include "RuntimeLib/Character.h"
#include "RuntimeLib/Inventory.h"
#include "RuntimeLib/Item.h"
#include "RuntimeLib/Runtime.h"
#include <stdlib.h>

static const struct {
    UInt32 ItemID;
    UInt32 ItemOption;
} kDungeonEntryItems[] = {
    { 1467, 1322 },
    { 1538, 1346 },
    { 1660, 1347 },
    { 1733, 1356 },
    { 1787, 1357 },
    { 2181, 1366 },
    { 2202, 1368 },
    { 2254, 1372 },
    { 2255, 1373 },
    { 2323, 1400 },
    { 2324, 1401 },
    { 2325, 1402 },
    { 2326, 1403 },
    { 2327, 1404 },
    { 2328, 1405 },
    { 2367, 1419 },
    { 2368, 1420 },
    { 2369, 1421 },
    { 2384, 1426 },
    { 2565, 1422 },
    { 2566, 1423 },
    { 2567, 1424 },
    { 2850, 1428 },
};

static Bool TestBotAccountIDListContains(const char* AccountIDs, Int32 AccountID) {
    if (!AccountIDs || AccountID <= 0) return false;
    const char* Cursor = AccountIDs;
    while (*Cursor) {
        char* End = NULL;
        long Value = strtol(Cursor, &End, 10);
        if (End == Cursor) {
            Cursor++;
            continue;
        }
        if (Value == AccountID) return true;
        Cursor = End;
    }
    return false;
}

Bool TestBotIsAccount(Int32 AccountID) {
    const ServerOptions* Options = ServerOptionsGet();
    return Options->TestBotEnabled && TestBotAccountIDListContains(Options->TestBotAccountIDs, AccountID);
}

Bool TestBotIsTelemetryAccount(Int32 AccountID) {
    const ServerOptions* Options = ServerOptionsGet();
    return TestBotAccountIDListContains(Options->TestBotTelemetryAccountIDs, AccountID);
}

Int32 TestBotMobDamage(Bool IsTestBotGM, Int32 MobHP, Int32 Damage) {
    const ServerOptions* Options = ServerOptionsGet();
    if (!IsTestBotGM || !Options->TestBotEnabled || !Options->TestBotOneHitKill) return Damage;
    return MobHP > Damage ? MobHP : Damage;
}

Void TestBotRestockInventory(RTRuntimeRef Runtime, struct _RTCharacterInventoryInfo* Inventory, Int32 SlotLimit) {
    if (!Runtime || !Inventory || SlotLimit <= 0) return;

    Int32 ItemCount = (Int32)(sizeof(kDungeonEntryItems) / sizeof(kDungeonEntryItems[0]));
    for (Int32 i = 0; i < ItemCount; i++) {
        UInt32 TargetID = kDungeonEntryItems[i].ItemID;
        UInt32 TargetOpt = kDungeonEntryItems[i].ItemOption;

        Bool AlreadyHave = false;
        for (Int32 s = 0; s < (Int32)Inventory->Count; s++) {
            RTItemSlotRef Slot = &Inventory->Slots[s];
            if ((Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX) == (TargetID & RUNTIME_ITEM_MASK_INDEX) &&
                (TargetOpt == 0 || Slot->ItemOptions == TargetOpt)) {
                AlreadyHave = true;
                break;
            }
        }
        if (AlreadyHave) continue;

        // Find first empty slot starting from slot 0
        Int32 FreeSlot = -1;
        for (Int32 SlotIndex = 0; SlotIndex < SlotLimit; SlotIndex++) {
            if (!RTInventoryGetSlot(Runtime, Inventory, SlotIndex)) {
                FreeSlot = SlotIndex;
                break;
            }
        }
        if (FreeSlot < 0) break;

        struct _RTItemSlot NewSlot = { 0 };
        NewSlot.SlotIndex = (UInt16)FreeSlot;
        NewSlot.Item.ID = TargetID;
        NewSlot.Item.Serial = 0;
        NewSlot.ItemOptions = TargetOpt;
        NewSlot.ItemDuration.DurationIndex = 31; // Permanent
        RTInventorySetSlot(Runtime, Inventory, &NewSlot);
    }
}
