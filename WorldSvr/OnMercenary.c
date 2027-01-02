#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Server.h"
#include "Notification.h"
#include "MercenaryState.h"
#include "MercenaryService.h"
#include "MercenaryProtocol.h"
#include "MercenaryBuffService.h"
#include <openssl/rand.h>

static Bool Ready(ClientContextRef client,RTCharacterRef character) {
    return client && character && client->ClientVersion==681 && (client->Flags&CLIENT_FLAGS_VERIFIED) && character->MercenaryInfo.Loaded;
}
static Bool InventoryReady(RTCharacterRef character) {
    if ((character->SyncState.PendingMask|character->SyncMask)&RUNTIME_CHARACTER_SYNC_INVENTORY) {
        character->SyncPriority|=RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;return false;
    }
    return true;
}
static Bool Commit(SocketRef socket,SocketConnectionRef connection,ClientContextRef client,RTCharacterRef character,struct _RTMercenaryChange* change) {
    Int32 result=MercenaryStateCommit(client->Account.AccountID,client->CharacterDatabaseID,&character->MercenaryInfo,&character->InventoryInfo,change);
    if (result!=1) {
        /* Inventory was clean and had no pending write. Never schedule its old
         * copy after an ambiguous commit; reload the authoritative DB on login. */
        character->MercenaryInfo.Loaded=false;
        LogMessageFormat(LOG_LEVEL_ERROR,"Mercenary commit rejected/uncertain: character=%d status=%d",client->CharacterDatabaseID,result);
        SocketDisconnect(socket,connection);return false;
    }
    character->InventoryInfo=*change->Inventory;character->MercenaryInfo=change->State;return true;
}
CLIENT_PROCEDURE_BINDING(MERCENARY_REGISTER) {
    UInt16 index=0;UInt32 result=1;UInt8 grade=0,level=0;
    if (MercenaryParseRegister(Packet,Packet->Signature.Length,&index) && Ready(Client,Character) && InventoryReady(Character)) {
        RTItemSlotRef slot=RTInventoryGetSlot(Runtime,&Character->InventoryInfo,index);
        RTItemDataRef item=slot ? RTRuntimeGetItemDataByIndex(Runtime,slot->Item.ID) : NULL;
        if (item && Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level>=item->MinLevel) {
            struct _RTCharacterInventoryInfo inventory;
            struct _RTMercenaryChange change={.Inventory=&inventory};
            result=RTMercenaryPrepareRegistration(Runtime,&Character->MercenaryInfo,&Character->InventoryInfo,index,(Int64)time(NULL),&change);
            if (!result) {
                if (!Commit(Socket,Connection,Client,Character,&change)) return;
                grade=change.Result.Grade;level=change.Result.Level;
            }
        }
    }
    UInt8* response=(UInt8*)_PacketInit(12,false);MercenaryBuildRegister(response,12,result,grade,level);SocketSend(Socket,Connection,response);
}
CLIENT_PROCEDURE_BINDING(MERCENARY_SUMMON) {
    UInt16 material=0;UInt32 id=0,result=RUNTIME_MERCENARY_SUMMON_FAILED;Timestamp now=GetMonotonicMilliseconds();
    if (MercenaryParseSummon(Packet,Packet->Signature.Length,&id,&material) && Ready(Client,Character) &&
        Server && Server->Config->Mercenary.SummoningPreview && RTCharacterIsAlive(Runtime,Character) && InventoryReady(Character)) {
        /* Em grupo o mercenario ocupa uma vaga: sem vaga = 6 "grupo cheio" (1491); o grupo tem no maximo 7 */
        if (Character->PartyID && MercenaryPartyOccupancy(Server,Client)+1>RUNTIME_MERCENARY_PARTY_SLOTS) result=RUNTIME_MERCENARY_SUMMON_PARTY_FULL;
        else if (now<Character->MercenaryActive.SummonReadyAt) result=RUNTIME_MERCENARY_SUMMON_COOLDOWN;
        else {
        RTWorldRef world=RTRuntimeGetWorldByCharacter(Runtime,Character);
        struct _RTCharacterInventoryInfo inventory;
        struct _RTMercenaryChange change={.Inventory=&inventory};
        result=RTMercenaryPrepareSummon(Runtime,&Character->MercenaryInfo,&Character->MercenaryActive,&Character->InventoryInfo,
            id,material,world,Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level,now,(Int64)time(NULL),&change);
        if (result==RUNTIME_MERCENARY_SUMMON_SUCCESS) {
            RTMovementUpdateDeadReckoning(Runtime,&Character->Movement);
            struct _RTMercenaryActiveSlot* active=&change.Active.Slots[change.Active.Count-1];
            active->X=(UInt16)Character->Movement.PositionCurrent.X;active->Y=(UInt16)Character->Movement.PositionCurrent.Y;
            if (!Commit(Socket,Connection,Client,Character,&change)) return;
            Character->MercenaryActive=change.Active;
            Character->MercenaryActive.SummonReadyAt=now+(Timestamp)Server->Config->Mercenary.SummonCooldownSec*1000;
            UInt8 bytes[20];MercenaryBuildSpawn(bytes,sizeof bytes,Character->CharacterIndex,active);
            BroadcastToWorld(Server,world,kEntityNull,active->X,active->Y,bytes);
            ServerPartyPublishUpdate(Server,Client);
            ServerSendMercenaryStatus(Server,Client); /* oficial: 2028 logo depois do 2143 */
        }
        }
    }
    {
        RTDataMercenaryDefinitionRef def=RTRuntimeDataMercenaryDefinitionGet(Runtime->Context,(Int32)id);
        RTWorldRef where=Character ? RTRuntimeGetWorldByCharacter(Runtime,Character) : NULL;
        LogMessageFormat(LOG_LEVEL_CONNECTION,"MERCENARY summon: character=%d id=%u category=%d material=%u result=%u active=%d [%u,%u,%u] party=%u world=%d type=%d",
            Client ? Client->CharacterDatabaseID : 0,id,def ? def->Category : -1,(UInt32)material,result,
            Character ? Character->MercenaryActive.Count : -1,
            Character ? Character->MercenaryActive.Slots[0].ID : 0,Character ? Character->MercenaryActive.Slots[1].ID : 0,
            Character ? Character->MercenaryActive.Slots[2].ID : 0,Character ? (UInt32)Character->PartyID : 0,
            where ? where->WorldIndex : -1,where ? (Int32)where->Type : -1);
    }
    UInt8* response=(UInt8*)_PacketInit(10,false);MercenaryBuildResult(response,10,2143,result);SocketSend(Socket,Connection,response);
}
CLIENT_PROCEDURE_BINDING(MERCENARY_DISMISS) {
    /* S2C 2145 (receptor 0x140898BC8): 1 ok, 2 nao invocado (aviso silencioso), outro 1496 */
    UInt32 id=0,result=0;
    if (MercenaryParseDismiss(Packet,Packet->Signature.Length,&id) && Ready(Client,Character)) {
        RTWorldRef world=RTRuntimeGetWorldByCharacter(Runtime,Character);
        result=MercenaryCancelOne(Server,Character,world,id) ? 1 : 2;
    }
    UInt8* response=(UInt8*)_PacketInit(10,false);MercenaryBuildResult(response,10,2145,result);SocketSend(Socket,Connection,response);
    LogMessageFormat(LOG_LEVEL_CONNECTION,"MERCENARY dismiss: character=%d id=%u result=%u active=%d",
        Client ? Client->CharacterDatabaseID : 0,id,result,Character ? Character->MercenaryActive.Count : -1);
}

CLIENT_PROCEDURE_BINDING(MERCENARY_UNBIND) {
    UInt32 id=0,result=1;UInt16 slot=0;struct _RTItemSlot item={0};
    if (MercenaryParseUnbind(Packet,Packet->Signature.Length,&id,&slot) && Ready(Client,Character) && InventoryReady(Character)) {
        struct _RTCharacterInventoryInfo inventory;
        struct _RTMercenaryChange change={.Inventory=&inventory};
        result=RTMercenaryPrepareUnbind(Runtime,&Character->MercenaryInfo,&Character->MercenaryActive,&Character->InventoryInfo,id,slot,&change,&item);
        if (!result && !Commit(Socket,Connection,Client,Character,&change)) return;
    }
    UInt8* response=(UInt8*)_PacketInit(40,false);MercenaryBuildUnbindResult(response,40,result,&item);SocketSend(Socket,Connection,response);
    LogMessageFormat(LOG_LEVEL_CONNECTION,"Mercenary unbind: character=%d mercenary=%u slot=%u result=%u",
        Client ? Client->CharacterDatabaseID : -1,id,(UInt32)slot,result);
}

CLIENT_PROCEDURE_BINDING(MERCENARY_SEAL) {
    UInt32 result=1;UInt16 card=0,kit=0;UInt64 serial=0;
    if (MercenaryParseSeal(Packet,Packet->Signature.Length,&card,&kit) && Ready(Client,Character) && InventoryReady(Character)) {
        struct _RTCharacterInventoryInfo inventory;
        struct _RTMercenaryChange change={.Inventory=&inventory,.State=Character->MercenaryInfo};
        result=RTMercenaryPrepareSeal(Runtime,&Character->InventoryInfo,card,kit,(Int64)time(NULL),&inventory,&serial);
        /* So o inventario muda: o mesmo commit do Mercenario grava o inventario com o elenco igual */
        if (!result && !Commit(Socket,Connection,Client,Character,&change)) return;
    }
    UInt8* response=(UInt8*)_PacketInit(18,false);MercenaryBuildSealResult(response,18,result,serial);SocketSend(Socket,Connection,response);
    LogMessageFormat(LOG_LEVEL_CONNECTION,"Mercenary card %s: character=%d card=%u kit=%u result=%u",kit ? "seal" : "unseal",
        Client ? Client->CharacterDatabaseID : -1,(UInt32)card,(UInt32)kit,result);
}

CLIENT_PROCEDURE_BINDING(MERCENARY_ACTIVE_BUFF) {
    UInt32 result=RUNTIME_MERCENARY_ACTIVE_BUFF_ERROR;
    if (Packet->Signature.Length==10 && Ready(Client,Character))
        result=MercenaryUseActiveBuff(Server,Character,RTRuntimeGetWorldByCharacter(Runtime,Character),GetMonotonicMilliseconds());
    UInt8* response=(UInt8*)_PacketInit(10,false);MercenaryBuildActiveBuffResult(response,10,result);SocketSend(Socket,Connection,response);
    LogMessageFormat(LOG_LEVEL_INFO,"Mercenary active buff: character=%d result=%u",Client ? Client->CharacterDatabaseID : -1,result);
}

static Bool ProgressDraw(Void* context,UInt32 bound,UInt32* ticket) {
    (void)context;if (!bound) return false;
    UInt32 word,threshold=(UInt32)(0u-bound)%bound;
    do { if (RAND_bytes((unsigned char*)&word,sizeof word)!=1) return false; } while (word<threshold);
    *ticket=word%bound;return true;
}
static Void Progress(ServerContextRef server,SocketRef socket,ClientContextRef client,SocketConnectionRef connection,
    RTRuntimeRef runtime,RTCharacterRef character,const Void* packet,UInt16 length,UInt16 command) {
    struct _RTMercenaryProgressRequest request={0};UInt16 result=8;struct _RTItemSlot item={0};
    if (MercenaryParseProgress(packet,length,&request) && request.Command==command && Ready(client,character) && InventoryReady(character)) {
        Bool summoned=false;
        for (UInt32 i=0;i<character->MercenaryActive.Count && i<RUNTIME_MERCENARY_MAX_ACTIVE;i++)
            if (character->MercenaryActive.Slots[i].ID==request.ID) summoned=true;
        if (!summoned) {
            struct _RTCharacterInventoryInfo inventory;
            struct _RTMercenaryChange change={.Inventory=&inventory};
            result=command==2750 ? RTMercenaryPrepareCraft(runtime,&character->MercenaryInfo,&character->InventoryInfo,&request,(Int64)time(NULL),&change,&item) :
                RTMercenaryPrepareProgress(runtime,&character->MercenaryInfo,&character->InventoryInfo,&request,(Int64)time(NULL),ProgressDraw,NULL,&change);
            if ((result==0 || result==9) && !Commit(socket,connection,client,character,&change)) return;
        }
    }
    UInt16 size=command==2750 ? 38 : 8;UInt8* response=(UInt8*)_PacketInit(size,false);
    MercenaryBuildProgressResult(response,size,command,result,&item);SocketSend(socket,connection,response);
    LogMessageFormat(LOG_LEVEL_INFO,"Mercenary progression: character=%d opcode=%u mercenary=%u result=%u",
        client ? client->CharacterDatabaseID : -1,command,request.ID,result);
    (void)server;
}
CLIENT_PROCEDURE_BINDING(MERCENARY_CRAFT) {
    Progress(Server,Socket,Client,Connection,Runtime,Character,Packet,Packet->Signature.Length,2750);
}
CLIENT_PROCEDURE_BINDING(MERCENARY_RANK_UP) {
    Progress(Server,Socket,Client,Connection,Runtime,Character,Packet,Packet->Signature.Length,2751);
}
CLIENT_PROCEDURE_BINDING(MERCENARY_LEVEL_UP) {
    Progress(Server,Socket,Client,Connection,Runtime,Character,Packet,Packet->Signature.Length,2752);
}
