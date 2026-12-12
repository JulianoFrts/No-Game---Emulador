#pragma once

#include "Base.h"
#include "Context.h"
#include "RuntimeLib/AnimaMastery.h"

EXTERN_C_BEGIN

Bool AnimaMasteryStateLoad(Int32 AccountID, struct _RTCharacterAnimaMasteryInfo* Info);
Bool AnimaMasteryStateSave(Int32 AccountID, const struct _RTCharacterAnimaMasteryInfo* Info);

/* Writes EP42 Anima Mastery data into S2C 142 (INITIALIZE) at the post-Wardrobe cursor. */
UInt32 AnimaMasteryWriteInitialize(
    const struct _RTCharacterAnimaMasteryInfo* Info,
    UInt8* Frame,
    UInt32 Length,
    UInt32 Capacity
);

Void AnimaMasteryHandleForceGemService(
    ServerContextRef Server,
    SocketConnectionRef Connection,
    ClientContextRef Client,
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 Action,
    const UInt8* Data,
    UInt32 DataLength
);

EXTERN_C_END
