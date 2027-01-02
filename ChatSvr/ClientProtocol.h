#pragma once

#include "Base.h"

EXTERN_C_BEGIN

#pragma pack(push, 1)

enum {
#define C2S_COMMAND(__NAME__, __VALUE__) __NAME__ = __VALUE__,
#include "ClientCommands.h"
};

enum {
#define S2C_COMMAND(__NAME__, __VALUE__) __NAME__ = __VALUE__,
#include "ClientCommands.h"
};

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt8 ServerID;
    UInt8 ChannelID;
    UInt16 Unknown1;
} C2S_DATA_CONNECT;

typedef struct {
    S2C_DATA_SIGNATURE;
    UInt32 XorKey;
    UInt32 AuthKey;
    UInt16 ConnectionID;
    UInt16 XorKeyIndex;
    UInt32 Unknown1;
    UInt32 Unknown2;
} S2C_DATA_CONNECT;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 Unknown1;
} C2S_DATA_AUTHENTICATE;

// Receiver 0x14060e550: Result 0 is success, the value at +0xa is kept by the client
typedef struct {
    S2C_DATA_SIGNATURE;
    UInt32 Unknown1;
    UInt32 SessionKey;
    UInt8 Result;
} S2C_DATA_AUTHENTICATE;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt8 Unknown1;
} C2S_DATA_INITIALIZE;

// Receiver 0x14060e6b4: Result 0 enables the messenger, anything else shows message 0x28b
typedef struct {
    S2C_DATA_SIGNATURE;
    UInt8 Result;
} S2C_DATA_INITIALIZE;

// Sender 0x14029f42b / 0x14017778f: Requests Event Inventory list (length=15)
typedef struct {
    C2S_DATA_SIGNATURE;
    Int32 Unknown1;
    UInt8 Unknown2;
} C2S_DATA_EVENT_INVENTORY;

// Receiver 0x1401769c4: Result bit 0x01 resets list, bit 0x04 clears 0xd4 (event item pending flag). Count is item count.
typedef struct {
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt16 Count;
} S2C_DATA_EVENT_INVENTORY;

// Saldo de Gems (Diamantes). Receptor EP42 0x140885110, na tabela da conexao do Chat (sub_14088AAC4): Result == 1 grava ForceGem em
// dword_1410C5904 (contador da Loja Cash); outro valor mostra a mensagem de erro do resultado. Sem captura oficial (14/11).
typedef struct {
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt32 ForceGem;
} S2C_DATA_FORCE_GEM;

// Messenger list requests: header only (length=10). The official server answers each with the
// same command; the lengths below come from the official capture (empty lists here).
typedef struct {
    C2S_DATA_SIGNATURE;
} C2S_DATA_MESSENGER_REQUEST;

typedef struct { S2C_DATA_SIGNATURE; UInt8 Data[21]; } S2C_DATA_MESSENGER_GROUPS;     // length=27
typedef struct { S2C_DATA_SIGNATURE; UInt8 Slot; UInt8 Next; UInt8 Data[108]; } S2C_DATA_MESSENGER_SLOTS; // length=116, sent twice
typedef struct { S2C_DATA_SIGNATURE; UInt8 Data[6]; } S2C_DATA_MESSENGER_LIST_2005; // length=12 (empty list: 01 00 00 00 00 count; 202-byte mail records follow)
typedef struct { S2C_DATA_SIGNATURE; UInt8 Data[6]; } S2C_DATA_MESSENGER_LIST_2006; // length=12 (empty list; 158-byte sent-mail records follow)
typedef struct { C2S_DATA_SIGNATURE; UInt32 LastMailID; } C2S_DATA_MAIL_NEW;    // length=14
typedef struct { S2C_DATA_SIGNATURE; UInt8 Data[6]; } S2C_DATA_MAIL_NEW;        // new mails only, same layout as 2005
typedef struct { S2C_DATA_SIGNATURE; UInt8 Data[10]; } S2C_DATA_MESSENGER_LIST_2019;  // length=16

typedef struct { S2C_DATA_SIGNATURE; } S2C_DATA_MESSENGER_404;                  // length=6
typedef struct { S2C_DATA_SIGNATURE; UInt8 Data[10]; } S2C_DATA_MESSENGER_462;   // length=16 (empty)
typedef struct { S2C_DATA_SIGNATURE; UInt8 Data[2]; } S2C_DATA_MESSENGER_2009;   // length=8
typedef struct { C2S_DATA_SIGNATURE; UInt8 Data[8]; } C2S_DATA_MESSENGER_2016;   // length=18
typedef struct { S2C_DATA_SIGNATURE; UInt8 Data[16]; } S2C_DATA_MESSENGER_2016;  // length=22: request body echoed + 8 zeros
typedef struct { S2C_DATA_SIGNATURE; UInt8 Data[93]; } S2C_DATA_MESSENGER_2055;  // length=99
typedef struct { S2C_DATA_SIGNATURE; UInt8 Data[20]; } S2C_DATA_MESSENGER_2076;  // length=26


// Chat message (whisper): request and delivery share the same shape, see OnWhisper.c
typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 Unknown1;
    UInt16 Type;
    UInt16 PayloadLength;
    UInt8 Data[0];
} C2S_DATA_WHISPER;

typedef struct {
    S2C_DATA_SIGNATURE;
    UInt32 SenderIndex;
    UInt32 Flags;
    UInt8 Unknown1;
    UInt8 Kind;
    UInt16 PayloadLength;
    UInt8 Data[0];
} S2C_DATA_WHISPER;

// Add friend request (C2S 2017) and its result (S2C 2018, receiver 0x140879b80), see OnFriend.c
typedef struct {
    C2S_DATA_SIGNATURE;
    UInt16 NameLength;
    Char Name[16];
} C2S_DATA_FRIEND_ADD;

typedef struct {
    S2C_DATA_SIGNATURE;
    UInt8 Result;
} S2C_DATA_FRIEND_RESULT;

// Answer to a friend request (C2S 2020, captured: Action 1 = accept, Kind 4) and the replies (S2C 2020 and S2C 2016), see OnFriend.c
typedef struct {
    C2S_DATA_SIGNATURE;
    UInt8 Action;
    UInt8 Kind;
    UInt8 Unknown1;
    UInt32 CharacterIndex;
} C2S_DATA_FRIEND_RESPOND;

typedef struct {
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt8 Kind;
    UInt8 Unknown1;
    UInt8 Unknown2;
    UInt32 CharacterIndex;
} S2C_DATA_FRIEND_RESPONSE;

typedef struct {
    S2C_DATA_SIGNATURE;
    UInt32 Unknown1;
    UInt32 CharacterIndex;
    UInt8 Unknown2[8];
} S2C_DATA_FRIEND_ADDED;

// Remove friend (C2S 471): the character index of the friend
typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 CharacterIndex;
} C2S_DATA_FRIEND_REMOVE;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 GuildID;
    UInt32 Reserved1;
} C2S_DATA_GUILD_INFO;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 GuildID;
    UInt32 Reserved1;
} C2S_DATA_GUILD_MEMBERS;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 GuildID;
    UInt32 Reserved1;
} C2S_DATA_GUILD_GROUPS;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
} C2S_DATA_GUILD_2044;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
} C2S_DATA_GUILD_CHANGE_STATE;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt16 DataLen;
    UInt16 TargetNameLen;
    Char TargetName[0];
} C2S_DATA_GUILD_INVITE;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 GuildID;
    UInt32 InviterCharIdx;
    UInt8 Accepted;
} C2S_DATA_GUILD_ANSWER_INVITE;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 TargetCharIdx;
} C2S_DATA_GUILD_KICK_OR_LEAVE;

typedef struct {
    C2S_DATA_SIGNATURE;
    Char Introduce[241];
    Char Notice[241];
    Char Url[81];
} C2S_DATA_GUILD_SET_NOTICE;

typedef struct {
    C2S_DATA_SIGNATURE;
} C2S_DATA_GUILD_DISBAND;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 Permissions;
    UInt16 DataLen;
    UInt16 NameLen;
    Char Name[0];
} C2S_DATA_GUILD_CREATE_GROUP;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 GroupIdx;
} C2S_DATA_GUILD_DELETE_GROUP;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 GroupIdx;
    UInt8 ChangeFlag;
    UInt32 NewPerm;
    UInt32 CurPerm;
    UInt16 DataLen;
    UInt8 Data[0];
} C2S_DATA_GUILD_EDIT_GROUP;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 TargetCharIdx;
    UInt32 FromGroupIdx;
    UInt32 ToGroupIdx;
    UInt32 Extra;
} C2S_DATA_GUILD_CHANGE_MEMBER_GROUP;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 TargetCharIdx;
} C2S_DATA_GUILD_TRANSFER_MASTER;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 GuildID;
    UInt8 SeeOnlyOnline;
} C2S_DATA_GUILD_MEMBERVIEW_SET;

typedef struct {
    C2S_DATA_SIGNATURE;
} C2S_DATA_GUILD_REPRESENTATIVE_SET;

typedef struct {
    C2S_DATA_SIGNATURE;
} C2S_DATA_GUILD_TREASURE_GRADE_INFO;

typedef struct {
    C2S_DATA_SIGNATURE;
} C2S_DATA_GUILD_CANDIDATE_LIST;

// S2C 2023 record, read by the EP42 receiver 0x1408813CC (8 byte header: u16 count; records every 370 bytes).
// Offsets marked "confirmed" follow the receiver copy and the values seen on screen; the others are inferred.
typedef struct {
    UInt32 GuildID;             // 0..3     -> entry +136
    UInt32 CharacterIndex;      // 4..7     -> entry +0, key sent back in C2S 2025 (confirmed)
    Char CharacterName[17];     // 8..24    (confirmed on screen)
    UInt32 Style;               // 25..28   -> entry +4/+8 (confirmed on screen)
    UInt8 Nation;               // 29
    UInt8 Gender;               // 30
    UInt32 Unknown31;           // 31..34   -> entry +28
    UInt32 Unknown35;           // 35..38   -> entry +24
    UInt32 Unknown39;           // 39..42   -> entry +20
    UInt64 ApplyTime;           // 43..50   -> entry +32 (date column)
    UInt8 Level;                // 51       -> entry +40 (inferred)
    UInt32 AttackPower;         // 52..55   -> entry +80 (confirmed on screen)
    UInt32 DefensePower;        // 56..59   -> entry +84 (confirmed on screen)
    UInt8 Concern;              // 60
    UInt8 ActivityTime;         // 61
    Char Message[241];          // 62..302  (same size as the C2S 2024 message)
    UInt64 GuildApplyTime;      // 303..310 -> entry +128
    UInt32 GuildLevel;          // 311..314 -> entry +140
    UInt8 GuildNation;          // 315      -> entry +144
    UInt32 GuildMemberCount;    // 316..319 -> entry +148
    Char GuildName[21];         // 320..340
    Char MasterName[17];        // 341..357
    UInt32 GuildMemberCapacity; // 358..361 -> entry +216
    UInt64 GuildCreatedAt;      // 362..369 -> entry +224
} S2C_DATA_GUILD_CANDIDATE_RECORD; // 370 bytes
_Static_assert(sizeof(S2C_DATA_GUILD_CANDIDATE_RECORD) == 370, "S2C 2023 record size");

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 GuildID;
    UInt32 Concern;
    UInt32 ActivityTime;
    Char Message[240];
} C2S_DATA_GUILD_JOIN_REQUEST;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 CandidateCharID;
    UInt8 Accept;
} C2S_DATA_GUILD_JOIN_RESPONSE;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 GuildID;
} C2S_DATA_GUILD_JOIN_CANCEL;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 Concern;
    UInt32 ActivityTime;
    UInt32 GuildLevLow;
    UInt32 GuildLevHigh;
    UInt32 RegLevelLimitLow;
    UInt32 RegLevelLimitHigh;
    UInt32 OrderType;
    UInt32 MasterGroupType;
} C2S_DATA_GUILD_SEARCH_USING_COND;

typedef struct {
    C2S_DATA_SIGNATURE;
    Char NameWord[21];
    UInt8 MasterGroupType;
} C2S_DATA_GUILD_SEARCH_USING_NAME;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 GuildID;
    UInt32 MasterCharIdx;
} C2S_DATA_GUILD_SEARCH_DETAILINFO;

typedef struct {
    C2S_DATA_SIGNATURE;
} C2S_DATA_GUILD_DUNGEON_LIST;

typedef struct {
    C2S_DATA_SIGNATURE;
} C2S_DATA_GUILD_MEMBER_MEMO_GET;

typedef struct {
    C2S_DATA_SIGNATURE;
    UInt32 TargetCharIdx;
    Char Memo[64];
} C2S_DATA_GUILD_MEMBER_MEMO_SET;

// S2C 2028 record, read by the EP42 receiver 0x140884A28 (9 byte header: u8 result, u16 count; records every 63 bytes).
typedef struct {
    UInt32 GuildID;             // 0..3   -> entry +0
    UInt32 Unknown4;            // 4..7   -> entry +60 (meaning not confirmed)
    UInt32 Ranking;             // 8..11  -> entry +8
    UInt8 Nation;               // 12     -> entry +4
    UInt32 Level;               // 13..16 -> entry +12
    Char GuildName[21];         // 17..37
    Char MasterName[17];        // 38..54
    UInt64 CreatedDate;         // 55..62 -> entry +120
} S2C_DATA_GUILD_SEARCH_RECORD; // 63 bytes
_Static_assert(sizeof(S2C_DATA_GUILD_SEARCH_RECORD) == 63, "S2C 2028 record size");

#pragma pack(pop)

EXTERN_C_END
