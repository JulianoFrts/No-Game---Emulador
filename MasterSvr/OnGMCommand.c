#include "Server.h"
#include "IPCProcs.h"
#include <string.h>

#define GM_FIND_PLAYER_TIMEOUT_MS 3000

static Void GMSendFindPlayerAck(
    ServerContextRef Server,
    UInt8 SourceChannelWorldID,
    UInt32 RequestID,
    Int32 GMCharacterDatabaseID,
    Bool Found,
    const IPC_DATA_WORLD_GM_FIND_PLAYER_RSP* Match,
    const Char* HostIP,
    UInt16 Port
) {
    ClientContextRef OriginWorld = ServerGetWorld(Server, SourceChannelWorldID);
    if (!OriginWorld || !OriginWorld->Connection) return;

    IPC_DATA_WORLD_GM_FIND_PLAYER_ACK* Ack = PacketInit(IPC_DATA_WORLD_GM_FIND_PLAYER_ACK);
    Ack->Command = IPC_WORLD_GM_FIND_PLAYER_ACK;
    Ack->RequestID = RequestID;
    Ack->Found = Found;
    Ack->GMCharacterDatabaseID = GMCharacterDatabaseID;
    if (Found && Match) {
        Ack->ChannelWorldID = Match->ChannelWorldID;
        if (HostIP && HostIP[0]) {
            strncpy(Ack->HostIP, HostIP, MAX_HOSTNAME_LENGTH);
            Ack->HostIP[MAX_HOSTNAME_LENGTH] = '\0';
        } else {
            strncpy(Ack->HostIP, Match->HostIP, MAX_HOSTNAME_LENGTH);
            Ack->HostIP[MAX_HOSTNAME_LENGTH] = '\0';
        }
        Ack->Port = Port ? Port : Match->Port;
        Ack->MapWorldID = Match->MapWorldID;
        Ack->DungeonID = Match->DungeonID;
        Ack->X = Match->X;
        Ack->Y = Match->Y;
        Ack->TargetCharacterDatabaseID = Match->TargetCharacterDatabaseID;
        strncpy(Ack->ExactName, Match->ExactName, MAX_CHARACTER_NAME_LENGTH);
        Ack->ExactName[MAX_CHARACTER_NAME_LENGTH] = '\0';
    }
    SocketSend(Server->WorldSocket, OriginWorld->Connection, Ack);
}

IPC_PROCEDURE_BINDING(OnWorldGMFindPlayerRequest, IPC_WORLD_GM_FIND_PLAYER_REQ, IPC_DATA_WORLD_GM_FIND_PLAYER_REQ) {
    (void)Socket;
    (void)Connection;
    if (!Server || !Packet) return;

    Timestamp Now = GetMonotonicMilliseconds();
    struct _ServerGMFindQuery* Slot = NULL;
    Int32 Count = (Int32)(sizeof(Server->GMFindQueries) / sizeof(Server->GMFindQueries[0]));
    for (Int32 Index = 0; Index < Count; Index += 1) {
        if (!Server->GMFindQueries[Index].Active || Server->GMFindQueries[Index].Deadline <= Now) {
            Slot = &Server->GMFindQueries[Index];
            break;
        }
    }
    if (!Slot) {
        GMSendFindPlayerAck(Server, Packet->SourceChannelWorldID, Packet->RequestID,
            Packet->GMCharacterDatabaseID, false, NULL, NULL, 0);
        return;
    }

    UInt8 SourceChannel = Client ? Client->World.WorldID : Packet->SourceChannelWorldID;
    Int32 Expected = 0;
    if (Server->WorldSocket) {
        for (Int32 Index = 0; Index < Server->WorldSocket->Connections.Count; Index += 1) {
            SocketConnectionRef Conn = (SocketConnectionRef)ArrayGetElementAtIndex(
                &Server->WorldSocket->Connections,
                Index
            );
            ClientContextRef WorldClient = Conn ? (ClientContextRef)Conn->Userdata : NULL;
            if (!WorldClient || !(WorldClient->Flags & CLIENT_FLAGS_WORLD_INITIALIZED)) continue;
            if (WorldClient->World.WorldID == SourceChannel) continue;

            IPC_DATA_WORLD_GM_FIND_PLAYER_QUERY* Query = PacketInit(IPC_DATA_WORLD_GM_FIND_PLAYER_QUERY);
            Query->Command = IPC_WORLD_GM_FIND_PLAYER_QUERY;
            Query->RequestID = Packet->RequestID;
            Query->SourceChannelWorldID = SourceChannel;
            Query->GMCharacterDatabaseID = Packet->GMCharacterDatabaseID;
            strncpy(Query->TargetName, Packet->TargetName, MAX_CHARACTER_NAME_LENGTH);
            Query->TargetName[MAX_CHARACTER_NAME_LENGTH] = '\0';
            SocketSend(Server->WorldSocket, Conn, Query);
            Expected += 1;
        }
    }

    if (Expected == 0) {
        memset(Slot, 0, sizeof(*Slot));
        GMSendFindPlayerAck(Server, SourceChannel, Packet->RequestID,
            Packet->GMCharacterDatabaseID, false, NULL, NULL, 0);
        return;
    }

    memset(Slot, 0, sizeof(*Slot));
    Slot->Active = true;
    Slot->RequestID = Packet->RequestID;
    Slot->SourceChannelWorldID = SourceChannel;
    Slot->GMCharacterDatabaseID = Packet->GMCharacterDatabaseID;
    Slot->ExpectedResponses = Expected;
    Slot->ReceivedResponses = 0;
    Slot->Deadline = Now + GM_FIND_PLAYER_TIMEOUT_MS;
}

IPC_PROCEDURE_BINDING(OnWorldGMFindPlayerResponse, IPC_WORLD_GM_FIND_PLAYER_RSP, IPC_DATA_WORLD_GM_FIND_PLAYER_RSP) {
    (void)Socket;
    (void)Connection;
    if (!Server || !Packet) return;

    struct _ServerGMFindQuery* Slot = NULL;
    Int32 Count = (Int32)(sizeof(Server->GMFindQueries) / sizeof(Server->GMFindQueries[0]));
    for (Int32 Index = 0; Index < Count; Index += 1) {
        if (Server->GMFindQueries[Index].Active && Server->GMFindQueries[Index].RequestID == Packet->RequestID) {
            Slot = &Server->GMFindQueries[Index];
            break;
        }
    }
    if (!Slot) return;

    if (Packet->Found) {
        UInt8 SourceChannel = Slot->SourceChannelWorldID;
        UInt32 RequestID = Slot->RequestID;
        Int32 GMDBID = Slot->GMCharacterDatabaseID;
        memset(Slot, 0, sizeof(*Slot));

        const Char* HostIP = (Client && Client->World.WorldHost[0]) ? Client->World.WorldHost : Packet->HostIP;
        UInt16 Port = (Client && Client->World.WorldPort) ? Client->World.WorldPort : Packet->Port;
        GMSendFindPlayerAck(Server, SourceChannel, RequestID, GMDBID, true, Packet, HostIP, Port);
        return;
    }

    Slot->ReceivedResponses += 1;
    if (Slot->ReceivedResponses >= Slot->ExpectedResponses) {
        UInt8 SourceChannel = Slot->SourceChannelWorldID;
        UInt32 RequestID = Slot->RequestID;
        Int32 GMDBID = Slot->GMCharacterDatabaseID;
        memset(Slot, 0, sizeof(*Slot));
        GMSendFindPlayerAck(Server, SourceChannel, RequestID, GMDBID, false, NULL, NULL, 0);
    }
}

Void MasterPollGMFindQueries(ServerContextRef Server) {
    if (!Server) return;
    Timestamp Now = GetMonotonicMilliseconds();
    Int32 Count = (Int32)(sizeof(Server->GMFindQueries) / sizeof(Server->GMFindQueries[0]));
    for (Int32 Index = 0; Index < Count; Index += 1) {
        struct _ServerGMFindQuery* Slot = &Server->GMFindQueries[Index];
        if (!Slot->Active || Slot->Deadline > Now) continue;
        UInt8 SourceChannel = Slot->SourceChannelWorldID;
        UInt32 RequestID = Slot->RequestID;
        Int32 GMDBID = Slot->GMCharacterDatabaseID;
        memset(Slot, 0, sizeof(*Slot));
        GMSendFindPlayerAck(Server, SourceChannel, RequestID, GMDBID, false, NULL, NULL, 0);
    }
}
