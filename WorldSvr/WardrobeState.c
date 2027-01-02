#include "WardrobeState.h"
#include "WardrobeInitialize.h"
#include "DatabaseConnection.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
#include <errno.h>
#include <limits.h>

static Bool ReadUnsigned(const char *Text, UInt64 Max, UInt64 *Out) {
    if (!Text || !*Text) return false;
    UInt64 v=0;
    for (const char *p=Text;*p;p++) {
        if (*p<'0'||*p>'9') return false;
        unsigned digit=(unsigned)(*p-'0');
        if (v>Max/10 || (v==Max/10 && digit>Max%10)) return false;
        v=v*10+digit;
    }
    *Out=v; return true;
}
static Bool Command(PGconn *db,const char *sql) {
    PGresult *r=PQexec(db,sql); Bool ok=r && PQresultStatus(r)==PGRES_COMMAND_OK; PQclear(r); return ok;
}
static PGresult *Query(PGconn *db,const char *sql,int count,const char **params) {
    PGresult *r=PQexecParams(db,sql,count,NULL,params,NULL,NULL,0);
    if (!r || PQresultStatus(r)!=PGRES_TUPLES_OK) { PQclear(r); return NULL; }
    return r;
}
#endif

UInt32 ServerRestoreWardrobe(ClientContextRef Client, RTCharacterRef Character,
                             UInt8 *Frame, UInt32 Length, UInt32 Capacity) {
    if (!Client || !Character || !Frame || Client->Account.AccountID<=0 || Client->CharacterDatabaseID<=0 ||
        !(Client->Flags & CLIENT_FLAGS_VERIFIED)) return Length;
#ifndef CABAL_DATABASE_POSTGRESQL
    (void)Capacity;
    return Length;
#else
    PGconn *db=ServerOptionsConnectDatabase("cabal-wardrobe-restore");
    PGresult *rows=NULL; WardrobeInitOwned *owned=NULL; WardrobeInitPreset presets[5]={{0}};
    UInt32 visuals[7]={0}, own_count=0, preset_count=0, mileage=0; UInt64 x;
    Bool in_tx=false, ok=false; int selected=-1;
    char account[16],character[16]; snprintf(account,sizeof account,"%d",Client->Account.AccountID);
    snprintf(character,sizeof character,"%d",Client->CharacterDatabaseID);
    const char *params[]={account,character};
    if (!db || PQstatus(db)!=CONNECTION_OK) goto done;
    if (!Command(db,"BEGIN ISOLATION LEVEL REPEATABLE READ READ ONLY")) goto done;
    in_tx=true;
    rows=Query(db,"SELECT 1 FROM characters WHERE id=$2::int AND account_id=$1::int",2,params);
    if (!rows || PQntuples(rows)!=1) goto done;
    PQclear(rows); rows=NULL;
    rows=Query(db,"SELECT item_id FROM wardrobe_owned WHERE account_id=$1::int ORDER BY item_id LIMIT 4095",1,params);
    if (!rows || PQntuples(rows)>4094) goto done;
    own_count=(UInt32)PQntuples(rows); owned=calloc(own_count?own_count:1,sizeof(*owned)); if (!owned) goto done;
    for (UInt32 i=0;i<own_count;i++) {
        if (PQgetisnull(rows,i,0) || !ReadUnsigned(PQgetvalue(rows,i,0),UINT32_MAX,&x) || !x) goto done;
        owned[i].id=(UInt32)x;
    }
    PQclear(rows); rows=NULL;
    rows=Query(db,"SELECT COALESCE((SELECT mileage FROM editor_account_wallet WHERE account_id=$1::int),0)::text",1,params);
    if (!rows || PQntuples(rows)!=1 || PQgetisnull(rows,0,0) ||
        !ReadUnsigned(PQgetvalue(rows,0,0),UINT64_MAX,&x)) goto done;
    mileage=x>INT32_MAX ? INT32_MAX : (UInt32)x; PQclear(rows); rows=NULL;
    rows=Query(db,"SELECT s.preset_index FROM wardrobe_selected_preset s JOIN characters c ON c.id=s.character_id WHERE s.character_id=$2::int AND c.account_id=$1::int",2,params);
    if (!rows || PQntuples(rows)>1) goto done;
    if (PQntuples(rows)) {
        if (PQgetisnull(rows,0,0) || !ReadUnsigned(PQgetvalue(rows,0,0),4,&x)) goto done;
        selected=(int)x;
    }
    PQclear(rows); rows=NULL;
    /* Each field is resolved only if it is owned and compatible in this same
       snapshot. Invalid legacy entries become empty rather than visual grants. */
    rows=Query(db,"SELECT p.preset_index, "
        "ARRAY(SELECT CASE WHEN u.item_id=0 OR EXISTS (SELECT 1 FROM wardrobe_owned o "
        "JOIN wardrobe_item_slot s USING(item_id) WHERE o.account_id=$1::int AND o.item_id=u.item_id "
        "AND s.slot_index=u.pos-1) THEN u.item_id ELSE 0 END "
        "FROM unnest(p.item_ids) WITH ORDINALITY u(item_id,pos) ORDER BY u.pos)::text "
        "FROM wardrobe_preset p WHERE p.character_id=$2::int ORDER BY p.preset_index LIMIT 6",2,params);
    if (!rows || PQntuples(rows)>5) goto done;
    preset_count=(UInt32)PQntuples(rows);
    for (UInt32 i=0;i<preset_count;i++) {
        if (PQgetisnull(rows,i,0) || PQgetisnull(rows,i,1) || !ReadUnsigned(PQgetvalue(rows,i,0),4,&x)) goto done;
        presets[i].index=(UInt32)x;
        const char *p=PQgetvalue(rows,i,1); if (*p++!='{') goto done;
        for (int j=0;j<7;j++) {
            char field[12]; size_t n=0;
            while (*p>='0' && *p<='9' && n<sizeof(field)-1) field[n++]=*p++;
            field[n]=0; if (!ReadUnsigned(field,UINT32_MAX,&x)) goto done;
            presets[i].ids[j]=(UInt32)x;
            if (*p++!=(j==6?'}':',')) goto done;
        }
        if (*p) goto done;
        if ((int)presets[i].index==selected) memcpy(visuals,presets[i].ids,sizeof visuals);
    }
    PQclear(rows); rows=NULL;
    if (!Command(db,"COMMIT")) goto done;
    in_tx=false;
    {
        UInt32 new_length=WardrobeInitializeAppend(Frame,Length,Capacity,Length,owned,own_count,presets,preset_count,mileage);
        if (!new_length) goto done;
        /* Both INITIALIZE and successful APPLY set the same two selection
           fields in client 681. Only restore a selected preset we loaded. */
        for (UInt32 i=0;i<preset_count;i++) {
            if ((int)presets[i].index==selected) {
                UInt32 index=presets[i].index;
                memcpy(Frame+0x302a,&index,sizeof(index));
                break;
            }
        }
        memcpy(Character->WardrobeVisualIDs,visuals,sizeof visuals);
        Length=new_length; ok=true;
    }
done:
    PQclear(rows);
    if (db && in_tx) Command(db,"ROLLBACK");
    if (db) PQfinish(db);
    free(owned);
    if (!ok) LogMessage(LOG_LEVEL_ERROR,"Wardrobe restore unavailable; using empty state");
    return Length;
#endif
}
