#pragma once
#include "Context.h"
Void MercenarySendSnapshot(ServerContextRef Server,ClientContextRef Receiver,RTCharacterRef Owner);
Void MercenaryCancelAll(ServerContextRef Server,RTCharacterRef Owner,RTWorldRef World);
/* Igual, mas manda o S2C 2146 (motivo RUNTIME_MERCENARY_CANCEL_*) ao dono para o cliente tirar o mercenario do quadro de grupo */
Void MercenaryCancelAllNotify(ServerContextRef Server,RTCharacterRef Owner,RTWorldRef World,UInt32 Reason);
Bool MercenaryCancelOne(ServerContextRef Server,RTCharacterRef Owner,RTWorldRef World,UInt32 ID);
Void MercenaryUpdateAll(ServerContextRef Server);
/* Reposiciona os mercenarios ativos junto ao dono apos warp interno no mesmo calabouco (S2C 2153 STOP/SetPosition) */
Void MercenaryRelocateAll(ServerContextRef Server,RTCharacterRef Owner,RTWorldRef World);
/* Vagas ocupadas (jogadores + mercenarios) no grupo do cliente; sem grupo = 1 + os proprios mercenarios */
UInt32 MercenaryPartyOccupancy(ServerContextRef Server,ClientContextRef Client);
