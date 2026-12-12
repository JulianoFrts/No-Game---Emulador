#define CABAL_DATABASE_POSTGRESQL
#include "../WorldSvr/WardrobeState.c"
#include <assert.h>

struct pg_conn { ConnStatusType status; };
struct pg_result { ExecStatusType status; int stage, rows; };
static struct pg_conn conn;
static struct pg_result result;
static int fail_stage, stage, begin_count, commit_count, rollback_count, finish_count, queries;
static int bad_connection, invalid_preset, empty_data;
static const ServerOptions options = {0};
const ServerOptions* ServerOptionsGet(void) { return &options; }
PGconn* PQconnectdbParams(const char* const* k,const char* const* v,int expand) {
 (void)k;(void)v;(void)expand; conn.status=bad_connection?CONNECTION_BAD:CONNECTION_OK; return &conn;
}
ConnStatusType PQstatus(const PGconn* p) { return p->status; }
void PQfinish(PGconn* p) { assert(p==&conn); finish_count++; }
PGresult* PQexec(PGconn* db,const char* sql) {
 assert(db==&conn); result.status=PGRES_COMMAND_OK;
 if(!strncmp(sql,"BEGIN",5)) { begin_count++; if(fail_stage==1) result.status=PGRES_FATAL_ERROR; }
 else if(!strcmp(sql,"COMMIT")) { commit_count++; if(fail_stage==7) result.status=PGRES_FATAL_ERROR; }
 else { assert(!strcmp(sql,"ROLLBACK")); rollback_count++; }
 return &result;
}
PGresult* PQexecParams(PGconn* db,const char* sql,int n,const Oid* types,const char* const* values,
                        const int* lengths,const int* formats,int result_format) {
 (void)types;(void)lengths;(void)formats;(void)result_format; assert(db==&conn);
 ++queries; stage=queries+1; assert(!strcmp(values[0],"42"));
 if(stage==2 || stage>=5) { assert(n==2 && !strcmp(values[1],"123")); } else assert(n==1);
 if(stage==2) assert(strstr(sql,"characters"));
 if(stage==3) assert(strstr(sql,"wardrobe_owned"));
 if(stage==4) assert(strstr(sql,"editor_account_wallet"));
 if(stage==5) assert(strstr(sql,"wardrobe_selected_preset"));
 if(stage==6) assert(strstr(sql,"wardrobe_item_slot") && strstr(sql,"wardrobe_owned") && strstr(sql,"u.pos-1"));
 result.stage=stage; result.status=stage==fail_stage?PGRES_FATAL_ERROR:PGRES_TUPLES_OK;
 result.rows=(stage==3 && !empty_data)?2:((stage>=3 && empty_data && stage!=4)?0:1);
 return &result;
}
ExecStatusType PQresultStatus(const PGresult* r){return r->status;}
int PQntuples(const PGresult* r){return r->rows;}
int PQgetisnull(const PGresult* r,int row,int col){(void)r;(void)row;(void)col;return 0;}
char* PQgetvalue(const PGresult* r,int row,int col){
 if(r->stage==3) return row==0?"101":"102";
 if(r->stage==4) return "2147483648";
 if(r->stage==5) return "2";
 assert(r->stage==6);
 if(col==0) return "2";
 /* SQL normalization represents an unowned or incompatible slot as zero. */
 return invalid_preset?"{101,999,0,0,0,0,0}":"{101,0,102,0,0,0,0}";
}
void PQclear(PGresult* r){(void)r;}
Void LogMessage(Int32 level,CString message){(void)level;(void)message;}
static uint32_t get32(const uint8_t*p){uint32_t v;memcpy(&v,p,4);return v;}
static void reset(void){fail_stage=stage=begin_count=commit_count=rollback_count=finish_count=queries=bad_connection=invalid_preset=empty_data=0;}
int main(void){
 static struct _ClientContext client; static struct _RTCharacter character;
 static uint8_t frame[65535],before[65535]; const UInt32 length=0x34c3;
 client.Account.AccountID=42; client.CharacterDatabaseID=123; client.Flags=CLIENT_FLAGS_VERIFIED;
 for(int scenario=0;scenario<11;scenario++) {
  reset(); memset(frame,0,sizeof(frame)); frame[0]=0xe2;frame[1]=0xb7;UInt16 n=length;memcpy(frame+2,&n,2);
  memcpy(before,frame,sizeof frame); for(int i=0;i<7;i++) character.WardrobeVisualIDs[i]=900+i;
  if(scenario>=1 && scenario<=7) fail_stage=scenario;
  if(scenario==8) bad_connection=1;
  if(scenario==9) invalid_preset=1;
  UInt32 cap=scenario==10?length+47:sizeof frame;
  UInt32 out=ServerRestoreWardrobe(&client,&character,frame,length,cap);
  if(!scenario){
   assert(out==length+48 && frame[0]==0xe2 && frame[1]==0xb7);
   UInt16 wire;memcpy(&wire,frame+2,2);assert(wire==out);
   assert(get32(frame+0x301a)==2 && get32(frame+0x301e)==INT32_MAX && get32(frame+0x3022)==1);
   assert(get32(frame+0x302a)==2);
   assert(get32(frame+length)==101 && get32(frame+length+8)==102 && get32(frame+length+16)==2);
   assert(character.WardrobeVisualIDs[0]==101 && character.WardrobeVisualIDs[1]==0 && character.WardrobeVisualIDs[2]==102);
   assert(queries==5 && begin_count==1 && commit_count==1 && rollback_count==0 && finish_count==1);
  } else {
   assert(out==length && !memcmp(frame,before,sizeof frame));
   for(int i=0;i<7;i++) assert(character.WardrobeVisualIDs[i]==900u+(unsigned)i);
   if(scenario>=2 && scenario<=7) assert(rollback_count==1);
  }
 }
 reset(); empty_data=1; memset(frame,0,sizeof frame);frame[0]=0xe2;frame[1]=0xb7;UInt16 n=length;memcpy(frame+2,&n,2);
 assert(ServerRestoreWardrobe(&client,&character,frame,length,sizeof frame)==length);
 for(int i=0;i<7;i++) assert(character.WardrobeVisualIDs[i]==0);
 assert(get32(frame+0x301a)==0 && get32(frame+0x3022)==0);
 /* 16-bit wire cap: even with sufficient backing capacity, append is refused. */
 reset(); memset(frame,0,sizeof frame); frame[0]=0xe2;frame[1]=0xb7; n=65520;memcpy(frame+2,&n,2);memcpy(before,frame,sizeof frame);
 character.WardrobeVisualIDs[0]=999;
 assert(ServerRestoreWardrobe(&client,&character,frame,n,sizeof frame)==n);
 assert(!memcmp(frame,before,sizeof frame) && character.WardrobeVisualIDs[0]==999);
 reset(); client.Flags=0; assert(ServerRestoreWardrobe(&client,&character,frame,n,sizeof frame)==n && queries==0 && finish_count==0);
 return 0;
}
