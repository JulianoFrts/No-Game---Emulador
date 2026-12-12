#include "RuntimeLib/Runtime.h"
#include "RuntimeLib/Buff.h"
#include <assert.h>
#include <string.h>

/* Espirito Sangrento (skill 221, level 20): attack +460 and defense x25% (value_type 4, -75), crit damage +40 (type 2) */
int main(void) {
    struct _RTBuffList list;
    memset(&list, 0, sizeof(list));
    list.Count = 1;
    list.Buffs[0].SkillID = 221;
    list.Buffs[0].EffectCount = 3;
    list.Buffs[0].Effects[0].Code = 3; list.Buffs[0].Effects[0].Value = 460; list.Buffs[0].Effects[0].ValueType = 1;
    list.Buffs[0].Effects[1].Code = 8; list.Buffs[0].Effects[1].Value = 40;  list.Buffs[0].Effects[1].ValueType = 2;
    list.Buffs[0].Effects[2].Code = 5; list.Buffs[0].Effects[2].Value = -75; list.Buffs[0].Effects[2].ValueType = 4;

    Int32 values[RUNTIME_ATTRIBUTE_COUNT];
    memset(values, 0, sizeof(values));
    values[RUNTIME_ATTRIBUTE_ATTACK] = 1000;
    values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE] = 20;
    values[RUNTIME_ATTRIBUTE_DEFENSE] = 4000;
    RTBuffListApply(&list, values);
    assert(values[RUNTIME_ATTRIBUTE_ATTACK] == 1460);          /* flat */
    assert(values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE] == 60);   /* percent points of an attribute already in percent */
    assert(values[RUNTIME_ATTRIBUTE_DEFENSE] == 1000);         /* x25% */

    /* Two multipliers add up and never go below zero */
    list.Count = 2;
    list.Buffs[1] = list.Buffs[0];
    values[RUNTIME_ATTRIBUTE_DEFENSE] = 4000;
    RTBuffListApply(&list, values);
    assert(values[RUNTIME_ATTRIBUTE_DEFENSE] == 0);

    /* GM blessing: code 1 is flat maximum HP, code 2 flat maximum MP */
    memset(&list, 0, sizeof(list));
    list.Count = 1;
    list.Buffs[0].EffectCount = 2;
    list.Buffs[0].Effects[0].Code = 1; list.Buffs[0].Effects[0].Value = 1000; list.Buffs[0].Effects[0].ValueType = 1;
    list.Buffs[0].Effects[1].Code = 2; list.Buffs[0].Effects[1].Value = 50;   list.Buffs[0].Effects[1].ValueType = 1;
    values[RUNTIME_ATTRIBUTE_HP_MAX] = 13005;
    values[RUNTIME_ATTRIBUTE_MP_MAX] = 1209;
    RTBuffListApply(&list, values);
    assert(values[RUNTIME_ATTRIBUTE_HP_MAX] == 14005);
    assert(values[RUNTIME_ATTRIBUTE_MP_MAX] == 1259);
    return 0;
}
