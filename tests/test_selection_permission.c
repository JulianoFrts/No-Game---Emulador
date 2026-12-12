#include "WorldSvr/ClientProcedures.h"
#include <assert.h>
#include <stdlib.h>
static UInt8 response[32];
static int sent,disconnected;
Void SocketSend(SocketRef socket,SocketConnectionRef connection,Void *packet) {
    (void)socket;(void)connection;
    PacketRef p=packet;
    assert(p->Length<=sizeof(response));
    memcpy(response,packet,p->Length);sent++;
}
Void SocketDisconnect(SocketRef socket,SocketConnectionRef connection) {(void)socket;(void)connection;disconnected++;}
int main(void) {
    struct _ClientContext client={0};
    RTCharacterRef character=calloc(1,sizeof(*character));assert(character);
    character->SyncMask=RUNTIME_CHARACTER_SYNC_INFO;
    client.Account.AccountID=2;client.Flags=CLIENT_FLAGS_VERIFIED;
    C2S_DATA_REQUEST_CHARACTER_SELECTION request={0};request.Signature.Length=sizeof(request);
    PROC_REQUEST_CHARACTER_SELECTION(NULL,NULL,&client,NULL,NULL,character,&request);
    const UInt8 expected[]={0xe2,0xb7,7,0,0xd9,3,1};
    assert(sent==1 && disconnected==0 && memcmp(response,expected,sizeof(expected))==0);
    assert(character->SyncMask==RUNTIME_CHARACTER_SYNC_INFO && client.Flags==CLIENT_FLAGS_VERIFIED);
    client.Flags=0;
    PROC_REQUEST_CHARACTER_SELECTION(NULL,NULL,&client,NULL,NULL,character,&request);
    assert(sent==1 && disconnected==1);
    client.Flags=CLIENT_FLAGS_VERIFIED;request.Signature.Length--;
    PROC_REQUEST_CHARACTER_SELECTION(NULL,NULL,&client,NULL,NULL,character,&request);
    assert(sent==1 && disconnected==2);
    free(character);return 0;
}
