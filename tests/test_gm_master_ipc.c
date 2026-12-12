#include "MasterSvr/IPCProcs.h"
#include "MasterSvr/MasterDB.h"
#include "MasterSvr/Server.h"
#include "MasterSvr/WorldSessions.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static struct _ClientContext world1, world2, world3;
static struct _SocketConnection conn1, conn2, conn3;
static struct _Socket worldSocket;
static UInt16 sentCmds[32];
static UInt8 sentBufs[32][sizeof(IPC_DATA_WORLD_ACKTRANSFER) + 512];
static Int32 sentTargetWorld[32];
static Int32 sentCount;

ClientContextRef ServerGetWorld(ServerContextRef Server, Int32 WorldID) {
    (void)Server;
    if (WorldID == 1) return &world1;
    if (WorldID == 2) return &world2;
    if (WorldID == 3) return &world3;
    return NULL;
}

Void SocketSend(SocketRef Socket, SocketConnectionRef Connection, Void* Packet) {
    (void)Socket;
    PacketRef P = Packet;
    struct { IPC_DATA_SIGNATURE; }* Header = Packet;
    assert(sentCount < 32 && P->Length <= sizeof(sentBufs[0]));
    ClientContextRef Receiver = Connection ? (ClientContextRef)Connection->Userdata : NULL;
    Int32 Target = Receiver ? Receiver->World.WorldID : 0;
    if (Target == 0) {
        if (Connection == &conn1) Target = 1;
        else if (Connection == &conn2) Target = 2;
        else if (Connection == &conn3) Target = 3;
    }
    sentTargetWorld[sentCount] = Target;
    sentCmds[sentCount] = Header->Command;
    memcpy(sentBufs[sentCount], Packet, P->Length);
    sentCount++;
}

Bool MasterDBGetOrCreateAccount(DatabaseRef Database, MASTERDB_DATA_ACCOUNT* Account) {
    (void)Database;
    Account->CharacterSlotID = 7;
    return Account->AccountID > 0;
}

int main(void) {
    ServerContextRef Server = calloc(1, sizeof(*Server));
    assert(Server);
    Server->WorldSocket = &worldSocket;
    ArrayInitializeEmpty(&worldSocket.Connections, sizeof(struct _SocketConnection), 8);

    struct _ClientContext* Worlds[3] = { &world1, &world2, &world3 };
    SocketConnectionRef Conns[3] = { &conn1, &conn2, &conn3 };
    const Char* Hosts[3] = { "127.0.0.1", "10.0.0.2", "10.0.0.3" };
    for (Int32 i = 0; i < 3; i++) {
        Worlds[i]->Flags = CLIENT_FLAGS_WORLD_INITIALIZED;
        Worlds[i]->World.WorldID = (UInt8)(i + 1);
        strcpy(Worlds[i]->World.WorldHost, Hosts[i]);
        Worlds[i]->World.WorldPort = (UInt16)(38101 + i);
        Worlds[i]->Connection = Conns[i];
        SocketConnectionRef Slot = (SocketConnectionRef)ArrayAppendUninitializedElement(&worldSocket.Connections);
        memset(Slot, 0, sizeof(*Slot));
        Slot->Userdata = Worlds[i];
    }

    /* 1. GM transfer state persists across MasterSvr NFYTRANSFER -> REQTRANSFER -> ACKTRANSFER */
    IPC_DATA_WORLD_NFYTRANSFER Nfy = { 0 };
    Nfy.AccountID = 2;
    Nfy.CharacterID = 10;
    Nfy.WorldID = 3;
    Nfy.ClientVersion = 681;
    strcpy(Nfy.SessionIP, "127.0.0.1");
    strcpy(Nfy.SessionKey, "gm-key");
    Nfy.GMFlags = 0x03;
    Nfy.HasPendingGMTP = true;
    Nfy.TargetMapWorldID = 43;
    Nfy.TargetX = 33;
    Nfy.TargetY = 44;
    Nfy.TargetCharacterDatabaseID = 55;
    Nfy.HasGMReturn = true;
    Nfy.GMReturnChannelID = 1;
    Nfy.GMReturnWorldID = 2;
    Nfy.GMReturnX = 120;
    Nfy.GMReturnY = 130;
    WorldSessionRemember(&world1, 2, Nfy.SessionKey);
    OnWorldNotifyTransfer(Server, NULL, &world1, NULL, &Nfy);

    IPC_DATA_WORLD_REQTRANSFER Req = { 0 };
    Req.ConnectionID = 9;
    Req.CharacterID = 10;
    Req.CharacterIndex = 160;
    strcpy(Req.SessionIP, "127.0.0.1");
    sentCount = 0;
    OnWorldRequestTransfer(Server, NULL, &world3, &conn3, &Req);
    assert(sentCount == 1 && sentCmds[0] == IPC_WORLD_ACKTRANSFER);
    IPC_DATA_WORLD_ACKTRANSFER* Ack = (Void*)sentBufs[0];
    assert(Ack->Success && Ack->GMFlags == 0x03 && Ack->HasPendingGMTP);
    assert(Ack->TargetMapWorldID == 43 && Ack->TargetX == 33 && Ack->TargetY == 44);
    assert(Ack->TargetCharacterDatabaseID == 55);
    assert(Ack->HasGMReturn && Ack->GMReturnChannelID == 1 && Ack->GMReturnWorldID == 2 &&
           Ack->GMReturnX == 120 && Ack->GMReturnY == 130);

    /* 2. Cross-channel player lookup fan-out & match response */
    sentCount = 0;
    IPC_DATA_WORLD_GM_FIND_PLAYER_REQ FindReq = { 0 };
    FindReq.Command = IPC_WORLD_GM_FIND_PLAYER_REQ;
    FindReq.RequestID = 77;
    FindReq.SourceChannelWorldID = 1;
    FindReq.GMCharacterDatabaseID = 10;
    strcpy(FindReq.TargetName, "TargetHero");
    OnWorldGMFindPlayerRequest(Server, &worldSocket, &world1, &conn1, &FindReq);
    assert(sentCount == 2);
    assert(sentTargetWorld[0] == 2 && sentCmds[0] == IPC_WORLD_GM_FIND_PLAYER_QUERY);
    assert(sentTargetWorld[1] == 3 && sentCmds[1] == IPC_WORLD_GM_FIND_PLAYER_QUERY);

    IPC_DATA_WORLD_GM_FIND_PLAYER_RSP Miss = { 0 };
    Miss.RequestID = 77;
    Miss.Found = false;
    sentCount = 0;
    OnWorldGMFindPlayerResponse(Server, &worldSocket, &world2, &conn2, &Miss);
    assert(sentCount == 0);

    IPC_DATA_WORLD_GM_FIND_PLAYER_RSP Hit = { 0 };
    Hit.RequestID = 77;
    Hit.Found = true;
    Hit.ChannelWorldID = 3;
    Hit.MapWorldID = 43;
    Hit.DungeonID = 4104;
    Hit.X = 77;
    Hit.Y = 88;
    Hit.TargetCharacterDatabaseID = 55;
    strcpy(Hit.ExactName, "TargetHero");
    OnWorldGMFindPlayerResponse(Server, &worldSocket, &world3, &conn3, &Hit);
    assert(sentCount == 1 && sentTargetWorld[0] == 1 && sentCmds[0] == IPC_WORLD_GM_FIND_PLAYER_ACK);
    IPC_DATA_WORLD_GM_FIND_PLAYER_ACK* FindAck = (Void*)sentBufs[0];
    assert(FindAck->Found && FindAck->ChannelWorldID == 3 && strcmp(FindAck->HostIP, "10.0.0.3") == 0);
    assert(FindAck->Port == 38103 && FindAck->MapWorldID == 43 && FindAck->DungeonID == 4104);

    /* 3. Timeout fallback produces Found = false ACK */
    sentCount = 0;
    FindReq.RequestID = 78;
    OnWorldGMFindPlayerRequest(Server, &worldSocket, &world1, &conn1, &FindReq);
    assert(sentCount == 2);
    Server->GMFindQueries[0].Deadline = 0;
    sentCount = 0;
    MasterPollGMFindQueries(Server);
    assert(sentCount == 1 && sentCmds[0] == IPC_WORLD_GM_FIND_PLAYER_ACK);
    IPC_DATA_WORLD_GM_FIND_PLAYER_ACK* TimeoutAck = (Void*)sentBufs[0];
    assert(!TimeoutAck->Found && TimeoutAck->RequestID == 78 && TimeoutAck->GMCharacterDatabaseID == 10);

    WorldSessionForget(&world3, 2, "gm-key");
    free(Server);
    return 0;
}
