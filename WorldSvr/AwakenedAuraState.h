#pragma once

#include "Base.h"
#include "Context.h"
#include "RuntimeLib/Runtime.h"
#include "RuntimeLib/AwakenedAura.h"

EXTERN_C_BEGIN

Bool AwakenedAuraStateLoad(Int32 CharacterID, struct _RTCharacterAwakenedAuraInfo* Info);
Bool AwakenedAuraStateSave(Int32 CharacterID, const struct _RTCharacterAwakenedAuraInfo* Info);
UInt32 AwakenedAuraWriteInitialize(
    const struct _RTCharacterAwakenedAuraInfo* Info,
    UInt8* Frame,
    UInt32 Length,
    UInt32 Capacity
);
Void AwakenedAuraUpdateProgress(
    ServerContextRef Server,
    ClientContextRef Client,
    RTCharacterRef Character,
    Timestamp Now,
    Bool ForceSync
);
Void AwakenedAuraOnExit(ClientContextRef Client, RTCharacterRef Character, Timestamp Now);
Void AwakenedAuraHandleReset(
    ServerContextRef Server,
    SocketConnectionRef Connection,
    ClientContextRef Client,
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 Category
);

EXTERN_C_END
