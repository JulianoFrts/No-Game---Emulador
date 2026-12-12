#include "BotInventory.h"
#include "RuntimeLib/Constants.h"
#include <string.h>

#define BOT_EP42_INITIALIZE_NAME_LENGTH_OFFSET 0x34c2
#define BOT_EP42_INITIALIZE_EQUIPMENT_COUNT_OFFSET 0x356
#define BOT_EP42_INITIALIZE_INVENTORY_COUNT_OFFSET 0x35f
#define BOT_EP42_ITEM_SLOT_SIZE 30
#define BOT_EP42_ITEM_ID_OFFSET 0
#define BOT_EP42_ITEM_SLOT_INDEX_OFFSET 24
#define BOT_ITEM_INDEX_MASK ((UInt32)~(0x001BF000u | 0x01000000u))

Bool BotInventoryParseInitialize(BotInventory* Inventory, const UInt8* Packet, UInt32 Length) {
    if (!Inventory || !Packet || Length < BOT_EP42_INITIALIZE_PREFIX_SIZE) return false;
    memset(Inventory, 0, sizeof(*Inventory));

    UInt8 NameLength = Packet[BOT_EP42_INITIALIZE_NAME_LENGTH_OFFSET];
    UInt8 EquipmentCount = Packet[BOT_EP42_INITIALIZE_EQUIPMENT_COUNT_OFFSET];
    UInt16 InventoryCount = 0;
    memcpy(&InventoryCount, Packet + BOT_EP42_INITIALIZE_INVENTORY_COUNT_OFFSET, sizeof(InventoryCount));
    if (NameLength < 2 || EquipmentCount > 51 || InventoryCount > BOT_INVENTORY_MAX_SLOT_COUNT) return false;

    UInt64 Start = (UInt64)BOT_EP42_INITIALIZE_PREFIX_SIZE + (UInt32)(NameLength - 1) +
        (UInt64)EquipmentCount * BOT_EP42_ITEM_SLOT_SIZE;
    UInt64 End = Start + (UInt64)InventoryCount * BOT_EP42_ITEM_SLOT_SIZE;
    if (End > Length) return false;

    Inventory->Count = InventoryCount;
    for (UInt32 Index = 0; Index < InventoryCount; Index++) {
        const UInt8* WireSlot = Packet + Start + (UInt64)Index * BOT_EP42_ITEM_SLOT_SIZE;
        BotInventoryEntry* Entry = &Inventory->Entries[Index];
        memcpy(&Entry->ItemID, WireSlot + BOT_EP42_ITEM_ID_OFFSET, sizeof(Entry->ItemID));
        memcpy(&Entry->SlotIndex, WireSlot + BOT_EP42_ITEM_SLOT_INDEX_OFFSET, sizeof(Entry->SlotIndex));
        if (Entry->SlotIndex >= BOT_INVENTORY_MAX_SLOT_COUNT) {
            Inventory->Count = 0;
            return false;
        }
    }
    return true;
}

Int32 BotInventoryFindItemSlot(const BotInventory* Inventory, UInt32 ItemID) {
    if (!Inventory || ItemID == 0) return -1;
    UInt32 Expected = ItemID & BOT_ITEM_INDEX_MASK;
    for (Int32 Index = 0; Index < Inventory->Count; Index++) {
        const BotInventoryEntry* Entry = &Inventory->Entries[Index];
        if (Entry->SlotIndex < RUNTIME_INVENTORY_TOTAL_SIZE && Entry->ItemID &&
            (Entry->ItemID & BOT_ITEM_INDEX_MASK) == Expected) return Entry->SlotIndex;
    }
    return -1;
}
