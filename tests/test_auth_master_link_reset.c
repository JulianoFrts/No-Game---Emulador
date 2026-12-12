#include "AuthSvr/Server.h"
#include "AuthSvr/MasterSocket.h"
#include <assert.h>
#include <stdlib.h>

static Int32 SessionResetCount;
static Int32 DisconnectCount;

Bool __wrap_AuthDBReleaseAllSessions(DatabaseRef Database) {
    assert(Database != NULL);
    SessionResetCount++;
    return true;
}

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
    struct _ServerContext Server = { 0 };
    struct _Socket ClientSocket = { 0 };
    struct _SocketConnection MasterConnection = { 0 };
    Server.ClientSocket = &ClientSocket;
    Server.Database = (DatabaseRef)&Server;
    ArrayInitializeEmpty(&ClientSocket.Connections, sizeof(struct _SocketConnection), 2);

    struct _SocketConnection Client1 = { 0 }, Client2 = { 0 };
    AppendConnection(&ClientSocket.Connections, &Client1);
    AppendConnection(&ClientSocket.Connections, &Client2);

    MasterContextRef Master = calloc(1, sizeof(*Master));
    assert(Master != NULL);
    ArrayInitializeEmpty(&Master->Worlds, sizeof(struct _MasterContextWorld), 0);
    MasterConnection.Userdata = Master;

    struct _Socket MasterSocket = { 0 };
    MasterSocket.Userdata = &Server;
    MasterSocketOnDisconnect(&MasterSocket, &MasterConnection);

    assert(SessionResetCount == 1);
    assert(DisconnectCount == 2);
    for (Int32 Index = 0; Index < ClientSocket.Connections.Count; Index++) {
        SocketConnectionRef Connection = ArrayGetElementAtIndex(&ClientSocket.Connections, Index);
        assert(Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED);
    }

    ArrayDeinitialize(&ClientSocket.Connections);
    puts("Auth Master link loss clears sessions and closes Auth clients: PASS");
    return 0;
}
