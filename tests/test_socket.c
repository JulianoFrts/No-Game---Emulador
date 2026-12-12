/* Exercise real transport code with deterministic short writes and no network. */
#include <NetLib/Socket.h>

Bool SocketFetchReadBuffer(SocketRef, SocketConnectionRef);
Bool SocketFlushWriteBuffer(SocketRef, SocketConnectionRef);
static int received, encrypted, send_calls, wire_length;
static UInt8 wire[128];
static int accept_pending, next_handle = 100, owner_count;
static SocketHandle last_send_handle = -1;
/* What a server keeps per client: the pointer to its connection and the handle it must reach. */
static struct { SocketConnectionRef Connection; SocketHandle Handle; } owners[64];

static void on_receive(SocketRef socket, SocketConnectionRef connection, PacketRef packet) {
    assert(packet->Length == 8);
    ++received;
}
static void on_send(SocketRef socket, SocketConnectionRef connection, PacketRef packet) {}
static void on_connect(SocketRef socket, SocketConnectionRef connection) {
    owners[owner_count].Connection = connection;
    owners[owner_count].Handle = connection->Handle;
    connection->Binding = &owners[owner_count].Connection;
    ++owner_count;
}
static void on_disconnect(SocketRef socket, SocketConnectionRef connection) {}

ssize_t __wrap_send(int fd, const void *buffer, size_t length, int flags) {
    ++send_calls;
    if (send_calls == 2) { errno = EAGAIN; return -1; }
    size_t count = send_calls == 1 && length > 3 ? 3 : length;
    memcpy(wire + wire_length, buffer, count);
    wire_length += count;
    return count;
}
Bool PlatformSocketSend(SocketHandle handle, UInt8 *buffer, Int32 length, Int32 *written) {
    last_send_handle = handle;
    ssize_t result = __wrap_send(handle, buffer, length, 0);
    *written = result > 0 ? result : 0;
    return result >= 0 || errno == EAGAIN;
}
/* Cipher mock checks transport ownership (encrypt once), not cipher correctness. */
void KeychainEncryptPacket(KeychainRef key, UInt8 *packet, Int32 length) {
    ++encrypted;
    for (int i=4; i<length; ++i) packet[i] ^= 0xa5;
}
void KeychainDecryptPacket(KeychainRef key, UInt8 *packet, Int32 length) {}
Int32 KeychainGetPacketLength(KeychainRef key, UInt8 *packet, Int32 length) { return ((PacketRef)packet)->Length; }
void KeychainInit(KeychainRef key, Bool client) {}
void KeychainSeed(KeychainRef key, UInt32 seed, UInt32 step) {}
void PlatformLoadSocketLibrary(void) {}
Bool PlatformSetSocketIOBlocking(SocketHandle h, Bool b) { return true; }
Bool PlatformSocketAccept(SocketHandle h, struct sockaddr *a, Int32 l, SocketHandle *r) {
    if (accept_pending < 1) return false;
    --accept_pending;
    *r = ++next_handle;
    return true;
}
Int32 PlatformSocketConnect(SocketHandle h, const struct sockaddr *a, Int32 l) { return 1; }
Bool PlatformSocketSelect(SocketHandle h, Timestamp t) { return false; }
Bool PlatformSocketRecv(SocketHandle h, UInt8 *b, Int32 l, Int32 *r) { *r=0; return true; }
void PlatformSocketClose(SocketHandle h) {}
void PlatformSocketAddressToString(SocketAddress a, Int32 l, CString b) {}
void LogMessage(Int32 l, CString m) {}
void LogMessageFormat(Int32 l, CString m, ...) {}
void FatalError(CString m) { fprintf(stderr,"%s\n",m); abort(); }
Bool GetPlatformErrorMessage(CString b, Int32 l) { return false; }

int main(int argc, char **argv) {
    assert(argc == 2);
    struct _Socket socket = {0};
    SocketConnectionRef connection = calloc(1,sizeof(*connection));
    assert(connection);
    socket.Flags = SOCKET_FLAGS_LISTENING | SOCKET_FLAGS_PLAIN;
    socket.OnReceived = on_receive;
    socket.OnSend = on_send;
    const UInt8 frame[8] = {0xe2,0xb7,8,0,0x11,0x22,0x33,0x44};
    if (strcmp(argv[1],"leave_keeps_others")==0) {
        /* Players A, B, C; B leaves to the character selection and comes back as D. C must keep receiving its own packets. */
        SocketInitPlainServer(&socket,8,on_connect,on_disconnect,on_send,on_receive,NULL);
        socket.Flags |= SOCKET_FLAGS_LISTENING;
        for (int i=0;i<3;++i) { accept_pending=1; SocketUpdate(&socket); }
        assert(owner_count==3 && socket.Connections.Count==3);
        SocketDisconnect(&socket,owners[1].Connection);
        SocketUpdate(&socket);
        assert(socket.Connections.Count==2);
        assert(owners[0].Connection==ArrayGetElementAtIndex(&socket.Connections,0));
        assert(owners[2].Connection==ArrayGetElementAtIndex(&socket.Connections,1));
        assert(owners[2].Connection->Handle==owners[2].Handle);
        accept_pending=1;
        SocketUpdate(&socket);
        assert(owner_count==4 && socket.Connections.Count==3);
        assert(owners[2].Connection!=owners[3].Connection);
        send_calls=10; /* no partial write here, only the destination matters */
        SocketSend(&socket,owners[2].Connection,(Void*)frame);
        SocketUpdate(&socket);
        assert(last_send_handle==owners[2].Handle);
        ArrayDeinitialize(&socket.Connections);
    } else if (strcmp(argv[1],"growth_keeps_others")==0) {
        /* No connection limit: the array grows by realloc and every connection may move */
        SocketInitPlainServer(&socket,-1,on_connect,on_disconnect,on_send,on_receive,NULL);
        socket.Flags |= SOCKET_FLAGS_LISTENING;
        Int32 initial_capacity=socket.Connections.Capacity;
        for (int i=0;i<=initial_capacity;++i) { accept_pending=1; SocketUpdate(&socket); }
        assert(socket.Connections.Capacity>initial_capacity);
        for (int i=0;i<owner_count;++i) {
            assert(owners[i].Connection==ArrayGetElementAtIndex(&socket.Connections,i));
            assert(owners[i].Connection->Handle==owners[i].Handle);
        }
        ArrayDeinitialize(&socket.Connections);
    } else if (strcmp(argv[1],"fragment")==0) {
        memcpy(connection->ReadBuffer,frame,5);
        connection->ReadBufferOffset=5;
        assert(SocketFetchReadBuffer(&socket,connection));
        assert(received==0);
        memcpy(connection->ReadBuffer+5,frame+5,3);
        connection->ReadBufferOffset=8;
        assert(SocketFetchReadBuffer(&socket,connection));
        assert(received==1 && connection->ReadBufferOffset==0);
        memcpy(connection->ReadBuffer,frame,8);
        memcpy(connection->ReadBuffer+8,frame,8);
        connection->ReadBufferOffset=16;
        assert(SocketFetchReadBuffer(&socket,connection));
        assert(received==3 && connection->ReadBufferOffset==0);
    } else if (strcmp(argv[1],"invalid")==0) {
        memset(connection->ReadBuffer,0,4);
        connection->ReadBufferOffset=4;
        assert(!SocketFetchReadBuffer(&socket,connection));
        assert(connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED);
    } else {
        UInt8 expected[8];
        memcpy(expected,frame,8);
        if (strcmp(argv[1],"encrypted")==0) {
            socket.Flags=SOCKET_FLAGS_LISTENING | SOCKET_FLAGS_ENCRYPTED;
            for (int i=4;i<8;++i) expected[i]^=0xa5;
        }
        memcpy(connection->WriteBuffer,frame,8);
        connection->WriteBufferOffset=8;
        for (int i=0;i<5;++i) SocketFlushWriteBuffer(&socket,connection);
        assert(!(connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED));
        assert(wire_length==8 && memcmp(wire,expected,8)==0);
        assert(connection->WriteBufferOffset==0);
        assert(encrypted==(strcmp(argv[1],"encrypted")==0));
    }
    free(connection);
    return 0;
}

Timestamp GetMonotonicMilliseconds(void) { return 1000; }
