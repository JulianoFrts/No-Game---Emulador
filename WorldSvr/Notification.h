#pragma once

#include "Base.h"
#include "Server.h"

EXTERN_C_BEGIN

Void ServerPartyMemberOffline(ServerContextRef Server, ClientContextRef Client);
Void ServerPartyResync(ServerContextRef Server);

Void BroadcastUserList(
    ServerContextRef Server
);

Void ServerUpdateCharacterView(
    ServerContextRef Server,
    ClientContextRef Client
);

Void ServerBroadcastMobListToClient(ServerContextRef Server, ClientContextRef Client);

// Party status (S2C 2028) every 2 seconds for the parties with 2 or more members
Void ServerUpdateParties(
    ServerContextRef Server
);

// Republica a presenca no MasterSvr (contagem de mercenarios mudou: vagas do grupo)
Void ServerPartyPublishUpdate(
    ServerContextRef Server,
    ClientContextRef Client
);

// Registro de 163 bytes do membro (2015/2016/2028) com os mercenarios ativos e o tempo restante de cada um
Void ServerBuildMemberStatus(
    ServerContextRef Server,
    ClientContextRef Client,
    RTCharacterRef Character,
    UInt8* Record
);

// Sem grupo e com mercenario ativo: S2C 2028 so com o proprio registro (o cliente tira dali o tempo de cada mercenario)
Void ServerSendMercenaryStatus(
    ServerContextRef Server,
    ClientContextRef Client
);

// A member of a party that comes back to the world gets the party again (S2C 2016)
Void ServerSendPartyOnEntry(
    ServerContextRef Server,
    ClientContextRef Client
);

/* S2C 287 tipo 8: EXP, OXP, MXP e AP/AXP atuais; o cliente mostra o ganho como "Bonus de grupo" */
Void ServerSendPartyExp(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character);

Void ServerRefreshCharacterViews(
    ServerContextRef Server
);

Void ServerBroadcastWardrobeAppearance(ServerContextRef Server, ClientContextRef Client);

// Natural HP/MP recovery of the characters in game (runtime characters are never removed, only clients count)
Void ServerUpdateCharacterRegeneration(
    ServerContextRef Server
);

Void BroadcastToServer(
    ServerContextRef Server,
    Void* Packet
);

/* S2C 275: Tecnica Combo ligada (0x80) ou desligada para quem esta em volta (ComboMode.h) */
Void ServerBroadcastComboState(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character);

/* S2C 221 seguido de S2C 175 (IsActivation 0): limpa visual e contagem ao encerrar Aura ou Modo de Batalha. */
Void ServerSendAuraModeEnd(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 SkillID);
Void ServerSendBattleModeEnd(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 SkillID);
Void ServerExpireCharacterModes(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Timestamp Now);
/* Desmonta a Moto/Prancha Astral (221 sem o bit 0x04 + 175 IsActivation 0); nada se nao estiver montado */
Void ServerSendVehicleEnd(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character);
Void ServerCancelCharacterMode(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 SkillID, Timestamp Now);

Void BroadcastToWorld(
    ServerContextRef Server,
    RTWorldRef World,
    RTEntity Entity,
    Int32 X,
    Int32 Y,
    Void* Packet
);

static inline Bool ServerCanCharacterSee(
    RTCharacterRef Viewer,
    RTCharacterRef Subject
) {
    if (!Subject || !RTCharacterIsGMInvisible(Subject)) return true;
    if (Viewer == Subject) return true;
    return RTCharacterIsGM(Viewer);
}

static inline Void BroadcastVisibleToWorld(
    ServerContextRef Server,
    RTWorldRef World,
    RTEntity Entity,
    RTCharacterRef Subject,
    Int32 X,
    Int32 Y,
    Void* Packet
) {
    if (Server) Server->BroadcastSubject = Subject;
    BroadcastToWorld(Server, World, Entity, X, Y, Packet);
    if (Server) Server->BroadcastSubject = NULL;
}

Void ServerSendGMInvisibleState(
    ServerContextRef Server,
    ClientContextRef Receiver,
    UInt32 CharacterIndex,
    UInt8 Flags
);

Void ServerBroadcastGMVisibilityChange(
    ServerContextRef Server,
    ClientContextRef GMClient,
    RTCharacterRef GMCharacter,
    Bool Invisible
);

Void ServerBroadcastGuildUpdate323(ServerContextRef Server, RTCharacterRef Character);

EXTERN_C_END
