#define CABAL_DATABASE_POSTGRESQL
#include "../WorldSvr/OnWardrobePurchase.c"
#include <assert.h>
#include <string.h>

struct pg_conn { ConnStatusType status; };
struct pg_result { ExecStatusType status; int rows, fields, isnull; const char *value; };
static struct pg_conn db;
static struct pg_result result = {PGRES_TUPLES_OK,1,1,0,"1"};
static int connects, queries, sends, disconnects;
Void ServerBroadcastWardrobeAppearance(ServerContextRef s,ClientContextRef c) {(void)s;(void)c;}
static ConnStatusType connect_status = CONNECTION_OK;
static S2C_DATA_COSTUME_WAREHOUSE_PURCHASE reply;
static char account[32], items[128], currencies[128];
const ServerOptions* ServerOptionsGet(void) { static ServerOptions o; return &o; }
PGconn* PQconnectdbParams(const char* const* k,const char* const* v,int e) {
    (void)k;(void)v;(void)e; connects++; db.status=connect_status; return &db;
}
ConnStatusType PQstatus(const PGconn* p) { return p->status; }
void PQfinish(PGconn* p) { (void)p; }
PGresult* PQexecParams(PGconn* c,const char* sql,int n,const Oid* t,
                       const char* const* v,const int* l,const int* f,int format) {
    (void)c;(void)t;(void)l;(void)f;(void)format;
    if (n == 4) {
        assert(strstr(sql, "wardrobe_save_preset"));
        assert(!strcmp(v[0], "42") && !strcmp(v[1], "73") && !strcmp(v[2], "2"));
        assert(!strcmp(v[3], "{101,0,0,0,0,0,0}"));
        queries++;
        return &result;
    }
    assert(n==3 && strstr(sql,"wardrobe_purchase") && strstr(sql,"gen_random_uuid()"));
    snprintf(account,sizeof(account),"%s",v[0]);
    snprintf(items,sizeof(items),"%s",v[1]);
    snprintf(currencies,sizeof(currencies),"%s",v[2]); queries++; return &result;
}
ExecStatusType PQresultStatus(const PGresult* r) { return r->status; }
int PQntuples(const PGresult* r) { return r->rows; }
int PQnfields(const PGresult* r) { return r->fields; }
int PQgetisnull(const PGresult* r,int row,int col) {(void)row;(void)col;return r->isnull;}
char* PQgetvalue(const PGresult* r,int row,int col) {(void)row;(void)col;return (char*)r->value;}
void PQclear(PGresult* r) {(void)r;}
Void SocketSend(SocketRef s,SocketConnectionRef c,Void* p) {
    (void)s;(void)c;assert(((PacketRef)p)->Length==sizeof(reply)); memcpy(&reply,p,sizeof(reply)); sends++;
}
Void SocketDisconnect(SocketRef s,SocketConnectionRef c) {(void)s;(void)c;disconnects++;}
static void put32(unsigned char* p, UInt32 v) { memcpy(p,&v,4); }
static void invoke(ClientContextRef c, RTCharacterRef ch, unsigned char* p, int expected) {
    int before=sends; PROC_COSTUME_WAREHOUSE_PURCHASE(NULL,NULL,c,NULL,NULL,ch,(C2S_DATA_COSTUME_WAREHOUSE_PURCHASE*)p);
    assert(sends==before+1 && !disconnects && reply.Command==3021 && reply.Result==expected);
}
int main(void) {
    struct _ClientContext client={0}; static struct _RTCharacter character;
    unsigned char packet[33]={0xe2,0xb7}; UInt16 length=33, command=3021;
    memcpy(packet+2,&length,2); memcpy(packet+8,&command,2);
    packet[10]=0; put32(packet+11,2); put32(packet+15,101); packet[19]=0;
    put32(packet+20,102); packet[24]=1;
    client.Account.AccountID=42;
    connect_status=CONNECTION_BAD; invoke(&client,&character,packet,0);
    assert(connects==1 && queries==0);
    connect_status=CONNECTION_OK; invoke(&client,&character,packet,1);
    assert(connects==2 && queries==1 && !strcmp(account,"42") && !strcmp(items,"{101,102}") && !strcmp(currencies,"{mileage,diamonds}"));
    packet[10]=1; invoke(&client,&character,packet,1); assert(queries==2);
    int q=queries;
    packet[10]=2; invoke(&client,&character,packet,0); packet[10]=0;
    packet[19]=2; invoke(&client,&character,packet,0); packet[19]=0;
    put32(packet+20,101); invoke(&client,&character,packet,0); put32(packet+20,102);
    packet[2]=32; invoke(&client,&character,packet,0); packet[2]=33;
    client.Account.AccountID=0; invoke(&client,&character,packet,0); client.Account.AccountID=42;
    invoke(&client,NULL,packet,0); invoke(NULL,&character,packet,0); invoke(&client,&character,NULL,0);
    assert(queries==q);
    result.status=PGRES_FATAL_ERROR; invoke(&client,&character,packet,0);
    result.status=PGRES_TUPLES_OK; result.rows=0; invoke(&client,&character,packet,0);
    result.rows=1; result.isnull=1; invoke(&client,&character,packet,0);
    result.isnull=0; result.value="0"; invoke(&client,&character,packet,0);
    assert(queries==q+4);
    q = queries;
    client.ClientVersion = 681;
    client.CharacterDatabaseID = 73;
    C2S_DATA_COSTUME_WAREHOUSE_APPLY apply = {0};
    apply.Signature.Length = sizeof(apply);
    apply.PresetIndex = 2;
    apply.ItemIDs[0] = 101;
    result.value = "1";
    PROC_COSTUME_WAREHOUSE_APPLY(NULL,NULL,&client,NULL,NULL,&character,&apply);
    assert(reply.Command == 3018 && reply.Result == 1 && queries == q+1);
    apply.Mode = 1;
    PROC_COSTUME_WAREHOUSE_APPLY(NULL,NULL,&client,NULL,NULL,&character,&apply);
    assert(reply.Result == 0 && queries == q+1);
    apply.Mode = 0;
    result.value = "0";
    PROC_COSTUME_WAREHOUSE_APPLY(NULL,NULL,&client,NULL,NULL,&character,&apply);
    assert(reply.Result == 0 && queries == q+2);
    unsigned char full[73]={0xe2,0xb7}; length=73;command=3021;
    memcpy(full+2,&length,2);memcpy(full+8,&command,2);put32(full+11,10);
    for(unsigned i=0;i<10;i++){put32(full+15+5*i,4294967295U-i);full[19+5*i]=1;}
    result.value="1";invoke(&client,&character,full,1);
    assert(strstr(items,"4294967286}") && strlen(items)==111);
    assert(!strcmp(currencies,"{diamonds,diamonds,diamonds,diamonds,diamonds,diamonds,diamonds,diamonds,diamonds,diamonds}"));
    return 0;
}

