#include "WorldSvr/IPCProcs.h"
#include "WorldSvr/Server.h"
#include "WorldSvr/MasterSocket.h"
#include <assert.h>

static Int32 DisconnectCount;

Void __wrap_SocketDisconnect(SocketRef Socket, SocketConnectionRef Connection) {
    (void)Socket;
    Connection->Flags |= SOCKET_CONNECTION_FLAGS_DISCONNECTED;
    DisconnectCount++;
}

static Void AppendConnection(Array* Connections, SocketConnectionRef Source) {
    SocketConnectionRef Target = ArrayAppendUninitializedElement(Connections);
    *Target = *Source;
}

int main(void) {
    struct _ServerContext World = { 0 };
    struct _Socket ClientSocket = { 0 };
    World.ClientSocket = &ClientSocket;
    ArrayInitializeEmpty(&ClientSocket.Connections, sizeof(struct _SocketConnection), 3);
    struct _SocketConnection Player1 = { 0 }, Player2 = { 0 }, AlreadyClosing = { 0 };
    AlreadyClosing.Flags = SOCKET_CONNECTION_FLAGS_DISCONNECTED;
    AppendConnection(&ClientSocket.Connections, &Player1);
    AppendConnection(&ClientSocket.Connections, &Player2);
    AppendConnection(&ClientSocket.Connections, &AlreadyClosing);

    IPC_DATA_WORLD_KICKALL Request = { 0 };
    Request.Command = IPC_WORLD_KICKALL;
    OnWorldKickAll(&World, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &Request);
    assert(DisconnectCount == 2);
    for (Int32 Index = 0; Index < ClientSocket.Connections.Count; Index++) {
        SocketConnectionRef Connection = ArrayGetElementAtIndex(&ClientSocket.Connections, Index);
        assert(Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED);
    }

    /* Losing the Master link must also invalidate clients; their final save
       continues through the existing disconnect path when the link returns. */
    for (Int32 Index = 0; Index < ClientSocket.Connections.Count; Index++) {
        SocketConnectionRef Connection = ArrayGetElementAtIndex(&ClientSocket.Connections, Index);
        Connection->Flags = 0;
    }
    struct _Socket MasterSocket = {0}; MasterSocket.Userdata = &World;
    struct _SocketConnection MasterConnection = {0};
    MasterConnection.Userdata = calloc(1, sizeof(struct _MasterContext)); assert(MasterConnection.Userdata);
    World.Flags = SERVER_FLAGS_MASTER_CONNECTED;
    MasterSocketOnDisconnect(&MasterSocket, &MasterConnection);
    assert(DisconnectCount == 5 && !(World.Flags & SERVER_FLAGS_MASTER_CONNECTED));

    ArrayDeinitialize(&ClientSocket.Connections);
    puts("World disconnects each connected client once on Auth reset: PASS");
    return 0;
}
