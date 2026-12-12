#include <NetLib/Socket.h>
#include <sys/socket.h>
void LogMessage(Int32 level, CString message) {}
void FatalError(CString message) { abort(); }
Bool GetPlatformErrorMessage(CString buffer, Int32 length) { return false; }
int main(void) {
    int pair[2]; assert(socketpair(AF_UNIX,SOCK_STREAM,0,pair)==0);
    assert(PlatformSetSocketIOBlocking(pair[0],false));
    assert(fcntl(pair[0],F_GETFL)&O_NONBLOCK);
    UInt8 byte=0; Int32 count=-1;
    assert(PlatformSocketRecv(pair[0],&byte,1,&count) && count==0);
    assert(PlatformSocketSelect(pair[0],0));
    assert(PlatformSocketSend(pair[0],(UInt8 *)"x",1,&count) && count==1);
    assert(recv(pair[1],&byte,1,0)==1 && byte=='x');
    close(pair[1]);
    assert(!PlatformSocketRecv(pair[0],&byte,1,&count));
    assert(!PlatformSocketSend(pair[0],&byte,1,&count));
    close(pair[0]);
    return 0;
}
