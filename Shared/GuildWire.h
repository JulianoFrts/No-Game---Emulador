#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    GUILD_STATE_FLAG_PRESENCE     = 0x0001,
    GUILD_STATE_FLAG_CHANNEL      = 0x0002,
    GUILD_STATE_FLAG_WORLD        = 0x0004,
    GUILD_STATE_FLAG_LEVEL        = 0x0008,
    GUILD_STATE_FLAG_CHATID       = 0x0010,
    GUILD_STATE_FLAG_NATION       = 0x0020,
    GUILD_STATE_FLAG_DUNGEON      = 0x0040,
    GUILD_STATE_FLAG_CHFLAGS      = 0x0080,
    GUILD_STATE_FLAG_OVERLORD     = 0x0200,
    GUILD_STATE_FLAG_MYTH_REBIRTH = 0x0400,
    GUILD_STATE_FLAG_MYTH_HOLY    = 0x0800,
    GUILD_STATE_FLAG_MYTH_LEVEL   = 0x1000,
};

typedef struct _GuildMemberWireInfo {
    uint32_t CharacterIndex;
    uint8_t Presence;
    uint32_t ChatID;
    uint8_t ServerID;
    uint8_t ChannelID;
    uint16_t ChannelFlags;
    uint8_t WorldID;
    uint16_t DungeonIndex;
    uint32_t RawStyle;
    uint8_t Nation;
    uint8_t BasicLevel;
    uint8_t OverlordLevel;
    uint32_t MythRebirthCount;
    uint32_t MythHolyPower;
    uint32_t MythLevel;
    uint32_t GroupIndex;
    uint8_t SeeOnlyOnline;
    uint64_t LogoutTime;
    const char* Name;
} GuildMemberWireInfo;

/* EP42 client (0x1405E2320): a member counts as online unless its state is 2 or 6, and a member whose packed nation is 3 (GM)
   is always forced to state 2. */
enum {
    GUILD_PRESENCE_ONLINE = 1,
    GUILD_PRESENCE_OFFLINE = 2,
    GUILD_NATION_GM = 3,
};

/* GMs are shown as neutral so the client does not hide them as offline in the guild window. */
static inline uint8_t GuildDisplayNation(uint8_t Nation) {
    return Nation == GUILD_NATION_GM ? 0 : Nation;
}

/* Guild points credited for one AP gain are capped ([Guild] MaxPointsPerAPGain). */
static inline uint32_t GuildCapMonsterAP(uint32_t APCount, uint32_t MaxPerGain) {
    return MaxPerGain > 0 && APCount > MaxPerGain ? MaxPerGain : APCount;
}

static inline uint32_t GuildPackMemberStyle(uint32_t RawStyle, uint8_t Nation) {
    uint32_t BattleStyleLow = (RawStyle >> 24) & 0x7U;
    uint32_t ExtendedBattleStyle = (RawStyle >> 15) & 0x1U;
    uint32_t BattleRank = (RawStyle >> 27) & 0x1FU;
    uint32_t Nation3 = (uint32_t)(GuildDisplayNation(Nation) & 0x7U);
    return BattleStyleLow | (Nation3 << 3) | (BattleRank << 6) | (ExtendedBattleStyle << 11);
}

enum { GUILD_EXINFO_502_LENGTH = 63 };

/* Official EP42 S2C 502 (capture 20261124-134726) is 63 bytes; the server also pushes it unrequested when guild points change. */
static inline size_t GuildWriteExInfo502(
    uint8_t Out[GUILD_EXINFO_502_LENGTH],
    uint32_t GuildID,
    uint32_t Level,
    uint8_t WarehouseLocked,
    uint32_t MemberCapacity,
    uint32_t CurrentGuildPoints,
    uint32_t NextLevelGuildPoints,
    uint8_t WarehouseTabs,
    uint64_t WarehouseAlz,
    uint32_t TreasureInfo,
    uint64_t CreatedAtUnix
) {
    uint16_t Magic = 0xb7e2;
    uint16_t Length = GUILD_EXINFO_502_LENGTH;
    uint16_t Command = 502;
    memset(Out, 0, GUILD_EXINFO_502_LENGTH);
    memcpy(Out + 0x00, &Magic, 2);
    memcpy(Out + 0x02, &Length, 2);
    memcpy(Out + 0x04, &Command, 2);
    memcpy(Out + 0x06, &GuildID, 4);
    memcpy(Out + 0x0a, &Level, 4);
    Out[0x0e] = WarehouseLocked;
    memcpy(Out + 0x0f, &MemberCapacity, 4);
    memcpy(Out + 0x13, &CurrentGuildPoints, 4);
    Out[0x17] = 0;
    memcpy(Out + 0x18, &NextLevelGuildPoints, 4);
    Out[0x1c] = WarehouseTabs;
    memcpy(Out + 0x1d, &WarehouseAlz, 8);
    memset(Out + 0x25, 0, 4);
    memcpy(Out + 0x29, &TreasureInfo, 4);
    memset(Out + 0x2d, 0, 2);
    memcpy(Out + 0x2f, &CreatedAtUnix, 8);
    return GUILD_EXINFO_502_LENGTH;
}

static inline size_t GuildWriteMemberEntry417(
    uint8_t* Out,
    size_t Capacity,
    const GuildMemberWireInfo* Info
) {
    if (!Out || !Info) return 0;
    size_t RawNameLen = Info->Name ? strlen(Info->Name) : 0;
    if (RawNameLen > UINT16_MAX) return 0;
    uint16_t NameLen = (uint16_t)RawNameLen;
    size_t EntryLen = 59U + (size_t)NameLen;
    if (Capacity < EntryLen) return 0;

    uint32_t PackedStyle = GuildPackMemberStyle(Info->RawStyle, Info->Nation);
    memset(Out, 0, EntryLen);
    memcpy(Out + 0x00, &Info->CharacterIndex, 4);
    Out[0x04] = Info->Presence;
    memcpy(Out + 0x05, &Info->ChatID, 4);
    Out[0x09] = Info->ServerID;
    Out[0x0a] = Info->ChannelID;
    memcpy(Out + 0x0b, &Info->ChannelFlags, 2);
    Out[0x0d] = Info->WorldID;
    memcpy(Out + 0x0e, &Info->DungeonIndex, 2);
    memcpy(Out + 0x10, &PackedStyle, 4);
    Out[0x14] = Info->BasicLevel;
    Out[0x15] = Info->OverlordLevel;
    memcpy(Out + 0x16, &Info->MythRebirthCount, 4);
    memcpy(Out + 0x1a, &Info->MythHolyPower, 4);
    memcpy(Out + 0x1e, &Info->MythLevel, 4);
    memcpy(Out + 0x22, &Info->GroupIndex, 4);
    Out[0x26] = Info->SeeOnlyOnline;
    memcpy(Out + 0x27, &Info->LogoutTime, 8);
    memcpy(Out + 0x39, &NameLen, 2);
    if (NameLen > 0) memcpy(Out + 0x3b, Info->Name, NameLen);
    return EntryLen;
}

static inline size_t GuildWriteMemberJoined425(
    uint8_t* Out,
    size_t Capacity,
    uint32_t GuildID,
    const GuildMemberWireInfo* Info
) {
    if (!Out || !Info) return 0;
    size_t RawNameLen = Info->Name ? strlen(Info->Name) : 0;
    if (RawNameLen > UINT16_MAX - 2) return 0;
    uint16_t NameLen = (uint16_t)RawNameLen;
    size_t TotalLen = 57U + (size_t)NameLen;
    if (TotalLen > UINT16_MAX || Capacity < TotalLen) return 0;

    uint16_t Magic = 0xb7e2;
    uint16_t Length = (uint16_t)TotalLen;
    uint16_t Command = 425;
    uint32_t PackedStyle = GuildPackMemberStyle(Info->RawStyle, Info->Nation);
    uint16_t OutDataLen = (uint16_t)(2U + NameLen);

    memset(Out, 0, TotalLen);
    memcpy(Out + 0x00, &Magic, 2);
    memcpy(Out + 0x02, &Length, 2);
    memcpy(Out + 0x04, &Command, 2);
    memcpy(Out + 0x06, &Info->CharacterIndex, 4);
    memcpy(Out + 0x0a, &GuildID, 4);
    memcpy(Out + 0x0e, &Info->GroupIndex, 4);
    memcpy(Out + 0x12, &Info->ChatID, 4);
    Out[0x16] = Info->ServerID;
    Out[0x17] = Info->ChannelID;
    Out[0x18] = Info->WorldID;
    memcpy(Out + 0x19, &PackedStyle, 4);
    Out[0x1d] = Info->BasicLevel;
    Out[0x1e] = Info->OverlordLevel;
    memcpy(Out + 0x1f, &Info->MythRebirthCount, 4);
    memcpy(Out + 0x23, &Info->MythHolyPower, 4);
    memcpy(Out + 0x27, &Info->MythLevel, 4);
    Out[0x34] = Info->Presence;
    memcpy(Out + 0x35, &OutDataLen, 2);
    memcpy(Out + 0x37, &NameLen, 2);
    if (NameLen > 0) memcpy(Out + 0x39, Info->Name, NameLen);
    return TotalLen;
}

static inline size_t GuildWriteChangeState410(
    uint8_t Out[49],
    uint32_t ChatID,
    uint16_t ChangeFlags,
    uint32_t CharacterIndex,
    uint8_t Presence,
    uint8_t Channel,
    uint8_t World,
    uint8_t ChFlag1,
    uint8_t ChFlag2,
    uint16_t DungeonIdx,
    uint8_t DungeonFlag,
    uint8_t BasicLevel,
    uint8_t Nation,
    uint8_t OverlordLevel,
    uint32_t MythRebirthCount,
    uint32_t MythHolyPower,
    uint32_t MythLevel
) {
    uint16_t Magic = 0xb7e2;
    uint16_t Length = 49;
    uint16_t Command = 410;
    memset(Out, 0, 49);
    memcpy(Out + 0x00, &Magic, 2);
    memcpy(Out + 0x02, &Length, 2);
    memcpy(Out + 0x04, &Command, 2);
    memcpy(Out + 0x06, &ChatID, 4);
    memcpy(Out + 0x0a, &ChangeFlags, 2);
    memcpy(Out + 0x0c, &CharacterIndex, 4);
    Out[0x10] = Presence;
    Out[0x11] = Channel;
    Out[0x12] = World;
    Out[0x13] = ChFlag1;
    Out[0x14] = ChFlag2;
    memcpy(Out + 0x15, &DungeonIdx, 2);
    Out[0x17] = DungeonFlag;
    Out[0x18] = BasicLevel;
    Out[0x19] = GuildDisplayNation(Nation);
    Out[0x1b] = OverlordLevel;
    memcpy(Out + 0x1c, &MythRebirthCount, 4);
    memcpy(Out + 0x20, &MythHolyPower, 4);
    memcpy(Out + 0x24, &MythLevel, 4);
    return 49;
}
