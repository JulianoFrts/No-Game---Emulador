#pragma once
#include "Context.h"
#include <RuntimeLib/Runtime.h>
/* Returns original length and does not change frame or visuals on failure. */
UInt32 ServerRestoreWardrobe(ClientContextRef Client, RTCharacterRef Character,
                             UInt8 *Frame, UInt32 Length, UInt32 Capacity);
