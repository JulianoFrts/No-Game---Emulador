#pragma once
#include "ClientProtocol.h"

/* Version 681 sender 0x14090ace8 inserts an unknown byte before SlotIndex.
 * Normalize only the wire representation; retain account and style checks. */
static inline Bool Ep42NormalizeCreateCharacter(const UInt8 *Source, UInt32 Length, UInt8 *Destination) {
    if (Length < 19) return false;
    UInt8 NameLength = Source[18];
    if (NameLength < MIN_CHARACTER_NAME_LENGTH || NameLength > MAX_CHARACTER_NAME_LENGTH ||
        Length < 19U + NameLength) return false;
    memcpy(Destination, Source, 16);
    Destination[16] = Source[17];
    Destination[17] = NameLength;
    memcpy(Destination + 18, Source + 19, NameLength);
    ((C2S_DATA_CREATE_CHARACTER *)Destination)->Signature.Length = 18 + NameLength;
    return true;
}

static inline Bool Ep42CreateAuraAllowed(UInt32 Version, UInt32 AuraCode) {
    /* Native 681 creation defaults observed: 0x0c004015 and 0x0c834615. */
    return AuraCode == 0 || (Version == 681 && AuraCode == 1);
}
