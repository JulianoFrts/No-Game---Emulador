#include "DungeonTestItems.h"
#include "CoreLib/ServerOptions.h"
#include "RuntimeLib/Inventory.h"
#include "RuntimeLib/Item.h"
#include "RuntimeLib/Runtime.h"
#include <stdlib.h>

#define DUNGEON_TEST_ITEM_INDEX_MASK 0xFEE40FFFu

enum { DUNGEON_TEST_MANDARAT_TICKET_COUNT = 6, DUNGEON_TEST_MANDARAT_TICKET_STACK = 20 };
static const UInt32 kMandaratTicketIDs[DUNGEON_TEST_MANDARAT_TICKET_COUNT] = {
    67109013, 67109014, 67109015, 67109016, 67109017, 67109018,
};

static Bool DungeonTestAccountIsAllowlisted(Int32 AccountID) {
    if (AccountID <= 0) return false;
    const char* Cursor = ServerOptionsGet()->DungeonTestGrantAccountIDs;
    while (Cursor && *Cursor) {
        char* End = NULL;
        long Value = strtol(Cursor, &End, 10);
        if (End == Cursor) { Cursor++; continue; }
        if (Value == AccountID) return true;
        Cursor = End;
    }
    return false;
}

static struct _RTItemSlot* DungeonTestInventoryFindItem(struct _RTCharacterInventoryInfo* Inventory, UInt32 ItemID) {
    if (!Inventory) return NULL;
    UInt32 Expected = ItemID & DUNGEON_TEST_ITEM_INDEX_MASK;
    for (UInt32 Index = 0; Index < Inventory->Count && Index < RUNTIME_MEMORY_MAX_ITEM_COUNT; Index++) {
        if (Inventory->Slots[Index].Item.ID &&
            (Inventory->Slots[Index].Item.ID & DUNGEON_TEST_ITEM_INDEX_MASK) == Expected) return &Inventory->Slots[Index];
    }
    return NULL;
}

Int32 DungeonTestGrantMandaratEntryTickets(
    RTRuntimeRef Runtime,
    struct _RTCharacterInventoryInfo* Inventory,
    Int32 SlotLimit,
    Int32 AccountID
) {
    if (!Runtime || !Inventory || !DungeonTestAccountIsAllowlisted(AccountID)) return 0;
    SlotLimit = MIN(SlotLimit, RUNTIME_INVENTORY_TOTAL_SIZE);
    if (SlotLimit <= 0) return 0;

    Int32 Granted = 0;
    for (Int32 Index = 0; Index < DUNGEON_TEST_MANDARAT_TICKET_COUNT; Index++) {
        UInt32 ItemID = kMandaratTicketIDs[Index];
        // The relics stack: the quantity lives in ItemOptions (0 showed as an empty stack in the client).
        struct _RTItemSlot* Existing = DungeonTestInventoryFindItem(Inventory, ItemID);
        if (Existing) {
            if (Existing->ItemOptions < DUNGEON_TEST_MANDARAT_TICKET_STACK) {
                Existing->ItemOptions = DUNGEON_TEST_MANDARAT_TICKET_STACK;
                Granted++;
            }
            continue;
        }
        Int32 SlotIndex = RTInventoryGetNextFreeSlotIndex(Runtime, Inventory);
        if (SlotIndex < 0 || SlotIndex >= SlotLimit) break;

        struct _RTItemSlot NewSlot = { 0 };
        NewSlot.SlotIndex = (UInt16)SlotIndex;
        NewSlot.Item.ID = ItemID;
        NewSlot.ItemOptions = DUNGEON_TEST_MANDARAT_TICKET_STACK;
        NewSlot.ItemDuration.DurationIndex = 31;
        if (RTInventorySetSlot(Runtime, Inventory, &NewSlot)) Granted++;
    }
    if (Granted > 0) {
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "Dungeon test fixture granted Mandarat tickets: account=%d count=%d", AccountID, Granted);
    }
    return Granted;
}
