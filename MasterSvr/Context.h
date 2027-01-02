#pragma once

#include "Base.h"
#include "Config.h"
#include "Constants.h"

EXTERN_C_BEGIN

enum {
    SERVER_FLAGS_AUTH_CONNECTED = 1 << 0,
};

enum {
    CLIENT_FLAGS_WORLD_INITIALIZED = 1 << 0,
};

struct _ServerContext {
#pragma pack(push, 8)
    struct {
        struct _Config ConfigMemory;
        struct _Socket AuthSocketMemory;
        struct _Socket WorldSocketMemory;
    } Memory;
#pragma pack(pop)

    ConfigRef Config;
    SocketRef AuthSocket;
    SocketRef WorldSocket;
    DatabaseRef Database;
    UInt32 Flags;
    Timestamp Timestamp;
    struct _PartyService* Parties;
    Timestamp PartyUpdateTimestamp;
    struct _SessionEviction* Evictions;
    Timestamp WorldListBroadcastTimestamp;
    Timestamp WorldListUpdateTimestamp;

    /* Select Channel switches announced by the source WorldSvr, claimed once by the target WorldSvr */
    struct _ServerCharacterTransfer {
        Int32 AccountID;
        UInt32 ClientVersion;
        Int32 CharacterID;
        UInt8 WorldID;
        UInt8 SourceWorldID;
        Char SessionIP[MAX_ADDRESSIP_LENGTH + 1];
        Char SessionKey[MAX_SESSIONKEY_LENGTH + 1];
        Timestamp ExpirationTimestamp;
        UInt8 GMFlags;
        Bool HasPendingGMTP;
        UInt8 TargetMapWorldID;
        UInt16 TargetX;
        UInt16 TargetY;
        Int32 TargetCharacterDatabaseID;
        Bool HasGMReturn;
        UInt8 GMReturnChannelID;
        UInt8 GMReturnWorldID;
        UInt16 GMReturnX;
        UInt16 GMReturnY;
    } CharacterTransfers[SERVER_MAX_CHARACTER_TRANSFER_COUNT];
    Int32 CharacterTransferCount;

    struct _ServerGMFindQuery {
        Bool Active;
        UInt32 RequestID;
        UInt8 SourceChannelWorldID;
        Int32 GMCharacterDatabaseID;
        Int32 ExpectedResponses;
        Int32 ReceivedResponses;
        Timestamp Deadline;
    } GMFindQueries[32];
};
typedef struct _ServerContext* ServerContextRef;

struct _ClientContext {
    SocketConnectionRef Connection;
    UInt32 Flags;
    struct _WorldSession* Sessions;
    UInt64 LastAnnouncementSequence;

    union {
        struct { 
            UInt8 _;
        } Auth;
        
        struct {
            UInt8 WorldID;
            Char WorldHost[65];
            UInt16 WorldPort;
            UInt32 WorldType;
            UInt16 PlayerCount;
            UInt16 MaxPlayerCount;
            UInt8 MinLevel;
            UInt8 LevelRange;
            UInt8 WarMapID;
            UInt8 Hidden;
        } World;
    };
};
typedef struct _ClientContext* ClientContextRef;

EXTERN_C_END
