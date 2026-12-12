#include "MercenaryFamiliarity.h"
#include "Runtime.h"
#include "Buff.h"

static RTDataMercenaryFamiliarityLevelRef GradeRow(RTRuntimeDataContextRef d,Int32 group,Int32 grade) {
    RTDataMercenaryFamiliarityRef rows=RTRuntimeDataMercenaryFamiliarityGet(d,group);if (!rows) return NULL;
    for (Int32 i=0;i<rows->MercenaryFamiliarityLevelCount;i++) if (rows->MercenaryFamiliarityLevelList[i].Level==grade) return &rows->MercenaryFamiliarityLevelList[i];
    return NULL;
}
/* +1 EXP; sobe de grau ao chegar no exp_max do grau atual (sobra passa para o proximo); no grau 5 a EXP fica em 0 */
static Bool Gain(RTRuntimeDataContextRef d,Int32 group,struct _RTMercenaryFamiliaritySlot* slot,UInt32 amount) {
    Bool changed=false;
    while (amount--) {
        if (slot->Grade>=RUNTIME_MERCENARY_FAMILIARITY_MAX_GRADE) { if (slot->Exp) { slot->Exp=0;changed=true; } break; }
        RTDataMercenaryFamiliarityLevelRef row=GradeRow(d,group,slot->Grade);
        if (!row || row->ExpMax<=0) break;
        slot->Exp++;changed=true;
        if (slot->Exp>=(UInt32)row->ExpMax) { slot->Exp-=(UInt32)row->ExpMax;slot->Grade++; }
        if (slot->Grade>=RUNTIME_MERCENARY_FAMILIARITY_MAX_GRADE) slot->Exp=0;
    }
    return changed;
}
Bool RTMercenaryPrepareFamiliarity(RTRuntimeDataContextRef d,const struct _RTMercenaryInfo* state,
    const struct _RTMercenaryActiveInfo* active,RTWorldRef world,Timestamp now,struct _RTMercenaryChange* change,Bool* changed) {
    if (!d || !state || !active || !change || !changed || !state->Loaded || active->Count>RUNTIME_MERCENARY_MAX_ACTIVE) return false;
    *changed=false;change->State=*state;change->Active=*active;
    if (!active->Count) { change->Active.FamiliarityLastAt=0;return true; }
    Timestamp start=active->FamiliarityLastAt;
    if (!start) {
        for (Int32 i=0;i<active->Count;i++) if (active->Slots[i].World==world && (!start || active->Slots[i].SummonedAt<start)) start=active->Slots[i].SummonedAt;
        if (!start) { change->Active.FamiliarityLastAt=0;return true; }
    }
    if (now<start) return false;
    UInt64 ticks=(UInt64)(now-start)/RUNTIME_MERCENARY_FAMILIARITY_TICK_MS;
    if (!ticks) { change->Active.FamiliarityLastAt=start;return true; }
    /* So os ticks que terminam antes do fim da invocacao mais longa contam: sem laco longo depois de pausa ou relogio parado */
    Timestamp latest=0;
    for (Int32 i=0;i<active->Count;i++) if (active->Slots[i].World==world && active->Slots[i].ExpiresAt>latest) latest=active->Slots[i].ExpiresAt;
    UInt64 counted=latest>start ? MIN(ticks,(UInt64)(latest-start)/RUNTIME_MERCENARY_FAMILIARITY_TICK_MS) : 0;
    for (Int32 group=0;group<RUNTIME_MERCENARY_FAMILIARITY_GROUPS;group++) {
        UInt32 gained=0;
        for (UInt64 k=1;k<=counted;k++) {
            Timestamp end=start+(Timestamp)(k*RUNTIME_MERCENARY_FAMILIARITY_TICK_MS),begin=end-RUNTIME_MERCENARY_FAMILIARITY_TICK_MS;
            for (Int32 i=0;i<active->Count;i++) {
                const struct _RTMercenaryActiveSlot* slot=&active->Slots[i];
                RTDataMercenaryDefinitionRef def=RTRuntimeDataMercenaryDefinitionGet(d,(Int32)slot->ID);
                if (!def || def->FamiliarityGroup!=group || slot->World!=world || slot->SummonedAt>begin || slot->ExpiresAt<end) continue;
                gained++;break;
            }
        }
        if (gained && Gain(d,group,&change->State.Familiarity[group],gained)) *changed=true;
    }
    change->Active.FamiliarityLastAt=start+(Timestamp)(ticks*RUNTIME_MERCENARY_FAMILIARITY_TICK_MS);
    return true;
}
Void RTMercenaryApplyFamiliarityAttributes(RTRuntimeDataContextRef d,const struct _RTMercenaryInfo* state,Int32* values) {
    if (!d || !state || !values || !state->Loaded) return;
    for (Int32 group=0;group<RUNTIME_MERCENARY_FAMILIARITY_GROUPS;group++) {
        RTDataMercenaryFamiliarityLevelRef row=GradeRow(d,group,state->Familiarity[group].Grade);
        RTDataMercenaryFamiliarityRewardRef reward=row && row->RewardID>0 ? RTRuntimeDataMercenaryFamiliarityRewardGet(d,row->RewardID) : NULL;
        if (!reward) continue;
        /* HP/MP como na Habilidade da Alma (Ability.c ApplyValue); o resto pelo mapa de forcas */
        for (Int32 i=0;i<reward->MercenaryFamiliarityForceCount;i++) {
            Int32 code=reward->MercenaryFamiliarityForceList[i].ForceID,value=reward->MercenaryFamiliarityForceList[i].Value;
            if (code==1) values[RUNTIME_ATTRIBUTE_HP_MAX]+=value;
            else if (code==2) values[RUNTIME_ATTRIBUTE_MP_MAX]+=value;
            else RTApplyForceEffect(values,code,value);
        }
    }
}
