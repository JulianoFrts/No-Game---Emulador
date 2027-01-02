#pragma once

#include "Base.h"

EXTERN_C_BEGIN

#pragma pack(push, 1)

#define RUNTIME_CHARACTER_MAX_OVERLORD_MASTERY_SLOT_COUNT 28

struct _RTOverlordSlot {
    UInt8 MasteryIndex;
    UInt8 Level;
};
typedef struct _RTOverlordSlot RTOverlordSlot;
typedef struct _RTOverlordSlot* RTOverlordSlotRef;

struct _RTCharacterOverlordInfo {
    UInt8 Count;
    UInt16 Point;
    struct _RTOverlordSlot Slots[RUNTIME_CHARACTER_MAX_OVERLORD_MASTERY_SLOT_COUNT];
};
typedef struct _RTCharacterOverlordInfo RTCharacterOverlordInfo;
typedef struct _RTCharacterOverlordInfo* RTCharacterOverlordInfoRef;

#pragma pack(pop)

EXTERN_C_END
