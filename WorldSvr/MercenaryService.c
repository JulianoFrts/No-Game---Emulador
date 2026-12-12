#include "MercenaryService.h"
#include "MercenaryProtocol.h"
#include "MercenaryCombat.h"
#include "MercenaryBuffService.h"
#include "Server.h"
#include "Notification.h"
#include "ClientSocket.h"
#include "MercenaryState.h"
#include "RuntimeLib/MercenaryFamiliarity.h"

static Void NotifyRemove(ServerContextRef server,RTCharacterRef owner,RTWorldRef world,UInt32 id) {
    UInt8 bytes[14];if (!MercenaryBuildRemove(bytes,sizeof bytes,owner->CharacterIndex,id)) return;
    if (world) BroadcastToWorld(server,world,owner->ID,owner->Movement.PositionCurrent.X,owner->Movement.PositionCurrent.Y,bytes);
    ClientContextRef client=ServerGetClientByEntity(server,owner->ID);
    if (client) SocketSend(server->ClientSocket,client->Connection,bytes);
}
static inline Timestamp MercenaryEffectiveNow(RTWorldRef world,Timestamp now) {
    return world && world->DungeonPaused && world->DungeonPausedAt && world->DungeonPausedAt<now ? world->DungeonPausedAt : now;
}
Void MercenarySendSnapshot(ServerContextRef server,ClientContextRef receiver,RTCharacterRef owner) {
    if (!server || !receiver || !owner || receiver->ClientVersion!=681) return;
    RTWorldRef world=RTRuntimeGetWorldByCharacter(server->Runtime,owner);
    RTCharacterRef viewer=RTRuntimeGetCharacter(server->Runtime,receiver->CharacterEntity);
    if (!world || !viewer || RTRuntimeGetWorldByCharacter(server->Runtime,viewer)!=world) return;
    Timestamp effectiveNow=MercenaryEffectiveNow(world,GetMonotonicMilliseconds());
    for (UInt32 i=0;i<owner->MercenaryActive.Count && i<RUNTIME_MERCENARY_MAX_ACTIVE;i++) {
        struct _RTMercenaryActiveSlot active=owner->MercenaryActive.Slots[i];
        if (active.World!=world || active.ExpiresAt<=effectiveNow) continue;
        UInt8 bytes[20];
        if (MercenaryBuildSpawn(bytes,sizeof bytes,owner->CharacterIndex,&active)) SocketSend(server->ClientSocket,receiver->Connection,bytes);
        if (active.MovementReady && active.Movement.IsDeadReckoning) {
            UInt8 move[22];MercenaryBuildMove(move,sizeof move,owner->CharacterIndex,active.ID,active.X,active.Y,
                (UInt16)active.Movement.PositionEnd.X,(UInt16)active.Movement.PositionEnd.Y);SocketSend(server->ClientSocket,receiver->Connection,move);
        }
        for (UInt32 e=0;e<4;e++) if (active.Effects[e].BuffID && active.Effects[e].ExpiresAt>effectiveNow) {
            UInt8 buff[29];MercenaryBuildBuff(buff,sizeof buff,owner->CharacterIndex,active.ID,active.Grade,active.Level,
                active.Effects[e].BuffID,owner->CharacterIndex,1);SocketSend(server->ClientSocket,receiver->Connection,buff);
        }
    }
}
Void MercenaryRelocateAll(ServerContextRef server,RTCharacterRef owner,RTWorldRef world) {
    if (!server || !server->Runtime || !owner || !world ||
        owner->MercenaryActive.Count>RUNTIME_MERCENARY_MAX_ACTIVE) return;
    UInt16 x=(UInt16)owner->Info.Position.X,y=(UInt16)owner->Info.Position.Y;
    for (UInt32 i=0;i<owner->MercenaryActive.Count;i++) {
        struct _RTMercenaryActiveSlot* active=&owner->MercenaryActive.Slots[i];
        if (active->World!=world) continue;
        RTDataMercenaryDefinitionRef def=server->Runtime->Context
            ? RTRuntimeDataMercenaryDefinitionGet(server->Runtime->Context,(Int32)active->ID) : NULL;
        Int32 speed=def ? MAX(1,def->MovementSpeed) : 1;
        active->X=x;active->Y=y;
        RTMovementInitialize(server->Runtime,&active->Movement,x,y,speed,RUNTIME_WORLD_TILE_WALL);
        active->MovementReady=true;
        UInt8 bytes[18];
        if (MercenaryBuildStop(bytes,sizeof bytes,owner->CharacterIndex,active->ID,x,y)) {
            BroadcastToWorld(server,world,kEntityNull,x,y,bytes);
        }
    }
}
Bool MercenaryCancelOne(ServerContextRef server,RTCharacterRef owner,RTWorldRef world,UInt32 id) {
    if (!server || !owner || owner->MercenaryActive.Count>RUNTIME_MERCENARY_MAX_ACTIVE) return false;
    for (UInt32 i=0;i<owner->MercenaryActive.Count;i++) if (owner->MercenaryActive.Slots[i].ID==id) {
        struct _RTMercenaryActiveSlot previous=owner->MercenaryActive.Slots[i];
        if (!RTMercenaryRemoveActive(&owner->MercenaryActive,id)) return false;
        MercenaryBuffCancel(server,owner,world,&previous);NotifyRemove(server,owner,world,id);
        ServerPartyPublishUpdate(server,ServerGetClientByEntity(server,owner->ID));return true;
    }
    return false;
}
/* Vagas ocupadas no grupo visto deste canal: jogadores (S2C 2016/2028) + mercenarios dos membros aqui; mercenario so existe em
   calabouco, e o grupo do calabouco esta no mesmo canal. Sem grupo = 1 (o proprio). */
UInt32 MercenaryPartyOccupancy(ServerContextRef server,ClientContextRef client) {
    if (!server || !client || !server->ClientSocket) return 1;
    RTCharacterRef self=RTRuntimeGetCharacter(server->Runtime,client->CharacterEntity);
    if (!client->PartyID) return 1+(self ? self->MercenaryActive.Count : 0);
    UInt32 total=client->PartyMemberCount ? client->PartyMemberCount : 1;
    for (Int32 i=0;i<server->ClientSocket->Connections.Count;i++) {
        SocketConnectionRef connection=ArrayGetElementAtIndex(&server->ClientSocket->Connections,i);
        ClientContextRef other=connection ? connection->Userdata : NULL;
        if (!other || other->PartyID!=client->PartyID || !other->CharacterEntity.Serial) continue;
        RTCharacterRef member=RTRuntimeGetCharacter(server->Runtime,other->CharacterEntity);
        if (member) total+=member->MercenaryActive.Count;
    }
    return total;
}
Void MercenaryCancelAll(ServerContextRef server,RTCharacterRef owner,RTWorldRef world) {
    if (!server || !owner) return;
    while (owner->MercenaryActive.Count && owner->MercenaryActive.Count<=RUNTIME_MERCENARY_MAX_ACTIVE) {
        UInt32 id=owner->MercenaryActive.Slots[owner->MercenaryActive.Count-1].ID;
        MercenaryCancelOne(server,owner,world,id);
    }
}
/* Dispensa todos com o aviso 2146 para o dono (captura oficial 20261120-203229: ao sair do calabouco chega um 2146 por mercenario e
   o 2028 para). Sem o aviso o cliente fica com o quadro de grupo do ultimo 2028 (os mercenarios "ativos" fora do calabouco, 21/11). */
Void MercenaryCancelAllNotify(ServerContextRef server,RTCharacterRef owner,RTWorldRef world,UInt32 reason) {
    if (!server || !owner) return;
    ClientContextRef client=ServerGetClientByEntity(server,owner->ID);
    while (owner->MercenaryActive.Count && owner->MercenaryActive.Count<=RUNTIME_MERCENARY_MAX_ACTIVE) {
        UInt32 id=owner->MercenaryActive.Slots[owner->MercenaryActive.Count-1].ID;
        if (!MercenaryCancelOne(server,owner,world,id)) break;
        UInt8 notice[14];
        if (client && client->Connection && MercenaryBuildCancelNotice(notice,sizeof notice,reason,id))
            SocketSend(server->ClientSocket,client->Connection,notice);
        LogMessageFormat(LOG_LEVEL_CONNECTION,"MERCENARY cancel: character=%d id=%u reason=%u",
            client ? client->CharacterDatabaseID : -1,id,reason);
    }
}
/* 10 s invocado = 1 EXP no grupo; grava so quando muda. Conflito (0) recarrega o estado do banco; incerto (-1) tenta no proximo tick. */
static Void MercenaryFamiliarityUpdate(RTRuntimeRef runtime,ClientContextRef client,RTCharacterRef owner,RTWorldRef world,Timestamp now) {
    if (!owner->MercenaryInfo.Loaded) return;
    struct _RTMercenaryChange change={0};Bool changed=false;
    if (!RTMercenaryPrepareFamiliarity(runtime->Context,&owner->MercenaryInfo,&owner->MercenaryActive,world,now,&change,&changed)) return;
    if (!changed) { owner->MercenaryActive.FamiliarityLastAt=change.Active.FamiliarityLastAt;return; }
    Int32 status=MercenaryStateCommitFamiliarity(client->Account.AccountID,client->CharacterDatabaseID,&owner->MercenaryInfo,&change.State);
    if (status==1) {
        Bool graded=false;
        for (Int32 g=0;g<RUNTIME_MERCENARY_FAMILIARITY_GROUPS;g++) if (change.State.Familiarity[g].Grade!=owner->MercenaryInfo.Familiarity[g].Grade) graded=true;
        owner->MercenaryInfo=change.State;owner->MercenaryActive.FamiliarityLastAt=change.Active.FamiliarityLastAt;
        if (graded) {
            RTCharacterInitializeAttributes(runtime,owner);
            owner->SyncPriority|=RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
            LogMessageFormat(LOG_LEVEL_INFO,"Mercenary familiarity grade: character=%d",client->CharacterDatabaseID);
        }
        return;
    }
    LogMessageFormat(LOG_LEVEL_ERROR,"Mercenary familiarity commit %s: character=%d revision=%llu",status ? "uncertain" : "rejected",
        client->CharacterDatabaseID,(unsigned long long)owner->MercenaryInfo.Revision);
    if (!status) {
        struct _RTMercenaryInfo reloaded;
        if (MercenaryStateLoad(runtime,client->Account.AccountID,client->CharacterDatabaseID,&reloaded)) owner->MercenaryInfo=reloaded;
        else owner->MercenaryInfo.Loaded=false;
    }
}
Void MercenaryUpdateAll(ServerContextRef server) {
    Timestamp now=GetMonotonicMilliseconds();
    for (Int32 i=0;i<server->ClientSocket->Connections.Count;i++) {
        SocketConnectionRef connection=ArrayGetElementAtIndex(&server->ClientSocket->Connections,i);
        ClientContextRef client=connection->Userdata;
        if (!client || !client->CharacterEntity.Serial) continue;
        RTCharacterRef owner=RTRuntimeGetCharacter(server->Runtime,client->CharacterEntity);
        if (!owner) continue;
        RTWorldRef world=RTRuntimeGetWorldByCharacter(server->Runtime,owner);
        Bool alive=RTCharacterIsAlive(server->Runtime,owner);
        Bool paused=world && world->DungeonPaused;
        Timestamp effectiveNow=MercenaryEffectiveNow(world,now);
        /* Intimidade antes dos cancelamentos: o tick que fecha junto com o fim da invocacao ainda conta */
        if (!paused) MercenaryFamiliarityUpdate(server->Runtime,client,owner,world,now);
        for (Int32 j=(Int32)owner->MercenaryActive.Count-1;j>=0 && j<RUNTIME_MERCENARY_MAX_ACTIVE;j--) {
            struct _RTMercenaryActiveSlot* active=&owner->MercenaryActive.Slots[j];
            /* Motivo do aviso 2146 (EP7 AssistantCancelType): morte, tempo, saiu do calabouco; entrar em grupo = dispensado */
            /* Em grupo o mercenario fica: ocupa uma vaga (M2); o MasterSvr nao deixa o grupo passar de 7 */
            Bool inDungeon=world && (world->Type==RUNTIME_WORLD_TYPE_DUNGEON || world->Type==RUNTIME_WORLD_TYPE_QUEST_DUNGEON);
            UInt32 reason=!alive ? RUNTIME_MERCENARY_CANCEL_DEAD : (!world || active->World!=world || !inDungeon) ? RUNTIME_MERCENARY_CANCEL_DUNGEON_OUT :
                active->ExpiresAt<=effectiveNow ? RUNTIME_MERCENARY_CANCEL_TIME_OVER : 0;
            if (reason) {
                UInt32 id=active->ID;
                Timestamp summonedAt=active->SummonedAt;
                if (MercenaryCancelOne(server,owner,world,id)) {
                    UInt8 notice[14];
                    if (MercenaryBuildCancelNotice(notice,sizeof notice,reason,id)) SocketSend(server->ClientSocket,client->Connection,notice);
                    UInt64 elapsedSec=(summonedAt && effectiveNow>summonedAt) ? (UInt64)((effectiveNow-summonedAt)/1000) : 0;
                    LogMessageFormat(LOG_LEVEL_CONNECTION,"MERCENARY cancel: character=%d id=%u reason=%u elapsed=%llus world=%d",
                        client->CharacterDatabaseID,id,reason,(unsigned long long)elapsedSec,world ? world->WorldIndex : -1);
                }
            }
        }
        /* Calabouco pausado: mercenario nao luta nem renova buff (os mobs estao congelados) */
        if (owner->MercenaryActive.Count && !paused) {
            MercenaryBuffUpdate(server,owner,world,now);
            MercenaryCombatUpdate(server,owner,world,now);
        }
    }
}
