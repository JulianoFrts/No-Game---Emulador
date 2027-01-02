#include "Character.h"
#include "OptionPool.h"
#include "Runtime.h"
#include <stdlib.h>
#include <string.h>

enum { RUNTIME_OPTION_POOL_MAX_OPTION_SLOTS = 3 };

struct _RTOptionPoolValue {
    Int32 Value;
    Int32 Rate;
};

struct _RTOptionPoolValueList {
    Int32 Count;
    Int32 Capacity;
    struct _RTOptionPoolValue* Values;
};

struct _RTOptionPoolOptionGroup {
    Int32 ItemType;
    Int32 Level;
    struct _RTOptionPoolValueList Options;
};

struct _RTOptionPoolGroupList {
    Int32 Count;
    Int32 Capacity;
    struct _RTOptionPoolOptionGroup* Groups;
};

struct _RTOptionPool {
    Int32 Index;
    struct _RTOptionPoolValueList ItemLevels;
    struct _RTOptionPoolValueList EpicLevels;
    struct _RTOptionPoolValueList ForceSlots;
    struct _RTOptionPoolValueList ForceOptionSlots;
    struct _RTOptionPoolGroupList EpicOptions;
    struct _RTOptionPoolGroupList ForceOptions;
};

struct _RTOptionPoolManager {
    Int32 Count;
    Int32 Capacity;
    struct _RTOptionPool* Pools;
};

typedef struct _RTOptionPoolItemOptionSlot {
    union {
        struct {
            UInt8 ForceIndex : 4;
            UInt8 ForceLevel : 3;
            UInt8 IsEpic : 1;
        };
        UInt8 Serial;
    };
} RTOptionPoolItemOptionSlot;

typedef struct _RTOptionPoolItemOptions {
    union {
        UInt64 Serial;
        struct {
            RTOptionPoolItemOptionSlot Slots[RUNTIME_OPTION_POOL_MAX_OPTION_SLOTS];
            struct {
                UInt8 ExtraForceIndex : 4;
                UInt8 SlotCount : 3;
                UInt8 Padding : 1;
            };
            UInt32 Padding1;
        } Equipment;
    };
} RTOptionPoolItemOptions;

typedef struct _RTOptionPoolItemOptionState {
    RTOptionPoolItemOptionSlot EpicSlots[RUNTIME_OPTION_POOL_MAX_OPTION_SLOTS];
    Int32 EpicSlotCount;
    UInt8 ForceSlots[RUNTIME_OPTION_POOL_MAX_OPTION_SLOTS];
    Int32 FilledForceSlotCount;
    Int32 ForceSlotCount;
} RTOptionPoolItemOptionState;

static Bool RTOptionPoolReserveValues(struct _RTOptionPoolValueList* List) {
    if (List->Count < List->Capacity) return true;
    Int32 Capacity = List->Capacity ? List->Capacity * 2 : 8;
    if (Capacity < List->Capacity || Capacity > 65536) return false;
    struct _RTOptionPoolValue* Values = realloc(List->Values, sizeof(*Values) * (size_t)Capacity);
    if (!Values) return false;
    List->Values = Values;
    List->Capacity = Capacity;
    return true;
}

static Bool RTOptionPoolReserveGroups(struct _RTOptionPoolGroupList* List) {
    if (List->Count < List->Capacity) return true;
    Int32 Capacity = List->Capacity ? List->Capacity * 2 : 8;
    if (Capacity < List->Capacity || Capacity > 8192) return false;
    struct _RTOptionPoolOptionGroup* Groups = realloc(List->Groups, sizeof(*Groups) * (size_t)Capacity);
    if (!Groups) return false;
    List->Groups = Groups;
    List->Capacity = Capacity;
    return true;
}

static struct _RTOptionPool* RTOptionPoolGetOrCreate(RTOptionPoolManagerRef Manager, Int32 PoolIndex) {
    for (Int32 Index = 0; Index < Manager->Count; Index++) {
        if (Manager->Pools[Index].Index == PoolIndex) return &Manager->Pools[Index];
    }

    if (Manager->Count >= 4096) return NULL;
    if (Manager->Count >= Manager->Capacity) {
        Int32 Capacity = Manager->Capacity ? Manager->Capacity * 2 : 16;
        Capacity = MIN(Capacity, 4096);
        struct _RTOptionPool* Pools = realloc(Manager->Pools, sizeof(*Pools) * (size_t)Capacity);
        if (!Pools) return NULL;
        Manager->Pools = Pools;
        Manager->Capacity = Capacity;
    }

    struct _RTOptionPool* Pool = &Manager->Pools[Manager->Count++];
    memset(Pool, 0, sizeof(*Pool));
    Pool->Index = PoolIndex;
    return Pool;
}

static struct _RTOptionPoolOptionGroup* RTOptionPoolGetOrCreateGroup(
    struct _RTOptionPoolGroupList* List,
    Int32 ItemType,
    Int32 Level
) {
    for (Int32 Index = 0; Index < List->Count; Index++) {
        struct _RTOptionPoolOptionGroup* Group = &List->Groups[Index];
        if (Group->ItemType == ItemType && Group->Level == Level) return Group;
    }

    if (!RTOptionPoolReserveGroups(List)) return NULL;
    struct _RTOptionPoolOptionGroup* Group = &List->Groups[List->Count++];
    memset(Group, 0, sizeof(*Group));
    Group->ItemType = ItemType;
    Group->Level = Level;
    return Group;
}

static Bool RTOptionPoolAppendValue(
    struct _RTOptionPoolValueList* List,
    Int32 Value,
    Int32 Rate
) {
    if (!RTOptionPoolReserveValues(List)) return false;
    List->Values[List->Count++] = (struct _RTOptionPoolValue) { .Value = Value, .Rate = Rate };
    return true;
}

static struct _RTOptionPoolValueList* RTOptionPoolValueListForType(
    struct _RTOptionPool* Pool,
    Int32 Type
) {
    switch (Type) {
    case RUNTIME_OPTION_POOL_VALUE_ITEM_LEVEL: return &Pool->ItemLevels;
    case RUNTIME_OPTION_POOL_VALUE_EPIC_LEVEL: return &Pool->EpicLevels;
    case RUNTIME_OPTION_POOL_VALUE_FORCE_SLOT: return &Pool->ForceSlots;
    case RUNTIME_OPTION_POOL_VALUE_FORCE_OPTION_SLOT: return &Pool->ForceOptionSlots;
    default: return NULL;
    }
}

static struct _RTOptionPoolGroupList* RTOptionPoolGroupListForType(
    struct _RTOptionPool* Pool,
    Int32 Type
) {
    switch (Type) {
    case RUNTIME_OPTION_POOL_VALUE_EPIC_OPTION: return &Pool->EpicOptions;
    case RUNTIME_OPTION_POOL_VALUE_FORCE_OPTION: return &Pool->ForceOptions;
    default: return NULL;
    }
}

static struct _RTOptionPoolOptionGroup* RTOptionPoolFindGroup(
    struct _RTOptionPoolGroupList* List,
    Int32 ItemType,
    Int32 Level
) {
    for (Int32 Index = 0; Index < List->Count; Index++) {
        struct _RTOptionPoolOptionGroup* Group = &List->Groups[Index];
        if (Group->ItemType == ItemType && Group->Level == Level) return Group;
    }
    return NULL;
}

static struct _RTOptionPoolValue* RTOptionPoolRollValue(
    struct _RTOptionPoolValueList* List,
    Int32* Seed
) {
    if (!List || !List->Count || !Seed) return NULL;
    Int32 Rate = RandomRange(Seed, 0, INT32_MAX);
    Int64 Offset = 0;
    for (Int32 Index = 0; Index < List->Count; Index++) {
        struct _RTOptionPoolValue* Value = &List->Values[Index];
        if ((Int64)Rate <= Offset + Value->Rate) return Value;
        Offset += Value->Rate;
    }
    return NULL;
}

static Bool RTOptionPoolInsertForceIndex(RTOptionPoolItemOptionState* State, UInt8 ForceIndex) {
    for (Int32 Index = 0; Index < State->FilledForceSlotCount; Index++) {
        if (State->ForceSlots[Index] != ForceIndex) continue;
        if (State->FilledForceSlotCount >= RUNTIME_OPTION_POOL_MAX_OPTION_SLOTS) return false;
        Int32 TailLength = RUNTIME_OPTION_POOL_MAX_OPTION_SLOTS - Index - 2;
        if (TailLength > 0) {
            memmove(&State->ForceSlots[Index + 2], &State->ForceSlots[Index + 1], (size_t)TailLength);
        }
        State->ForceSlots[Index + 1] = State->ForceSlots[Index];
        State->FilledForceSlotCount++;
        return true;
    }
    return false;
}

static Bool RTOptionPoolAppendSlot(RTOptionPoolItemOptionState* State, RTOptionPoolItemOptionSlot Slot) {
    if (Slot.IsEpic) {
        if (State->EpicSlotCount >= RUNTIME_OPTION_POOL_MAX_OPTION_SLOTS) return false;
        State->EpicSlots[State->EpicSlotCount++] = Slot;
        return true;
    }

    if (State->FilledForceSlotCount + 1 > MIN(State->ForceSlotCount, RUNTIME_OPTION_POOL_MAX_OPTION_SLOTS)) return false;
    if (!RTOptionPoolInsertForceIndex(State, Slot.ForceIndex)) {
        if (State->FilledForceSlotCount >= RUNTIME_OPTION_POOL_MAX_OPTION_SLOTS) return false;
        State->ForceSlots[State->FilledForceSlotCount++] = Slot.ForceIndex;
    }
    return true;
}

static Void RTOptionPoolDecodeOptions(UInt64 Serial, RTOptionPoolItemOptionState* State) {
    memset(State, 0, sizeof(*State));
    RTOptionPoolItemOptions Options = { .Serial = Serial };
    for (Int32 Index = 0; Index < RUNTIME_OPTION_POOL_MAX_OPTION_SLOTS; Index++) {
        RTOptionPoolItemOptionSlot Slot = Options.Equipment.Slots[Index];
        if (Slot.IsEpic) {
            State->EpicSlots[State->EpicSlotCount++] = Slot;
        }
        else {
            for (Int32 Offset = 0; Offset < Slot.ForceLevel && State->FilledForceSlotCount < RUNTIME_OPTION_POOL_MAX_OPTION_SLOTS; Offset++) {
                State->ForceSlots[State->FilledForceSlotCount++] = Slot.ForceIndex;
            }
        }
    }
    State->ForceSlotCount = Options.Equipment.SlotCount;
}

static UInt64 RTOptionPoolEncodeOptions(RTOptionPoolItemOptionState State) {
    RTOptionPoolItemOptions Options = { 0 };
    Options.Equipment.SlotCount = (UInt8)MIN(State.ForceSlotCount, 7);
    Int32 NextSlotIndex = 0;
    for (Int32 Index = 0; Index < State.EpicSlotCount; Index++) {
        RTOptionPoolItemOptionSlot Slot = State.EpicSlots[Index];
        if (!Slot.Serial) continue;
        if (NextSlotIndex >= RUNTIME_OPTION_POOL_MAX_OPTION_SLOTS) break;
        Options.Equipment.Slots[NextSlotIndex++].Serial = Slot.Serial;
    }
    for (Int32 Index = 0; Index < State.FilledForceSlotCount; Index++) {
        UInt8 ForceIndex = State.ForceSlots[Index];
        if (NextSlotIndex > 0 && !Options.Equipment.Slots[NextSlotIndex - 1].IsEpic &&
            Options.Equipment.Slots[NextSlotIndex - 1].ForceIndex == ForceIndex) {
            if (Options.Equipment.Slots[NextSlotIndex - 1].ForceLevel < 7) {
                Options.Equipment.Slots[NextSlotIndex - 1].ForceLevel++;
            }
        }
        else if (ForceIndex > 0) {
            if (NextSlotIndex >= RUNTIME_OPTION_POOL_MAX_OPTION_SLOTS) {
                Options.Equipment.ExtraForceIndex = ForceIndex;
                NextSlotIndex++;
            }
            else {
                Options.Equipment.Slots[NextSlotIndex].ForceIndex = ForceIndex;
                Options.Equipment.Slots[NextSlotIndex].ForceLevel = 1;
                NextSlotIndex++;
            }
        }
    }
    return Options.Serial;
}

RTOptionPoolManagerRef RTOptionPoolManagerCreate(Void) {
    return calloc(1, sizeof(struct _RTOptionPoolManager));
}

Bool RTOptionPoolManagerAddPool(RTOptionPoolManagerRef Manager, Int32 PoolIndex) {
    return Manager && PoolIndex > 0 && RTOptionPoolGetOrCreate(Manager, PoolIndex) != NULL;
}

Void RTOptionPoolManagerDestroy(RTOptionPoolManagerRef Manager) {
    if (!Manager) return;
    for (Int32 Index = 0; Index < Manager->Count; Index++) {
        struct _RTOptionPool* Pool = &Manager->Pools[Index];
        free(Pool->ItemLevels.Values);
        free(Pool->EpicLevels.Values);
        free(Pool->ForceSlots.Values);
        free(Pool->ForceOptionSlots.Values);
        for (Int32 Group = 0; Group < Pool->EpicOptions.Count; Group++) free(Pool->EpicOptions.Groups[Group].Options.Values);
        for (Int32 Group = 0; Group < Pool->ForceOptions.Count; Group++) free(Pool->ForceOptions.Groups[Group].Options.Values);
        free(Pool->EpicOptions.Groups);
        free(Pool->ForceOptions.Groups);
    }
    free(Manager->Pools);
    free(Manager);
}

Bool RTOptionPoolManagerAddValue(
    RTOptionPoolManagerRef Manager,
    Int32 PoolIndex,
    Int32 Type,
    Int32 ItemType,
    Int32 Level,
    Int32 Value,
    Float64 Rate
) {
    if (!Manager || PoolIndex < 1 || Type < RUNTIME_OPTION_POOL_VALUE_ITEM_LEVEL ||
        Type > RUNTIME_OPTION_POOL_VALUE_FORCE_OPTION || ItemType < 0 || Level < 0 || Value < 0 ||
        Rate < 0 || Rate > 100) return false;

    struct _RTOptionPool* Pool = RTOptionPoolGetOrCreate(Manager, PoolIndex);
    if (!Pool) return false;
    Int32 ScaledRate = (Int32)MAX(0, MIN((Int64)INT32_MAX, (Int64)(Rate * (Float64)INT32_MAX / 100.0 + 0.5)));

    struct _RTOptionPoolValueList* List = RTOptionPoolValueListForType(Pool, Type);
    if (List) return RTOptionPoolAppendValue(List, Value, ScaledRate);
    struct _RTOptionPoolGroupList* Groups = RTOptionPoolGroupListForType(Pool, Type);
    if (!Groups) return false;
    struct _RTOptionPoolOptionGroup* Group = RTOptionPoolGetOrCreateGroup(Groups, ItemType, Type == RUNTIME_OPTION_POOL_VALUE_EPIC_OPTION ? Level : 0);
    return Group && RTOptionPoolAppendValue(&Group->Options, Value, ScaledRate);
}

Bool RTOptionPoolManagerContains(RTOptionPoolManagerRef Manager, Int32 PoolIndex) {
    if (!Manager || PoolIndex < 1) return false;
    for (Int32 Index = 0; Index < Manager->Count; Index++) {
        if (Manager->Pools[Index].Index == PoolIndex) return true;
    }
    return false;
}

Int32 RTOptionPoolManagerGetPoolCount(RTOptionPoolManagerRef Manager) {
    return Manager ? Manager->Count : 0;
}

Void RTOptionPoolManagerCalculateOptions(
    RTRuntimeRef Runtime,
    RTOptionPoolManagerRef Manager,
    Int32 PoolIndex,
    RTItem* Item,
    UInt64* ItemOptions,
    Int32* Seed
) {
    if (!Runtime || !Manager || !Item || !ItemOptions || !Seed || PoolIndex < 1) return;
    RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, (Int32)Item->ID);
    if (!ItemData) return;

    struct _RTOptionPool* Pool = NULL;
    for (Int32 Index = 0; Index < Manager->Count; Index++) {
        if (Manager->Pools[Index].Index == PoolIndex) {
            Pool = &Manager->Pools[Index];
            break;
        }
    }
    if (!Pool) return;

    struct _RTOptionPoolValue* ItemLevel = RTOptionPoolRollValue(&Pool->ItemLevels, Seed);
    if (ItemLevel) Item->UpgradeLevel = (UInt64)MIN(ItemLevel->Value, 31);

    Int32 EpicOptionCount = RTItemOptionRollCount((Int32)Item->ID, ItemData->ItemType);
    if (EpicOptionCount <= 0) return;

    RTOptionPoolItemOptionState State;
    RTOptionPoolDecodeOptions(*ItemOptions, &State);
    struct _RTOptionPoolValue* ForceSlot = RTOptionPoolRollValue(&Pool->ForceSlots, Seed);
    if (ForceSlot) State.ForceSlotCount = MIN(ForceSlot->Value, 7);

    for (Int32 Index = 0; Index < EpicOptionCount; Index++) {
        struct _RTOptionPoolValue* EpicLevel = RTOptionPoolRollValue(&Pool->EpicLevels, Seed);
        if (!EpicLevel || EpicLevel->Value <= 0) continue;
        struct _RTOptionPoolOptionGroup* Group = RTOptionPoolFindGroup(&Pool->EpicOptions, ItemData->ItemType, EpicLevel->Value);
        struct _RTOptionPoolValue* Option = Group ? RTOptionPoolRollValue(&Group->Options, Seed) : NULL;
        if (!Option || Option->Value <= 0 || Option->Value > 15) continue;
        RTOptionPoolItemOptionSlot Slot = { .ForceIndex = (UInt8)Option->Value, .ForceLevel = (UInt8)MIN(EpicLevel->Value, 7), .IsEpic = 1 };
        RTOptionPoolAppendSlot(&State, Slot);
    }

    struct _RTOptionPoolValue* ForceOptionSlot = RTOptionPoolRollValue(&Pool->ForceOptionSlots, Seed);
    if (ForceOptionSlot && ForceOptionSlot->Value > 0) {
        struct _RTOptionPoolOptionGroup* Group = RTOptionPoolFindGroup(&Pool->ForceOptions, ItemData->ItemType, 0);
        for (Int32 Index = 0; Index < MIN(ForceOptionSlot->Value, 16); Index++) {
            struct _RTOptionPoolValue* Option = Group ? RTOptionPoolRollValue(&Group->Options, Seed) : NULL;
            if (!Option || Option->Value <= 0 || Option->Value > 15) continue;
            RTOptionPoolItemOptionSlot Slot = { .ForceIndex = (UInt8)Option->Value, .ForceLevel = 1, .IsEpic = 0 };
            RTOptionPoolAppendSlot(&State, Slot);
        }
    }

    *ItemOptions = RTOptionPoolEncodeOptions(State);
}
