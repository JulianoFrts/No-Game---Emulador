#define CABAL_DATABASE_POSTGRESQL
#include "../WorldSvr/PremiumService.c"
#include "../WorldSvr/OnUsePremiumItem.c"
#include "../WorldSvr/OnPremiumBenefits.c"
#include <assert.h>
struct pg_conn { ConnStatusType status; };
struct pg_result { ExecStatusType status; };
static struct pg_conn db={CONNECTION_OK};
static struct pg_result rows={PGRES_TUPLES_OK};
static unsigned calls,sends,disconnects; static unsigned mode;
static UInt8 use_result; static UInt16 use_command; static UInt32 service; static Timestamp expires;
static unsigned benefits;
Timestamp GetTimestamp(void){return 1000;}
static struct _RTItemData premium_data;
RTItemDataRef RTRuntimeGetItemDataByIndex(RTRuntimeRef r,Int32 id){(void)r;(void)id;return &premium_data;}
RTItemSlotRef RTInventoryGetSlot(RTRuntimeRef r,struct _RTCharacterInventoryInfo *inventory,Int32 slot){
 (void)r;for(UInt32 i=0;i<inventory->Count;i++)if(inventory->Slots[i].SlotIndex==slot)return &inventory->Slots[i];return NULL;
}
const ServerOptions* ServerOptionsGet(void){static ServerOptions o; o.SaveAckTimeoutMs=5000;return &o;}
Timestamp GetMonotonicMilliseconds(void){return 100;}
Void PremiumServiceSendState(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    S2C_DATA_GET_PREMIUM_SERVICE* Response = PacketInit(S2C_DATA_GET_PREMIUM_SERVICE);
    Response->Command = S2C_GET_PREMIUM_SERVICE;
    Response->ServiceType = Character->PremiumServiceType;
    Response->ExpirationDate = Character->PremiumExpiredAt;
    if (Client->ClientVersion == 681) Response->Signature.Length -= sizeof(UInt32);
    SocketSend(Server->ClientSocket, Client->Connection, Response);
}
Int32 BlessingBeadCustomizingData(const UInt8** OutData) {
    if (OutData) *OutData = NULL;
    return 0;
}
PGconn* PQconnectdbParams(const char*const*k,const char*const*v,int e){(void)k;(void)v;(void)e;return &db;}
ConnStatusType PQstatus(const PGconn*p){return p->status;}
void PQfinish(PGconn*p){(void)p;}
PGresult* PQexecParams(PGconn*c,const char*q,int n,const Oid*t,const char*const*v,const int*l,const int*f,int fmt){
 (void)c;(void)t;(void)fmt;assert(strstr(q,"premium_use_item")&&n==5);calls++;
 assert(!strcmp(v[0],"42")&&!strcmp(v[1],"73")&&!strcmp(v[2],"9"));
 assert(f[3]==1&&f[4]==1&&l[3]==15364&&l[4]==15364);
 const struct _RTCharacterInventoryInfo *before=(const void*)v[3],*after=(const void*)v[4];
 assert(before->Count==2&&after->Count==1&&after->Slots[0].SlotIndex==10);
 return mode==2?NULL:&rows;
}
ExecStatusType PQresultStatus(const PGresult*r){return r->status;}
int PQntuples(const PGresult*r){(void)r;return 1;}
int PQnfields(const PGresult*r){(void)r;return 6;}
int PQgetisnull(const PGresult*r,int i,int j){(void)r;(void)i;(void)j;return 0;}
char* PQgetvalue(const PGresult*r,int i,int j){(void)r;(void)i;static char* values[]={"6","1000","1180","100","50","1"};return values[j];}
void PQclear(PGresult*r){(void)r;}
Void SocketSend(SocketRef s,SocketConnectionRef c,Void*p){
 (void)s;(void)c;sends++;
 UInt16 command;memcpy(&command,(UInt8*)p+4,2);
 if(((PacketRef)p)->Magic==0xc8f3){
  const S2C_DATA_PREMIUM_BENEFITS *info=p;assert(info->Command==999&&info->Result==0&&info->BeadCount==0);
  if(info->ServiceCount){
   assert(info->ServiceCount==1&&((PacketRef)p)->Length==188);
   const S2C_DATA_PREMIUM_BENEFIT *row=(const void*)((const UInt8*)p+13);
   assert(row->ServiceID==6&&row->Type==0&&row->ExpBonus==100&&row->SkillExpBonus==50&&row->GPSWarpMask==1);
  }else assert(((PacketRef)p)->Length==13);
  benefits++;return;
 }
 if(command==285||command==2075){use_command=command;use_result=((S2C_DATA_USE_ITEM*)p)->Result;assert(((PacketRef)p)->Length==7);}
 else{assert(command==324&&((PacketRef)p)->Length==34);service=((S2C_DATA_GET_PREMIUM_SERVICE*)p)->ServiceType;expires=((S2C_DATA_GET_PREMIUM_SERVICE*)p)->ExpirationDate;}
}
Void SocketDisconnect(SocketRef s,SocketConnectionRef c){(void)s;(void)c;disconnects++;}
int main(void){
 static struct _ServerContext server;static struct _ClientContext client;static struct _RTCharacter character;
 static struct _SocketConnection connection;client.Connection=&connection;client.ClientVersion=681;
 client.Account.AccountID=42;client.CharacterDatabaseID=73;
 character.InventoryInfo.Count=2;character.InventoryInfo.Slots[0].SlotIndex=9;character.InventoryInfo.Slots[0].Item.ID=2246;
 character.InventoryInfo.Slots[1].SlotIndex=10;character.InventoryInfo.Slots[1].Item.ID=777;
 struct _RTCharacterInventoryInfo original=character.InventoryInfo;
 assert(PremiumServiceQueue(&client,&character,9));
 character.SyncState.PendingMask=RUNTIME_CHARACTER_SYNC_INVENTORY;
 PremiumServiceProcess(&server,&client,&character);assert(!calls&&!sends&&client.PremiumUsePending);
 character.SyncState.PendingMask=0;character.SyncMask=RUNTIME_CHARACTER_SYNC_INVENTORY;
 PremiumServiceProcess(&server,&client,&character);assert(!calls&&client.PremiumUsePending);
 character.SyncMask=0;rows.status=PGRES_FATAL_ERROR;
 PremiumServiceProcess(&server,&client,&character);assert(calls==1&&use_result==1&&!client.PremiumUsePending&&!memcmp(&original,&character.InventoryInfo,sizeof original));
 assert(PremiumServiceQueue(&client,&character,9));rows.status=PGRES_TUPLES_OK;
 PremiumServiceProcess(&server,&client,&character);assert(calls==2&&use_result==0&&service==6&&expires==1180&&character.InventoryInfo.Count==1&&!client.PremiumUsePending);
 assert(character.PremiumServiceType==6&&character.PremiumExpiredAt==1180&&character.PremiumExpPercent==100&&character.PremiumSkillExpPercent==50&&character.PremiumGPS);
 PremiumServiceProcess(&server,&client,&character);assert(calls==2);
 character.InventoryInfo=original;assert(PremiumServiceQueue(&client,&character,9));mode=2;
 PremiumServiceProcess(&server,&client,&character);assert(disconnects==1&&!character.SyncMask&&!memcmp(&original,&character.InventoryInfo,sizeof original));
 mode=0;assert(PremiumServiceQueue(&client,&character,9));character.InventoryInfo.Slots[0].Item.ID=1;
 unsigned q=calls;PremiumServiceProcess(&server,&client,&character);assert(calls==q&&!client.PremiumUsePending&&use_result==1);
 character.InventoryInfo=original;client.Flags=CLIENT_FLAGS_VERIFIED;premium_data.ItemType=79;
 C2S_DATA_USE_PREMIUM_ITEM request={0};request.Signature.Length=14;request.InventorySlotIndex=9;
 unsigned prior=calls;
 request.Signature.Length=13;PROC_USE_PREMIUM_ITEM(&server,NULL,&client,&connection,NULL,&character,&request);assert(calls==prior);
 request.Signature.Length=14;request.InventorySlotIndex=65545;
 PROC_USE_PREMIUM_ITEM(&server,NULL,&client,&connection,NULL,&character,&request);assert(calls==prior);
 request.InventorySlotIndex=9;premium_data.ItemType=14;
 PROC_USE_PREMIUM_ITEM(&server,NULL,&client,&connection,NULL,&character,&request);assert(calls==prior);
 premium_data.ItemType=79;client.Flags=0;
 PROC_USE_PREMIUM_ITEM(&server,NULL,&client,&connection,NULL,&character,&request);assert(calls==prior);
 client.Flags=CLIENT_FLAGS_VERIFIED;
 character.SyncState.PendingMask=RUNTIME_CHARACTER_SYNC_INVENTORY;
 PROC_USE_PREMIUM_ITEM(&server,NULL,&client,&connection,NULL,&character,&request);
 assert(calls==prior&&client.PremiumUsePending&&client.PremiumUseCommand==2075);
 character.SyncState.PendingMask=0;
 PremiumServiceProcess(&server,&client,&character);
 assert(calls==prior+1&&use_command==2075&&use_result==17&&character.InventoryInfo.Count==1);
 assert(benefits>=2);
 character.InventoryInfo=original;rows.status=PGRES_FATAL_ERROR;
 PROC_USE_PREMIUM_ITEM(&server,NULL,&client,&connection,NULL,&character,&request);
 assert(use_command==2075&&use_result==20&&!memcmp(&original,&character.InventoryInfo,sizeof original));
 C2S_DATA_PREMIUM_BENEFITS details={0};details.Signature.Length=11;details.Category=1;
 unsigned sent=benefits;
 PROC_PREMIUM_BENEFITS(&server,NULL,&client,&connection,NULL,&character,&details);assert(benefits==sent+1);
 details.Signature.Length=10;
 PROC_PREMIUM_BENEFITS(&server,NULL,&client,&connection,NULL,&character,&details);assert(benefits==sent+1);
 details.Signature.Length=11;character.PremiumExpiredAt=999;
 PROC_PREMIUM_BENEFITS(&server,NULL,&client,&connection,NULL,&character,&details);assert(benefits==sent+2);
 return 0;
}
