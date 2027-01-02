#pragma once
#include "Server.h"
#include "AuthDBProtocol.h"
Bool AuthRequestSessionEviction(ServerContextRef Server, ClientContextRef Client, SocketConnectionRef LoginConnection,
    Bool CredentialsAccepted, const AUTHDB_DATA_SESSION* OldSession);
