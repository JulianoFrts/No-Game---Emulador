#include "MasterSvr/Notification.h"
#include "MasterSvr/Server.h"
#include "MasterSvr/AuthSocket.h"
#include "MasterSvr/IPCProcs.h"
#include <assert.h>
#include <stdlib.h>

static Int32 SentCount;
static UInt16 LastCommand;

Void __wrap_SocketSend(SocketRef Socket, SocketConnectionRef Connection, Void* Data) {
    (void)Socket;
    (void)Connection;
    LastCommand = *(UInt16*)((UInt8*)Data + sizeof(struct _PacketSignature) + sizeof(UInt16));
    SentCount++;
}

static Void AppendConnection(Array* Connections, SocketConnectionRef Source) {
    SocketConnectionRef Target = ArrayAppendUninitializedElement(Connections);
    *Target = *Source;
}

int main(void) {
    struct _ServerContext Master = { 0 };
    struct _Socket WorldSocket = { 0 };
    Master.WorldSocket = &WorldSocket;
    Master.Config = calloc(1, sizeof(struct _Config));
    assert(Master.Config != NULL);
    ArrayInitializeEmpty(&WorldSocket.Connections, sizeof(struct _SocketConnection), 3);

    struct _SocketConnection WorldConnection1 = { 0 }, WorldConnection2 = { 0 }, NotInitialized = { 0 };
    struct _ClientContext World1 = { 0 }, World2 = { 0 }, Pending = { 0 };
    WorldConnection1.Userdata = &World1;
    WorldConnection2.Userdata = &World2;
    NotInitialized.Userdata = &Pending;
    World1.Flags = CLIENT_FLAGS_WORLD_INITIALIZED;
    World2.Flags = CLIENT_FLAGS_WORLD_INITIALIZED;
    AppendConnection(&WorldSocket.Connections, &WorldConnection1);
    AppendConnection(&WorldSocket.Connections, &WorldConnection2);
    AppendConnection(&WorldSocket.Connections, &NotInitialized);

    BroadcastAuthSessionReset(&Master);
    assert(SentCount == 2);
    assert(LastCommand == IPC_WORLD_KICKALL);

    struct _Socket AuthSocket = { 0 };
    AuthSocket.Userdata = &Master;
    struct _SocketConnection AuthConnection = { 0 };
    AuthSocketOnConnect(&AuthSocket, &AuthConnection);
    assert(!(Master.Flags & SERVER_FLAGS_AUTH_CONNECTED));
    assert(SentCount == 3 && LastCommand == IPC_AUTH_REQCONNECT);

    IPC_DATA_AUTH_ACKCONNECT Ack = { 0 };
    OnAuthConnect(&Master, NULL, NULL, NULL, &Ack);
    assert(SentCount == 3);
    assert(!(Master.Flags & SERVER_FLAGS_AUTH_CONNECTED));
    AuthSocketOnDisconnect(&AuthSocket, &AuthConnection);
    assert(SentCount == 3); /* A rejected, provisional link must not kick Worlds. */

    AuthConnection = (struct _SocketConnection){ 0 };
    AuthSocketOnConnect(&AuthSocket, &AuthConnection);
    Ack.Success = true;
    OnAuthConnect(&Master, NULL, NULL, NULL, &Ack);
    assert(Master.Flags & SERVER_FLAGS_AUTH_CONNECTED);
    assert(SentCount == 6); /* Accepted reconnect forces a cleanup pass. */
    AuthSocketOnDisconnect(&AuthSocket, &AuthConnection);
    assert(!(Master.Flags & SERVER_FLAGS_AUTH_CONNECTED));
    assert(SentCount == 8); /* Link loss immediately informs every World. */

    ArrayDeinitialize(&WorldSocket.Connections);
    free(Master.Config);
    puts("Master sends Auth reset IPC to each initialized World: PASS");
    return 0;
}
