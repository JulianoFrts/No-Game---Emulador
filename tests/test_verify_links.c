#include <IPCProtocol.h>

/*
 * Plays AuthSvr (the MasterSvr connects to it) and WorldSvr (connects to the MasterSvr) at once,
 * and checks that VERIFYLINKS reaches the world with the client address seen by the auth server.
 * Runs inside the compose network as host "auth": CABAL_TEST_MASTER_HOST, CABAL_TEST_MASTER_PORT, CABAL_TEST_AUTH_PORT.
 */

enum { STEP_TIMEOUT = 15000 };

struct Peer {
    SocketConnectionRef Connection;
    UInt16 Command;
    UInt8 Buffer[0x20000];
};

static struct Peer Auth, World;
static struct _Socket AuthSocketMemory, WorldSocketMemory;

static Void OnConnect(SocketRef Socket, SocketConnectionRef Connection) {
    ((struct Peer *)Socket->Userdata)->Connection = Connection;
}

static Void OnDisconnect(SocketRef Socket, SocketConnectionRef Connection) {
    ((struct Peer *)Socket->Userdata)->Connection = NULL;
}

static Void OnReceived(SocketRef Socket, SocketConnectionRef Connection, PacketRef Packet) {
    struct Peer *Peer = Socket->Userdata;
    struct { IPC_DATA_SIGNATURE; } *Header = (void *)Packet;
    if (Header->Command == IPC_AUTH_NFYWORLDLIST || Header->Command == IPC_AUTH_REQCONNECT) {
        if (Header->Command == IPC_AUTH_REQCONNECT) {
            IPC_DATA_AUTH_ACKCONNECT *Response = PacketInit(IPC_DATA_AUTH_ACKCONNECT);
            Response->Command = IPC_AUTH_ACKCONNECT;
            Response->Success = true;
            SocketSend(Socket, Connection, Response);
        }
        return;
    }
    Peer->Command = Header->Command;
    memcpy(Peer->Buffer, Packet, Packet->Length);
}

static Void Update(void) {
    SocketUpdate(&AuthSocketMemory);
    SocketUpdate(&WorldSocketMemory);
}

static Void *Await(struct Peer *Peer, UInt16 Command) {
    Peer->Command = 0;
    Timestamp Deadline = GetMonotonicMilliseconds() + STEP_TIMEOUT;
    while (Peer->Command != Command) {
        if (GetMonotonicMilliseconds() > Deadline) {
            fprintf(stderr, "FAIL: no packet %d\n", Command);
            exit(1);
        }
        Update();
    }
    return Peer->Buffer;
}

static Void Check(Bool Condition, CString Message) {
    if (!Condition) {
        fprintf(stderr, "FAIL: %s\n", Message);
        exit(1);
    }
    fprintf(stdout, "ok: %s\n", Message);
}

int main(void) {
    CString MasterHost = getenv("CABAL_TEST_MASTER_HOST");
    CString MasterPort = getenv("CABAL_TEST_MASTER_PORT");
    CString AuthPort = getenv("CABAL_TEST_AUTH_PORT");
    if (!MasterHost || !MasterPort || !AuthPort) {
        fprintf(stderr, "CABAL_TEST_* not set, skipping\n");
        return 77;
    }

    SocketInitPlainServer(&AuthSocketMemory, 1, &OnConnect, &OnDisconnect, NULL, &OnReceived, &Auth);
    SocketListen(&AuthSocketMemory, (UInt16)atoi(AuthPort));
    SocketInitPlainServer(&WorldSocketMemory, 1, &OnConnect, &OnDisconnect, NULL, &OnReceived, &World);

    Timestamp Deadline = GetMonotonicMilliseconds() + STEP_TIMEOUT;
    while ((!Auth.Connection || !World.Connection) && GetMonotonicMilliseconds() < Deadline) {
        if (!(WorldSocketMemory.Flags & (SOCKET_FLAGS_CONNECTING | SOCKET_FLAGS_CONNECTED))) {
            SocketConnect(&WorldSocketMemory, MasterHost, (UInt16)atoi(MasterPort), 0);
        }
        Update();
    }
    Check(Auth.Connection != NULL, "MasterSvr connected to the fake AuthSvr");
    Check(World.Connection != NULL, "fake WorldSvr connected to the MasterSvr");

    IPC_DATA_WORLD_REQCONNECT *Connect = PacketInit(IPC_DATA_WORLD_REQCONNECT);
    Connect->Command = IPC_WORLD_REQCONNECT;
    Connect->WorldID = 1;
    memcpy(Connect->WorldHost, "127.0.0.1", 10);
    Connect->WorldPort = 38121;
    Connect->MaxPlayerCount = 1;
    SocketSend(&WorldSocketMemory, World.Connection, Connect);
    IPC_DATA_WORLD_ACKCONNECT *Connected = Await(&World, IPC_WORLD_ACKCONNECT);
    Check(Connected->Success, "world 1 registered");

    IPC_DATA_AUTH_VERIFYLINKS *Verify = PacketInit(IPC_DATA_AUTH_VERIFYLINKS);
    Verify->Command = IPC_AUTH_VERIFYLINKS;
    Verify->ConnectionID = 5;
    Verify->ServerID = 1;
    Verify->WorldID = 1;
    Verify->AccountID = 920001;
    Verify->AuthKey = 42;
    Verify->EntityID = 7;
    Verify->ClientVersion = 681;
    memcpy(Verify->SessionIP, "10.1.2.3", 9);
    SocketSend(&AuthSocketMemory, Auth.Connection, Verify);

    IPC_DATA_WORLD_VERIFYLINKS *Forwarded = Await(&World, IPC_WORLD_VERIFYLINKS);
    Check(Forwarded->ConnectionID == 5 && Forwarded->AuthKey == 42 && Forwarded->EntityID == 7, "VERIFYLINKS forwarded with session keys");
    Check(Forwarded->Account.AccountID == 920001, "VERIFYLINKS carries the account");
    Check(Forwarded->ClientVersion == 681, "VERIFYLINKS carries the negotiated client profile");
    Check(strncmp(Forwarded->SessionIP, "10.1.2.3", MAX_ADDRESSIP_LENGTH + 1) == 0, "VERIFYLINKS carries the client address from AuthSvr");

    IPC_DATA_WORLD_VERIFYRESULT *Result = PacketInit(IPC_DATA_WORLD_VERIFYRESULT);
    Result->Command = IPC_WORLD_VERIFYRESULT;
    Result->ConnectionID = Forwarded->ConnectionID;
    Result->ServerID = Forwarded->ServerID;
    Result->WorldID = Forwarded->WorldID;
    Result->AccountID = Forwarded->Account.AccountID;
    Result->Status = 1;
    SocketSend(&WorldSocketMemory, World.Connection, Result);

    IPC_DATA_AUTH_VERIFYRESULT *Verified = Await(&Auth, IPC_AUTH_VERIFYRESULT);
    Check(Verified->ConnectionID == 5 && Verified->Status == 1, "VERIFYRESULT returned to AuthSvr");
    return 0;
}
