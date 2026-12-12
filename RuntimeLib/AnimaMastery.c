#include "AnimaMastery.h"
#include "Buff.h"
#include "Character.h"
#include "Inventory.h"
#include "Runtime.h"
#include <string.h>

static Int32 AnimaMasterySeed = 0;

static Bool AnimaCategoryUnlocked(const struct _RTCharacterAnimaMasteryInfo* Info, UInt8 CategoryIndex) {
    if (!Info || CategoryIndex >= RUNTIME_ANIMA_MASTERY_CATEGORY_COUNT) return false;
    UInt32 Flags = Info->UnlockedCategoryFlags | RUNTIME_ANIMA_MASTERY_DEFAULT_UNLOCK_FLAGS;
    return (Flags & (1U << CategoryIndex)) != 0;
}

static Bool AnimaStorageIsEmpty(const struct _RTAnimaMasteryStorageEntry* Entry) {
    if (!Entry) return true;
    for (Int32 i = 0; i < RUNTIME_ANIMA_MASTERY_SLOTS_PER_STORAGE; i++) {
        if (Entry->Orders[i] != 0) return false;
    }
    return true;
}

static Bool ConsumeSingleUnitAtSlot(
    RTRuntimeRef Runtime,
    RTCharacterInventoryInfoRef Inventory,
    Int32 SlotIndex
) {
    if (!Runtime || !Inventory || SlotIndex < 0 || SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) return false;
    RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, Inventory, SlotIndex);
    if (!Slot) return false;

    RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
    if (!Data) return false;

    if (Data->MaxStackSize > 1 && Slot->ItemOptions > 1) {
        Slot->ItemOptions -= 1;
        return true;
    }
    return RTInventoryClearSlot(Runtime, Inventory, SlotIndex);
}

static Void InitPresetDefaults(struct _RTAnimaMasteryPresetEntry* Preset) {
    for (Int32 i = 0; i < RUNTIME_ANIMA_MASTERY_WIRE_CATEGORIES; i++) {
        Preset->CategorySlots[i] = (UInt8)(i & 0x0F);
    }
}

Void RTAnimaMasteryInitDefault(struct _RTCharacterAnimaMasteryInfo* Info) {
    if (!Info) return;
    memset(Info, 0, sizeof(*Info));
    Info->PresetCount = RUNTIME_ANIMA_MASTERY_DEFAULT_PRESETS;
    Info->UnlockedCategoryFlags = RUNTIME_ANIMA_MASTERY_DEFAULT_UNLOCK_FLAGS;
    Info->ActivePresetIndex = 0;
    for (Int32 i = 0; i < RUNTIME_ANIMA_MASTERY_MAX_PRESETS; i++) {
        InitPresetDefaults(&Info->Presets[i]);
    }
}

Void RTAnimaMasteryNormalize(struct _RTCharacterAnimaMasteryInfo* Info) {
    if (!Info) return;
    if (Info->PresetCount < RUNTIME_ANIMA_MASTERY_DEFAULT_PRESETS) {
        Info->PresetCount = RUNTIME_ANIMA_MASTERY_DEFAULT_PRESETS;
    }
    if (Info->PresetCount > RUNTIME_ANIMA_MASTERY_MAX_PRESETS) {
        Info->PresetCount = RUNTIME_ANIMA_MASTERY_MAX_PRESETS;
    }
    Info->UnlockedCategoryFlags =
        (Info->UnlockedCategoryFlags & 0xFU) | RUNTIME_ANIMA_MASTERY_DEFAULT_UNLOCK_FLAGS;
    if (Info->ActivePresetIndex >= Info->PresetCount) {
        Info->ActivePresetIndex = 0;
    }
    for (Int32 p = 0; p < RUNTIME_ANIMA_MASTERY_MAX_PRESETS; p++) {
        for (Int32 c = 0; c < RUNTIME_ANIMA_MASTERY_WIRE_CATEGORIES; c++) {
            UInt8 Storage = (UInt8)((Info->Presets[p].CategorySlots[c] >> 4) & 0x0F);
            if (Storage >= RUNTIME_ANIMA_MASTERY_STORAGES_PER_CATEGORY) Storage = 0;
            Info->Presets[p].CategorySlots[c] = (UInt8)((Storage << 4) | (c & 0x0F));
        }
    }
    if (Info->StorageCount > RUNTIME_ANIMA_MASTERY_MAX_STORAGES) {
        Info->StorageCount = RUNTIME_ANIMA_MASTERY_MAX_STORAGES;
    }
    Int32 ValidCount = 0;
    for (Int32 i = 0; i < (Int32)Info->StorageCount; i++) {
        struct _RTAnimaMasteryStorageEntry Entry = Info->Storages[i];
        if (Entry.CategoryIndex >= RUNTIME_ANIMA_MASTERY_CATEGORY_COUNT ||
            Entry.StorageIndex >= RUNTIME_ANIMA_MASTERY_STORAGES_PER_CATEGORY) {
            continue;
        }
        for (Int32 s = 0; s < RUNTIME_ANIMA_MASTERY_SLOTS_PER_STORAGE; s++) {
            if (Entry.Orders[s] && !RTAnimaMasteryGetOption(Entry.CategoryIndex, Entry.Orders[s])) {
                Entry.Orders[s] = 0;
            }
        }
        if (AnimaStorageIsEmpty(&Entry)) continue;
        Bool Duplicate = false;
        for (Int32 j = 0; j < ValidCount; j++) {
            if (Info->Storages[j].CategoryIndex == Entry.CategoryIndex &&
                Info->Storages[j].StorageIndex == Entry.StorageIndex) {
                Duplicate = true;
                break;
            }
        }
        if (!Duplicate) {
            Info->Storages[ValidCount++] = Entry;
        }
    }
    Info->StorageCount = (UInt8)ValidCount;
    for (Int32 i = ValidCount; i < RUNTIME_ANIMA_MASTERY_MAX_STORAGES; i++) {
        memset(&Info->Storages[i], 0, sizeof(Info->Storages[i]));
    }
}

const struct _RTAnimaMasteryPriceData* RTAnimaMasteryGetPrice(UInt8 CategoryIndex) {
    Int32 Count = (Int32)(sizeof(kRTAnimaMasteryPrices) / sizeof(kRTAnimaMasteryPrices[0]));
    for (Int32 i = 0; i < Count; i++) {
        if (kRTAnimaMasteryPrices[i].CategoryIndex == CategoryIndex) {
            return &kRTAnimaMasteryPrices[i];
        }
    }
    return NULL;
}

const struct _RTAnimaMasteryOptionData* RTAnimaMasteryGetOption(UInt8 CategoryIndex, UInt8 Order) {
    if (Order == 0) return NULL;
    Int32 Count = (Int32)(sizeof(kRTAnimaMasteryOptions) / sizeof(kRTAnimaMasteryOptions[0]));
    for (Int32 i = 0; i < Count; i++) {
        if (kRTAnimaMasteryOptions[i].CategoryIndex == CategoryIndex &&
            kRTAnimaMasteryOptions[i].Order == Order) {
            return &kRTAnimaMasteryOptions[i];
        }
    }
    return NULL;
}

UInt8 RTAnimaMasteryPresetGetStorageIndex(
    const struct _RTAnimaMasteryPresetEntry* Preset,
    UInt8 CategoryIndex
) {
    if (!Preset || CategoryIndex >= RUNTIME_ANIMA_MASTERY_CATEGORY_COUNT) return 0;
    UInt8 Storage = (UInt8)((Preset->CategorySlots[CategoryIndex] >> 4) & 0x0F);
    return Storage < RUNTIME_ANIMA_MASTERY_STORAGES_PER_CATEGORY ? Storage : 0;
}

Void RTAnimaMasteryPresetSetStorageIndex(
    struct _RTAnimaMasteryPresetEntry* Preset,
    UInt8 CategoryIndex,
    UInt8 StorageIndex
) {
    if (!Preset || CategoryIndex >= RUNTIME_ANIMA_MASTERY_CATEGORY_COUNT ||
        StorageIndex >= RUNTIME_ANIMA_MASTERY_STORAGES_PER_CATEGORY) {
        return;
    }
    Preset->CategorySlots[CategoryIndex] = (UInt8)((StorageIndex << 4) | (CategoryIndex & 0x0F));
}

struct _RTAnimaMasteryStorageEntry* RTAnimaMasteryFindStorage(
    struct _RTCharacterAnimaMasteryInfo* Info,
    UInt8 CategoryIndex,
    UInt8 StorageIndex
) {
    if (!Info || CategoryIndex >= RUNTIME_ANIMA_MASTERY_CATEGORY_COUNT ||
        StorageIndex >= RUNTIME_ANIMA_MASTERY_STORAGES_PER_CATEGORY) {
        return NULL;
    }
    for (Int32 i = 0; i < (Int32)Info->StorageCount && i < RUNTIME_ANIMA_MASTERY_MAX_STORAGES; i++) {
        if (Info->Storages[i].CategoryIndex == CategoryIndex &&
            Info->Storages[i].StorageIndex == StorageIndex) {
            return &Info->Storages[i];
        }
    }
    return NULL;
}

static struct _RTAnimaMasteryStorageEntry* GetOrCreateStorage(
    struct _RTCharacterAnimaMasteryInfo* Info,
    UInt8 CategoryIndex,
    UInt8 StorageIndex
) {
    struct _RTAnimaMasteryStorageEntry* Existing = RTAnimaMasteryFindStorage(Info, CategoryIndex, StorageIndex);
    if (Existing) return Existing;
    if (Info->StorageCount >= RUNTIME_ANIMA_MASTERY_MAX_STORAGES) return NULL;
    struct _RTAnimaMasteryStorageEntry* Entry = &Info->Storages[Info->StorageCount++];
    memset(Entry, 0, sizeof(*Entry));
    Entry->CategoryIndex = CategoryIndex;
    Entry->StorageIndex = StorageIndex;
    return Entry;
}

static Void RemoveStorageIfEmpty(
    struct _RTCharacterAnimaMasteryInfo* Info,
    UInt8 CategoryIndex,
    UInt8 StorageIndex
) {
    for (Int32 i = 0; i < (Int32)Info->StorageCount && i < RUNTIME_ANIMA_MASTERY_MAX_STORAGES; i++) {
        if (Info->Storages[i].CategoryIndex != CategoryIndex ||
            Info->Storages[i].StorageIndex != StorageIndex) {
            continue;
        }
        if (!AnimaStorageIsEmpty(&Info->Storages[i])) return;
        Int32 Tail = (Int32)Info->StorageCount - i - 1;
        if (Tail > 0) {
            memmove(&Info->Storages[i], &Info->Storages[i + 1], sizeof(Info->Storages[0]) * (size_t)Tail);
        }
        Info->StorageCount -= 1;
        memset(&Info->Storages[Info->StorageCount], 0, sizeof(Info->Storages[0]));
        return;
    }
}

static UInt8 RollAnimaOrder(UInt8 CategoryIndex, UInt8 AvoidOrder) {
    if (!AnimaMasterySeed) AnimaMasterySeed = (Int32)GetTimestamp();
    const struct _RTAnimaMasteryOptionData* Pool[32];
    Int32 PoolCount = 0;
    Int32 TotalCount = (Int32)(sizeof(kRTAnimaMasteryOptions) / sizeof(kRTAnimaMasteryOptions[0]));
    for (Int32 i = 0; i < TotalCount && PoolCount < 32; i++) {
        if (kRTAnimaMasteryOptions[i].CategoryIndex == CategoryIndex) {
            Pool[PoolCount++] = &kRTAnimaMasteryOptions[i];
        }
    }
    if (PoolCount <= 0) return 0;
    if (PoolCount == 1) return Pool[0]->Order;

    for (Int32 Attempt = 0; Attempt < 8; Attempt++) {
        Int32 Pick = RandomRange(&AnimaMasterySeed, 0, PoolCount - 1);
        if (Pool[Pick]->Order != AvoidOrder) return Pool[Pick]->Order;
    }
    return Pool[RandomRange(&AnimaMasterySeed, 0, PoolCount - 1)]->Order;
}

Void RTAnimaMasteryApplyAttributes(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
) {
    (void)Runtime;
    if (!Character) return;
    struct _RTCharacterAnimaMasteryInfo* Info = &Character->AnimaMasteryInfo;
    if (Info->ActivePresetIndex >= Info->PresetCount || Info->ActivePresetIndex >= RUNTIME_ANIMA_MASTERY_MAX_PRESETS) {
        return;
    }
    const struct _RTAnimaMasteryPresetEntry* Preset = &Info->Presets[Info->ActivePresetIndex];

    for (UInt8 Cat = 0; Cat < RUNTIME_ANIMA_MASTERY_CATEGORY_COUNT; Cat++) {
        if (!AnimaCategoryUnlocked(Info, Cat)) continue;
        UInt8 StorageIdx = RTAnimaMasteryPresetGetStorageIndex(Preset, Cat);
        struct _RTAnimaMasteryStorageEntry* Storage = RTAnimaMasteryFindStorage(Info, Cat, StorageIdx);
        if (!Storage) continue;

        for (Int32 s = 0; s < RUNTIME_ANIMA_MASTERY_SLOTS_PER_STORAGE; s++) {
            UInt8 Order = Storage->Orders[s];
            if (!Order) continue;
            const struct _RTAnimaMasteryOptionData* Opt = RTAnimaMasteryGetOption(Cat, Order);
            if (!Opt || !Opt->Value) continue;
            if (Opt->ForceID == 1) {
                Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] += Opt->Value;
            } else if (Opt->ForceID == 2) {
                Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] += Opt->Value;
            } else {
                RTApplyForceEffect(Character->Attributes.Values, Opt->ForceID, Opt->Value);
            }
        }
    }
}

Int32 RTAnimaMasteryUnlockCategory(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 CategoryIndex
) {
    (void)Runtime;
    if (!Character || CategoryIndex >= RUNTIME_ANIMA_MASTERY_CATEGORY_COUNT) {
        return RUNTIME_ANIMA_MASTERY_RESULT_UNLOCK_FAILED;
    }
    struct _RTCharacterAnimaMasteryInfo* Info = &Character->AnimaMasteryInfo;
    if (AnimaCategoryUnlocked(Info, CategoryIndex)) {
        return RUNTIME_ANIMA_MASTERY_RESULT_UNLOCK_FAILED;
    }
    const struct _RTAnimaMasteryPriceData* Price = RTAnimaMasteryGetPrice(CategoryIndex);
    if (!Price) return RUNTIME_ANIMA_MASTERY_RESULT_UNLOCK_FAILED;

    if (Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < Price->OpenAlz) {
        return RUNTIME_ANIMA_MASTERY_RESULT_UNLOCK_FAILED;
    }
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= Price->OpenAlz;
    Info->UnlockedCategoryFlags |= (1U << CategoryIndex);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    return RUNTIME_ANIMA_MASTERY_RESULT_OK;
}

Int32 RTAnimaMasteryTrainSlot(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 CategoryIndex,
    UInt8 SlotIndex,
    Int32 ConversionKitSlotIndex,
    UInt16 MaterialSlotCount,
    UInt16* MaterialSlotIndex,
    UInt8* OutOrder
) {
    if (OutOrder) *OutOrder = 0;
    if (!Runtime || !Character || CategoryIndex >= RUNTIME_ANIMA_MASTERY_CATEGORY_COUNT ||
        SlotIndex >= RUNTIME_ANIMA_MASTERY_SLOTS_PER_STORAGE) {
        return RUNTIME_ANIMA_MASTERY_RESULT_INVALID_DATA;
    }
    struct _RTCharacterAnimaMasteryInfo* Info = &Character->AnimaMasteryInfo;
    if (!AnimaCategoryUnlocked(Info, CategoryIndex)) {
        return RUNTIME_ANIMA_MASTERY_RESULT_NOT_UNLOCKED;
    }
    if (Info->ActivePresetIndex >= Info->PresetCount) {
        return RUNTIME_ANIMA_MASTERY_RESULT_NOT_UNLOCKED;
    }
    const struct _RTAnimaMasteryPriceData* Price = RTAnimaMasteryGetPrice(CategoryIndex);
    if (!Price) return RUNTIME_ANIMA_MASTERY_RESULT_INVALID_DATA;

    UInt8 StorageIdx = RTAnimaMasteryPresetGetStorageIndex(&Info->Presets[Info->ActivePresetIndex], CategoryIndex);
    struct _RTAnimaMasteryStorageEntry* Storage = RTAnimaMasteryFindStorage(Info, CategoryIndex, StorageIdx);
    UInt8 CurrentOrder = Storage ? Storage->Orders[SlotIndex] : 0;

    if (ConversionKitSlotIndex >= 0) {
        if (ConversionKitSlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) {
            return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
        }
        RTItemSlotRef KitSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, ConversionKitSlotIndex);
        RTItemDataRef KitData = KitSlot ? RTRuntimeGetItemDataByIndex(Runtime, KitSlot->Item.ID) : NULL;
        if (!KitSlot || !KitData ||
            ((KitSlot->Item.ID & RUNTIME_ITEM_MASK_INDEX) != RUNTIME_ANIMA_MASTERY_TRANSFORM_KIT_ITEM_ID &&
             KitData->ItemType != RUNTIME_ITEM_TYPE_PET_UNTRAIN_KIT_OPTION_SELECTIVE)) {
            return RUNTIME_ANIMA_MASTERY_RESULT_INSUFFICIENT_MAT;
        }
        if (CurrentOrder == 0) {
            return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
        }
        UInt8 NewOrder = RollAnimaOrder(CategoryIndex, CurrentOrder);
        if (!NewOrder) return RUNTIME_ANIMA_MASTERY_RESULT_INVALID_DATA;

        if (!ConsumeSingleUnitAtSlot(Runtime, &Character->InventoryInfo, ConversionKitSlotIndex)) {
            return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
        }
        Storage->Orders[SlotIndex] = NewOrder;
        if (OutOrder) *OutOrder = NewOrder;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
        return RUNTIME_ANIMA_MASTERY_RESULT_OK;
    }

    if (Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < Price->SlotAlz) {
        return RUNTIME_ANIMA_MASTERY_RESULT_INSUFFICIENT_ALZ;
    }
    if (!MaterialSlotCount || !MaterialSlotIndex ||
        !RTInventoryCanConsumeStackableItems(
            Runtime,
            &Character->InventoryInfo,
            Price->NeedItemID,
            Price->NeedValue,
            MaterialSlotCount,
            MaterialSlotIndex
        )) {
        return RUNTIME_ANIMA_MASTERY_RESULT_INSUFFICIENT_MAT;
    }
    Storage = GetOrCreateStorage(Info, CategoryIndex, StorageIdx);
    if (!Storage) return RUNTIME_ANIMA_MASTERY_RESULT_INVALID_DATA;

    UInt8 NewOrder = RollAnimaOrder(CategoryIndex, CurrentOrder);
    if (!NewOrder) {
        RemoveStorageIfEmpty(Info, CategoryIndex, StorageIdx);
        return RUNTIME_ANIMA_MASTERY_RESULT_INVALID_DATA;
    }

    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= Price->SlotAlz;
    RTInventoryConsumeStackableItems(
        Runtime,
        &Character->InventoryInfo,
        Price->NeedItemID,
        Price->NeedValue,
        MaterialSlotCount,
        MaterialSlotIndex
    );
    Storage->Orders[SlotIndex] = NewOrder;
    if (OutOrder) *OutOrder = NewOrder;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    return RUNTIME_ANIMA_MASTERY_RESULT_OK;
}

Int32 RTAnimaMasteryResetStorageDirect(
    struct _RTCharacterAnimaMasteryInfo* Info,
    UInt8 CategoryIndex,
    UInt8 StorageIndex
) {
    if (!Info || CategoryIndex >= RUNTIME_ANIMA_MASTERY_CATEGORY_COUNT ||
        StorageIndex >= RUNTIME_ANIMA_MASTERY_STORAGES_PER_CATEGORY) {
        return 0;
    }
    struct _RTAnimaMasteryStorageEntry* Storage = RTAnimaMasteryFindStorage(Info, CategoryIndex, StorageIndex);
    if (!Storage) return 0;
    Int32 Cleared = 0;
    for (Int32 i = 0; i < RUNTIME_ANIMA_MASTERY_SLOTS_PER_STORAGE; i++) {
        if (Storage->Orders[i] != 0) {
            Storage->Orders[i] = 0;
            Cleared++;
        }
    }
    RemoveStorageIfEmpty(Info, CategoryIndex, StorageIndex);
    return Cleared;
}

Int32 RTAnimaMasteryResetSlot(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 CategoryIndex,
    UInt8 StorageIndex,
    Int32 InventorySlotIndex
) {
    if (!Runtime || !Character || CategoryIndex >= RUNTIME_ANIMA_MASTERY_CATEGORY_COUNT ||
        StorageIndex >= RUNTIME_ANIMA_MASTERY_STORAGES_PER_CATEGORY) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }
    struct _RTCharacterAnimaMasteryInfo* Info = &Character->AnimaMasteryInfo;
    if (!AnimaCategoryUnlocked(Info, CategoryIndex)) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }
    struct _RTAnimaMasteryStorageEntry* Storage = RTAnimaMasteryFindStorage(Info, CategoryIndex, StorageIndex);
    if (!Storage || AnimaStorageIsEmpty(Storage)) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }
    if (InventorySlotIndex < 0 || InventorySlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }
    RTItemSlotRef KitSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, InventorySlotIndex);
    RTItemDataRef KitData = KitSlot ? RTRuntimeGetItemDataByIndex(Runtime, KitSlot->Item.ID) : NULL;
    if (!KitSlot || !KitData ||
        ((KitSlot->Item.ID & RUNTIME_ITEM_MASK_INDEX) != RUNTIME_ANIMA_MASTERY_RESET_KIT_ITEM_ID &&
         KitData->ItemType != RUNTIME_ITEM_TYPE_PET_BUFF_REMOVER)) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }
    if (!ConsumeSingleUnitAtSlot(Runtime, &Character->InventoryInfo, InventorySlotIndex)) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }
    RTAnimaMasteryResetStorageDirect(Info, CategoryIndex, StorageIndex);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    return RUNTIME_ANIMA_MASTERY_RESULT_OK;
}

Int32 RTAnimaMasterySeal(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 CategoryIndex,
    UInt8 StorageIndex,
    Int32 TargetInventorySlotIndex,
    Int32 SourceInventorySlotIndex
) {
    if (!Runtime || !Character || CategoryIndex >= RUNTIME_ANIMA_MASTERY_CATEGORY_COUNT ||
        StorageIndex >= RUNTIME_ANIMA_MASTERY_STORAGES_PER_CATEGORY) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }
    if (TargetInventorySlotIndex < 0 || TargetInventorySlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE ||
        SourceInventorySlotIndex < 0 || SourceInventorySlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE ||
        TargetInventorySlotIndex == SourceInventorySlotIndex) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }
    struct _RTCharacterAnimaMasteryInfo* Info = &Character->AnimaMasteryInfo;
    if (!AnimaCategoryUnlocked(Info, CategoryIndex)) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }
    struct _RTAnimaMasteryStorageEntry* Storage = RTAnimaMasteryFindStorage(Info, CategoryIndex, StorageIndex);
    if (!Storage || AnimaStorageIsEmpty(Storage)) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }
    if (!RTInventoryIsSlotEmpty(Runtime, &Character->InventoryInfo, TargetInventorySlotIndex)) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }
    RTItemSlotRef SourceSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SourceInventorySlotIndex);
    RTItemDataRef SourceData = SourceSlot ? RTRuntimeGetItemDataByIndex(Runtime, SourceSlot->Item.ID) : NULL;
    if (!SourceSlot || !SourceData ||
        SourceData->ItemType != RUNTIME_ITEM_TYPE_PET_SEAL ||
        SourceData->Options[0] != (Int32)CategoryIndex) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }

    UInt64 PackedOptions = ((UInt64)CategoryIndex & 0x0FULL) << 60;
    for (Int32 i = 0; i < RUNTIME_ANIMA_MASTERY_SLOTS_PER_STORAGE; i++) {
        PackedOptions |= ((UInt64)Storage->Orders[i] & 0x3FULL) << (i * 6);
    }

    struct _RTItemSlot GemSlot = { 0 };
    GemSlot.Item.ID = RUNTIME_ANIMA_MASTERY_GEM_ITEM_ID;
    GemSlot.ItemOptions = PackedOptions;
    GemSlot.SlotIndex = (UInt16)TargetInventorySlotIndex;
    if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &GemSlot)) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }

    ConsumeSingleUnitAtSlot(Runtime, &Character->InventoryInfo, SourceInventorySlotIndex);
    RTAnimaMasteryResetStorageDirect(Info, CategoryIndex, StorageIndex);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    return RUNTIME_ANIMA_MASTERY_RESULT_OK;
}

Int32 RTAnimaMasteryUnseal(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 StorageIndex,
    Int32 InventorySlotIndex
) {
    if (!Runtime || !Character || StorageIndex >= RUNTIME_ANIMA_MASTERY_STORAGES_PER_CATEGORY) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }
    if (InventorySlotIndex < 0 || InventorySlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }
    RTItemSlotRef GemSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, InventorySlotIndex);
    RTItemDataRef GemData = GemSlot ? RTRuntimeGetItemDataByIndex(Runtime, GemSlot->Item.ID) : NULL;
    if (!GemSlot || !GemData || GemData->ItemType != RUNTIME_ITEM_TYPE_ANIMA_GEM) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }

    UInt64 Options = GemSlot->ItemOptions;
    UInt8 CategoryIndex = (UInt8)((Options >> 60) & 0x0FULL);
    if (CategoryIndex >= RUNTIME_ANIMA_MASTERY_CATEGORY_COUNT) {
        return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }
    struct _RTCharacterAnimaMasteryInfo* Info = &Character->AnimaMasteryInfo;
    if (!AnimaCategoryUnlocked(Info, CategoryIndex)) {
        return RUNTIME_ANIMA_MASTERY_RESULT_CATEGORY_LOCKED;
    }

    struct _RTAnimaMasteryStorageEntry* Existing = RTAnimaMasteryFindStorage(Info, CategoryIndex, StorageIndex);
    if (Existing && !AnimaStorageIsEmpty(Existing)) {
        return RUNTIME_ANIMA_MASTERY_RESULT_STORAGE_NOT_EMPTY;
    }

    UInt8 Orders[RUNTIME_ANIMA_MASTERY_SLOTS_PER_STORAGE] = { 0 };
    Bool HasAny = false;
    for (Int32 i = 0; i < RUNTIME_ANIMA_MASTERY_SLOTS_PER_STORAGE; i++) {
        UInt8 Order = (UInt8)((Options >> (i * 6)) & 0x3FULL);
        if (Order != 0) {
            if (!RTAnimaMasteryGetOption(CategoryIndex, Order)) {
                return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
            }
            HasAny = true;
        }
        Orders[i] = Order;
    }
    if (!HasAny) return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;

    struct _RTAnimaMasteryStorageEntry* Target = GetOrCreateStorage(Info, CategoryIndex, StorageIndex);
    if (!Target) return RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;

    memcpy(Target->Orders, Orders, sizeof(Orders));
    RTInventoryClearSlot(Runtime, &Character->InventoryInfo, InventorySlotIndex);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    return RUNTIME_ANIMA_MASTERY_RESULT_OK;
}

Int32 RTAnimaMasterySetActiveStorage(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 CategoryIndex,
    UInt8 StorageIndex
) {
    (void)Runtime;
    if (!Character || CategoryIndex >= RUNTIME_ANIMA_MASTERY_CATEGORY_COUNT ||
        StorageIndex >= RUNTIME_ANIMA_MASTERY_STORAGES_PER_CATEGORY) {
        return RUNTIME_ANIMA_MASTERY_RESULT_NOT_UNLOCKED;
    }
    struct _RTCharacterAnimaMasteryInfo* Info = &Character->AnimaMasteryInfo;
    if (!AnimaCategoryUnlocked(Info, CategoryIndex)) {
        return RUNTIME_ANIMA_MASTERY_RESULT_NOT_UNLOCKED;
    }
    if (Info->ActivePresetIndex >= Info->PresetCount) {
        return RUNTIME_ANIMA_MASTERY_RESULT_PRESET_LOCKED;
    }
    RTAnimaMasteryPresetSetStorageIndex(&Info->Presets[Info->ActivePresetIndex], CategoryIndex, StorageIndex);
    return RUNTIME_ANIMA_MASTERY_RESULT_OK;
}

Int32 RTAnimaMasterySetActivePreset(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 PresetIndex
) {
    (void)Runtime;
    if (!Character) return RUNTIME_ANIMA_MASTERY_RESULT_PRESET_LOCKED;
    struct _RTCharacterAnimaMasteryInfo* Info = &Character->AnimaMasteryInfo;
    if (PresetIndex >= Info->PresetCount || PresetIndex >= RUNTIME_ANIMA_MASTERY_MAX_PRESETS) {
        return RUNTIME_ANIMA_MASTERY_RESULT_PRESET_LOCKED;
    }
    Info->ActivePresetIndex = PresetIndex;
    return RUNTIME_ANIMA_MASTERY_RESULT_OK;
}

Bool RTAnimaMasteryExpandPreset(struct _RTCharacterAnimaMasteryInfo* Info) {
    if (!Info) return false;
    if (Info->PresetCount >= RUNTIME_ANIMA_MASTERY_MAX_PRESETS) return false;
    InitPresetDefaults(&Info->Presets[Info->PresetCount]);
    Info->PresetCount += 1;
    return true;
}
