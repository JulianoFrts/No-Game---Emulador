#include "PremiumService.h"
#include "DatabaseConnection.h"
#include <errno.h>
#include <stdlib.h>

Bool PremiumServiceLoad(ClientContextRef Client,RTCharacterRef Character) {
    if (!Client || !Character || Client->Account.AccountID<=0) return false;
    Character->PremiumServiceType=0;Character->PremiumExpiredAt=0;
    Character->PremiumExpPercent=0;Character->PremiumSkillExpPercent=0;Character->PremiumGPS=false;
    Character->PremiumDropRatePercent=0;Character->PremiumWarExpPercent=0;
    Character->PremiumAXPPercent=0;Character->PremiumForceWingExpPercent=0;
    Character->PremiumInventoryTabs=0;Character->PremiumWarehouseTabs=0;
    Character->PremiumRemoteWarehouse=false;Character->PremiumRemoteShop=false;
    Character->PremiumAgentShopSlots=0;Character->PremiumAgentShopQuantity=0;
    Character->PremiumRequestAmitySlots=0;Character->PremiumDungeonPlayTimeSeconds=0;
#ifdef CABAL_DATABASE_POSTGRESQL
    static PGconn *DB;
    if (DB && PQstatus(DB)!=CONNECTION_OK) {PQfinish(DB);DB=NULL;}
    if (!DB) DB=ServerOptionsConnectDatabase("cabal-premium-state");
    if (!DB || PQstatus(DB)!=CONNECTION_OK) return false;
    char Account[16];snprintf(Account,sizeof Account,"%d",Client->Account.AccountID);
    const char *Values[]={Account};
    PGresult *Rows=PQexecParams(DB,
        "SELECT s.service_type,s.expired_at,COALESCE(r.exp_bonus_percent,0),"
        "COALESCE(r.skill_exp_bonus_percent,0),COALESCE(r.gps,false)::int,"
        "COALESCE(r.drop_rate_percent,0),COALESCE(r.war_exp_percent,0),"
        "COALESCE(r.axp_percent,0),COALESCE(r.force_wing_exp_percent,0),"
        "COALESCE(r.inventory_tabs,0),COALESCE(r.warehouse_tabs,0),"
        "COALESCE(r.remote_warehouse,false)::int,COALESCE(r.remote_shop,false)::int,"
        "COALESCE(r.agent_shop_slots,0),COALESCE(r.agent_shop_quantity,0),"
        "COALESCE(r.request_amity_slots,0),COALESCE(r.dungeon_play_time_seconds,0) FROM services s "
        "LEFT JOIN premium_service_rules r USING(service_type) "
        "WHERE s.account_id=$1::int AND s.started_at<=unix_timestamp() AND s.expired_at>=unix_timestamp() "
        "ORDER BY s.expired_at DESC,s.id LIMIT 2",1,NULL,Values,NULL,NULL,0);
    int Fields = Rows ? PQnfields(Rows) : 0;
    if (!Rows || PQresultStatus(Rows)!=PGRES_TUPLES_OK || (Fields!=5 && Fields!=17) || PQntuples(Rows)>1) {
        PQclear(Rows);return false;
    }
    if (!PQntuples(Rows)) {PQclear(Rows);return true;}
    UInt64 Parsed[17]={0};
    UInt64 Max[]={UINT32_MAX,INT64_MAX,100000,100000,1,100000,100000,100000,100000,6,4,1,1,100,100,10,86400};
    for (int I=0;I<Fields;I++) {
        if (PQgetisnull(Rows,0,I)) {PQclear(Rows);return false;}
        const char *Text=PQgetvalue(Rows,0,I);
        if (!*Text) {PQclear(Rows);return false;}
        for (const char *P=Text;*P;P++) if (*P<'0'||*P>'9') {PQclear(Rows);return false;}
        errno=0;char *End;Parsed[I]=strtoull(Text,&End,10);
        if (errno || *End || Parsed[I]>Max[I]) {PQclear(Rows);return false;}
    }
    Character->PremiumServiceType=(UInt32)Parsed[0];Character->PremiumExpiredAt=(Timestamp)Parsed[1];
    Character->PremiumExpPercent=(UInt32)Parsed[2];Character->PremiumSkillExpPercent=(UInt32)Parsed[3];
    Character->PremiumGPS=Parsed[4]!=0;
    if (Fields >= 17) {
        Character->PremiumDropRatePercent=(UInt32)Parsed[5];
        Character->PremiumWarExpPercent=(UInt32)Parsed[6];
        Character->PremiumAXPPercent=(UInt32)Parsed[7];
        Character->PremiumForceWingExpPercent=(UInt32)Parsed[8];
        Character->PremiumInventoryTabs=(UInt32)Parsed[9];
        Character->PremiumWarehouseTabs=(UInt32)Parsed[10];
        Character->PremiumRemoteWarehouse=Parsed[11]!=0;
        Character->PremiumRemoteShop=Parsed[12]!=0;
        Character->PremiumAgentShopSlots=(UInt32)Parsed[13];
        Character->PremiumAgentShopQuantity=(UInt32)Parsed[14];
        Character->PremiumRequestAmitySlots=(UInt32)Parsed[15];
        Character->PremiumDungeonPlayTimeSeconds=(UInt32)Parsed[16];
    }
    PQclear(Rows);return true;
#else
    return false;
#endif
}
