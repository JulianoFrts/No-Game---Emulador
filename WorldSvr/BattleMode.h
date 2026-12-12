#pragma once

#include "Base.h"
#include "RuntimeLib/Runtime.h"
#include "AuraMode.h"

EXTERN_C_BEGIN

/* Modos de Batalha (BM1/BM2/BM3): skills do grupo 32, uma de cada nivel por classe (skill.enc: intensity 1/2/3, cost sp="111").
 * Pedido: C2S 175 de 15 bytes (IsActivation UInt16, enviado pelo cliente em 0x1408EC530); resposta S2C 175 de 14 bytes
 * (CurrentMP UInt32, IsActivation UInt16); aviso S2C 221 de 23 bytes (sem o Unknown2 da Aura) com o bit 0x10/0x20/0x40 do
 * estilo estendido (receptor 0x1409786F4). Captura oficial 20261107-103531: BM1 (342) ligado 10:37:12 e desligado pelo
 * proprio cliente 10:38:18 (~66 s), sem nenhum 287 de SP; com a Aura em BM2 o 221 leva 0x28. Cada BM usado custa uma barra
 * (5000 de SP), descontada na hora da ativacao. Os bonus vem do skill_value pela formula
 * (a * nivel + b) / 10. */
#define BATTLE_MODE_SKILL_GROUP RUNTIME_SKILL_GROUP_BATTLE_MODE
#define BATTLE_MODE_SP_COST 5000
/* O temporizador EP42 usa 45 ciclos completos de 2 segundos por barra. */
#define BATTLE_MODE_DURATION_MS ((Timestamp)(BATTLE_MODE_SP_COST / AURA_MODE_SP_PER_TICK) * AURA_MODE_TICK_MS)
#define BATTLE_MODE_STYLE_MASK 0x70

enum {
    BATTLE_MODE_OK = 0,
    BATTLE_MODE_NOT_BATTLE_MODE = 1,
    BATTLE_MODE_NO_SP = 2,
    BATTLE_MODE_FAILED = 3,
    BATTLE_MODE_ALREADY_ACTIVE = 4,
    BATTLE_MODE_COMBINATION_ENDED = 5,
    BATTLE_MODE_CLASS_RANK_TOO_LOW = 6,
};

/* 1, 2 ou 3 para as skills de BM (intensity do skill.enc), 0 para as demais */
static inline Int32 BattleModeLevel(Int32 SkillID) {
    switch (SkillID) {
        case 340: case 342: case 344: case 346: case 348: case 350: case 352: case 512: case 663: return 1;
        case 341: case 343: case 345: case 347: case 349: case 351: case 353: case 513: case 664: return 2;
        case 171: case 475: case 476: case 477: case 478: case 479: case 480: case 519: case 668: return 3;
        default: return 0;
    }
}

static inline UInt8 BattleModeExtendedStyleBit(Int32 Level) {
    return Level == 1 ? 0x10 : Level == 2 ? 0x20 : Level == 3 ? 0x40 : 0;
}

static inline Int32 ModeRequiredClassRank(Int32 BattleLevel, Bool WithAura) {
    // EP36 checks these thresholds in the client before allowing the cast.
    static const Int32 Alone[] = {2, 3, 6, 14};
    static const Int32 Combined[] = {2, 5, 7, 14};
    return WithAura ? Combined[BattleLevel] : Alone[BattleLevel];
}

/* Nivel da Aura/BM: Battle Rank (Style) menos a base de cada modo (Aura 2, BM1 3, BM2 5, BM3 13).
 * O slot de skill guarda 1 (skill_order end_level 1); os tooltips do cliente do
 * Guerreiro Rank 20 mostram BM1 Nv.17, BM2 Nv.15 e BM3 Nv.7. Retorna 0 para skills que nao sao Aura/BM. */
static inline Int32 ModeSkillLevel(RTCharacterRef Character, Int32 SkillID) {
    Int32 LearnRank = AuraModeIsAuraSkill(SkillID) ? 2 : BattleModeLevel(SkillID) == 1 ? 3 : BattleModeLevel(SkillID) == 2 ? 5 :
        BattleModeLevel(SkillID) == 3 ? 13 : 0;
    if (!LearnRank || !Character) return 0;
    Int32 Level = (Int32)Character->Info.Style.BattleRank - LearnRank;
    return Level < 1 ? 1 : Level;
}

/* Skill do BM ativo ou 0 */
static inline Int32 BattleModeActiveSkill(RTCharacterRef Character) {
    if (!Character) return 0;
    for (Int32 Index = 0; Index < Character->BuffList.Count; Index++) {
        if (BattleModeLevel(Character->BuffList.Buffs[Index].SkillID)) return Character->BuffList.Buffs[Index].SkillID;
    }
    return 0;
}

/* Estilo estendido do personagem (S2C 221 e spawn): arma astral 0x02, veiculo 0x04 (VehicleMode.h), Aura 0x08,
   BM 0x10/0x20/0x40, Combo 0x80 (ComboMode.h) */
static inline UInt8 CharacterExtendedStyle(RTCharacterRef Character) {
    if (!Character) return 0;
    return (UInt8)((Character->IsAstralWeaponActive ? RUNTIME_CHARACTER_EXTENDED_STYLE_ASTRAL_WEAPON : 0) |
        (Character->ActiveVehicleSkill ? RUNTIME_CHARACTER_EXTENDED_STYLE_VEHICLE : 0) |
        (AuraModeActiveSkill(Character) ? AURA_MODE_EXTENDED_STYLE : 0) |
        BattleModeExtendedStyleBit(BattleModeLevel(BattleModeActiveSkill(Character))) |
        (Character->ComboLastActionTimestamp ? 0x80 : 0));
}

/* Liga o BM: exige e desconta uma barra na hora (287 de SP). */
Int32 BattleModeActivate(RTRuntimeRef Runtime, RTCharacterRef Character, RTCharacterSkillDataRef Skill, Int32 SkillLevel, Timestamp Now);

/* Encerra o BM (remove o buff se ainda existir), sem cobrar de novo. NotifyEnd manda o 287 tipo 11 (fim decidido pelo
 * servidor); no fim pedido pelo cliente o oficial nao manda nada. Retorna false se nenhum BM estava ativo. */
Bool BattleModeEnd(RTRuntimeRef Runtime, RTCharacterRef Character, Timestamp Now, Bool NotifyEnd);

/* Cancelamento pelo jogador com Aura e BM ligados: cancelar qualquer um encerra os dois (regra do usuario; o cliente manda os
 * dois pedidos, Aura e depois BM, como no oficial). Nao cobra nada (a barra saiu na ativacao) nem manda 287.
 * Retorna true se algo estava ligado. */
Bool BattleModeCancelAll(RTRuntimeRef Runtime, RTCharacterRef Character, Timestamp Now);

typedef struct {
    Int32 AuraSkill;
    Int32 BattleSkill;
} CharacterModeEnds;

CharacterModeEnds BattleModeExpire(RTRuntimeRef Runtime, RTCharacterRef Character, Timestamp Now);

EXTERN_C_END
