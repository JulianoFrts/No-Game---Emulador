#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/CreateCharacter.h"
#include <assert.h>
#include <stdlib.h>

static S2C_DATA_CREATE_CHARACTER answer;
static int sent,disconnected;
Void SocketSend(SocketRef socket, SocketConnectionRef connection, Void *packet) {
    (void)socket;(void)connection;
    assert(((PacketRef)packet)->Length==sizeof(answer));memcpy(&answer,packet,sizeof(answer));sent++;
}
Void SocketSendAll(SocketRef socket, Void *packet) {(void)socket;(void)packet;abort();}
Void SocketDisconnect(SocketRef socket, SocketConnectionRef connection) {(void)socket;(void)connection;disconnected++;}
int main(void) {
    /* EP42 sender 0x14090ace8: extra byte at 16, slot 17, name length 18. */
    UInt8 ep42[25]={0}, normalized[34]={0};
    ((C2S_DATA_CREATE_CHARACTER*)ep42)->Signature.Length=sizeof(ep42);
    ((C2S_DATA_CREATE_CHARACTER*)ep42)->Style=0x1540000c;
    ep42[17]=2;ep42[18]=6;memcpy(ep42+19,"Sample",6);
    assert(Ep42NormalizeCreateCharacter(ep42,sizeof(ep42),normalized));
    C2S_DATA_CREATE_CHARACTER *fixed=(void*)normalized;
    assert(fixed->SlotIndex==2 && fixed->NameLength==6);
    assert(fixed->Signature.Length==24 && fixed->Style==0x1540000c);
    assert(memcmp(fixed->Name,"Sample",6)==0);
    assert(!Ep42NormalizeCreateCharacter(ep42,18,normalized));
    assert(!Ep42NormalizeCreateCharacter(ep42,24,normalized));
    ep42[18]=17;assert(!Ep42NormalizeCreateCharacter(ep42,sizeof(ep42),normalized));
    assert(Ep42CreateAuraAllowed(681,1));
    assert(!Ep42CreateAuraAllowed(275,1));
    assert(!Ep42CreateAuraAllowed(681,2));
    assert(Ep42CreateAuraAllowed(275,0));
    ClientContextRef client=calloc(1,sizeof(*client));assert(client);
    UInt8 buffer[64]={0};C2S_DATA_CREATE_CHARACTER *request=(void*)buffer;
    request->Signature.Length=sizeof(*request)+7;request->NameLength=7;memcpy(request->Name,"Example",7);
    client->Account.AccountID=2;client->Flags=CLIENT_FLAGS_CHARACTER_INDEX_LOADED;
    client->Account.CharacterSlotFlags=1;
    PROC_CREATE_CHARACTER(NULL,NULL,client,NULL,NULL,NULL,request);
    assert(sent==1 && answer.Command==134 && answer.Status==5); /* Invalid style, proper error opcode. */
    request->SlotIndex=250;
    PROC_CREATE_CHARACTER(NULL,NULL,client,NULL,NULL,NULL,request);
    assert(sent==2 && answer.Command==134 && answer.Status==5);
    request->SlotIndex=0;request->Signature.Length=sizeof(*request)+1;
    PROC_CREATE_CHARACTER(NULL,NULL,client,NULL,NULL,NULL,request);
    assert(sent==3 && answer.Command==134 && answer.Status==4);
    request->Signature.Length=10;
    PROC_CREATE_CHARACTER(NULL,NULL,client,NULL,NULL,NULL,request);
    assert(sent==3 && disconnected==1);
    ServerContextRef server=calloc(1,sizeof(*server));assert(server);
    server->RuntimeData=calloc(1,sizeof(*server->RuntimeData));assert(server->RuntimeData);
    SocketConnectionRef connection=calloc(1,sizeof(*connection));assert(connection);
    client->ClientVersion=681;client->Account.CharacterSlotFlags=4;
    client->Characters[0].ID=99;ep42[18]=6;
    PROC_CREATE_CHARACTER(server,NULL,client,connection,NULL,NULL,(void*)ep42);
    /* Slot 2 and native AuraCode 1 pass validation; deliberately absent class template. */
    assert(sent==4 && answer.Command==134 && answer.Status==CREATE_CHARACTER_STATUS_DBERROR);
    ((C2S_DATA_CREATE_CHARACTER*)ep42)->Style=0x1640000c;
    PROC_CREATE_CHARACTER(server,NULL,client,connection,NULL,NULL,(void*)ep42);
    assert(sent==5 && answer.Status==CREATE_CHARACTER_STATUS_NOT_ALLOWED);
    client->ClientVersion=275;
    PROC_CREATE_CHARACTER(server,NULL,client,connection,NULL,NULL,fixed);
    assert(sent==6 && answer.Status==CREATE_CHARACTER_STATUS_NOT_ALLOWED);
    free(connection);free(server->RuntimeData);free(server);
    free(client);return 0;
}

