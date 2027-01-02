#pragma once

#include "Base.h"
#include "AnimaMasteryData.h"

EXTERN_C_BEGIN

#pragma pack(push, 1)

#define RUNTIME_ANIMA_MASTERY_CATEGORY_COUNT 4
#define RUNTIME_ANIMA_MASTERY_WIRE_CATEGORIES 10
#define RUNTIME_ANIMA_MASTERY_SLOTS_PER_STORAGE 10
#define RUNTIME_ANIMA_MASTERY_STORAGES_PER_CATEGORY 5
#define RUNTIME_ANIMA_MASTERY_MAX_PRESETS 5
#define RUNTIME_ANIMA_MASTERY_DEFAULT_PRESETS 3
#define RUNTIME_ANIMA_MASTERY_MAX_STORAGES 20
#define RUNTIME_ANIMA_MASTERY_DEFAULT_UNLOCK_FLAGS 0x7U

#define RUNTIME_ANIMA_MASTERY_ESSENCE_ITEM_ID 33556435U
#define RUNTIME_ANIMA_MASTERY_TRANSFORM_KIT_ITEM_ID 3337U
#define RUNTIME_ANIMA_MASTERY_RESET_KIT_ITEM_ID 1466U
#define RUNTIME_ANIMA_MASTERY_GEM_ITEM_ID 1735U

enum {
    RUNTIME_ANIMA_MASTERY_RESULT_OK = 1,
    RUNTIME_ANIMA_MASTERY_RESULT_STORAGE_NOT_EMPTY = 6,
    RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR = 7,
    RUNTIME_ANIMA_MASTERY_RESULT_CATEGORY_LOCKED = 9,
    RUNTIME_ANIMA_MASTERY_RESULT_INVALID_DATA = 10,
    RUNTIME_ANIMA_MASTERY_RESULT_NOT_UNLOCKED = 11,
    RUNTIME_ANIMA_MASTERY_RESULT_INSUFFICIENT_ALZ = 12,
    RUNTIME_ANIMA_MASTERY_RESULT_INSUFFICIENT_MAT = 13,
    RUNTIME_ANIMA_MASTERY_RESULT_UNLOCK_FAILED = 14,
    RUNTIME_ANIMA_MASTERY_RESULT_PRESET_LOCKED = 15,
};

struct _RTAnimaMasteryPresetEntry {
    UInt8 CategorySlots[RUNTIME_ANIMA_MASTERY_WIRE_CATEGORIES];
};

_Static_assert(sizeof(struct _RTAnimaMasteryPresetEntry) == 10, "RTAnimaMasteryPresetEntry size");

struct _RTAnimaMasteryStorageEntry {
    UInt8 CategoryIndex;
    UInt8 StorageIndex;
    UInt8 Orders[RUNTIME_ANIMA_MASTERY_SLOTS_PER_STORAGE];
};

_Static_assert(sizeof(struct _RTAnimaMasteryStorageEntry) == 12, "RTAnimaMasteryStorageEntry size");

struct _RTCharacterAnimaMasteryInfo {
    Bool Loaded;
    UInt8 PresetCount;
    UInt8 StorageCount;
    UInt32 UnlockedCategoryFlags;
    UInt8 ActivePresetIndex;
    struct _RTAnimaMasteryPresetEntry Presets[RUNTIME_ANIMA_MASTERY_MAX_PRESETS];
    struct _RTAnimaMasteryStorageEntry Storages[RUNTIME_ANIMA_MASTERY_MAX_STORAGES];
};

struct _RTRuntime;
struct _RTCharacter;

Void RTAnimaMasteryInitDefault(struct _RTCharacterAnimaMasteryInfo* Info);
Void RTAnimaMasteryNormalize(struct _RTCharacterAnimaMasteryInfo* Info);

const struct _RTAnimaMasteryPriceData* RTAnimaMasteryGetPrice(UInt8 CategoryIndex);
const struct _RTAnimaMasteryOptionData* RTAnimaMasteryGetOption(UInt8 CategoryIndex, UInt8 Order);

UInt8 RTAnimaMasteryPresetGetStorageIndex(
    const struct _RTAnimaMasteryPresetEntry* Preset,
    UInt8 CategoryIndex
);
Void RTAnimaMasteryPresetSetStorageIndex(
    struct _RTAnimaMasteryPresetEntry* Preset,
    UInt8 CategoryIndex,
    UInt8 StorageIndex
);

struct _RTAnimaMasteryStorageEntry* RTAnimaMasteryFindStorage(
    struct _RTCharacterAnimaMasteryInfo* Info,
    UInt8 CategoryIndex,
    UInt8 StorageIndex
);

Void RTAnimaMasteryApplyAttributes(
    struct _RTRuntime* Runtime,
    struct _RTCharacter* Character
);

Int32 RTAnimaMasteryUnlockCategory(
    struct _RTRuntime* Runtime,
    struct _RTCharacter* Character,
    UInt8 CategoryIndex
);

Int32 RTAnimaMasteryTrainSlot(
    struct _RTRuntime* Runtime,
    struct _RTCharacter* Character,
    UInt8 CategoryIndex,
    UInt8 SlotIndex,
    Int32 ConversionKitSlotIndex,
    UInt16 MaterialSlotCount,
    UInt16* MaterialSlotIndex,
    UInt8* OutOrder
);

Int32 RTAnimaMasteryResetSlot(
    struct _RTRuntime* Runtime,
    struct _RTCharacter* Character,
    UInt8 CategoryIndex,
    UInt8 StorageIndex,
    Int32 InventorySlotIndex
);

Int32 RTAnimaMasteryResetStorageDirect(
    struct _RTCharacterAnimaMasteryInfo* Info,
    UInt8 CategoryIndex,
    UInt8 StorageIndex
);

Int32 RTAnimaMasterySeal(
    struct _RTRuntime* Runtime,
    struct _RTCharacter* Character,
    UInt8 CategoryIndex,
    UInt8 StorageIndex,
    Int32 TargetInventorySlotIndex,
    Int32 SourceInventorySlotIndex
);

Int32 RTAnimaMasteryUnseal(
    struct _RTRuntime* Runtime,
    struct _RTCharacter* Character,
    UInt8 StorageIndex,
    Int32 InventorySlotIndex
);

Int32 RTAnimaMasterySetActiveStorage(
    struct _RTRuntime* Runtime,
    struct _RTCharacter* Character,
    UInt8 CategoryIndex,
    UInt8 StorageIndex
);

Int32 RTAnimaMasterySetActivePreset(
    struct _RTRuntime* Runtime,
    struct _RTCharacter* Character,
    UInt8 PresetIndex
);

Bool RTAnimaMasteryExpandPreset(
    struct _RTCharacterAnimaMasteryInfo* Info
);

#pragma pack(pop)

EXTERN_C_END
