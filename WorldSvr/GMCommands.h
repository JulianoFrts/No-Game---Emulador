#pragma once

#include "Base.h"
#include "Context.h"

EXTERN_C_BEGIN

Void GMCommandsRegister(ServerContextRef Server);

Void GMSendNotice(
    ServerContextRef Server,
    ClientContextRef Client,
    const Char* Text
);

Void GMSendErrorNotice(
    ServerContextRef Server,
    ClientContextRef Client,
    const Char* Text
);

ClientContextRef GMFindLocalClientByName(
    ServerContextRef Server,
    const Char* Name
);

ClientContextRef GMFindLocalClientByDatabaseID(
    ServerContextRef Server,
    Int32 CharacterDatabaseID
);

Bool GMHandleChatCommand(
    ServerContextRef Server,
    SocketRef Socket,
    ClientContextRef Client,
    SocketConnectionRef Connection,
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    const Char* Message,
    UInt16 MessageLength
);

Void GMTriggerPendingDungeonTeleport(
    ServerContextRef Server,
    ClientContextRef Client,
    RTCharacterRef Character
);

Void GMOnWorldCharacterDespawn(
    ServerContextRef Server,
    RTWorldRef World,
    RTCharacterRef DepartingCharacter
);

Void GMUpdate(ServerContextRef Server);

EXTERN_C_END
