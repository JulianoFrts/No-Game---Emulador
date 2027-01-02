#pragma once

#include "Base.h"
#include "Server.h"

EXTERN_C_BEGIN

Void BroadcastWorldList(
    ServerContextRef Server
);

Void BroadcastAuthSessionReset(
    ServerContextRef Server
);

EXTERN_C_END
