#pragma once

#include "Base.h"
#include "Item.h"

EXTERN_C_BEGIN

Bool RTForceCoreAddSlotOption(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 ItemSlotIndex,
    Int32 CatalystSlotIndex,
    Int32 OptionScrollSlotIndex,
    Int32 ProtecterSlotIndex,
    UInt8 ForceCoreCount,
    const Int32* ForceCoreSlotIndices,
    Int32* Seed,
    UInt64* OutItemOptions,
    UInt8* OutScrollProtected
);

EXTERN_C_END
