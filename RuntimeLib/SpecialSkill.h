#pragma once

#include "Base.h"

EXTERN_C_BEGIN

/* Tecnicas especiais do EP42 tem espaco fixo (cliente 0x1404FFAA0): fora dele o cliente nao as acha para usar. Os espacos 36 a 39 do
 * rank.enc sao dos episodios antigos. 0 = tecnica comum, sem espaco fixo. */
Int32 RTSpecialSkillSlot(Int32 SkillID);

/* BM1 e BM2 do Mago Negro: o rank.enc (e o Rank.scp do EP36) aponta 647/648, que sao golpes comuns; os Modos sao 663/664 */
Int32 RTSpecialSkillRankSkill(Int32 BattleStyleIndex, Int32 SkillID);

/* Ja tem a tecnica; qualquer Aura vale como a Aura do rank */
Bool RTSpecialSkillIsOwned(const struct _RTCharacterSkillSlotInfo* Skills, Int32 SkillID);

/* No login, antes de montar o INITIALIZE: leva as tecnicas especiais ao espaco delas (com os atalhos da barra) e entrega as que o
 * personagem ja liberou e nao recebeu: as do rank de classe (Combo, Aura, BM1 e BM2), as das missoes de promocao de ranks ja passados
 * (Moto Astral) e as da Asa Arcana. Devolve quantas tecnicas mudaram; QuickSlotsChanged = algum atalho mudou. */
Int32 RTSpecialSkillRepair(
    RTRuntimeRef Runtime,
    Int32 BattleStyleIndex,
    Int32 BattleRank,
    Bool HasForceWing,
    struct _RTCharacterSkillSlotInfo* Skills,
    struct _RTCharacterQuickSlotInfo* QuickSlots,
    Bool* QuickSlotsChanged
);

EXTERN_C_END
