#pragma once

#include "ClientProtocol.h"
#include "Server.h"
#include "AnnouncementProtocol.h"

static inline UInt16 AnnouncementReadText(const UInt8* Data, UInt16 Size, Bool Shout, Bool AllowColors, UInt8* Text) {
    if (Size < 2) return 0;
    UInt16 Length;
    memcpy(&Length, Data, sizeof(Length));
    if (Length == 0 || Length > Size - 2) return 0;
    Data += 2;

    /* The normal EP42 shout encodes its nation and coordinates before the text. */
    if (Shout && Length >= 5 && Data[0] == 0xfe && Data[1] == 0xfe) {
        Data += 5;
        Length -= 5;
    }
    if (Length == 0 || Length > ANNOUNCEMENT_TEXT_MAX) return 0;
    Bool HasText = false;
    Bool ColorOpen = false;
    for (UInt16 Index = 0; Index < Length; Index++) {
        UInt8 Byte = Data[Index];
        if (Byte < 0x20 || Byte == 0x7f) return 0;
        if (Byte == '$') {
            UInt16 End = Index + 1;
            UInt16 Color = 0;
            while (End < Length && End - Index <= 3 && Data[End] >= '0' && Data[End] <= '9') {
                Color = Color * 10 + Data[End] - '0';
                End++;
            }
            if (End > Index + 1 && End < Length && Data[End] == '#' && Color <= 255) {
                if (!AllowColors) return 0;
                ColorOpen = true;
                Index = End;
                continue;
            }
            if (ColorOpen && End == Index + 1) {
                ColorOpen = false;
                continue;
            }
            ColorOpen = false;
            HasText = true;
            continue;
        }
        if (Byte != ' ') HasText = true;
    }
    if (!HasText) return 0;
    memcpy(Text, Data, Length);
    return Length;
}

UInt32 AnnouncementSendMegaphone(ServerContextRef Server, ClientContextRef Client,
    RTRuntimeRef Runtime, RTCharacterRef Character, UInt16 SlotIndex, const UInt8* Payload,
    UInt16 PayloadLength, Bool Shout);

Bool AnnouncementTryRoleShout(ServerContextRef Server, ClientContextRef Client,
    RTCharacterRef Character, const UInt8* Payload, UInt16 PayloadLength, Bool Shout, UInt32 RequestedType);

Bool AnnouncementQueueGMShout(ServerContextRef Server, ClientContextRef Client,
    RTCharacterRef Character, const UInt8* Payload, UInt16 PayloadLength);
