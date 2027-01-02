#pragma once

#include <RuntimeLib/RuntimeLib.h>

EXTERN_C_BEGIN

/* One-time test fixture aid. Only IDs in [DungeonTesting] GrantTicketAccountIDs are affected;
   it grants the six official Mandarat entry tickets, but does not enable TestBot behavior. */
Int32 DungeonTestGrantMandaratEntryTickets(
    RTRuntimeRef Runtime,
    struct _RTCharacterInventoryInfo* Inventory,
    Int32 SlotLimit,
    Int32 AccountID
);

EXTERN_C_END
