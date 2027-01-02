#include "MercenaryBuffService.h"
#include "MercenaryProtocol.h"
#include "RuntimeLib/MercenaryEffects.h"
#include "Server.h"
#include "Notification.h"
#include "BattleMode.h"

/* Slots do Effects[]: 0 passivo individual, 1 passivo de grupo, 2 gatilho individual, 3 ativo de grupo (2148) */
enum { KIND_PASSIVE_SINGLE = 0, KIND_PASSIVE_PARTY = 1, KIND_TRIGGER_SINGLE = 2, KIND_ACTIVE_PARTY = 3 };
#define MERCENARY_MAX_BUFF_TARGETS 8

static Void Notify(ServerContextRef server,RTCharacterRef owner,RTWorldRef world,const struct _RTMercenaryActiveSlot* active,UInt32 id,UInt32 state) {
    UInt8 bytes[29];
    if (world && MercenaryBuildBuff(bytes,sizeof bytes,owner->CharacterIndex,active->ID,active->Grade,active->Level,id,owner->CharacterIndex,state))
        BroadcastToWorld(server,world,kEntityNull,owner->Movement.PositionCurrent.X,owner->Movement.PositionCurrent.Y,bytes);
}
static Void NotifyTargets(ServerContextRef server,RTCharacterRef owner,RTWorldRef world,const struct _RTMercenaryActiveSlot* active,UInt32 id,
    const UInt32* targets,const UInt32* states,UInt32 count) {
    UInt8 bytes[21+8*MERCENARY_MAX_BUFF_TARGETS];
    if (world && MercenaryBuildBuffTargets(bytes,sizeof bytes,owner->CharacterIndex,active->ID,active->Grade,active->Level,id,targets,states,count))
        BroadcastToWorld(server,world,kEntityNull,owner->Movement.PositionCurrent.X,owner->Movement.PositionCurrent.Y,bytes);
}
static Bool Triggered(RTCharacterRef owner,RTDataMercenaryBuffRef buff) {
    if (!buff->TriggerType) return true;
    if (buff->TriggerType==1) return buff->TriggerValue>0 && buff->TriggerValue<=100 &&
        (Int64)owner->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]*100<=(Int64)owner->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX]*buff->TriggerValue;
    if (buff->TriggerType==2) return BattleModeLevel(BattleModeActiveSkill(owner))==buff->TriggerValue;
    /* Trigger 3/4 need combat-event semantics; don't activate them as permanent buffs. */
    return false;
}
static Bool Timing(RTDataMercenaryBuffRef buff,Int32* duration,Int32* cooldown) {
    *duration=0;*cooldown=0;
    for (Int32 f=0;f<buff->MercenaryBuffForceCount;f++) {
        RTDataMercenaryBuffForceRef force=&buff->MercenaryBuffForceList[f];
        *duration=MAX(*duration,force->DurationMs);*cooldown=MAX(*cooldown,force->CooldownMs);
    }
    return *duration>=0 && *cooldown>0 && *duration<=RUNTIME_BUFF_MAX_DURATION_MS;
}
/* O dono primeiro; depois os membros do grupo vivos, no mesmo mundo e a ate RUNTIME_MERCENARY_PARTY_BUFF_RANGE tiles */
static UInt32 PartyTargets(ServerContextRef server,RTCharacterRef owner,RTWorldRef world,RTCharacterRef* out,UInt32 max) {
    UInt32 count=0;out[count++]=owner;
    if (!owner->PartyID || !server->ClientSocket) return count;
    for (Int32 i=0;i<server->ClientSocket->Connections.Count && count<max;i++) {
        SocketConnectionRef connection=ArrayGetElementAtIndex(&server->ClientSocket->Connections,i);
        ClientContextRef client=connection ? connection->Userdata : NULL;
        if (!client || !client->CharacterEntity.Serial) continue;
        RTCharacterRef member=RTRuntimeGetCharacter(server->Runtime,client->CharacterEntity);
        if (!member || member==owner || member->PartyID!=owner->PartyID || RTRuntimeGetWorldByCharacter(server->Runtime,member)!=world ||
            member->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]<=0) continue;
        Int64 dx=(Int64)member->Movement.PositionCurrent.X-owner->Movement.PositionCurrent.X;
        Int64 dy=(Int64)member->Movement.PositionCurrent.Y-owner->Movement.PositionCurrent.Y;
        if (dx*dx+dy*dy>(Int64)RUNTIME_MERCENARY_PARTY_BUFF_RANGE*RUNTIME_MERCENARY_PARTY_BUFF_RANGE) continue;
        out[count++]=member;
    }
    return count;
}
/* Aplica um buff de grupo: no dono vai no Effects[kind]; nos membros, no MercenaryReceived. Avisa todos num 2149 so. */
static UInt32 ApplyParty(ServerContextRef server,RTCharacterRef owner,RTWorldRef world,struct _RTMercenaryActiveSlot* active,UInt32 kind,
    UInt32 id,RTDataMercenaryBuffRef buff,Int32 duration,Int32 cooldown,Timestamp now,RTCharacterRef* targets,UInt32 count) {
    struct _RTMercenaryActiveEffect* effect=&active->Effects[kind];
    Timestamp expires=MIN(active->ExpiresAt,now+(UInt32)MAX(1,duration));
    UInt32 indexes[MERCENARY_MAX_BUFF_TARGETS],states[MERCENARY_MAX_BUFF_TARGETS],sent=0;
    for (UInt32 t=0;t<count && sent<MERCENARY_MAX_BUFF_TARGETS;t++) {
        Bool inserted=false;
        if (targets[t]==owner) {
            inserted=effect->BuffID!=id;effect->BuffID=id;effect->ExpiresAt=expires;
        } else if (!RTMercenaryReceive(&targets[t]->MercenaryReceived,owner->CharacterIndex,active->ID,active->Level,id,expires,now,&inserted)) continue;
        if (inserted) RTCharacterRefreshEquipmentAttributes(server->Runtime,targets[t]);
        indexes[sent]=targets[t]->CharacterIndex;states[sent]=inserted ? 1 : 2;sent++;
    }
    effect->NextPulseAt=now+(UInt32)cooldown;
    for (Int32 f=0;f<buff->MercenaryBuffForceCount;f++) if (buff->MercenaryBuffForceList[f].ForceID==63) {
        for (UInt32 t=0;t<count;t++) RTCharacterAddHP(server->Runtime,targets[t],RTMercenaryEffectValue(buff->MercenaryBuffForceList[f].Value,active->Level),false);
    }
    if (sent) NotifyTargets(server,owner,world,active,id,indexes,states,sent);
    return sent;
}
static Void RevokeFromMembers(ServerContextRef server,RTCharacterRef owner,UInt32 mercenaryID) {
    if (!server->ClientSocket) return;
    for (Int32 i=0;i<server->ClientSocket->Connections.Count;i++) {
        SocketConnectionRef connection=ArrayGetElementAtIndex(&server->ClientSocket->Connections,i);
        ClientContextRef client=connection ? connection->Userdata : NULL;
        if (!client || !client->CharacterEntity.Serial) continue;
        RTCharacterRef member=RTRuntimeGetCharacter(server->Runtime,client->CharacterEntity);
        /* Sem 2149: estado 3 e "trocado", o cliente recolocaria o icone; o icone do membro vence pela duracao */
        if (member && member!=owner && RTMercenaryRevokeReceived(&member->MercenaryReceived,owner->CharacterIndex,mercenaryID))
            RTCharacterRefreshEquipmentAttributes(server->Runtime,member);
    }
}
Void MercenaryBuffCancel(ServerContextRef server,RTCharacterRef owner,RTWorldRef world,struct _RTMercenaryActiveSlot* active) {
    if (!server || !owner || !active) return;Bool changed=false;
    for (UInt32 i=0;i<4;i++) if (active->Effects[i].BuffID) {
        Notify(server,owner,world,active,active->Effects[i].BuffID,3);
        memset(&active->Effects[i],0,sizeof active->Effects[i]);changed=true;
    }
    RevokeFromMembers(server,owner,active->ID);
    if (changed) RTCharacterRefreshEquipmentAttributes(server->Runtime,owner);
}
Void MercenaryBuffUpdate(ServerContextRef server,RTCharacterRef owner,RTWorldRef world,Timestamp now) {
    if (!server || !owner || !world || world->Closed || owner->MercenaryActive.Count>RUNTIME_MERCENARY_MAX_ACTIVE ||
        owner->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]<=0) return;
    Bool changed=false;
    for (UInt32 i=0;i<owner->MercenaryActive.Count;i++) {
        struct _RTMercenaryActiveSlot* active=&owner->MercenaryActive.Slots[i];
        if (active->World!=world || active->ExpiresAt<=now) continue;
        RTDataMercenaryLevelRef level=RTMercenaryGetLevel(server->Runtime->Context,active->ID,active->Grade,active->Level);
        if (!level) continue;
        /* 0 e 2 so no dono; 1 (passivo de grupo) no dono e nos membros proximos. O 3 (ativo de grupo) so pelo 2148. */
        for (UInt32 kind=0;kind<3;kind++) {
            UInt32 id=(UInt32)(kind==KIND_PASSIVE_SINGLE ? level->PassiveSingle : kind==KIND_PASSIVE_PARTY ? level->PassiveParty : level->TriggerSingle);
            struct _RTMercenaryActiveEffect* effect=&active->Effects[kind];
            RTDataMercenaryBuffRef buff=id ? RTRuntimeDataMercenaryBuffGet(server->Runtime->Context,(Int32)id) : NULL;
            Bool revoke=effect->BuffID && (!buff || effect->BuffID!=id || effect->ExpiresAt<=now || (buff->TriggerType==2 && !Triggered(owner,buff)));
            if (revoke) {
                Notify(server,owner,world,active,effect->BuffID,3);effect->BuffID=0;effect->ExpiresAt=0;changed=true;
            }
            if (!buff || now<effect->NextPulseAt || !Triggered(owner,buff) || !buff->MercenaryBuffForceCount) continue;
            Int32 duration=0,cooldown=0;
            if (!Timing(buff,&duration,&cooldown)) continue;
            if (kind==KIND_PASSIVE_PARTY) {
                RTCharacterRef targets[MERCENARY_MAX_BUFF_TARGETS];
                ApplyParty(server,owner,world,active,kind,id,buff,duration,cooldown,now,targets,PartyTargets(server,owner,world,targets,MERCENARY_MAX_BUFF_TARGETS));
                continue;
            }
            UInt32 result=effect->BuffID ? 2 : 1;
            if (!effect->BuffID) changed=true;
            effect->BuffID=id;effect->ExpiresAt=MIN(active->ExpiresAt,now+(UInt32)MAX(1,duration));effect->NextPulseAt=now+(UInt32)cooldown;
            for (Int32 f=0;f<buff->MercenaryBuffForceCount;f++) if (buff->MercenaryBuffForceList[f].ForceID==63) {
                RTCharacterAddHP(server->Runtime,owner,RTMercenaryEffectValue(buff->MercenaryBuffForceList[f].Value,active->Level),false);
            }
            Notify(server,owner,world,active,id,result);
        }
    }
    if (changed) RTCharacterRefreshEquipmentAttributes(server->Runtime,owner);
}
/* C2S 2148: buff ativo de grupo do mercenario invocado (active_party). Um so invocado (1907), com recarga do proprio buff,
   e precisa de pelo menos um membro do grupo por perto (EP7 NO_PARTYMEMBER). */
UInt32 MercenaryUseActiveBuff(ServerContextRef server,RTCharacterRef owner,RTWorldRef world,Timestamp now) {
    if (!server || !owner || !world || world->Closed || owner->MercenaryActive.Count>RUNTIME_MERCENARY_MAX_ACTIVE ||
        owner->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]<=0) return RUNTIME_MERCENARY_ACTIVE_BUFF_ERROR;
    struct _RTMercenaryActiveSlot* active=NULL;UInt32 summoned=0;
    for (UInt32 i=0;i<owner->MercenaryActive.Count;i++) {
        struct _RTMercenaryActiveSlot* slot=&owner->MercenaryActive.Slots[i];
        if (slot->World==world && slot->ExpiresAt>now) { summoned++;active=slot; }
    }
    if (!summoned) return RUNTIME_MERCENARY_ACTIVE_BUFF_NOT_SUMMONED;
    if (summoned>1) return RUNTIME_MERCENARY_ACTIVE_BUFF_TWO_SUMMONED;
    RTDataMercenaryLevelRef level=RTMercenaryGetLevel(server->Runtime->Context,active->ID,active->Grade,active->Level);
    UInt32 id=level ? (UInt32)level->ActiveParty : 0;
    RTDataMercenaryBuffRef buff=id ? RTRuntimeDataMercenaryBuffGet(server->Runtime->Context,(Int32)id) : NULL;
    if (!buff || !buff->MercenaryBuffForceCount) return RUNTIME_MERCENARY_ACTIVE_BUFF_NONE;
    if (now<active->Effects[KIND_ACTIVE_PARTY].NextPulseAt) return RUNTIME_MERCENARY_ACTIVE_BUFF_COOLDOWN;
    Int32 duration=0,cooldown=0;
    if (!Timing(buff,&duration,&cooldown)) return RUNTIME_MERCENARY_ACTIVE_BUFF_ERROR;
    RTCharacterRef targets[MERCENARY_MAX_BUFF_TARGETS];
    UInt32 count=PartyTargets(server,owner,world,targets,MERCENARY_MAX_BUFF_TARGETS);
    if (count<2) return RUNTIME_MERCENARY_ACTIVE_BUFF_NO_MEMBER;
    ApplyParty(server,owner,world,active,KIND_ACTIVE_PARTY,id,buff,duration,cooldown,now,targets,count);
    return RUNTIME_MERCENARY_ACTIVE_BUFF_SUCCESS;
}
