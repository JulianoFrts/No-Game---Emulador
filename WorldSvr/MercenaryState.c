#include "MercenaryState.h"
#include "MercenaryProtocol.h"
#include "RuntimeLib/Runtime.h"
#include "RuntimeLib/Character.h"
#include "DatabaseConnection.h"
#include <errno.h>

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* Connection(Void) {
    static PGconn* db;
    if (db && PQstatus(db)!=CONNECTION_OK) { PQfinish(db);db=NULL; }
    if (!db) db=ServerOptionsConnectDatabase("cabal-mercenary-state");
    return db && PQstatus(db)==CONNECTION_OK ? db : NULL;
}
static Bool Number(const Char* text,UInt64 limit,UInt64* output) {
    if (!text || *text<'0' || *text>'9') return false;
    Char* end=NULL;errno=0;unsigned long long value=strtoull(text,&end,10);
    if (errno || !end || *end || value>limit) return false;*output=value;return true;
}
#endif

Bool MercenaryStateLoad(RTRuntimeRef rt,Int32 account,Int32 character,struct _RTMercenaryInfo* state) {
    if (!rt || !state || account<=0 || character<=0) return false;
    memset(state,0,sizeof(*state));
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* db=Connection();if (!db) return false;
    Char a[16],c[16];snprintf(a,sizeof a,"%d",account);snprintf(c,sizeof c,"%d",character);const Char* params[]={a,c};
    PGresult* rows=PQexecParams(db,"SELECT COALESCE(s.revision,0)::text,COALESCE(s.owned_count,0)::text,"
        "COALESCE(s.owned,''::bytea),COALESCE(s.familiarity,decode(repeat('00',80),'hex')) "
        "FROM characters c LEFT JOIN character_mercenary_state s ON s.character_id=c.id WHERE c.account_id=$1::int AND c.id=$2::int",
        2,NULL,params,NULL,NULL,1);
    Bool ok=rows && PQresultStatus(rows)==PGRES_TUPLES_OK && PQntuples(rows)==1;
    UInt64 revision=0,count=0;
    if (ok) ok=!PQgetisnull(rows,0,0) && !PQgetisnull(rows,0,1) && !PQgetisnull(rows,0,2) && !PQgetisnull(rows,0,3) &&
        Number(PQgetvalue(rows,0,0),INT64_MAX,&revision) && Number(PQgetvalue(rows,0,1),RUNTIME_MERCENARY_MAX_OWNED,&count) &&
        PQgetlength(rows,0,2)==6*(Int32)count && PQgetlength(rows,0,3)==80;
    struct _RTMercenaryInfo next={.Loaded=true,.Revision=revision,.Count=(UInt16)count};
    if (ok) {
        for (UInt32 i=0;i<count;i++) MercenaryDecodeOwned((const UInt8*)PQgetvalue(rows,0,2)+6*i,&next.Slots[i]);
        const UInt8* groups=(const UInt8*)PQgetvalue(rows,0,3);
        for (UInt32 i=0;i<16;i++) { next.Familiarity[i].Grade=groups[5*i];next.Familiarity[i].Exp=MercenaryRead32(groups+5*i+1); }
        ok=RTMercenaryValidate(rt->Context,&next);
    }
    PQclear(rows);if (ok) *state=next;return ok;
#else
    return false;
#endif
}

Int32 MercenaryStateCommit(Int32 account,Int32 character,const struct _RTMercenaryInfo* before,
    RTCharacterInventoryInfoRef inventory,struct _RTMercenaryChange* change) {
    if (!before || !inventory || !change || !change->Inventory || account<=0 || character<=0 || before->Revision>=INT64_MAX ||
        change->State.Count>RUNTIME_MERCENARY_MAX_OWNED) return 0;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* db=Connection();if (!db) return -1;
    UInt8 owned[6*RUNTIME_MERCENARY_MAX_OWNED],groups[80];
    for (UInt32 i=0;i<change->State.Count;i++) MercenaryEncodeOwned(owned+6*i,&change->State.Slots[i]);
    for (UInt32 i=0;i<16;i++) { groups[5*i]=change->State.Familiarity[i].Grade;MercenaryWrite32(groups+5*i+1,change->State.Familiarity[i].Exp); }
    Char a[16],c[16],r[32],n[16];snprintf(a,sizeof a,"%d",account);snprintf(c,sizeof c,"%d",character);
    snprintf(r,sizeof r,"%llu",(unsigned long long)before->Revision);snprintf(n,sizeof n,"%u",change->State.Count);
    const Char* params[]={a,c,r,(const Char*)inventory,(const Char*)change->Inventory,n,(const Char*)owned,(const Char*)groups};
    const Int32 lengths[]={0,0,0,sizeof(*inventory),sizeof(*inventory),0,6*change->State.Count,80};
    const Int32 formats[]={0,0,0,1,1,0,1,1};
    PGresult* rows=PQexecParams(db,"SELECT mercenary_state_commit($1::int,$2::int,$3::bigint,$4::bytea,$5::bytea,$6::int,$7::bytea,$8::bytea)::text",
        8,NULL,params,lengths,formats,0);Int32 status=-1;
    if (rows && PQresultStatus(rows)==PGRES_TUPLES_OK && PQntuples(rows)==1 && !PQgetisnull(rows,0,0)) {
        UInt64 revision=0;
        if (!strcmp(PQgetvalue(rows,0,0),"-1")) status=0;
        else if (Number(PQgetvalue(rows,0,0),INT64_MAX,&revision) && revision==before->Revision+1) { change->State.Revision=revision;status=1; }
    }
    PQclear(rows);return status;
#else
    return -1;
#endif
}

Int32 MercenaryStateCommitFamiliarity(Int32 account,Int32 character,const struct _RTMercenaryInfo* before,struct _RTMercenaryInfo* after) {
    if (!before || !after || account<=0 || character<=0 || before->Revision>=INT64_MAX || before->Count>RUNTIME_MERCENARY_MAX_OWNED ||
        after->Count!=before->Count) return 0;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* db=Connection();if (!db) return -1;
    UInt8 owned[6*RUNTIME_MERCENARY_MAX_OWNED],groups[80];
    for (UInt32 i=0;i<before->Count;i++) MercenaryEncodeOwned(owned+6*i,&before->Slots[i]);
    for (UInt32 i=0;i<16;i++) { groups[5*i]=after->Familiarity[i].Grade;MercenaryWrite32(groups+5*i+1,after->Familiarity[i].Exp); }
    Char a[16],c[16],r[32];snprintf(a,sizeof a,"%d",account);snprintf(c,sizeof c,"%d",character);
    snprintf(r,sizeof r,"%llu",(unsigned long long)before->Revision);
    const Char* params[]={a,c,r,(const Char*)owned,(const Char*)groups};
    const Int32 lengths[]={0,0,0,6*before->Count,80};
    const Int32 formats[]={0,0,0,1,1};
    PGresult* rows=PQexecParams(db,"SELECT mercenary_familiarity_commit($1::int,$2::int,$3::bigint,$4::bytea,$5::bytea)::text",
        5,NULL,params,lengths,formats,0);Int32 status=-1;
    if (rows && PQresultStatus(rows)==PGRES_TUPLES_OK && PQntuples(rows)==1 && !PQgetisnull(rows,0,0)) {
        UInt64 revision=0;
        if (!strcmp(PQgetvalue(rows,0,0),"-1")) status=0;
        else if (Number(PQgetvalue(rows,0,0),INT64_MAX,&revision) && revision==before->Revision+1) { after->Revision=revision;status=1; }
    }
    PQclear(rows);return status;
#else
    return -1;
#endif
}
