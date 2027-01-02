#pragma once

#include "Base.h"

EXTERN_C_BEGIN

/* Kit de Mudanca de Estilo de Luta (tipo 150). Regras do BattleStyleChange (cliente EP42 e BattleStyleChange.scp do EP36): faixa de
 * nivel de cada kit, runas de ataque fisico e magico que se trocam e missoes de classe equivalentes. */

/* Por que nao pode trocar; NULL = pode */
const Char* RTClassChangeRefusal(RTCharacterRef Character, Int32 ItemID, Int32 BattleStyleIndex);

/* Runas depois da troca, para gravar antes de mudar o personagem. Devolve quantas mudaram */
Int32 RTClassChangeAbilities(const struct _RTCharacterSoulAbilityInfo* Current, Int32 BattleStyleIndex, struct _RTCharacterSoulAbilityInfo* Next);

/* Itens entregues com a classe nova: pacote de livros de tecnica e caixas de armadura e arma de SIGMetal. Devolve quantos */
#define RUNTIME_CLASS_CHANGE_ITEM_COUNT 3
Int32 RTClassChangeItems(Int32 BattleStyleIndex, Int32 Items[RUNTIME_CLASS_CHANGE_ITEM_COUNT]);

/* Troca a classe: atributos no inicial da classe nova com os pontos livres de volta, tecnicas da classe antiga trocadas pelas iniciais e
 * pelas do rank na nova (pontos devolvidos), atalhos e missoes. Runas e item ficam com quem chama. false = faltam dados, nada mudou */
Bool RTClassChangeApply(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 BattleStyleIndex,
    const struct _RTCharacterSkillSlotInfo* OldTemplate,
    const struct _RTCharacterSkillSlotInfo* NewTemplate
);

EXTERN_C_END
