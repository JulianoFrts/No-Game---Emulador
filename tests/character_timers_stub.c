#include "RuntimeLib/Runtime.h"

/* Testes dos handlers de skill sem o CharacterTimers.c (banco e tabela de tempos): resfriamento ignorado */
Void CharacterTimersStartCooldown(RTCharacterRef Character, Int32 SkillID, Int32 SkillLevel, Timestamp Now) {
    (void)Character; (void)SkillID; (void)SkillLevel; (void)Now;
}

Bool CharacterTimersIsOnCooldown(RTCharacterRef Character, Int32 SkillID, Timestamp Now) {
    (void)Character; (void)SkillID; (void)Now;
    return false;
}

Timestamp CharacterTimersCooldownMs(Int32 SkillID, Int32 SkillLevel) {
    (void)SkillID; (void)SkillLevel;
    return 0;
}
