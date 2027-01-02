#pragma once
#include "Server.h"

EXTERN_C_BEGIN

/* Virtual GM bot living inside the WorldSvr (prototype). Off unless CABAL_BOT=1.
   The bot is a runtime character that is NOT in World->Characters and has no socket:
   its visibility, walking, buffs and chat are sent only by this module, so the
   existing visibility/movement/chat code paths are untouched. */
Void BotPresenceUpdate(ServerContextRef Server);

EXTERN_C_END
