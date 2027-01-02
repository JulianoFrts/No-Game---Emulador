#pragma once
#include "Server.h"

EXTERN_C_BEGIN

/* On unless CABAL_CHAT_TABS=0 (S2C 3144 with the chat window tabs, sent after INITIALIZE like the official server). */
Bool ServerChatTabsEnabled(Void);

Void ServerSendChatTabs(
    ServerContextRef Server,
    SocketConnectionRef Connection,
    ClientContextRef Client
);

EXTERN_C_END
