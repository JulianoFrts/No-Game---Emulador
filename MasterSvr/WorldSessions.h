#pragma once
#include "Server.h"
#include "IPCProtocol.h"

Void WorldSessionRemember(ClientContextRef World, Int32 AccountID, CString SessionKey);
Bool WorldSessionForget(ClientContextRef World, Int32 AccountID, CString SessionKey);
Void WorldSessionRelease(ServerContextRef Server, ClientContextRef World);
