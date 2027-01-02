#include "PremiumService.h"
#include "PlatinumBuff.h"
#include "ClientProtocol.h"
#include "DatabaseConnection.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>

static Void PremiumUseReply(ServerContextRef Server,ClientContextRef Client,UInt8 Result) {
    S2C_DATA_USE_ITEM *Response=PacketInit(S2C_DATA_USE_ITEM);
    Bool Dedicated=Client->PremiumUseCommand==C2S_USE_PREMIUM_ITEM;
    Response->Command=Dedicated?S2C_USE_PREMIUM_ITEM:S2C_USE_ITEM;
    Response->Result=Dedicated?(Result?20:17):Result;
    SocketSend(Server->ClientSocket,Client->Connection,Response);
}
Bool PremiumServiceQueue(ClientContextRef Client,RTCharacterRef Character,UInt16 SlotIndex) {
    if (!Client || !Character || Client->ClientVersion!=681 || Client->Account.AccountID<=0 ||
        Client->CharacterDatabaseID<=0 || SlotIndex>=RUNTIME_INVENTORY_TOTAL_SIZE ||
        Client->PremiumUsePending || Character->InventoryInfo.Count>RUNTIME_INVENTORY_TOTAL_SIZE) return false;
    for (UInt32 I=0;I<Character->InventoryInfo.Count;I++) {
        const struct _RTItemSlot *Slot=&Character->InventoryInfo.Slots[I];
        if (Slot->SlotIndex!=SlotIndex) continue;
        if (Slot->ItemOptions && (Slot->ItemOptions<180 || Slot->ItemOptions>31536000)) return false;
        Client->PremiumUseSlot=SlotIndex;
        Client->PremiumUseCommand=C2S_USE_ITEM;
        Client->PremiumUseSerial=Slot->Item.Serial;
        Client->PremiumUseOptions=Slot->ItemOptions;
        Client->PremiumUseDeadline=GetMonotonicMilliseconds()+SERVER_DBSYNC_TIMEOUT_ACK;
        Client->PremiumUsePending=true;
        Character->SyncPriority|=RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
        return true;
    }
    return false;
}
static Bool PremiumNumber(const char *Text,UInt64 Maximum,UInt64 *Value) {
    if (!Text || !*Text) return false;
    for (const char *P=Text;*P;P++) if (*P<'0'||*P>'9') return false;
    errno=0;char *End;unsigned long long N=strtoull(Text,&End,10);
    if (errno || *End || N>Maximum) return false;
    *Value=N;return true;
}
Void PremiumServiceProcess(ServerContextRef Server,ClientContextRef Client,RTCharacterRef Character) {
    if (!Server || !Client || !Character || !Client->PremiumUsePending) return;
    /* Never write inventory through a second connection while an old snapshot
       is in flight. No gameplay C2S is dispatched while this request waits. */
    if (GetMonotonicMilliseconds()>=Client->PremiumUseDeadline) goto failure;
    if (Character->SyncState.PendingMask || (Character->SyncMask&RUNTIME_CHARACTER_SYNC_INVENTORY)) return;
    /* Same size premium_use_item and blessing_bead_use_item check in the database (migration 0087). */
    _Static_assert(sizeof(struct _RTCharacterInventoryInfo)==19204,"Premium inventory persistence layout");
    _Static_assert(sizeof(struct _RTItemSlot)==30,"Premium slot persistence layout");
    if (!Character->InventoryInfo.Count || Character->InventoryInfo.Count>RUNTIME_INVENTORY_TOTAL_SIZE) goto failure;
    UInt32 Found=Character->InventoryInfo.Count;
    for (UInt32 I=0;I<Character->InventoryInfo.Count;I++) {
        const struct _RTItemSlot *Slot=&Character->InventoryInfo.Slots[I];
        if (Slot->SlotIndex==Client->PremiumUseSlot && Slot->Item.Serial==Client->PremiumUseSerial &&
            Slot->ItemOptions==Client->PremiumUseOptions) { Found=I;break; }
    }
    if (Found==Character->InventoryInfo.Count) goto failure;
#ifdef CABAL_DATABASE_POSTGRESQL
    struct _RTCharacterInventoryInfo *After=malloc(sizeof(*After));
    if (!After) goto failure;
    memcpy(After,&Character->InventoryInfo,sizeof(*After));
    if (Found+1<After->Count) memmove(&After->Slots[Found],&After->Slots[Found+1],(After->Count-Found-1)*sizeof(After->Slots[0]));
    After->Count--;
    static PGconn *DB;
    if (DB && PQstatus(DB)!=CONNECTION_OK) { PQfinish(DB);DB=NULL; }
    if (!DB) DB=ServerOptionsConnectDatabase("cabal-premium-use");
    if (!DB || PQstatus(DB)!=CONNECTION_OK) {free(After);goto failure;}
    char Account[16],CharacterID[16],SlotID[16];
    snprintf(Account,sizeof Account,"%d",Client->Account.AccountID);
    snprintf(CharacterID,sizeof CharacterID,"%d",Client->CharacterDatabaseID);
    snprintf(SlotID,sizeof SlotID,"%u",Client->PremiumUseSlot);
    const char *Values[]={Account,CharacterID,SlotID,(const char*)&Character->InventoryInfo,(const char*)After};
    Oid Types[]={23,23,23,17,17};int Lengths[]={0,0,0,sizeof(*After),sizeof(*After)},Formats[]={0,0,0,1,1};
    PGresult *Rows=PQexecParams(DB,
        "WITH activated AS MATERIALIZED (SELECT premium_use_item($1::int,$2::int,$3::int,$4::bytea,$5::bytea,gen_random_uuid()) AS r) "
        "SELECT r->>'service_type',r->>'started_at',r->>'expired_at',r->>'exp_bonus_percent',"
        "r->>'skill_exp_bonus_percent',r->>'gps',"
        "r->>'drop_rate_percent',r->>'war_exp_percent',r->>'axp_percent',r->>'force_wing_exp_percent',"
        "r->>'inventory_tabs',r->>'warehouse_tabs',r->>'remote_warehouse',r->>'remote_shop',"
        "r->>'agent_shop_slots',r->>'agent_shop_quantity',r->>'request_amity_slots',r->>'dungeon_play_time_seconds' FROM activated",
        5,Types,Values,Lengths,Formats,0);
    /* A lost database response can hide a committed transaction. The inventory
       was clean before the call: disconnect without marking it dirty, so
       reconnect reads the authoritative before-or-after state from PostgreSQL. */
    if (!Rows || PQstatus(DB)!=CONNECTION_OK) {
        PQclear(Rows);free(After);Client->PremiumUsePending=false;
        SocketDisconnect(Server->ClientSocket,Client->Connection);return;
    }
    UInt64 Type=0,Started=0,Expired=0,ExpBonus=0,SkillBonus=0,GPS=0;
    int Fields = Rows ? PQnfields(Rows) : 0;
    Bool Ok=PQresultStatus(Rows)==PGRES_TUPLES_OK && PQntuples(Rows)==1 && (Fields==6 || Fields==18) &&
        !PQgetisnull(Rows,0,0) && !PQgetisnull(Rows,0,1) && !PQgetisnull(Rows,0,2) &&
        !PQgetisnull(Rows,0,3) && !PQgetisnull(Rows,0,4) && !PQgetisnull(Rows,0,5) &&
        PremiumNumber(PQgetvalue(Rows,0,0),UINT32_MAX,&Type) && Type>0 &&
        PremiumNumber(PQgetvalue(Rows,0,1),INT64_MAX,&Started) &&
        PremiumNumber(PQgetvalue(Rows,0,2),INT64_MAX,&Expired) && Expired>Started &&
        PremiumNumber(PQgetvalue(Rows,0,3),100000,&ExpBonus) &&
        PremiumNumber(PQgetvalue(Rows,0,4),100000,&SkillBonus) &&
        PremiumNumber(PQgetvalue(Rows,0,5),1,&GPS);
    UInt64 DropRate=0,WarExp=0,AXP=0,ForceWingExp=0,InvTabs=0,WareTabs=0,RemoteWare=0,RemoteShop=0,AgentSlots=0,AgentQty=0,AmitySlots=0,DungeonTime=0;
    if (Ok && Fields >= 18) {
        Ok = !PQgetisnull(Rows,0,6) && !PQgetisnull(Rows,0,7) && !PQgetisnull(Rows,0,8) &&
             !PQgetisnull(Rows,0,9) && !PQgetisnull(Rows,0,10) && !PQgetisnull(Rows,0,11) &&
             !PQgetisnull(Rows,0,12) && !PQgetisnull(Rows,0,13) && !PQgetisnull(Rows,0,14) &&
             !PQgetisnull(Rows,0,15) && !PQgetisnull(Rows,0,16) && !PQgetisnull(Rows,0,17) &&
             PremiumNumber(PQgetvalue(Rows,0,6),100000,&DropRate) &&
             PremiumNumber(PQgetvalue(Rows,0,7),100000,&WarExp) &&
             PremiumNumber(PQgetvalue(Rows,0,8),100000,&AXP) &&
             PremiumNumber(PQgetvalue(Rows,0,9),100000,&ForceWingExp) &&
             PremiumNumber(PQgetvalue(Rows,0,10),6,&InvTabs) &&
             PremiumNumber(PQgetvalue(Rows,0,11),4,&WareTabs) &&
             PremiumNumber(PQgetvalue(Rows,0,12),1,&RemoteWare) &&
             PremiumNumber(PQgetvalue(Rows,0,13),1,&RemoteShop) &&
             PremiumNumber(PQgetvalue(Rows,0,14),100,&AgentSlots) &&
             PremiumNumber(PQgetvalue(Rows,0,15),100,&AgentQty) &&
             PremiumNumber(PQgetvalue(Rows,0,16),10,&AmitySlots) &&
             PremiumNumber(PQgetvalue(Rows,0,17),86400,&DungeonTime);
    }
    Bool Committed=PQresultStatus(Rows)==PGRES_TUPLES_OK;
    PQclear(Rows);
    if (!Ok) {
        free(After);
        if (Committed) {Client->PremiumUsePending=false;SocketDisconnect(Server->ClientSocket,Client->Connection);return;}
        goto failure;
    }
    memcpy(&Character->InventoryInfo,After,sizeof(*After));free(After);
    Timestamp Now = GetTimestamp();
    /* + 1: o unix_timestamp() do banco arredonda, e na segunda metade do segundo o inicio vem 1 s na frente do nosso relogio */
    if (Started <= Now + 1 && Expired >= Now) {
        Character->PremiumServiceType=(UInt32)Type;
        Character->PremiumExpiredAt=(Timestamp)Expired;
        Character->PremiumExpPercent=(UInt32)ExpBonus;
        Character->PremiumSkillExpPercent=(UInt32)SkillBonus;
        Character->PremiumGPS=GPS!=0;
        Character->PremiumDropRatePercent=(UInt32)DropRate;
        Character->PremiumWarExpPercent=(UInt32)WarExp;
        Character->PremiumAXPPercent=(UInt32)AXP;
        Character->PremiumForceWingExpPercent=(UInt32)ForceWingExp;
        Character->PremiumInventoryTabs=(UInt32)InvTabs;
        Character->PremiumWarehouseTabs=(UInt32)WareTabs;
        Character->PremiumRemoteWarehouse=RemoteWare!=0;
        Character->PremiumRemoteShop=RemoteShop!=0;
        Character->PremiumAgentShopSlots=(UInt32)AgentSlots;
        Character->PremiumAgentShopQuantity=(UInt32)AgentQty;
        Character->PremiumRequestAmitySlots=(UInt32)AmitySlots;
        Character->PremiumDungeonPlayTimeSeconds=(UInt32)DungeonTime;
    }
    Client->PremiumUsePending=false;
    LogMessageFormat(LOG_LEVEL_CONNECTION,"Premium activated: account=%d character=%d slot=%u command=%u service=%u expires=%llu",
        Client->Account.AccountID,Client->CharacterDatabaseID,Client->PremiumUseSlot,Client->PremiumUseCommand,
        Character->PremiumServiceType,(unsigned long long)Character->PremiumExpiredAt);
    PremiumUseReply(Server,Client,0);
    PremiumServiceSendBenefits(Server,Client,Character);
    PremiumServiceSendState(Server,Client,Character);
    PlatinumBuffPremiumChanged(Server,Client,Character);
    return;
#endif
failure:
    Client->PremiumUsePending=false;
    LogMessageFormat(LOG_LEVEL_CONNECTION,"Premium use rejected: account=%d character=%d slot=%u command=%u",
        Client->Account.AccountID,Client->CharacterDatabaseID,Client->PremiumUseSlot,Client->PremiumUseCommand);
    PremiumUseReply(Server,Client,1);
}
