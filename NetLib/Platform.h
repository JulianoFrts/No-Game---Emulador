#pragma once

#include "Base.h"

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
#else
    #include <arpa/inet.h>
    #include <netinet/in.h>
    #include <netdb.h>
    #include <sys/socket.h>
    #include <unistd.h>
    #include <fcntl.h>
#endif

#ifdef _WIN32
typedef SOCKET SocketHandle;
#else
typedef Int32 SocketHandle;
#endif

typedef struct sockaddr_in SocketAddress;

Void PlatformLoadSocketLibrary();

Bool PlatformSetSocketIOBlocking(
    SocketHandle Handle,
    Bool Blocking
);

Bool PlatformSocketAccept(
    SocketHandle Handle,
    struct sockaddr* Address,
    Int32 Length,
    SocketHandle* Result
);

Int32 PlatformSocketConnect(
    SocketHandle Handle,
    const struct sockaddr* Address,
    Int32 Length
);

Bool PlatformSocketSelect(
    SocketHandle Handle,
    Timestamp Timeout
);

enum {
    PLATFORM_SOCKET_IO_ERROR = -1,
    PLATFORM_SOCKET_IO_PEER_CLOSED = 0,
    PLATFORM_SOCKET_IO_DATA = 1,
    PLATFORM_SOCKET_IO_WOULD_RETRY = 2,
};

Bool PlatformSocketRecv(
    SocketHandle Handle,
    UInt8* Buffer,
    Int32 Length,
    Int32* ReadLength
);

/* Como PlatformSocketRecv, mas separa peer fechado (0) de erro real (-1) e devolve o codigo do SO em ErrorCode.
   Em PLATFORM_SOCKET_IO_WOULD_RETRY nao houve dado nem fechamento (EAGAIN/EWOULDBLOCK/EINTR). */
Int32 PlatformSocketRecvStatus(
    SocketHandle Handle,
    UInt8* Buffer,
    Int32 Length,
    Int32* ReadLength,
    Int32* ErrorCode
);

/* Ultimo codigo de erro do SO (WSAGetLastError no Windows, errno no POSIX). Usado para diagnosticar falhas de send/recv. */
Int32 PlatformSocketLastError(void);

Bool PlatformSocketErrorWouldRetry(Int32 Error);

Void PlatformSocketClose(
    SocketHandle Handle
);

Bool PlatformSocketSend(SocketHandle Handle, UInt8* Buffer, Int32 Length, Int32* Written);

Void PlatformSocketAddressToString(
    SocketAddress Address,
    Int32 Length,
    CString Buffer
);
