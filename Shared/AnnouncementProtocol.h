#pragma once

#include <NetLib/NetLib.h>
#include <string.h>

#define ANNOUNCEMENT_TEXT_MAX 999
#define ANNOUNCEMENT_WAR_CHANNEL 0x0008u

enum {
    ANNOUNCEMENT_MEGAPHONE,
    ANNOUNCEMENT_BRINGER,
    ANNOUNCEMENT_GUARDIAN,
    ANNOUNCEMENT_GM_SHOUT = 4,
};

enum {
    ANNOUNCEMENT_SCOPE_NORMAL,
    ANNOUNCEMENT_SCOPE_NATION,
    ANNOUNCEMENT_SCOPE_WAR,
    ANNOUNCEMENT_SCOPE_GLOBAL,
};

#pragma pack(push, 1)
typedef struct {
    IPC_DATA_SIGNATURE;
    UInt64 Sequence;
    UInt32 CharacterIndex;
    UInt8 Type;
    UInt8 Scope;
    UInt8 Nation;
    UInt8 SourceChannel;
    UInt8 NameLength;
    UInt16 TextLength;
    UInt8 Data[0];
} IPC_DATA_WORLD_ANNOUNCEMENT;
#pragma pack(pop)

static inline Bool AnnouncementCanReceive(
    UInt8 Scope, UInt8 Nation, UInt8 SourceChannel, UInt32 RecipientChannelType,
    UInt8 RecipientChannel, UInt8 RecipientNation
) {
    Bool WarChannel = (RecipientChannelType & ANNOUNCEMENT_WAR_CHANNEL) != 0;
    switch (Scope) {
    case ANNOUNCEMENT_SCOPE_NORMAL:
        return !WarChannel;
    case ANNOUNCEMENT_SCOPE_NATION:
        return !WarChannel && Nation == RecipientNation;
    case ANNOUNCEMENT_SCOPE_WAR:
        return WarChannel && SourceChannel == RecipientChannel && Nation == RecipientNation;
    case ANNOUNCEMENT_SCOPE_GLOBAL:
        return true;
    default:
        return false;
    }
}

static inline Bool AnnouncementPacketValid(const IPC_DATA_WORLD_ANNOUNCEMENT* Packet, UInt8 MaxNameLength) {
    if (!Packet || Packet->Signature.Length < sizeof(*Packet)) return false;
    if (!Packet->Sequence || !Packet->CharacterIndex || !Packet->SourceChannel ||
        !Packet->NameLength || Packet->NameLength > MaxNameLength || !Packet->TextLength ||
        Packet->TextLength > ANNOUNCEMENT_TEXT_MAX ||
        Packet->Signature.Length != sizeof(*Packet) + Packet->NameLength + Packet->TextLength) return false;
    if (Packet->Type == ANNOUNCEMENT_GM_SHOUT) return Packet->Scope == ANNOUNCEMENT_SCOPE_GLOBAL && Packet->Nation == 3;
    if (Packet->Type > ANNOUNCEMENT_GUARDIAN || Packet->Scope > ANNOUNCEMENT_SCOPE_WAR) return false;
    if (Packet->Scope != ANNOUNCEMENT_SCOPE_NORMAL && (Packet->Nation < 1 || Packet->Nation > 2)) return false;
    if (Packet->Type == ANNOUNCEMENT_MEGAPHONE && Packet->Scope == ANNOUNCEMENT_SCOPE_WAR) return false;
    if (Packet->Type != ANNOUNCEMENT_MEGAPHONE && Packet->Scope == ANNOUNCEMENT_SCOPE_NATION) return false;
    return true;
}
