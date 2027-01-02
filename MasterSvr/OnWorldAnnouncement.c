#include "IPCProcs.h"
#include "Server.h"

IPC_PROCEDURE_BINDING(OnWorldAnnouncement, IPC_WORLD_ANNOUNCEMENT, IPC_DATA_WORLD_ANNOUNCEMENT) {
    if (!Client || !(Client->Flags & CLIENT_FLAGS_WORLD_INITIALIZED) ||
        !AnnouncementPacketValid(Packet, MAX_CHARACTER_NAME_LENGTH) ||
        Packet->SourceChannel != Client->World.WorldID) return;
    Bool SourceInWar = (Client->World.WorldType & ANNOUNCEMENT_WAR_CHANNEL) != 0;
    if ((Packet->Scope != ANNOUNCEMENT_SCOPE_GLOBAL && SourceInWar != (Packet->Scope == ANNOUNCEMENT_SCOPE_WAR)) ||
        Packet->Sequence <= Client->LastAnnouncementSequence) return;
    Client->LastAnnouncementSequence = Packet->Sequence;

    for (Int32 Index = 0; Index < Server->WorldSocket->Connections.Count; Index++) {
        SocketConnectionRef Target = ArrayGetElementAtIndex(&Server->WorldSocket->Connections, Index);
        ClientContextRef World = Target ? Target->Userdata : NULL;
        if (!World || !(World->Flags & CLIENT_FLAGS_WORLD_INITIALIZED)) continue;
        if (!AnnouncementCanReceive(Packet->Scope, Packet->Nation, Packet->SourceChannel,
            World->World.WorldType, World->World.WorldID, Packet->Nation)) continue;
        SocketTrySendRaw(Server->WorldSocket, Target, (UInt8*)Packet, Packet->Signature.Length);
    }
}
