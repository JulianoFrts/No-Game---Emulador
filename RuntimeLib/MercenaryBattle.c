#include "MercenaryBattle.h"
#include "BattleSystem.h"

Bool RTMercenaryRollDamage(RTDataMercenaryAttackLevelRef data,UInt32 hitRoll,UInt32 criticalRoll,struct _RTMercenaryHit* hit) {
    if (!data || !hit || hitRoll>=100 || criticalRoll>=100 || data->BaseValue<=0 ||
        data->AttackRate<0 || data->AttackRate>100 || data->CriticalRate<0 || data->CriticalRate>100 || data->CriticalDamage<0) return false;
    struct _RTMercenaryHit result={.Type=RUNTIME_ATTACK_TYPE_MISS};
    if (hitRoll<(UInt32)data->AttackRate) {
        result.Type=criticalRoll<(UInt32)data->CriticalRate ? RUNTIME_ATTACK_TYPE_CRITICAL : RUNTIME_ATTACK_TYPE_NORMAL;
        UInt64 damage=(UInt32)data->BaseValue;
        if (result.Type==RUNTIME_ATTACK_TYPE_CRITICAL) damage=damage*(100u+(UInt64)data->CriticalDamage)/100;
        if (damage>INT32_MAX) return false;
        result.Damage=(UInt32)damage;
    }
    *hit=result;return true;
}
RTDataMercenaryAttackLevelRef RTMercenaryGetAttack(RTRuntimeDataContextRef data,const struct _RTMercenaryActiveSlot* active) {
    if (!data || !active) return NULL;
    RTDataMercenaryDefinitionRef def=RTRuntimeDataMercenaryDefinitionGet(data,(Int32)active->ID);
    if (!def || !def->AttackEnabled) return NULL;
    RTDataMercenaryAttackRef attack=RTRuntimeDataMercenaryAttackGet(data,(Int32)active->ID);
    if (!attack) return NULL;
    for (Int32 g=0;g<attack->MercenaryAttackGradeCount;g++) {
        RTDataMercenaryAttackGradeRef grade=&attack->MercenaryAttackGradeList[g];
        if (grade->Grade!=active->Grade) continue;
        for (Int32 l=0;l<grade->MercenaryAttackLevelCount;l++)
            if (grade->MercenaryAttackLevelList[l].Level==active->Level) return &grade->MercenaryAttackLevelList[l];
    }
    return NULL;
}
