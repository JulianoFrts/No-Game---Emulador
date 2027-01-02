#include "Socket.h"

static Bool kIsSocketLibraryLoaded = false;

// TODO: WSACleanup(); is missing!
Void PlatformLoadSocketLibrary() {
    if (kIsSocketLibraryLoaded) return;

    kIsSocketLibraryLoaded = true;

#ifdef _WIN32
    WSADATA WSAData = { 0 };
    Int32 Result = WSAStartup(MAKEWORD(2, 2), &WSAData);
    if (Result != 0) {
        Char MessageBuffer[50] = { 0 };

        if (!GetPlatformErrorMessage(MessageBuffer, sizeof(MessageBuffer)))
            strcpy(MessageBuffer, "Socket library loading failed!");

        FatalError(MessageBuffer);
    }
#endif
}

Bool PlatformSetSocketIOBlocking(
    SocketHandle Handle,
    Bool Blocking
) {
   if (Handle < 0) return false;

#ifdef _WIN32
   u_long Mode = Blocking ? 0 : 1;
   return (ioctlsocket(Handle, FIONBIO, &Mode) == 0) ? true : false;
#else
   int Flags = fcntl(Handle, F_GETFL, 0);
   if (Flags == -1) return false;
    Flags = Blocking ? (Flags & ~O_NONBLOCK) : (Flags | O_NONBLOCK);
   return (fcntl(Handle, F_SETFL, Flags) == 0) ? true : false;
#endif
}

Bool PlatformSocketAccept(SocketHandle Handle, struct sockaddr* Address, Int32 Length, SocketHandle* Result) {
#ifdef _WIN32
    int size=Length;
#else
    socklen_t size=(socklen_t)Length;
#endif
    SocketHandle client=accept(Handle,Address,&size);
#ifdef _WIN32
    if (client==INVALID_SOCKET) return false;
#else
    if (client<0) return false;
#endif
    if (!PlatformSetSocketIOBlocking(client,false)) { PlatformSocketClose(client); return false; }
    *Result=client; return true;
}

Int32 PlatformSocketConnect(
    SocketHandle Handle,
    const struct sockaddr* Address,
    Int32 Length
) {
    Int32 Result = connect(Handle, Address, Length);
    if (Result == 0) return 0;

#if _WIN32
    return (Result == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) ? 1 : -1;
#else
    return (Result == -1 && errno == EINPROGRESS) ? 1 : -1;
#endif
}

Bool PlatformSocketSelect(SocketHandle Handle, Timestamp Timeout) {
#ifndef _WIN32
    if (Handle<0 || Handle>=FD_SETSIZE) return false;
#endif
    fd_set writeSet, errorSet;
    FD_ZERO(&writeSet); FD_ZERO(&errorSet);
    FD_SET(Handle,&writeSet); FD_SET(Handle,&errorSet);
    struct timeval timeout={(long)(Timeout/1000),(long)((Timeout%1000)*1000)};
#ifdef _WIN32
    int count=0;
#else
    int count=Handle+1;
#endif
    int result=select(count,NULL,&writeSet,&errorSet,&timeout);
    if (result<=0 || FD_ISSET(Handle,&errorSet) || !FD_ISSET(Handle,&writeSet)) return false;
    int error=0;
#ifdef _WIN32
    int size=sizeof(error);
#else
    socklen_t size=sizeof(error);
#endif
    return getsockopt(Handle,SOL_SOCKET,SO_ERROR,(char *)&error,&size)==0 && error==0;
}

Int32 PlatformSocketLastError(void) {
#ifdef _WIN32
    return (Int32)WSAGetLastError();
#else
    return (Int32)errno;
#endif
}
Bool PlatformSocketErrorWouldRetry(Int32 Error) {
#ifdef _WIN32
    return Error==WSAEWOULDBLOCK || Error==WSAEINTR;
#else
    return Error==EAGAIN || Error==EWOULDBLOCK || Error==EINTR;
#endif
}
static Bool PlatformSocketWouldRetry(void) {
    return PlatformSocketErrorWouldRetry(PlatformSocketLastError());
}
Int32 PlatformSocketRecvStatus(SocketHandle Handle, UInt8* Buffer, Int32 Length, Int32* ReadLength, Int32* ErrorCode) {
    *ReadLength=0;
    if (ErrorCode) *ErrorCode=0;
    if (Length<=0) {
        if (ErrorCode) *ErrorCode=PlatformSocketLastError();
        return PLATFORM_SOCKET_IO_ERROR;
    }
    int result=recv(Handle,(char *)Buffer,Length,0);
    if (result>0) { *ReadLength=result; return PLATFORM_SOCKET_IO_DATA; }
    if (result==0) return PLATFORM_SOCKET_IO_PEER_CLOSED;
    Int32 error=PlatformSocketLastError();
    if (ErrorCode) *ErrorCode=error;
    return PlatformSocketErrorWouldRetry(error) ? PLATFORM_SOCKET_IO_WOULD_RETRY : PLATFORM_SOCKET_IO_ERROR;
}
Bool PlatformSocketRecv(SocketHandle Handle, UInt8* Buffer, Int32 Length, Int32* ReadLength) {
    Int32 error=0;
    Int32 status=PlatformSocketRecvStatus(Handle,Buffer,Length,ReadLength,&error);
    return status==PLATFORM_SOCKET_IO_DATA || status==PLATFORM_SOCKET_IO_WOULD_RETRY;
}
Bool PlatformSocketSend(SocketHandle Handle, UInt8* Buffer, Int32 Length, Int32* Written) {
    *Written=0;
    if (Length<=0) return false;
#ifdef _WIN32
    int flags=0;
#else
    int flags=MSG_NOSIGNAL;
#endif
    int result=send(Handle,(char *)Buffer,Length,flags);
    if (result>0) { *Written=result; return true; }
    return result<0 && PlatformSocketWouldRetry();
}

Void PlatformSocketClose(
    SocketHandle Handle
) {
#if _WIN32
    closesocket(Handle);
#else
    close(Handle);
#endif
}

Void PlatformSocketAddressToString(
    SocketAddress Address,
    Int32 Length,
    CString Buffer
) {
    Char* Result = inet_ntoa(Address.sin_addr);
    if (Length > 0) snprintf(Buffer, (size_t)Length, "%s", Result ? Result : "");
}