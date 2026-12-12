#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include "../WorldSvr/ClientProcedures.h"
#include "../WorldSvr/WardrobeNames.h"
static unsigned sends;
static uint8_t sent[10];
Void SocketSend(SocketRef s, SocketConnectionRef c, Void *packet) {
    (void)s; (void)c; memcpy(sent,packet,sizeof(sent)); ++sends;
}
int main(void) {
    uint8_t data[12]; memset(data,0xa5,sizeof(data));
    const uint8_t expected[10]={0xe2,0xb7,0x0a,0,0xe6,0x0b,0,0,0,0};
    assert(WardrobeNamesEmpty(NULL,10)==0);
    assert(WardrobeNamesEmpty(data,9)==0);
    for (unsigned i=0;i<sizeof(data);i++) assert(data[i]==0xa5);
    assert(WardrobeNamesEmpty(data,sizeof(data))==10);
    assert(memcmp(data,expected,10)==0);
    assert(data[10]==0xa5 && data[11]==0xa5);
    ClientContextRef client=calloc(1,sizeof(*client));
    RTCharacterRef character=calloc(1,sizeof(*character));
    C2S_DATA_COSTUME_WAREHOUSE_NAME_LIST request={0};
    assert(client && character);
    request.Signature.Length=sizeof(request);
    client->ClientVersion=681; client->Account.AccountID=1; client->CharacterDatabaseID=2;
    PROC_COSTUME_WAREHOUSE_NAME_LIST(NULL,NULL,client,NULL,NULL,character,&request);
    assert(sends==1 && memcmp(sent,expected,sizeof(sent))==0);
    request.Signature.Length--;
    PROC_COSTUME_WAREHOUSE_NAME_LIST(NULL,NULL,client,NULL,NULL,character,&request);
    request.Signature.Length=sizeof(request); client->Account.AccountID=0;
    PROC_COSTUME_WAREHOUSE_NAME_LIST(NULL,NULL,client,NULL,NULL,character,&request);
    client->Account.AccountID=1; client->CharacterDatabaseID=0;
    PROC_COSTUME_WAREHOUSE_NAME_LIST(NULL,NULL,client,NULL,NULL,character,&request);
    client->CharacterDatabaseID=2; client->ClientVersion=680;
    PROC_COSTUME_WAREHOUSE_NAME_LIST(NULL,NULL,client,NULL,NULL,character,&request);
    client->ClientVersion=681;
    PROC_COSTUME_WAREHOUSE_NAME_LIST(NULL,NULL,client,NULL,NULL,NULL,&request);
    PROC_COSTUME_WAREHOUSE_NAME_LIST(NULL,NULL,NULL,NULL,NULL,character,&request);
    PROC_COSTUME_WAREHOUSE_NAME_LIST(NULL,NULL,client,NULL,NULL,character,NULL);
    assert(sends==1);
    free(character); free(client);
    return 0;
}
