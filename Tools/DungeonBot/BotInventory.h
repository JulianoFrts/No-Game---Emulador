#pragma once

#include "CoreLib/Base.h"

EXTERN_C_BEGIN

#define BOT_INVENTORY_MAX_SLOT_COUNT 702
#define BOT_EP42_INITIALIZE_PREFIX_SIZE 0x34c3

typedef struct {
    UInt32 ItemID;
    UInt16 SlotIndex;
} BotInventoryEntry;

typedef struct {
    Int32 Count;
    BotInventoryEntry Entries[BOT_INVENTORY_MAX_SLOT_COUNT];
} BotInventory;

/* Reads the EP42 build 681 S2C 142 variable tail (after Ep42TranslateInitialize). */
Bool BotInventoryParseInitialize(BotInventory* Inventory, const UInt8* Packet, UInt32 Length);
Int32 BotInventoryFindItemSlot(const BotInventory* Inventory, UInt32 ItemID);

EXTERN_C_END
