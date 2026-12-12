#include <IPCProtocol.h>
#include <Enumerations.h>

/*
 * Acts as a WorldSvr against a running MasterSvr, using the same NetLib socket and IPC structs.
 * Environment: CABAL_TEST_MASTER_HOST, CABAL_TEST_MASTER_PORT, CABAL_TEST_ACCOUNT_ID.
 * Prints the created ids so the caller can check the rows in PostgreSQL.
 */

enum { STEP_TIMEOUT = 10000 };

static struct {
    SocketConnectionRef Connection;
    Bool Disconnected;
    UInt16 Command;
    Int32 Length;
    UInt8 Buffer[0x20000];
} Context;

static struct _RTCharacterInfo kInfo;
static struct _RTCharacterInventoryInfo kInventory;

static Void OnConnect(SocketRef Socket, SocketConnectionRef Connection) {
    Context.Connection = Connection;
}

static Void OnDisconnect(SocketRef Socket, SocketConnectionRef Connection) {
    Context.Connection = NULL;
    Context.Disconnected = true;
}

static Void OnReceived(SocketRef Socket, SocketConnectionRef Connection, PacketRef Packet) {
    struct { IPC_DATA_SIGNATURE; } *Header = (void *)Packet;
    if (Header->Command == IPC_AUTH_NFYWORLDLIST) return;
    assert(Packet->Length <= (Int32)sizeof(Context.Buffer));
    Context.Command = Header->Command;
    Context.Length = Packet->Length;
    memcpy(Context.Buffer, Packet, Packet->Length);
}

static Void *Await(SocketRef Socket, UInt16 Command) {
    Context.Command = 0;
    Timestamp Deadline = GetMonotonicMilliseconds() + STEP_TIMEOUT;
    while (Context.Command != Command) {
        if (Context.Disconnected || GetMonotonicMilliseconds() > Deadline) {
            fprintf(stderr, "FAIL: no reply %d\n", Command);
            exit(1);
        }
        SocketUpdate(Socket);
    }
    return Context.Buffer;
}

static Void Check(Bool Condition, CString Message) {
    if (!Condition) {
        fprintf(stderr, "FAIL: %s\n", Message);
        exit(1);
    }
    fprintf(stdout, "ok: %s\n", Message);
}

static Void Fill(Void *Memory, Int32 Length, UInt8 Seed) {
    for (Int32 Index = 0; Index < Length; Index++) ((UInt8 *)Memory)[Index] = (UInt8)(Index * 7 + Seed);
}

static UInt32 SendSync(SocketRef Socket, Int32 AccountID, Int32 CharacterID, UInt32 Sequence, Bool Truncate) {
    IPC_DATA_WORLD_REQDBSYNC *Request = PacketInit(IPC_DATA_WORLD_REQDBSYNC);
    Request->Command = IPC_WORLD_REQDBSYNC;
    Request->AccountID = AccountID;
    Request->CharacterID = CharacterID;
    Request->DBSyncSequence = Sequence;
    Request->DBSyncMask = RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_INVENTORY;
    Request->DBSyncPriority = RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
    PacketAppendMemoryCopy(&kInfo, sizeof(kInfo));
    PacketAppendMemoryCopy(&kInventory, Truncate ? (Int32)sizeof(kInventory) - 1 : (Int32)sizeof(kInventory));
    SocketSend(Socket, Context.Connection, Request);

    IPC_DATA_WORLD_ACKDBSYNC *Response = Await(Socket, IPC_WORLD_ACKDBSYNC);
    Check(Response->DBSyncSequence == Sequence, "DBSync ACK echoes the sequence");
    return Response->DBSyncMaskFailure;
}

int main(void) {
    CString Host = getenv("CABAL_TEST_MASTER_HOST");
    CString Port = getenv("CABAL_TEST_MASTER_PORT");
    CString Account = getenv("CABAL_TEST_ACCOUNT_ID");
    if (!Host || !Port || !Account) {
        fprintf(stderr, "CABAL_TEST_MASTER_* not set, skipping\n");
        return 77;
    }

    Int32 AccountID = atoi(Account);
    Check(sizeof(IPC_DATA_WORLD_ACKGETCHARACTER) <= SOCKET_MAX_PACKET_SIZE, "ACKGETCHARACTER fits in one IPC packet");

    static struct _Socket SocketMemory;
    SocketRef Socket = &SocketMemory;
    SocketInitPlainServer(Socket, 1, &OnConnect, &OnDisconnect, NULL, &OnReceived, NULL);

    Timestamp Deadline = GetMonotonicMilliseconds() + STEP_TIMEOUT;
    while (!Context.Connection && GetMonotonicMilliseconds() < Deadline) {
        if (!(Socket->Flags & (SOCKET_FLAGS_CONNECTING | SOCKET_FLAGS_CONNECTED))) {
            SocketConnect(Socket, Host, (UInt16)atoi(Port), 0);
        }
        SocketUpdate(Socket);
    }
    Check(Context.Connection != NULL, "connected to MasterSvr");

    /* WorldID 20 does not collide with a real WorldSvr */
    IPC_DATA_WORLD_REQCONNECT *Connect = PacketInit(IPC_DATA_WORLD_REQCONNECT);
    Connect->Command = IPC_WORLD_REQCONNECT;
    Connect->WorldID = 20;
    memcpy(Connect->WorldHost, "127.0.0.1", 10);
    Connect->WorldPort = 38199;
    Connect->MaxPlayerCount = 1;
    SocketSend(Socket, Context.Connection, Connect);
    IPC_DATA_WORLD_ACKCONNECT *Connected = Await(Socket, IPC_WORLD_ACKCONNECT);
    Check(Connected->Success, "world registered");

    /* Account: created on first request by MasterDBGetOrCreateAccount */
    IPC_DATA_WORLD_REQGETCHARACTERS *GetCharacters = PacketInit(IPC_DATA_WORLD_REQGETCHARACTERS);
    GetCharacters->Command = IPC_WORLD_REQGETCHARACTERS;
    GetCharacters->AccountID = AccountID;
    SocketSend(Socket, Context.Connection, GetCharacters);
    IPC_DATA_WORLD_ACKGETCHARACTERS *Characters = Await(Socket, IPC_WORLD_ACKGETCHARACTERS);
    Check(Characters->Characters[0].ID == 0, "new account has no characters");

    /* Character */
    Char Name[MAX_CHARACTER_NAME_LENGTH + 1] = { 0 };
    snprintf(Name, sizeof(Name), "Test%d", AccountID % 100000);
    IPC_DATA_WORLD_REQCREATECHARACTER *Create = PacketInit(IPC_DATA_WORLD_REQCREATECHARACTER);
    Create->Command = IPC_WORLD_REQCREATECHARACTER;
    Create->AccountID = AccountID;
    Create->SlotIndex = 0;
    Create->NameLength = (UInt8)strlen(Name);
    memcpy(Create->Name, Name, Create->NameLength);
    Fill(&Create->CharacterData, sizeof(Create->CharacterData), 1);
    Fill(&Create->CharacterInventory, sizeof(Create->CharacterInventory), 2);
    SocketSend(Socket, Context.Connection, Create);
    IPC_DATA_WORLD_ACKCREATECHARACTER *Created = Await(Socket, IPC_WORLD_ACKCREATECHARACTER);
    Check(Created->Status == CREATE_CHARACTER_STATUS_SUCCESS, "character created");
    Int32 CharacterID = Created->Character.ID;
    Check(CharacterID > 0, "character id returned");

    /* Save: new info and inventory, then rejected requests */
    Fill(&kInfo, sizeof(kInfo), 101);
    Fill(&kInventory, sizeof(kInventory), 202);
    Check(SendSync(Socket, AccountID, CharacterID, 1, false) == 0, "DBSync saved info and inventory");

    struct _RTCharacterInfo SavedInfo = kInfo;
    struct _RTCharacterInventoryInfo SavedInventory = kInventory;
    Fill(&kInfo, sizeof(kInfo), 55);
    Fill(&kInventory, sizeof(kInventory), 66);
    Check(SendSync(Socket, AccountID + 1, CharacterID, 2, false) != 0, "DBSync for another account is rejected");
    Check(SendSync(Socket, AccountID, CharacterID, 3, true) != 0, "DBSync with a short block is rejected");

    /* Reload */
    IPC_DATA_WORLD_REQGETCHARACTER *Get = PacketInit(IPC_DATA_WORLD_REQGETCHARACTER);
    Get->Command = IPC_WORLD_REQGETCHARACTER;
    Get->AccountID = AccountID;
    Get->CharacterID = CharacterID;
    SocketSend(Socket, Context.Connection, Get);
    IPC_DATA_WORLD_ACKGETCHARACTER *Loaded = Await(Socket, IPC_WORLD_ACKGETCHARACTER);
    Check(Loaded->Success, "character reloaded");
    Check(Context.Length == (Int32)sizeof(IPC_DATA_WORLD_ACKGETCHARACTER), "reload packet has the full length");
    Check(strcmp(Loaded->Character.Name, Name) == 0, "name preserved");
    Check(memcmp(&Loaded->Character.CharacterData, &SavedInfo, sizeof(SavedInfo)) == 0, "info equals the saved block");
    Check(memcmp(&Loaded->Character.InventoryData, &SavedInventory, sizeof(SavedInventory)) == 0, "inventory equals the saved block");

    fprintf(stdout, "ACCOUNT_ID=%d CHARACTER_ID=%d NAME=%s\n", AccountID, CharacterID, Name);
    return 0;
}
