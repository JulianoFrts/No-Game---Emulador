#include "StellarState.h"
#include "StellarProtocol.h"
#include "RuntimeLib/Runtime.h"
#include "RuntimeLib/Character.h"
#include "DatabaseConnection.h"
#include <errno.h>

Bool RTRuntimeDataContextLoadArchive(RTRuntimeDataContextRef Context, Archive* Archive);

Bool StellarLoadRates(RTRuntimeRef runtime, CString directory) {
    if (!runtime || !runtime->Context || !directory) return false;
    Archive archive={0};
    RTRuntimeDataContextRef profile=RTRuntimeDataContextCreate();
    Bool loaded=ArchiveLoadFromFile(&archive,PathCombineNoAlloc(directory,"stellar_link_rates.xml"),false);
    Bool ok=loaded && RTRuntimeDataContextLoadArchive(profile,&archive) && profile->StellarRateRuleCount>0;
    ok=ok && RTStellarLinkValidateRates(runtime->Context,profile);
    if (ok) {
#define COPY_RATE(Name) runtime->Context->Name##Count=profile->Name##Count; \
    memcpy(runtime->Context->Name##List,profile->Name##List,sizeof(profile->Name##List))
        COPY_RATE(StellarRateRule);COPY_RATE(StellarGradePool);COPY_RATE(StellarOptionPool);COPY_RATE(StellarValuePool);
#undef COPY_RATE
        LogMessageFormat(LOG_LEVEL_WARNING,"Stellar Link: loaded provisional historical CabalOVA rates, rules=%d (not verified current BR RNG)",profile->StellarRateRuleCount);
    } else LogMessage(LOG_LEVEL_ERROR,"Stellar Link rates unavailable or incompatible; imprint will not consume materials");
    if (loaded) ArchiveUnload(&archive);
    Archive forceArchive={0};
    if (ArchiveLoadFromFile(&forceArchive,PathCombineNoAlloc(directory,"stellar_force_rates.xml"),false)) {
        if (RTRuntimeDataContextLoadArchive(profile,&forceArchive)) {
#define COPY_FORCE_RATE(Name) runtime->Context->Name##Count=profile->Name##Count; \
    memcpy(runtime->Context->Name##List,profile->Name##List,sizeof(profile->Name##List))
            COPY_FORCE_RATE(StellarCrystalOptionDraw);
            COPY_FORCE_RATE(StellarCrystalLevelDraw);
            COPY_FORCE_RATE(StellarBuffOptionDraw);
            COPY_FORCE_RATE(StellarBuffGradeDraw);
#undef COPY_FORCE_RATE
            LogMessageFormat(LOG_LEVEL_INFO,"Stellar Force: loaded rate tables (crystal_opts=%d crystal_lvls=%d buff_opts=%d buff_grades=%d)",
                profile->StellarCrystalOptionDrawCount,profile->StellarCrystalLevelDrawCount,
                profile->StellarBuffOptionDrawCount,profile->StellarBuffGradeDrawCount);
        }
        ArchiveUnload(&forceArchive);
    }
    RTRuntimeDataContextDestroy(profile);return ok;
}

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* StateConnection(Void) {
    static PGconn* connection;
    if (connection && PQstatus(connection)!=CONNECTION_OK) { PQfinish(connection);connection=NULL; }
    if (!connection) connection=ServerOptionsConnectDatabase("cabal-stellar-link");
    return connection && PQstatus(connection)==CONNECTION_OK ? connection : NULL;
}
static Bool Number(const Char* text, UInt64 limit, UInt64* value) {
    if (!text || !*text || *text<'0' || *text>'9') return false;
    char* end=NULL;errno=0;unsigned long long v=strtoull(text,&end,10);
    if (errno || !end || *end || v>limit) return false;*value=v;return true;
}
#endif

Bool StellarStateLoad(RTRuntimeRef runtime, Int32 account, Int32 character, struct _RTStellarLinkInfo* state) {
    if (!runtime || !state || account<=0 || character<=0) return false;
    memset(state,0,sizeof(*state));
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* db=StateConnection();if (!db) return false;
    Char accountText[16],characterText[16];snprintf(accountText,sizeof accountText,"%d",account);snprintf(characterText,sizeof characterText,"%d",character);
    const Char* params[]={accountText,characterText};
    PGresult* rows=PQexecParams(db,"SELECT COALESCE(s.revision,0)::text,COALESCE(s.slot_count,0)::text,"
        "COALESCE(s.slots,''::bytea) FROM characters c LEFT JOIN character_stellar_link s ON s.character_id=c.id "
        "WHERE c.account_id=$1::int AND c.id=$2::int",2,NULL,params,NULL,NULL,1);
    Bool ok=rows && PQresultStatus(rows)==PGRES_TUPLES_OK && PQntuples(rows)==1;
    UInt64 revision=0,count=0;
    if (ok) ok=!PQgetisnull(rows,0,0) && !PQgetisnull(rows,0,1) && !PQgetisnull(rows,0,2) &&
        Number(PQgetvalue(rows,0,0),INT64_MAX,&revision) && Number(PQgetvalue(rows,0,1),RUNTIME_STELLAR_MAX_SLOTS,&count) &&
        PQgetlength(rows,0,2)==16*(Int32)count;
    struct _RTStellarLinkInfo next={.Loaded=true,.Revision=revision,.Count=(UInt16)count};
    if (ok) {
        for (UInt32 i=0;i<count;i++) StellarDecodeSlot((const UInt8*)PQgetvalue(rows,0,2)+16*i,&next.Slots[i]);
        ok=RTStellarLinkValidate(runtime->Context,&next);
    }
    PQclear(rows);if (ok) *state=next;return ok;
#else
    return false;
#endif
}

Int32 StellarStateCommit(Int32 account, Int32 character, const struct _RTStellarLinkInfo* before,
    RTCharacterInventoryInfoRef inventory, struct _RTStellarLinkChange* change) {
    if (!before || !inventory || !change || !change->Inventory || account<=0 || character<=0 ||
        before->Revision>=INT64_MAX || !change->State.Count || change->State.Count>RUNTIME_STELLAR_MAX_SLOTS) return 0;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* db=StateConnection();if (!db) return -1;
    UInt8 payload[16*RUNTIME_STELLAR_MAX_SLOTS];
    for (UInt32 i=0;i<change->State.Count;i++) StellarEncodeSlot(payload+16*i,&change->State.Slots[i]);
    Char a[16],c[16],rev[32],count[16];snprintf(a,sizeof a,"%d",account);snprintf(c,sizeof c,"%d",character);
    snprintf(rev,sizeof rev,"%llu",(unsigned long long)before->Revision);snprintf(count,sizeof count,"%u",change->State.Count);
    const Char* params[]={a,c,rev,(const Char*)inventory,(const Char*)change->Inventory,count,(const Char*)payload};
    const Int32 lengths[]={0,0,0,sizeof(*inventory),sizeof(*inventory),0,16*change->State.Count};
    const Int32 formats[]={0,0,0,1,1,0,1};
    PGresult* rows=PQexecParams(db,"SELECT stellar_link_commit($1::int,$2::int,$3::bigint,$4::bytea,$5::bytea,$6::int,$7::bytea)::text",
        7,NULL,params,lengths,formats,0);
    Int32 status=-1;
    if (rows && PQresultStatus(rows)==PGRES_TUPLES_OK && PQntuples(rows)==1 && !PQgetisnull(rows,0,0)) {
        UInt64 revision=0;
        if (!strcmp(PQgetvalue(rows,0,0),"-1")) status=0;
        else if (Number(PQgetvalue(rows,0,0),INT64_MAX,&revision) && revision==before->Revision+1) {
            change->State.Revision=revision;status=1;
        }
    }
    PQclear(rows);return status;
#else
    return -1;
#endif
}

Bool StellarForceStateLoad(RTRuntimeRef runtime, Int32 account, Int32 character, struct _RTStellarForceInfo* state) {
    if (!runtime || !state || account<=0 || character<=0) return false;
    memset(state,0,sizeof(*state));
    for (UInt32 b=0;b<RUNTIME_STELLAR_FORCE_BUFF_SLOTS;b++) state->BuffSlots[b].Slot=(UInt8)b;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* db=StateConnection();if (!db) return false;
    Char accountText[16],characterText[16];
    snprintf(accountText,sizeof accountText,"%d",account);
    snprintf(characterText,sizeof characterText,"%d",character);
    const Char* params[]={accountText,characterText};
    PGresult* rows=PQexecParams(db,
        "SELECT COALESCE(s.revision,0)::text, COALESCE(s.active_preset,0)::text, "
        "COALESCE(s.presets,''::bytea), COALESCE(s.buff_slots,''::bytea) "
        "FROM characters c LEFT JOIN character_stellar_force s ON s.character_id=c.id "
        "WHERE c.account_id=$1::int AND c.id=$2::int",2,NULL,params,NULL,NULL,1);
    Bool ok=rows && PQresultStatus(rows)==PGRES_TUPLES_OK && PQntuples(rows)==1;
    UInt64 revision=0,activePreset=0;
    if (ok) {
        ok=!PQgetisnull(rows,0,0) && !PQgetisnull(rows,0,1) && !PQgetisnull(rows,0,2) && !PQgetisnull(rows,0,3) &&
            Number(PQgetvalue(rows,0,0),INT64_MAX,&revision) &&
            Number(PQgetvalue(rows,0,1),RUNTIME_STELLAR_FORCE_PRESET_COUNT-1,&activePreset);
    }
    struct _RTStellarForceInfo next={.Loaded=true,.Revision=revision,.ActivePreset=(UInt32)activePreset};
    for (UInt32 b=0;b<RUNTIME_STELLAR_FORCE_BUFF_SLOTS;b++) next.BuffSlots[b].Slot=(UInt8)b;
    if (ok) {
        Int32 presetsLen=PQgetlength(rows,0,2),buffsLen=PQgetlength(rows,0,3);
        if (presetsLen==240 && buffsLen==45) {
            StellarForceDecodePresets((const UInt8*)PQgetvalue(rows,0,2),&next);
            StellarForceDecodeBuffSlots((const UInt8*)PQgetvalue(rows,0,3),&next);
        } else if (presetsLen!=0 || buffsLen!=0 || revision!=0) {
            ok=false;
        }
        if (ok) ok=RTStellarForceValidate(runtime,&next);
    }
    PQclear(rows);
    if (ok) *state=next;
    return ok;
#else
    return false;
#endif
}

Int32 StellarForceStateCommit(Int32 account, Int32 character, const struct _RTStellarForceInfo* before,
    RTCharacterInventoryInfoRef inventory, struct _RTStellarForceChange* change) {
    if (!before || !inventory || !change || !change->Inventory || account<=0 || character<=0 ||
        before->Revision>=INT64_MAX || change->State.ActivePreset>=RUNTIME_STELLAR_FORCE_PRESET_COUNT) return 0;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* db=StateConnection();if (!db) return -1;
    UInt8 presets[240]={0},buffs[45]={0};
    StellarForceEncodePresets(presets,&change->State);
    StellarForceEncodeBuffSlots(buffs,&change->State);
    Char a[16],c[16],rev[32],preset[16];
    snprintf(a,sizeof a,"%d",account);
    snprintf(c,sizeof c,"%d",character);
    snprintf(rev,sizeof rev,"%llu",(unsigned long long)before->Revision);
    snprintf(preset,sizeof preset,"%u",change->State.ActivePreset);
    const Char* params[]={a,c,rev,(const Char*)inventory,(const Char*)change->Inventory,preset,(const Char*)presets,(const Char*)buffs};
    const Int32 lengths[]={0,0,0,sizeof(*inventory),sizeof(*inventory),0,240,45};
    const Int32 formats[]={0,0,0,1,1,0,1,1};
    PGresult* rows=PQexecParams(db,
        "SELECT stellar_force_commit($1::int,$2::int,$3::bigint,$4::bytea,$5::bytea,$6::int,$7::bytea,$8::bytea)::text",
        8,NULL,params,lengths,formats,0);
    Int32 status=-1;
    if (rows && PQresultStatus(rows)==PGRES_TUPLES_OK && PQntuples(rows)==1 && !PQgetisnull(rows,0,0)) {
        UInt64 revision=0;
        if (!strcmp(PQgetvalue(rows,0,0),"-1")) status=0;
        else if (Number(PQgetvalue(rows,0,0),INT64_MAX,&revision) && revision==before->Revision+1) {
            change->State.Revision=revision;status=1;
        }
    }
    PQclear(rows);return status;
#else
    return -1;
#endif
}
