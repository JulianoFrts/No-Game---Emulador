#include "ChatSvr/GuildPresence.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    struct _ServerContext Server = { 0 };
    struct _Socket Socket = { 0 };
    Server.ClientSocket = &Socket;
    ArrayInitializeEmpty(&Socket.Connections, sizeof(struct _SocketConnection), 3);

    struct _ClientContext OlderClient = { 0 };
    struct _ClientContext NewerClient = { 0 };
    struct _SocketConnection OlderConnection = { 0 };
    struct _SocketConnection NewerConnection = { 0 };
    OlderClient.Flags = CLIENT_FLAGS_AUTHENTICATED;
    OlderClient.CharacterID = 42;
    OlderClient.AuthenticatedAt = 100;
    OlderClient.ChannelID = 4;
    NewerClient.Flags = CLIENT_FLAGS_AUTHENTICATED;
    NewerClient.CharacterID = 42;
    NewerClient.AuthenticatedAt = 200;
    NewerClient.ChannelID = 5;
    OlderConnection.ID = 10;
    OlderConnection.Userdata = &OlderClient;
    NewerConnection.ID = 11;
    NewerConnection.Userdata = &NewerClient;
    ArrayAppendElement(&Socket.Connections, &OlderConnection);
    ArrayAppendElement(&Socket.Connections, &NewerConnection);

    SocketConnectionRef SelectedConnection = NULL;
    ClientContextRef Selected = GuildFindCurrentOnlineClient(&Server, 42, &SelectedConnection);
    assert(Selected == &NewerClient && SelectedConnection && SelectedConnection->ID == 11);
    assert(Selected->ChannelID == 5);

    SocketConnectionRef StoredNewer = (SocketConnectionRef)ArrayGetElementAtIndex(&Socket.Connections, 1);
    StoredNewer->Flags |= SOCKET_CONNECTION_FLAGS_DISCONNECTED;
    Selected = GuildFindCurrentOnlineClient(&Server, 42, &SelectedConnection);
    assert(Selected == &OlderClient && SelectedConnection && SelectedConnection->ID == 10);

    SocketConnectionRef StoredOlder = (SocketConnectionRef)ArrayGetElementAtIndex(&Socket.Connections, 0);
    StoredOlder->Flags |= SOCKET_CONNECTION_FLAGS_DISCONNECTED;
    Selected = GuildFindCurrentOnlineClient(&Server, 42, &SelectedConnection);
    assert(Selected == NULL && SelectedConnection == NULL);

    ArrayDeinitialize(&Socket.Connections);
    puts("chat guild presence selection: ok");
    return 0;
}
