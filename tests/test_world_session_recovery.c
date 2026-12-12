#include "MasterSvr/WorldSessions.h"
#include "MasterSvr/WorldSocket.h"
#include <assert.h>
#include <stdlib.h>
static Int32 Sent, Accounts[8];
static Char Keys[8][MAX_SESSIONKEY_LENGTH + 1];
Void __wrap_SocketSendAll(SocketRef Socket, Void* Data) {
    (void)Socket; IPC_DATA_AUTH_NFYLOGOUT* P = Data;
    assert(P->Command == IPC_AUTH_NFYLOGOUT && Sent < 8);
    Accounts[Sent] = P->AccountID; memcpy(Keys[Sent++], P->SessionKey, sizeof(P->SessionKey));
}
int main(void) {
    struct _ServerContext Server = {0}; struct _Socket Socket = {0}; Socket.Userdata = &Server;
    ClientContextRef A = calloc(1, sizeof(*A)), B = calloc(1, sizeof(*B)); assert(A && B);
    A->World.WorldID = 2; B->World.WorldID = 3; A->Flags = B->Flags = CLIENT_FLAGS_WORLD_INITIALIZED;
    WorldSessionRemember(A, 2, "old-key"); WorldSessionRemember(A, 2, "new-key");
    WorldSessionRemember(A, 4, "transfer-key");
    WorldSessionRemember(B, 3, "other-channel");
    assert(!WorldSessionForget(A, 2, "old-key"));
    assert(WorldSessionForget(A, 4, "transfer-key"));
    WorldSessionRemember(B, 4, "transfer-key");
    struct _SocketConnection Connection = {0}; Connection.Userdata = A;
    WorldSocketOnDisconnect(&Socket, &Connection);
    assert(Sent == 1 && Accounts[0] == 2 && strcmp(Keys[0], "new-key") == 0);
    /* The other channel and the transferred session survive source restart. */
    assert(WorldSessionForget(B, 3, "other-channel"));
    assert(!WorldSessionForget(B, 4, "wrong-key"));
    WorldSessionRelease(&Server, B);
    assert(Sent == 2 && Accounts[1] == 4 && strcmp(Keys[1], "transfer-key") == 0);
    WorldSessionRelease(&Server, B); assert(Sent == 2); free(B);
    puts("World loss releases only its exact session keys; transfers and newer sessions survive: PASS"); return 0;
}
