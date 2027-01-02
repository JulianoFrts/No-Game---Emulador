#pragma once

#include "Base.h"
#include "RuntimeLib/Runtime.h"

EXTERN_C_BEGIN

/* Sinergias do BM3 (docs/BM3_SINERGIAS.md). skill.enc cabal_skill.battlemode3: bm3_set liga um combo de 4 golpes A/B a uma
 * sinergia; bm3_synergy traz os efeitos (target_type 1 = o personagem, 2 = o alvo). Regras do blog TDR Nevareth ("BM3 e
 * Sinergias", 2014): ate 3 sinergias acumulam e so valem no Fatal; a mesma sinergia repetida vale 50% na 2a e 3a vez; o combo
 * cai sem ataque em 4 s. Captura oficial 20261107-103531: nenhum pacote proprio, so o dano muda (o cliente mostra a mensagem
 * azul e os atributos por conta propria). Os Fatais sao os tres ids seguintes ao golpe B (483..485, 488..490, 174..176...). */
#define BM3_COMBO_LENGTH 4
#define BM3_MAX_QUEUED 3
#define BM3_COMBO_TIMEOUT_MS 4000
#define BM3_MAX_SETS 64
#define BM3_MAX_SYNERGIES 64
#define BM3_SYNERGY_MAX_VALUES 8
/* Buff do personagem por sinergia: SkillID = base + synergy_id (nao existe no skill.enc; o cliente nao recebe REMOVE_BUFF) */
#define BM3_SYNERGY_BUFF_BASE 900000
#define BM3_TARGET_SELF 1
#define BM3_TARGET_OPPONENT 2

enum {
    BM3_SKILL_NONE = 0,
    BM3_SKILL_COMBO = 1,
    BM3_SKILL_FATAL = 2,
};

struct _Bm3SynergyValue {
    Int32 ForceCode;
    Int32 ForceValue;
    Int32 ValueType;
    Int32 Duration;
    Int32 TargetType;
};

/* Sinergias soltas por um Fatal: ids distintos e quantas vezes cada um foi acumulado */
struct _Bm3Release {
    Int32 Count;
    Int32 SynergyID[BM3_MAX_QUEUED];
    Int32 Stacks[BM3_MAX_QUEUED];
};

static inline Bool Bm3IsExtremeComboAllowed(RTWorldRef World) {
    return World && (World->Type == RUNTIME_WORLD_TYPE_DUNGEON || World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON);
}

static inline Bool Bm3IsExtremeSkill(Int32 SkillID, Int32 SkillGroup) {
    return (SkillID >= 724 && SkillID <= 732) || SkillGroup == 47;
}

Void Bm3SynergyReset(Void);
Bool Bm3SynergyAddSet(Int32 ClassID, Int32 SetID, Int32 SynergyID, const Int32* Combo);
Bool Bm3SynergyAddValue(Int32 SynergyID, struct _Bm3SynergyValue Value);
Int32 Bm3SynergySetCount(Void);

/* Golpe A/B de combo, Fatal ou nada (a partir dos combos carregados) */
Int32 Bm3SkillRole(Int32 SkillID);

/* Processa um golpe de BM3 antes do dano. Golpe A/B: guarda no combo e, ao fechar um padrao, acumula a sinergia (ate 3).
 * Fatal: aplica as sinergias acumuladas no personagem (buff) e devolve em Release as que tambem afetam o alvo. Fora do BM3
 * o estado e zerado. Retorna o papel do golpe (BM3_SKILL_*). */
Int32 Bm3SynergyOnSkill(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SkillID, Timestamp Now, struct _Bm3Release* Release);

/* Aplica no monstro os efeitos de alvo das sinergias soltas (debuff temporario) */
Void Bm3SynergyApplyToMob(const struct _Bm3Release* Release, RTMobRef Mob, Timestamp Now);

/* Lista das sinergias soltas como o cliente espera no S2C 174 (ids repetidos pelo numero de acumulos, ate 3, resto 0) */
static inline Void Bm3ReleaseList(const struct _Bm3Release* Release, Int32* Out) {
    Int32 Count = 0;
    for (Int32 Index = 0; Index < BM3_MAX_QUEUED; Index++) Out[Index] = 0;
    for (Int32 Index = 0; Release && Index < Release->Count; Index++) {
        for (Int32 Stack = 0; Stack < Release->Stacks[Index] && Count < BM3_MAX_QUEUED; Stack++) Out[Count++] = Release->SynergyID[Index];
    }
}

EXTERN_C_END
