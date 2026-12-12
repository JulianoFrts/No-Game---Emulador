#pragma once

#include "Base.h"
#include "Item.h"

EXTERN_C_BEGIN

enum {
    RUNTIME_OPTION_POOL_VALUE_ITEM_LEVEL = 1,
    RUNTIME_OPTION_POOL_VALUE_EPIC_LEVEL,
    RUNTIME_OPTION_POOL_VALUE_EPIC_OPTION,
    RUNTIME_OPTION_POOL_VALUE_FORCE_SLOT,
    RUNTIME_OPTION_POOL_VALUE_FORCE_OPTION_SLOT,
    RUNTIME_OPTION_POOL_VALUE_FORCE_OPTION,
};

RTOptionPoolManagerRef RTOptionPoolManagerCreate(Void);
Void RTOptionPoolManagerDestroy(RTOptionPoolManagerRef Manager);
Bool RTOptionPoolManagerAddPool(RTOptionPoolManagerRef Manager, Int32 PoolIndex);
Bool RTOptionPoolManagerAddValue(
    RTOptionPoolManagerRef Manager,
    Int32 PoolIndex,
    Int32 Type,
    Int32 ItemType,
    Int32 Level,
    Int32 Value,
    Float64 Rate
);
Bool RTOptionPoolManagerContains(RTOptionPoolManagerRef Manager, Int32 PoolIndex);
Int32 RTOptionPoolManagerGetPoolCount(RTOptionPoolManagerRef Manager);
Void RTOptionPoolManagerCalculateOptions(
    RTRuntimeRef Runtime,
    RTOptionPoolManagerRef Manager,
    Int32 PoolIndex,
    RTItem* Item,
    UInt64* ItemOptions,
    Int32* Seed
);

EXTERN_C_END
