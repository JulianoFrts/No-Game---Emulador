#include "MasterSvr/IPCProcs.h"
#include "MasterSvr/MasterDB.h"
#include "MasterSvr/Server.h"
#include "MasterSvr/WorldSessions.h"
#include <assert.h>
#include <stdlib.h>

static int sends;
static IPC_DATA_WORLD_ACKTRANSFER last;
static struct _ClientContext channel2;
ClientContextRef ServerGetWorld(ServerContextRef server, Int32 worldID) { (void)server; return worldID == 2 ? &channel2 : NULL; }
Void SocketSend(SocketRef socket, SocketConnectionRef connection, Void* packet) {
    memcpy(&last, packet, sizeof(last)); sends++;
}
Bool MasterDBGetOrCreateAccount(DatabaseRef database, MASTERDB_DATA_ACCOUNT* account) {
    account->CharacterSlotID = 7; return account->AccountID > 0;
}

static Void Announce(ServerContextRef server, Int32 characterID, UInt8 worldID, CString ip) {
    IPC_DATA_WORLD_NFYTRANSFER notification = {0};
    notification.AccountID = 2; notification.CharacterID = characterID; notification.WorldID = worldID;
    notification.ClientVersion = 681;
    strcpy(notification.SessionIP, ip);
    strcpy(notification.SessionKey, "transfer-key");
    channel2.World.WorldID = 2;
    WorldSessionRemember(&channel2, 2, notification.SessionKey);
    OnWorldNotifyTransfer(server, NULL, &channel2, NULL, &notification);
}

static Bool Claim(ServerContextRef server, struct _ClientContext* world, Int32 characterID, CString ip) {
    IPC_DATA_WORLD_REQTRANSFER request = {0};
    request.ConnectionID = 5; request.CharacterID = characterID; request.CharacterIndex = characterID * 16;
    strcpy(request.SessionIP, ip);
    int before = sends;
    OnWorldRequestTransfer(server, NULL, world, NULL, &request);
    assert(sends == before + 1 && last.Command == IPC_WORLD_ACKTRANSFER && last.ConnectionID == 5);
    return last.Success;
}

int main(void) {
    struct _ServerContext *server = calloc(1, sizeof(*server)); assert(server);
    struct _ClientContext channel3 = {0}; channel3.World.WorldID = 3;
    struct _ClientContext channel4 = {0}; channel4.World.WorldID = 4;

    // Announced switch is accepted once on the picked channel from the same address
    Announce(server, 1, 3, "172.21.0.1");
    assert(server->CharacterTransferCount == 1);
    assert(Claim(server, &channel3, 1, "172.21.0.1"));
    assert(last.Account.AccountID == 2 && last.Account.CharacterSlotID == 7 && last.CharacterIndex == 16);
    assert(last.ClientVersion == 681);
    assert(!WorldSessionForget(&channel2, 2, "transfer-key"));
    assert(WorldSessionForget(&channel3, 2, "transfer-key"));
    assert(!Claim(server, &channel3, 1, "172.21.0.1") && server->CharacterTransferCount == 0);

    // Other address, other channel or an unannounced character are rejected and consume the switch
    Announce(server, 1, 3, "172.21.0.1");
    assert(!Claim(server, &channel3, 1, "10.0.0.9"));
    assert(!Claim(server, &channel3, 1, "172.21.0.1"));
    Announce(server, 1, 3, "172.21.0.1");
    assert(!Claim(server, &channel4, 1, "172.21.0.1"));
    assert(!Claim(server, &channel3, 2, "172.21.0.1"));

    // A newer switch of the same character replaces the previous one
    Announce(server, 1, 3, "172.21.0.1");
    Announce(server, 1, 4, "172.21.0.1");
    assert(server->CharacterTransferCount == 1);
    assert(!Claim(server, &channel3, 1, "172.21.0.1"));
    Announce(server, 1, 4, "172.21.0.1");
    assert(Claim(server, &channel4, 1, "172.21.0.1"));

    // Expired switches are dropped
    Announce(server, 1, 3, "172.21.0.1");
    server->CharacterTransfers[0].ExpirationTimestamp = 0;
    assert(!Claim(server, &channel3, 1, "172.21.0.1") && server->CharacterTransferCount == 0);

    WorldSessionForget(&channel2, 2, "transfer-key");
    WorldSessionForget(&channel3, 2, "transfer-key");
    WorldSessionForget(&channel4, 2, "transfer-key");
    free(server); return 0;
}
