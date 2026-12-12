#include "Tools/DungeonBot/BotInventory.h"
#include "RuntimeLib/Constants.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#define PREFIX BOT_EP42_INITIALIZE_PREFIX_SIZE
#define SLOT_SIZE 30

int main(void) {
    const UInt8 NameLength = 5; /* four name bytes plus the terminating NUL */
    const UInt8 EquipmentCount = 1;
    const UInt16 InventoryCount = 2;
    const UInt32 Length = PREFIX + (NameLength - 1) +
        SLOT_SIZE * (EquipmentCount + InventoryCount);
    UInt8* Packet = calloc(1, Length);
    assert(Packet);
    Packet[PREFIX - 1] = NameLength;
    Packet[0x356] = EquipmentCount;
    memcpy(Packet + 0x35f, &InventoryCount, sizeof(InventoryCount));

    UInt8* Equipment = Packet + PREFIX + NameLength - 1;
    UInt32 EquipmentItem = 999;
    UInt16 EquipmentSlot = 0;
    memcpy(Equipment, &EquipmentItem, sizeof(EquipmentItem));
    memcpy(Equipment + 24, &EquipmentSlot, sizeof(EquipmentSlot));

    UInt8* Inventory = Equipment + SLOT_SIZE;
    UInt32 OtherItem = 33554732;
    UInt16 OtherSlot = 19;
    memcpy(Inventory, &OtherItem, sizeof(OtherItem));
    memcpy(Inventory + 24, &OtherSlot, sizeof(OtherSlot));

    Inventory += SLOT_SIZE;
    UInt32 TicketID = 67109013;
    UInt32 BoundTicketID = TicketID | RUNTIME_ITEM_MASK_CHARACTER_BINDING;
    UInt16 TicketSlot = 511;
    memcpy(Inventory, &BoundTicketID, sizeof(BoundTicketID));
    memcpy(Inventory + 24, &TicketSlot, sizeof(TicketSlot));

    BotInventory Parsed;
    assert(BotInventoryParseInitialize(&Parsed, Packet, Length));
    assert(Parsed.Count == 2);
    assert(BotInventoryFindItemSlot(&Parsed, TicketID) == TicketSlot);
    assert(BotInventoryFindItemSlot(&Parsed, OtherItem) == OtherSlot);
    assert(BotInventoryFindItemSlot(&Parsed, 67109014) == -1);
    assert(!BotInventoryParseInitialize(&Parsed, Packet, PREFIX));

    free(Packet);
    return 0;
}
