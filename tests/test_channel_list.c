#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/IPCProcs.h"
#include "WorldSvr/Server.h"
#include <assert.h>
#include <stddef.h>
#include <stdlib.h>

static int sends, disconnects;
static UInt8 bytes[1024];
Void SocketSend(SocketRef socket, SocketConnectionRef connection, Void* packet) {
    PacketRef p = packet; assert(p->Length <= sizeof(bytes));
    memcpy(bytes, packet, p->Length); sends++;
}
Void SocketDisconnect(SocketRef socket, SocketConnectionRef connection) { disconnects++; }

int main(void) {
    // Client receiver 0x1403947cc walks 0x67 byte entries, the Auth list uses the same layout
    assert(sizeof(S2C_DATA_INITIALIZE_SERVER) == 0x67);
    assert(offsetof(S2C_DATA_GET_CHANNEL_LIST, WorldCount) == 7);
    assert(sizeof(S2C_DATA_GET_UNKNOWN_5383) == 14);

    struct _ServerContext *server = calloc(1, sizeof(*server)); assert(server);
    struct _MasterContext master = { .ServerID = 1 };

    // Master broadcast with channels 1 and 3
    UInt8 buffer[sizeof(IPC_DATA_WORLD_NFYWORLDLIST) + 2 * sizeof(IPC_DATA_AUTH_WORLD)] = {0};
    IPC_DATA_WORLD_NFYWORLDLIST* list = (void*)buffer;
    list->Signature.Length = sizeof(buffer);
    list->WorldCount = 2;
    IPC_DATA_AUTH_WORLD* worlds = (void*)list->Data;
    worlds[0].WorldID = 1; worlds[0].WorldPort = 38121; worlds[0].MaxPlayerCount = 100; strcpy(worlds[0].WorldHost, "127.0.0.1");
    worlds[1].WorldID = 3; worlds[1].WorldPort = 38123; worlds[1].MaxPlayerCount = 100; strcpy(worlds[1].WorldHost, "127.0.0.1");
    OnWorldWorldList(server, NULL, &master, NULL, NULL, NULL, NULL, NULL, list);
    assert(server->WorldListCount == 2 && server->WorldListServerID == 1);

    // A truncated broadcast is ignored
    list->Signature.Length -= 1;
    OnWorldWorldList(server, NULL, &master, NULL, NULL, NULL, NULL, NULL, list);
    assert(server->WorldListCount == 2);

    struct _ClientContext client = {0};
    client.Flags = CLIENT_FLAGS_VERIFIED; client.Account.AccountID = 2;
    C2S_DATA_GET_CHANNEL_LIST request = {0}; request.Signature.Length = sizeof(request);
    PROC_GET_CHANNEL_LIST(server, NULL, &client, NULL, NULL, NULL, &request);
    assert(sends == 1);
    S2C_DATA_GET_CHANNEL_LIST* response = (void*)bytes;
    assert(response->Signature.Length == sizeof(*response) + 2 * 0x67);
    assert(response->Command == 2112 && response->ServerID == 1 && response->WorldCount == 2);
    S2C_DATA_INITIALIZE_SERVER* channels = (void*)(bytes + 8);
    assert(channels[0].ServerID == 1 && channels[0].WorldID == 1 && channels[0].Address.Port == 38121);
    assert(channels[1].WorldID == 3 && channels[1].Address.Port == 38123);
    assert(strcmp(channels[1].Address.Host, "127.0.0.1") == 0);

    C2S_DATA_GET_UNKNOWN_5383 unknown = {0}; unknown.Signature.Length = sizeof(unknown);
    PROC_GET_UNKNOWN_5383(server, NULL, &client, NULL, NULL, NULL, &unknown);
    assert(sends == 2 && ((S2C_DATA_GET_UNKNOWN_5383*)bytes)->Command == 5383);

    // Not verified sessions are dropped
    client.Flags = 0;
    PROC_GET_CHANNEL_LIST(server, NULL, &client, NULL, NULL, NULL, &request);
    assert(disconnects == 1 && sends == 2);
    free(server); return 0;
}
