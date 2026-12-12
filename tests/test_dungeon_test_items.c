#include "OptionsFixture.h"
#include "WorldSvr/DungeonTestItems.h"
#include "RuntimeLib/Inventory.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>

static const UInt32 TicketIDs[] = { 67109013, 67109014, 67109015, 67109016, 67109017, 67109018 };

static void PrepareItemProfiles(RTRuntimeRef Runtime) {
    Runtime->ItemDataCount = (Int32)(sizeof(TicketIDs) / sizeof(TicketIDs[0]));
    for (Int32 Index = 0; Index < Runtime->ItemDataCount; Index++) {
        Runtime->ItemData[Index].ItemID = (Int32)(TicketIDs[Index] & 0xFEE40FFFu);
    }
}

int main(void) {
    LoadOptionsFixture("[TestBot]\nEnabled=0\nAccountIDs=4\n[DungeonTesting]\nGrantTicketAccountIDs=4\n");
    assert(ServerOptionsGet()->TestBotEnabled == 0);

    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    PrepareItemProfiles(Runtime);
    struct _RTCharacterInventoryInfo Inventory = { 0 };
    assert(DungeonTestGrantMandaratEntryTickets(Runtime, &Inventory, 128, 4) == 6);
    assert(Inventory.Count == 6);
    for (Int32 Index = 0; Index < 6; Index++) {
        assert(Inventory.Slots[Index].Item.ID == TicketIDs[Index]);
        assert(Inventory.Slots[Index].SlotIndex == Index);
        assert(Inventory.Slots[Index].ItemDuration.DurationIndex == 31);
        assert(Inventory.Slots[Index].ItemOptions == 20);
    }
    assert(DungeonTestGrantMandaratEntryTickets(Runtime, &Inventory, 128, 4) == 0);
    assert(Inventory.Count == 6);
    Inventory.Slots[2].ItemOptions = 0;
    assert(DungeonTestGrantMandaratEntryTickets(Runtime, &Inventory, 128, 4) == 1);
    assert(Inventory.Slots[2].ItemOptions == 20);
    assert(Inventory.Count == 6);
    assert(DungeonTestGrantMandaratEntryTickets(Runtime, &Inventory, 128, 5) == 0);

    struct _RTCharacterInventoryInfo Limited = { 0 };
    assert(DungeonTestGrantMandaratEntryTickets(Runtime, &Limited, 2, 4) == 2);
    assert(Limited.Count == 2);

    RTRuntimeDestroy(Runtime);
    return 0;
}
