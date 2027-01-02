#include "IPCProcs.h"
#include "NationWar.h"
#include "Server.h"

/* Missao de Guerra: comando de GM (!war start/stop) repassado pelo Master. So os canais de guerra agem (NationWarApplyCommand). */
IPC_PROCEDURE_BINDING(OnWorldNationWar, IPC_WORLD_NATION_WAR, IPC_DATA_WORLD_NATION_WAR) {
    if (!Packet || Packet->Signature.Length < sizeof(*Packet)) return;
    if (Packet->Type == IPC_NATION_WAR_COMMAND) NationWarApplyCommand(Server, Packet->Action);
    else if (Packet->Type == IPC_NATION_WAR_NOTICE) NationWarApplyNotice(Server, Packet->Action, Packet->Remaining, Packet->SourceWorldID);
}
