#pragma once

#include "Base.h"
#include "AwakenedAuraData.h"

EXTERN_C_BEGIN

#pragma pack(push, 1)

#define RUNTIME_AWAKENED_AURA_CATEGORY_COUNT 4
#define RUNTIME_AWAKENED_AURA_SLOT_PER_CATEGORY 10
#define RUNTIME_AWAKENED_AURA_MAX_SLOTS 40
#define RUNTIME_AWAKENED_AURA_MAX_TIME 69000U
#define RUNTIME_AWAKENED_AURA_MAX_POINTS 230U

struct _RTAwakenedAuraSlot {
    UInt8 Category;
    UInt8 SlotIndex;
    UInt8 IsOpen;
    UInt8 Level;
};
_Static_assert(sizeof(struct _RTAwakenedAuraSlot) == 4, "RTAwakenedAuraSlot size");

struct _RTCharacterAwakenedAuraInfo {
    Bool Loaded;
    UInt32 Points;
    UInt32 AccumulatedTime;
    UInt8 SlotCount;
    struct _RTAwakenedAuraSlot Slots[RUNTIME_AWAKENED_AURA_MAX_SLOTS];
};

#pragma pack(pop)

struct _RTRuntime;
struct _RTCharacter;

UInt32 RTAwakenedAuraEarnedPointsForTime(UInt32 AccumulatedTime);
UInt32 RTAwakenedAuraSpentPoints(const struct _RTCharacterAwakenedAuraInfo* Info);
const struct _RTAwakenedAuraSlotDef* RTAwakenedAuraFindSlotDef(UInt8 Category, UInt8 SlotIndex);
const struct _RTAwakenedAuraOptionDef* RTAwakenedAuraFindOptionDef(UInt8 Category, UInt8 SlotIndex, UInt8 Level);
struct _RTAwakenedAuraSlot* RTAwakenedAuraFindSlot(struct _RTCharacterAwakenedAuraInfo* Info, UInt8 Category, UInt8 SlotIndex);
const struct _RTAwakenedAuraSlot* RTAwakenedAuraFindSlotConst(const struct _RTCharacterAwakenedAuraInfo* Info, UInt8 Category, UInt8 SlotIndex);
Bool RTAwakenedAuraIsBonusActive(const struct _RTCharacterAwakenedAuraInfo* Info, UInt8 Category);
Void RTAwakenedAuraApplyAttributes(struct _RTRuntime* Runtime, struct _RTCharacter* Character);
Bool RTAwakenedAuraOpenSlot(
    struct _RTRuntime* Runtime,
    struct _RTCharacter* Character,
    UInt8 Category,
    UInt8 SlotIndex,
    UInt16 Mat1Count,
    UInt16 Mat2Count,
    const UInt16* InvSlots
);
Bool RTAwakenedAuraLevelUpSlot(
    struct _RTRuntime* Runtime,
    struct _RTCharacter* Character,
    UInt8 Category,
    UInt8 SlotIndex
);
Int32 RTAwakenedAuraReset(struct _RTCharacterAwakenedAuraInfo* Info, Int32 Category);
Bool RTAwakenedAuraAdvanceTime(struct _RTCharacterAwakenedAuraInfo* Info, UInt32 DeltaSeconds, Bool* OutPointsChanged);

EXTERN_C_END
