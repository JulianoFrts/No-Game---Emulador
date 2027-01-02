#pragma once

#include "RuntimeLib/Runtime.h"
#include "NetLib/Socket.h"

EXTERN_C_BEGIN

struct _ServerContext;
struct _ClientContext;

Int32 SpecialDungeonGetDailyLimit(Int32 DungeonID);

Void SpecialDungeonOnComplete(
    struct _ServerContext* Server,
    SocketRef Socket,
    SocketConnectionRef Connection,
    struct _ClientContext* Client,
    RTCharacterRef Character,
    RTWorldRef World,
    Int32 ElapsedSeconds
);

EXTERN_C_END
