#define CABAL_DATABASE_POSTGRESQL
#include "../WorldSvr/OnWardrobeShopping.c"
#include <assert.h>
#include <string.h>
struct pg_conn { ConnStatusType status; };
struct pg_result { ExecStatusType status; int rows,fields,isnull; const char *value; };
static struct pg_conn db;
static struct pg_result result={PGRES_TUPLES_OK,1,1,0,"1"};
static unsigned sends, queries, disconnects;
static S2C_DATA_COSTUME_WAREHOUSE_SHOPPING reply;
static char account[32], items[128];
const ServerOptions* ServerOptionsGet(void){static ServerOptions o;return &o;}
PGconn* PQconnectdbParams(const char* const*k,const char* const*v,int e){(void)k;(void)v;(void)e;db.status=CONNECTION_OK;return &db;}
ConnStatusType PQstatus(const PGconn*p){return p->status;}
void PQfinish(PGconn*p){(void)p;}
PGresult* PQexecParams(PGconn*c,const char*s,int n,const Oid*t,const char*const*v,const int*l,const int*f,int fmt){
 (void)c;(void)t;(void)l;(void)f;(void)fmt;assert(n==2 && strstr(s,"wardrobe_catalog") && strstr(s,"wardrobe_owned"));
 snprintf(account,sizeof account,"%s",v[0]);snprintf(items,sizeof items,"%s",v[1]);queries++;return &result;
}
ExecStatusType PQresultStatus(const PGresult*r){return r->status;}
int PQntuples(const PGresult*r){return r->rows;}
int PQnfields(const PGresult*r){return r->fields;}
int PQgetisnull(const PGresult*r,int row,int col){(void)row;(void)col;return r->isnull;}
char* PQgetvalue(const PGresult*r,int row,int col){(void)row;(void)col;return (char*)r->value;}
void PQclear(PGresult*r){(void)r;}
Void SocketSend(SocketRef s,SocketConnectionRef c,Void*p){(void)s;(void)c;assert(((PacketRef)p)->Length==sizeof reply);memcpy(&reply,p,sizeof reply);sends++;}
Void SocketDisconnect(SocketRef s,SocketConnectionRef c){(void)s;(void)c;disconnects++;}
static void p32(unsigned char*p,UInt32 v){memcpy(p,&v,4);}
static void invoke(ClientContextRef c,RTCharacterRef ch,unsigned char*p,unsigned expected){unsigned s=sends;PROC_COSTUME_WAREHOUSE_SHOPPING(NULL,NULL,c,NULL,NULL,ch,(void*)p);assert(sends==s+1&&!disconnects&&reply.Command==3020&&reply.Result==expected);}
int main(void){
 struct _ClientContext client={0};static struct _RTCharacter character;unsigned char p[25]={0xe2,0xb7};
 UInt16 n=25,cmd=3020;memcpy(p+2,&n,2);memcpy(p+8,&cmd,2);p[10]=1;p32(p+11,2);p32(p+15,101);p[19]=0;p32(p+20,102);p[24]=1;
 client.Account.AccountID=42;client.ClientVersion=681;
 invoke(&client,&character,p,1);assert(queries==1&&!strcmp(account,"42")&&!strcmp(items,"{101,102}"));
 p[10]=1;invoke(&client,&character,p,1);unsigned q=queries;
 p[10]=2;invoke(&client,&character,p,0);p[10]=1;
 p[19]=2;invoke(&client,&character,p,0);p[19]=0;
 p32(p+20,101);invoke(&client,&character,p,0);p32(p+20,102);
 p[2]=24;invoke(&client,&character,p,0);p[2]=25;
 client.ClientVersion=596;invoke(&client,&character,p,0);client.ClientVersion=681;
 client.Account.AccountID=0;invoke(&client,&character,p,0);client.Account.AccountID=42;
 invoke(NULL,&character,p,0);invoke(&client,NULL,p,0);invoke(&client,&character,NULL,0);assert(queries==q);
 result.value="0";invoke(&client,&character,p,0);result.status=PGRES_FATAL_ERROR;invoke(&client,&character,p,0);
 result.status=PGRES_TUPLES_OK;result.value="1";result.rows=0;invoke(&client,&character,p,0);
 result.rows=1;result.isnull=1;invoke(&client,&character,p,0);result.isnull=0;
 n=15;memcpy(p+2,&n,2);p32(p+11,0);q=queries;invoke(&client,&character,p,1);assert(queries==q);
 unsigned char full[70]={0xe2,0xb7}; n=65;memcpy(full+2,&n,2);memcpy(full+8,&cmd,2);full[10]=1;p32(full+11,10);
 for(unsigned i=0;i<10;i++)p32(full+15+5*i,101+i);
 invoke(&client,&character,full,1);assert(queries==q+1);
 /* Removing a valid cart must work even when a catalog item became unavailable,
    is already owned, or the database is down. It never grants or charges. */
 full[10]=0;result.status=PGRES_FATAL_ERROR;q=queries;
 invoke(&client,&character,full,1);assert(queries==q);
 /* Native delete-selected sender copies a byte without assigning currency.
    That ignored field can contain any byte in remove mode. */
 for(unsigned i=0;i<10;i++)full[19+5*i]=(UInt8)(0xf0+i);
 invoke(&client,&character,full,1);assert(queries==q);
 full[10]=1;invoke(&client,&character,full,0);assert(queries==q);full[10]=0;
 n=70;memcpy(full+2,&n,2);p32(full+11,11);invoke(&client,&character,full,0);
 return 0;
}
