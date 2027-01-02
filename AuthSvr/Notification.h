#pragma once

#include "Base.h"
#include "Server.h"

EXTERN_C_BEGIN

Void BroadcastWorldList(
    ServerContextRef Server
);

Void BroadcastWorldListToConnection(
    ServerContextRef Server,
    SocketConnectionRef Connection
);

Void AuthSendReturningSession(ServerContextRef Server, SocketConnectionRef Connection);
Void AuthResumeSession(ServerContextRef Server, SocketConnectionRef Connection, Int32 AccountID);
Void AuthRememberReturningAccount(CString IP, Int32 AccountID);
Bool AuthTakeReturningAccount(CString IP, Int32* AccountID);
Void AuthExpireReturningSessions(ServerContextRef Server);

EXTERN_C_END
