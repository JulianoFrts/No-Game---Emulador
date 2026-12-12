#pragma once

#include "Base.h"
#include "Skill.h"

EXTERN_C_BEGIN

#define RUNTIME_BUFF_MAX_COUNT 32
#define RUNTIME_BUFF_MAX_DURATION_MS (60 * 60 * 1000)
#define RUNTIME_BUFF_DEFAULT_DURATION_MS (30 * 1000)

// One active buff or debuff. The effects are the force effects of the skill (skill_value) already calculated for its level.
struct _RTBuffEffect {
    Int32 Code;
    Int32 Value;
    Int32 ValueType; // 1 flat, 2 percent, 3 state (stun, slow...): states change no attribute
};

struct _RTBuff {
    Int32 SkillID;
    Int32 SkillLevel;
    Int32 SkillGroup;
    UInt32 CasterIndex; // character index of who cast it: only the caster may remove it by hand
    Timestamp ExpireTimestamp;
    Int32 EffectCount;
    struct _RTBuffEffect Effects[RUNTIME_SKILL_MAX_VALUE_COUNT];
    Int32 BuffType; // BuffType do 703/704: 0 skill, 3 item (pocao/bencao); escolhe a lista do S2C 2110 no login
};

struct _RTBuffList {
    Int32 Count;
    struct _RTBuff Buffs[RUNTIME_BUFF_MAX_COUNT];
};
typedef struct _RTBuffList* RTBuffListRef;

// Adds a force effect (code and value as in the item and skill tables) to a set of battle attributes
Int32 RTCanonicalForceCode(Int32 Code);
Void RTApplyForceEffect(Int32* AttributeValues, Int32 Code, Int64 Value);

// Duration of a skill buff in milliseconds: (a * level + b) of the first effect that has one, bounded
Int32 RTBuffCalculateDuration(RTCharacterSkillDataRef Skill, Int32 SkillLevel);

// Adds or refreshes (same skill) a buff. Returns false when the skill has no effects or the list is full.
Bool RTBuffListAdd(RTBuffListRef List, RTCharacterSkillDataRef Skill, Int32 SkillLevel, Timestamp Now);
/* Igual ao RTBuffListAdd, mas aceita skill sem skill_value (Asa 698: so o icone e o tempo, dur do skill.enc ou 30 s) */
Bool RTBuffListAddTimed(RTBuffListRef List, RTCharacterSkillDataRef Skill, Int32 SkillLevel, Timestamp Now);
Bool RTBuffListRemove(RTBuffListRef List, Int32 SkillID);
/* Dano de Asa do Ataque de Asa (codigos 133/134): % do golpe; Consume gasta uma ativacao e devolve o buff encerrado */
Int32 RTBuffListWingDamage(RTBuffListRef List, Bool Consume, Int32* OutEndedSkillID);
struct _RTBuff* RTBuffListFind(RTBuffListRef List, Int32 SkillID);
Bool RTBuffListExpire(RTBuffListRef List, Timestamp Now);   // true if a buff ended
Void RTBuffListClear(RTBuffListRef List);
Bool RTBuffListHas(RTBuffListRef List, Int32 SkillID);

// Adds the effects of every active buff to the attributes
Void RTBuffListApply(RTBuffListRef List, Int32* AttributeValues);

// Timed debuffs on monsters ("overs"). The original attributes are kept while a monster is debuffed and restored when
// the last debuff ends or the monster dies.
typedef struct _RTMob* RTMobDebuffTarget;
Bool RTMobDebuffApply(RTMobDebuffTarget Mob, RTCharacterSkillDataRef Skill, Int32 SkillLevel, Timestamp Now);
Void RTMobDebuffUpdate(Timestamp Now);

EXTERN_C_END
