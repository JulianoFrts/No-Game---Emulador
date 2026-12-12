#pragma once
#include "Server.h"
Void EditorPresenceStart(ServerContextRef Server);
Bool EditorPresenceAcquire(Int32 CharacterID);
Void EditorPresencePoll(ServerContextRef Server);
Void EditorPresenceStop(Void);
