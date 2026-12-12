#include "MercenaryEffects.h"
#include "Buff.h"

Int32 RTMercenaryEffectValue(const Float32 pair[2],UInt8 level) {
    if (!pair || !level || level>10 || !isfinite(pair[0]) || !isfinite(pair[1]) || fabsf(pair[0])>10000000 || fabsf(pair[1])>10000000) return 0;
    /* Restore decimal precision before scaling: 3.1 + 9*0.1 must be 4. */
    Int64 value=llround((double)pair[0]*10000)+llround((double)pair[1]*10000)*(level-1);
    return (Int32)MAX(INT32_MIN,MIN(INT32_MAX,value/10000));
}
RTDataMercenaryLevelRef RTMercenaryGetLevel(RTRuntimeDataContextRef data,UInt32 id,UInt8 grade,UInt8 level) {
    if (!data) return NULL;
    RTDataMercenaryDefinitionRef def=RTRuntimeDataMercenaryDefinitionGet(data,(Int32)id);if (!def) return NULL;
    for (Int32 g=0;g<def->MercenaryGradeCount;g++) if (def->MercenaryGradeList[g].Grade==grade) {
        RTDataMercenaryGradeRef row=&def->MercenaryGradeList[g];
        for (Int32 l=0;l<row->MercenaryLevelCount;l++) if (row->MercenaryLevelList[l].Level==level) return &row->MercenaryLevelList[l];
    }
    return NULL;
}
#define MERCENARY_EFFECT_CANDIDATES (4*RUNTIME_MERCENARY_MAX_ACTIVE+RUNTIME_MERCENARY_MAX_RECEIVED)
/* Um buff por buff_group: fica o de ID maior (e, no empate, o de nivel maior), venha do proprio mercenario ou de outro membro */
static Void Pick(RTDataMercenaryBuffRef* selected,UInt8* levels,UInt32* count,RTDataMercenaryBuffRef buff,UInt8 level) {
    UInt32 j=0;while (j<*count && selected[j]->BuffGroup!=buff->BuffGroup) j++;
    if (j<*count && (selected[j]->ID>buff->ID || (selected[j]->ID==buff->ID && levels[j]>=level))) return;
    if (j==*count && *count>=MERCENARY_EFFECT_CANDIDATES) return;
    selected[j]=buff;levels[j]=level;if (j==*count) (*count)++;
}
Void RTMercenaryApplyAttributes(RTRuntimeDataContextRef data,const struct _RTMercenaryActiveInfo* active,Int32* values,Timestamp now) {
    RTMercenaryApplyAllAttributes(data,active,NULL,values,now);
}
Void RTMercenaryApplyAllAttributes(RTRuntimeDataContextRef data,const struct _RTMercenaryActiveInfo* active,
    const struct _RTMercenaryReceivedInfo* received,Int32* values,Timestamp now) {
    if (!data || !active || !values || active->Count>RUNTIME_MERCENARY_MAX_ACTIVE) return;
    RTDataMercenaryBuffRef selected[MERCENARY_EFFECT_CANDIDATES]={0};UInt8 levels[MERCENARY_EFFECT_CANDIDATES]={0};UInt32 count=0;
    for (UInt32 i=0;i<active->Count;i++) for (UInt32 e=0;e<4;e++) {
        const struct _RTMercenaryActiveEffect* effect=&active->Slots[i].Effects[e];
        if (!effect->BuffID || effect->ExpiresAt<=now || active->Slots[i].ExpiresAt<=now) continue;
        RTDataMercenaryBuffRef buff=RTRuntimeDataMercenaryBuffGet(data,(Int32)effect->BuffID);if (!buff) continue;
        Pick(selected,levels,&count,buff,active->Slots[i].Level);
    }
    for (UInt32 i=0;received && i<RUNTIME_MERCENARY_MAX_RECEIVED;i++) {
        const struct _RTMercenaryReceivedEffect* effect=&received->Effects[i];
        if (!effect->BuffID || effect->ExpiresAt<=now) continue;
        RTDataMercenaryBuffRef buff=RTRuntimeDataMercenaryBuffGet(data,(Int32)effect->BuffID);if (!buff) continue;
        Pick(selected,levels,&count,buff,effect->Level);
    }
    for (UInt32 i=0;i<count;i++) for (Int32 e=0;e<selected[i]->MercenaryBuffForceCount;e++) {
        RTDataMercenaryBuffForceRef force=&selected[i]->MercenaryBuffForceList[e];
        Int32 value=RTMercenaryEffectValue(force->Value,levels[i]);
        if (force->ForceID==1) values[RUNTIME_ATTRIBUTE_HP_MAX]+=value;
        else if (force->ForceID==2) values[RUNTIME_ATTRIBUTE_MP_MAX]+=value;
        else if (force->ForceID==37) values[RUNTIME_ATTRIBUTE_AUTO_HEAL_HP]+=value;
        else if (force->ForceID==88) values[RUNTIME_ATTRIBUTE_AUTO_HEAL_SP]+=value;
        else if (force->ForceID!=63) RTApplyForceEffect(values,force->ForceID,value);
    }
}
