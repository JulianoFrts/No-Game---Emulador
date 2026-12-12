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
    Char CharacterName[24];
};
typedef struct _ClientContext* ClientContextRef;

// AuctionDB.c: shared database connection of the AuctionSvr (false when the database is not available)
Bool AuctionConnectionReady(Void);
// AuctionDB.c: runs a query with text parameters, NULL (logged) when it failed; the caller clears the result
Void* AuctionQuery(CString Query, Int32 ParameterCount, const Char* const* Parameters);
// AuctionDB.c: account and name of the character, false when it does not exist
Bool AuctionLoadCharacter(ClientContextRef Client);
// OnAuthenticate.c: S2C 103 with the values of the configuration
Void AuctionSendEnvironment(ServerContextRef Server, SocketRef Socket, SocketConnectionRef Connection);

EXTERN_C_END
