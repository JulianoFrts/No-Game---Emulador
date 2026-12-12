#pragma once

#include "Base.h"
#include "Config.h"
#include "Constants.h"

EXTERN_C_BEGIN

enum {
    CLIENT_FLAGS_CONNECTED = 1 << 0,
    CLIENT_FLAGS_AUTHENTICATED = 1 << 1,
};

struct _ServerContext {
#pragma pack(push, 8)
    struct {
        struct _Config ConfigMemory;
        struct _Socket ClientSocketMemory;
    } Memory;
#pragma pack(pop)

    ConfigRef Config;
    SocketRef ClientSocket;
    UInt32 Flags;
    Timestamp Timestamp;
};
typedef struct _ServerContext* ServerContextRef;

struct _ClientContext {
    SocketConnectionRef Connection;
    UInt32 Flags;
    UInt32 AuthKey;
    UInt32 CharacterIndex;
    Int32 CharacterID;
    Int32 AccountID;
    Timestamp AuthenticatedAt;
    UInt32 GuildID;
    UInt8 ServerID;
    UInt8 ChannelID;
    UInt8 WorldID;
    Bool GuildRosterRequested;
    Bool GuildCandidatesRequested;
    UInt32 GuildRosterReserved1;
    Char CharacterName[24];
    Bool MailTracked;
    Int64 MailSignature;
    Bool EventTracked;
    Int64 EventSignature;
    Bool GemTracked;
    Int64 GemBalance;
};
typedef struct _ClientContext* ClientContextRef;

// OnMail.c: pushes the received list again when the character's inbox changed (delete, new mail)
Void MailPushUpdates(ServerContextRef Server);
// OnMail.c: opens the shared database connection of the ChatSvr (returns false when the database is not available)
Bool MailConnectionReady(Void);
// OnEventInventory.c: sends the event inventory list (S2C 2080) and returns its signature (count and highest id of the live items)
Int64 EventInventorySignature(UInt32 CharacterID);
Void EventInventorySendList(ClientContextRef Client, SocketRef Socket, SocketConnectionRef Connection);
// OnForceGem.c: account Gems balance of the character (editor_account_balances.force_gems), -1 when it cannot be read
Int64 ForceGemBalance(UInt32 CharacterID);
// OnForceGem.c: sends S2C 2068 with the balance (the WorldSvr connection does not carry it: the client handles 2068 on the Chat connection)
Void ForceGemSend(SocketRef Socket, SocketConnectionRef Connection, Int64 Balance);
// OnForceGem.c: every 250 ms, pushes S2C 2068 to the clients whose account Gems changed
Void ForceGemPushUpdates(ServerContextRef Server);
// OnGuild.c: notifies online guild members when a member connects or disconnects (S2C 410)
Void GuildBroadcastMemberPresence(ServerContextRef Server, ClientContextRef Client, UInt8 Presence);
// OnGuild.c: pushes S2C 502 to online members when the database announces a guild points/level change (NOTIFY guild_changed)
Void GuildPushUpdates(ServerContextRef Server);
// OnGuild.c: sends S2C 2028 with every guild by ranking (Search tab)
Void GuildSendSearchList(SocketRef Socket, SocketConnectionRef Connection);
// OnGuild.c: sends S2C 2076 with the guild treasure weekly ranking
Void GuildSendTreasureWeeklyRank(ClientContextRef Client, SocketRef Socket, SocketConnectionRef Connection);

EXTERN_C_END
