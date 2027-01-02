#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"

/* Missao de Guerra (WorldSvr/NationWar.c). STATE: o canal de guerra entra/sai da lista de canais sem desconectar do Master.
 * COMMAND: comando de GM (!war start/stop) digitado em qualquer canal, repassado a todos os WorldSvr (so os de guerra agem).
 * NOTICE: o canal de guerra mudou de fase; repassado a todos os WorldSvr, que avisam os seus jogadores. */
IPC_PROCEDURE_BINDING(OnWorldNationWar, IPC_WORLD_NATION_WAR, IPC_DATA_WORLD_NATION_WAR) {
    if (!Client || !(Client->Flags & CLIENT_FLAGS_WORLD_INITIALIZED) || Packet->Signature.Length < sizeof(*Packet)) return;

    if (Packet->Type == IPC_NATION_WAR_STATE) {
        UInt8 Hidden = Packet->Hidden ? 1 : 0;
        if (Client->World.Hidden == Hidden) return;
        Client->World.Hidden = Hidden;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR world %u %s the channel list",
            (UInt32)Client->World.WorldID, Hidden ? "left" : "joined");
        Server->WorldListUpdateTimestamp = Server->Timestamp;
        BroadcastWorldList(Server);
        return;
    }

    if (Packet->Type == IPC_NATION_WAR_COMMAND || Packet->Type == IPC_NATION_WAR_NOTICE) {
        IPC_DATA_WORLD_NATION_WAR Relay = *Packet;
        Relay.SourceWorldID = Client->World.WorldID;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR %s %u from world %u relayed",
            Relay.Type == IPC_NATION_WAR_NOTICE ? "notice" : "command", (UInt32)Relay.Action, (UInt32)Relay.SourceWorldID);
        for (Int32 Index = 0; Index < Server->WorldSocket->Connections.Count; Index++) {
            SocketConnectionRef Target = ArrayGetElementAtIndex(&Server->WorldSocket->Connections, Index);
            ClientContextRef World = Target ? Target->Userdata : NULL;
            if (!World || !(World->Flags & CLIENT_FLAGS_WORLD_INITIALIZED)) continue;
            SocketTrySendRaw(Server->WorldSocket, Target, (UInt8*)&Relay, sizeof(Relay));
        }
    }
}
