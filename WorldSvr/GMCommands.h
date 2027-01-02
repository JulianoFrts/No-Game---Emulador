#pragma once

#include "Base.h"
#include "Context.h"

EXTERN_C_BEGIN

Void GMCommandsRegister(ServerContextRef Server);

/* Conta um pedido na janela de 1 segundo; false = passou de Maximum e deve ser ignorado */
static inline Bool GMRateAllow(Timestamp* Start, UInt32* Count, UInt32 Maximum) {
    Timestamp Now = GetMonotonicMilliseconds();
    if (Now - *Start >= 1000) {
        *Start = Now;
        *Count = 0;
    }
    if (*Count <= Maximum) *Count += 1; /* para em Maximum + 1 */
    return *Count <= Maximum;
}

static inline Bool GMChatIsMuted(ClientContextRef Client) {
    return Client->ChatMutedUntil && GetMonotonicMilliseconds() < Client->ChatMutedUntil;
}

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

/* Usados pelo !invisible / !tp e pelos comandos do proprio cliente (OnGMCommand.c). Quem chama confere se e GM. */
Void GMSetInvisible(
    ServerContextRef Server,
    ClientContextRef Client,
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Bool Enable
);

Void GMTeleportToPlayer(
    ServerContextRef Server,
    SocketRef Socket,
    ClientContextRef Client,
    SocketConnectionRef Connection,
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    const Char* Name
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
