#include "BotNet.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <stdlib.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

Void BotConnInitKeys(BotConn* Conn) {
    KeychainInit(&Conn->Keys, true);
    Conn->ReceivedLength = 0;
}

Void BotConnSeed(BotConn* Conn, UInt32 XorKey, UInt32 XorKeyIndex) {
    KeychainSeed(&Conn->Keys, XorKey, XorKeyIndex);
}

Void BotConnEncrypt(BotConn* Conn, UInt8* Packet, Int32 Length) {
    KeychainEncryptPacket(&Conn->Keys, Packet, Length);
}

Bool BotConnFeed(BotConn* Conn, const UInt8* Data, Int32 Length) {
    if (Length < 0 || Conn->ReceivedLength + Length > BOT_NET_BUFFER) return false;
    memcpy(Conn->Received + Conn->ReceivedLength, Data, (size_t)Length);
    Conn->ReceivedLength += Length;
    return true;
}

Int32 BotConnExtract(BotConn* Conn, UInt8** Packet) {
    if (Conn->ReceivedLength < 6) return 0;

    Int32 Length = KeychainGetPacketLength(&Conn->Keys, Conn->Received, Conn->ReceivedLength);
    if (Length < 6 || Length > BOT_NET_MAX_PACKET) return -1;
    if (Length > Conn->ReceivedLength) return 0;

    memset(Conn->Packet, 0, (size_t)Length + 8);
    memcpy(Conn->Packet, Conn->Received, (size_t)Length);
    KeychainDecryptPacket(&Conn->Keys, Conn->Packet, Length);
    Conn->ReceivedLength -= Length;
    memmove(Conn->Received, Conn->Received + Length, (size_t)Conn->ReceivedLength);
    *Packet = Conn->Packet;
    return Length;
}

Bool BotConnOpen(BotConn* Conn, CString Host, Int32 Port) {
    BotConnInitKeys(Conn);
    Conn->Socket = -1;

    struct addrinfo Hints = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM };
    struct addrinfo* Result = NULL;
    Char PortText[16];
    snprintf(PortText, sizeof(PortText), "%d", Port);
    if (getaddrinfo(Host, PortText, &Hints, &Result) != 0 || !Result) return false;

    Conn->Socket = socket(Result->ai_family, Result->ai_socktype, Result->ai_protocol);
    Bool Connected = Conn->Socket >= 0 && connect(Conn->Socket, Result->ai_addr, Result->ai_addrlen) == 0;
    freeaddrinfo(Result);
    if (!Connected) BotConnClose(Conn);
    return Connected;
}

Void BotConnClose(BotConn* Conn) {
    if (Conn->Socket >= 0) close(Conn->Socket);
    Conn->Socket = -1;
}

Bool BotConnSend(BotConn* Conn, const Void* Packet) {
    UInt16 Length = 0;
    memcpy(&Length, (const UInt8*)Packet + 2, sizeof(Length));
    if (Length < 10 || Conn->Socket < 0) return false;

    static UInt8 Wire[BOT_NET_MAX_PACKET + 8];
    memset(Wire, 0, (size_t)Length + 8);
    memcpy(Wire, Packet, Length);
    BotConnEncrypt(Conn, Wire, Length);

    Int32 Sent = 0;
    while (Sent < Length) {
        ssize_t Count = send(Conn->Socket, Wire + Sent, (size_t)(Length - Sent), MSG_NOSIGNAL);
        if (Count <= 0) {
            if (getenv("DUNGEONBOT_TRACE_AUTH")) fprintf(stderr, "bot_tx_failed fd=%d sent=%d errno=%d\n", Conn->Socket, Sent, errno);
            return false;
        }
        Sent += (Int32)Count;
    }
    if (getenv("DUNGEONBOT_TRACE_AUTH")) fprintf(stderr, "bot_tx fd=%d bytes=%d\n", Conn->Socket, Sent);
    return true;
}

Int32 BotConnPoll(BotConn* Conn, Int32 TimeoutMs, UInt8** Packet) {
    for (;;) {
        Int32 Length = BotConnExtract(Conn, Packet);
        if (Length != 0) return Length;
        if (Conn->Socket < 0) return -1;

        struct pollfd Descriptor = { .fd = Conn->Socket, .events = POLLIN };
        Int32 Ready = poll(&Descriptor, 1, TimeoutMs);
        if (Ready == 0) return 0;
        if (Ready < 0) return -1;

        UInt8 Chunk[16384];
        ssize_t Count = recv(Conn->Socket, Chunk, sizeof(Chunk), 0);
        if (Count <= 0 || !BotConnFeed(Conn, Chunk, (Int32)Count)) {
            BotConnClose(Conn);
            return -1;
        }
    }
}
