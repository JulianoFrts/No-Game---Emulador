#pragma once

#include "Base.h"

EXTERN_C_BEGIN

#pragma pack(push, 1)

struct _RTEssenceAbilitySlot {
    UInt32 AbilityID;
    UInt16 Level;
    UInt16 Unknown1;
};

/* Habilidade da Alma (EP42): as tres abas usam os mesmos pedidos 1060/1061/1062 com o tipo no pedido (cliente 0x1408ecf38: 1 Essencia,
   2 Combinado, 3 Karma). Registros iguais ao leitor do INITIALIZE (0x14088e137..0x14088e1fd): Essencia 8 bytes (id, nivel), Combinado
   12 bytes (id, dois u32), Karma 6 bytes (id, nivel). Slots: Essencia 16 + extra (+0x3C9), Combinado 3 + extra (+0x3CB), Karma
   10 + extra (+0x3CD). */
enum {
    RUNTIME_SOUL_ABILITY_ESSENCE = 1,
    RUNTIME_SOUL_ABILITY_BLENDED = 2,
    RUNTIME_SOUL_ABILITY_KARMA = 3,
};

#define RUNTIME_SOUL_ABILITY_ESSENCE_BASE_SLOTS 16
#define RUNTIME_SOUL_ABILITY_BLENDED_BASE_SLOTS 3
#define RUNTIME_SOUL_ABILITY_KARMA_BASE_SLOTS   10
/* Tetos com os extensores (Mr. Wormy: Essencia 16+44 = 60, Suprema 3+27 = 30; Karma sem fonte, fica no vetor). O cliente nao
   limita: o servidor responde 58 no S2C 285 ("Slots da Runa ... nao podem ser mais extendidos", 0x140896EC0). */
#define RUNTIME_SOUL_ABILITY_MAX_ESSENCE        60
#define RUNTIME_SOUL_ABILITY_MAX_BLENDED        30
#define RUNTIME_SOUL_ABILITY_MAX_KARMA          48
#define RUNTIME_SOUL_ABILITY_MAX_MATERIALS      64
#define RUNTIME_SOUL_ABILITY_LEGACY_PAYLOAD     1062 /* formato antigo: 48 Essencia, 32 Suprema, 48 Karma */

/* Login (0x14088e1fd -> sub_14063B920(id, ativa, validade)): o cliente marca ativa so a primeira Suprema aprendida */
struct _RTBlendedAbilitySlot {
    UInt32 AbilityID;
    UInt32 Active;
    UInt32 Period;
};

struct _RTKarmaAbilitySlot {
    UInt32 AbilityID;
    UInt16 Level;
};

struct _RTCharacterSoulAbilityInfo {
    UInt8 EssenceCount;
    UInt8 EssenceExtraSlots;
    UInt8 BlendedCount;
    UInt8 BlendedExtraSlots;
    UInt8 KarmaCount;
    UInt8 KarmaExtraSlots;
    struct _RTEssenceAbilitySlot Essence[RUNTIME_SOUL_ABILITY_MAX_ESSENCE];
    struct _RTBlendedAbilitySlot Blended[RUNTIME_SOUL_ABILITY_MAX_BLENDED];
    struct _RTKarmaAbilitySlot Karma[RUNTIME_SOUL_ABILITY_MAX_KARMA];
};

#pragma pack(pop)

/* Criar Runa Suprema (C2S 1063 {u16 receita, u16 slot do resultado, u16 materiais[]}; S2C {u32 item}, 0 = falhou). O cliente
   (EP7 DoAfterCraft) poe o item no slot e apaga materiais e Alz sozinho, com sucesso ou falha: o servidor gasta igual. */
typedef Bool (*RTSoulAbilityDraw)(Void* Context, UInt32 Bound, UInt32* Ticket);
Bool RTCharacterSoulAbilityCraft(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 RecipeID, UInt16 ResultSlot,
    UInt16 MaterialCount, UInt16* MaterialSlots, RTSoulAbilityDraw Draw, Void* DrawContext, UInt32* OutResultItem, const char** OutReason);

/* Runas de FOR/INT/DES (forcas 45/46/47 do ability.enc: "FOR", "INT", "DES" e as II): somam no atributo base antes das formulas,
   como o Stellar (RTStellarLinkStatBonus). StatIndex = RUNTIME_CHARACTER_STAT_STR/DEX/INT. */
#define RUNTIME_SOUL_ABILITY_FORCE_STR 45
#define RUNTIME_SOUL_ABILITY_FORCE_INT 46
#define RUNTIME_SOUL_ABILITY_FORCE_DEX 47
Int32 RTCharacterSoulAbilityStatBonus(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 StatIndex);
/* Soma do valor de uma forca nas runas de Essencia e Karma aprendidas (no nivel atual) */
Int32 RTCharacterSoulAbilityForceTotal(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Force);

/* Runas de bonus em % (ability.enc, valores 1-15 por nivel): somam no mesmo % da Conta de Bencao/Premium de cada ponto.
   41 Tecnica XP, 106 Grupo XP (so com grupo), 107 EXP, 108 Pet XP (sem sistema de EXP de pet no servidor), 43 quantia de Alz,
   109 taxa de drop de Alz, 110 taxa de Bomba de Alz. */
enum {
    RUNTIME_SOUL_ABILITY_FORCE_SKILL_EXP = 41,
    RUNTIME_SOUL_ABILITY_FORCE_ALZ_AMOUNT = 43,
    RUNTIME_SOUL_ABILITY_FORCE_PARTY_EXP = 106,
    RUNTIME_SOUL_ABILITY_FORCE_EXP = 107,
    RUNTIME_SOUL_ABILITY_FORCE_PET_EXP = 108,
    RUNTIME_SOUL_ABILITY_FORCE_ALZ_RATE = 109,
    RUNTIME_SOUL_ABILITY_FORCE_ALZ_BOMB = 110,
};
UInt32 RTCharacterSoulAbilityPercent(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Force);

/* Runa Suprema em combate (ability.enc blended value_abilityitem): act_rate em milesimos (EP7 GetActRate = act_rate / 10 %, entao
   10 = 1% e 20 = 2%), target_type 1 golpe em mob, 2 golpe em personagem, 3 em qualquer golpe. Forcas do EP42: 3 ataque, 4 ataque
   magico, 6 taxa de ataque, 30/32 amp, 39 dano adicional (somam no atacante), 5 defesa negativa (tira do alvo), 63 cura em si mesmo
   (EP7 BlendedAbilityEffectData.healing). Rola uma vez por pacote de ataque; vale so as Supremas marcadas ativas. */
enum {
    RUNTIME_BLENDED_TARGET_MOB = 1,
    RUNTIME_BLENDED_TARGET_CHARACTER = 2,
    RUNTIME_BLENDED_TARGET_SELF = 3,
};

#define RUNTIME_BLENDED_ACT_RATE_BOUND 1000
#define RUNTIME_BLENDED_REPORT_COUNT   3 /* EP7 applyAbilityKind[MAX_BLENDED_ABILITY_NUM] */
#define RUNTIME_BLENDED_FORCE_HEAL     63
#define RUNTIME_BLENDED_FORCE_DEFENSE  5
#define RUNTIME_BLENDED_MAX_FORCES     (RUNTIME_BLENDED_REPORT_COUNT * 4)

struct _RTBlendedActivation {
    Int32 Count;
    UInt32 Kinds[RUNTIME_BLENDED_REPORT_COUNT];
    Int32 ForceCount;
    Int32 Forces[RUNTIME_BLENDED_MAX_FORCES][2]; /* forca, valor (sem a cura) */
    Int32 Heal;
};

/* Roll recebe o limite (1000) e devolve 0..limite-1 */
typedef Int32 (*RTBlendedRoll)(Void* Context, Int32 Bound);
Int32 RTCharacterRollBlendedAbility(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 TargetType, RTBlendedRoll Roll, Void* RollContext,
    struct _RTBlendedActivation* Out);
Void RTBlendedActivationApply(const struct _RTBlendedActivation* Activation, Int32* AttackerValues, Int32* DefenderValues);

EXTERN_C_END
