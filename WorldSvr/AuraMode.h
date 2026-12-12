#pragma once

#include "Base.h"
#include "RuntimeLib/Runtime.h"

EXTERN_C_BEGIN

/* Modo Aura: skills 333..338 (Terra, Agua, Vento, Fogo, Gelo, Trovao), grupo astral, slot especial 70.
 * Captura oficial 20261107-023431: SP 25761 no login, nada descontado nem avisado na ativacao (S2C 175 + 221 com estilo
 * estendido 0x08) e, ~91 s depois, um S2C 287 tipo 11 com o SP novo (20761 = uma barra a menos); nenhum 175/221 de
 * desligamento para o proprio jogador. skill.enc da 333: cost sp="111" (gasto a cada 2 s) e intensity 4 (o cliente liga o
 * visual pelo bit 0x08 do estilo estendido, receptor 0x140978504). Uma barra (5000) da 5000 / 111 x 2 s = ~90 s.
 * Regra do usuario: cada uso custa a barra inteira (5000), descontada na hora da ativacao. So uma Aura fica ativa e os bonus vem do skill_value da skill pela formula (a * nivel + b) / 10, aplicados como buff. */
#define AURA_MODE_FIRST_SKILL 333
#define AURA_MODE_LAST_SKILL 338
#define AURA_MODE_SP_COST 5000
#define AURA_MODE_SP_PER_TICK 111
#define AURA_MODE_TICK_MS 2000
#define AURA_MODE_DURATION_MS ((Timestamp)(AURA_MODE_SP_COST / AURA_MODE_SP_PER_TICK) * AURA_MODE_TICK_MS)
#define COMBINED_MODE_MAX_MS 90000ULL
/* Estilo estendido do S2C 221 (e do spawn) com a Aura ativa (captura oficial: 0x08) */
#define AURA_MODE_EXTENDED_STYLE 0x08

enum {
    AURA_MODE_OK = 0,
    AURA_MODE_NOT_AURA = 1,
    AURA_MODE_NO_SP = 2,
    AURA_MODE_FAILED = 3,
    AURA_MODE_ALREADY_ACTIVE = 4,
    AURA_MODE_COMBINATION_ENDED = 5,
    AURA_MODE_CLASS_RANK_TOO_LOW = 6,
};

static inline Bool AuraModeIsAuraSkill(Int32 SkillID) {
    return SkillID >= AURA_MODE_FIRST_SKILL && SkillID <= AURA_MODE_LAST_SKILL;
}

/* Skill da Aura ativa ou 0. */
static inline Int32 AuraModeActiveSkill(RTCharacterRef Character) {
    if (!Character) return 0;
    for (Int32 Index = 0; Index < Character->BuffList.Count; Index++) {
        if (AuraModeIsAuraSkill(Character->BuffList.Buffs[Index].SkillID)) return Character->BuffList.Buffs[Index].SkillID;
    }
    return 0;
}

/* Fim previsto da Aura ativa ou 0. */
Timestamp AuraModeActiveExpire(RTCharacterRef Character);

static inline Bool ModeCombinationWindowOpen(RTCharacterRef Character, struct _RTBuff* Companion, Timestamp Now) {
    return !Companion || Companion->ExpireTimestamp <= Now || Character->CombinedModeLimit > Now;
}

Timestamp ModeSetDeadline(RTCharacterRef Character, struct _RTBuff* Companion, Bool ReplacingActive, Timestamp Now, Timestamp Duration);

/* Desconta SP na hora com o aviso de SP (287 tipo 5); usado pela Aura e pelos BMs. Retorna o SP descontado. */
Int32 ModeChargeSP(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SP);

/* Ativa a Aura com o custo de uma barra e compartilha o prazo com um BM ativo. */
Int32 AuraModeActivate(RTRuntimeRef Runtime, RTCharacterRef Character, RTCharacterSkillDataRef Skill, Int32 SkillLevel, Timestamp Now);

/* Fim da Aura decidido pelo servidor (buff ja removido): manda o 287 tipo 11 que encerra a Aura no cliente (captura oficial),
 * sem cobrar de novo. */
Void AuraModeFinish(RTRuntimeRef Runtime, RTCharacterRef Character);

/* Desliga a Aura ativa (clique), sem cobrar nem avisar SP (oficial: so 175 + 221). Retorna false se nenhuma estava ativa. */
Bool AuraModeDeactivate(RTRuntimeRef Runtime, RTCharacterRef Character, Timestamp Now);

EXTERN_C_END
