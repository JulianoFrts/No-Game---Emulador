#include "WorldSvr/IPCProcs.h"
#include "WorldSvr/ClientProtocol.h"
#include "WorldSvr/ClientProcedures.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
static unsigned sends, disconnects, requests;
static IPC_DATA_WORLD_REQPREMIUMSERVICE requested;
static unsigned char bytes[sizeof(S2C_DATA_GET_PREMIUM_SERVICE)];
static size_t length;
static SocketConnectionRef sent_connection;
Void SocketSend(SocketRef socket, SocketConnectionRef connection, Void* packet) {
    (void)socket; sent_connection=connection; length=((PacketRef)packet)->Length;
    assert(length<=sizeof(bytes)); memset(bytes,0,sizeof(bytes)); memcpy(bytes,packet,length); sends++;
}
Void SocketDisconnect(SocketRef socket, SocketConnectionRef connection) {
    (void)socket;(void)connection; disconnects++;
}
Void SocketSendAll(SocketRef socket, Void* packet) {
    (void)socket;
    requested = *(IPC_DATA_WORLD_REQPREMIUMSERVICE*)packet;
    requests++;
}
Void ServerBroadcastGuildUpdate323(ServerContextRef Server, RTCharacterRef Character) {
    (void)Server; (void)Character;
}
static void invoke(ServerContextRef s, SocketConnectionRef master, SocketConnectionRef client_connection,
                   ClientContextRef client, IPC_DATA_WORLD_ACKPREMIUMSERVICE* p) {
    OnWorldGetPremiumService(s,NULL,NULL,master,client_connection,client,NULL,NULL,p);
}
int main(void) {
    ServerContextRef server=calloc(1,sizeof(*server)); assert(server);
    struct _Socket socket={0}; struct _SocketConnection master={0}, connection={0};
    struct _ClientContext client={0}; server->ClientSocket=&socket; client.ClientVersion=681;
    IPC_DATA_WORLD_ACKPREMIUMSERVICE ack={0}; ack.Signature.Length=sizeof(ack);
    ack.ServiceType=1; ack.ExpiredAt=123456789;
    /* An acknowledgement can arrive after the player has gone away. */
    invoke(server,&master,NULL,NULL,&ack); assert(disconnects==0 && sends==0);
    invoke(server,&master,NULL,&client,&ack); assert(disconnects==0 && sends==0);
    invoke(server,&master,&connection,NULL,&ack); assert(disconnects==0 && sends==0);
    invoke(server,&master,&connection,&client,NULL); assert(disconnects==0 && sends==0);
    ack.Signature.Length=sizeof(ack)-1;
    invoke(server,&master,&connection,&client,&ack); assert(disconnects==0 && sends==0);
    ack.Signature.Length=sizeof(ack);
    invoke(server,&master,&connection,&client,&ack);
    assert(sends==1 && !disconnects && sent_connection==&connection && length==34);
    S2C_DATA_GET_PREMIUM_SERVICE* response=(void*)bytes;
    assert(response->Command==324 && response->ServiceType==1 && response->ExpirationDate==123456789);
    assert(response->Unknown1==0 && response->Unknown2==0 && response->Unknown3==0 && response->Unknown4==0);
    ack.ServiceType=0; ack.ExpiredAt=0;
    invoke(server,&master,&connection,&client,&ack);
    assert(sends==2 && length==34 && response->ServiceType==0 && response->ExpirationDate==0);
    client.ClientVersion=596;
    invoke(server,&master,&connection,&client,&ack);
    assert(sends==3 && length==sizeof(*response));
    assert(response->Command==324 && response->ServiceType==0 && response->ExpirationDate==0 && response->Unknown5==0);

    C2S_DATA_GET_PREMIUM_SERVICE_EP42 request = {0};
    request.Signature.Length = sizeof(request);
    client.ClientVersion = 681;
    client.Flags = CLIENT_FLAGS_VERIFIED;
    client.Account.AccountID = 2;
    connection.ID = 19;
    PROC_GET_PREMIUM_SERVICE_EP42(server, &socket, &client, &connection, NULL, NULL, &request);
    assert(requests == 1 && requested.Command == IPC_WORLD_REQPREMIUMSERVICE);
    assert(requested.AccountID == 2 && requested.ConnectionID == 19);
    request.Signature.Length--;
    PROC_GET_PREMIUM_SERVICE_EP42(server, &socket, &client, &connection, NULL, NULL, &request);
    assert(requests == 1);
    request.Signature.Length++;
    client.Flags = 0;
    PROC_GET_PREMIUM_SERVICE_EP42(server, &socket, &client, &connection, NULL, NULL, &request);
    assert(requests == 1 && disconnects == 1);
    free(server); return 0;
}

