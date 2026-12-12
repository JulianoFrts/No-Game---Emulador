#include "WorldSvr/ItemStackRule.h"
#include "RuntimeLib/Item.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    /* Nao empilhaveis continuam intactos */
    assert(ItemStackRuleMaxStackFor(100, RUNTIME_ITEM_TYPE_SUIT, 0) == 0);
    assert(ItemStackRuleMaxStackFor(101, RUNTIME_ITEM_TYPE_WEAPON_ONE_HAND, 1) == 1);

    /* Posoes e consumiveis passam de 50 para 999 (permitindo x200 e x500 da loja) */
    assert(ItemStackRuleMaxStackFor(3, RUNTIME_ITEM_TYPE_POTION, 50) == 999);
    assert(ItemStackRuleMaxStackFor(4, RUNTIME_ITEM_TYPE_POTION, 50) == 999);
    /* Pocao de buff tipo 27: quantidade em 7 bits (o valor do buff fica acima) */
    assert(ItemStackRuleMaxStackFor(646, RUNTIME_ITEM_TYPE_POTION_SPECIAL, 50) == 50);
    assert(ItemStackRuleMaxStackFor(646, RUNTIME_ITEM_TYPE_POTION_SPECIAL, 999) == 127);
    assert(ItemStackRuleMaxStackFor(12, RUNTIME_ITEM_TYPE_RETURN_STONE, 50) == 999);
    assert(ItemStackRuleMaxStackFor(1833, RUNTIME_ITEM_TYPE_WARP_STONE, 50) == 999);

    /* Nucleos de aprimoramento e forca empilham ate 999 (permitindo x10 e x100 da loja) */
    assert(ItemStackRuleMaxStackFor(1, RUNTIME_ITEM_TYPE_UPGRADE_CORE, 0) == 999);
    assert(ItemStackRuleMaxStackFor(2, RUNTIME_ITEM_TYPE_FORCE_CORE, 0) == 999);
    /* Nucleo do Caos nao empilha (um por slot, como o Divino) */
    assert(ItemStackRuleMaxStackFor(301, RUNTIME_ITEM_TYPE_CHAOS_CORE, 0) == 0);
    assert(ItemStackRuleMaxStackFor(912, RUNTIME_ITEM_TYPE_CORE_ENHANCER, 999) == 999);

    /* Itens de missao continuam respeitando o limite seguro de 7 bits (127) */
    assert(ItemStackRuleMaxStackFor(207, RUNTIME_ITEM_TYPE_QUEST_S, 127) == 127);
    assert(ItemStackRuleMaxStackFor(493, RUNTIME_ITEM_TYPE_QUEST_N, 0) == 127);
    assert(ItemStackRuleMaxStackFor(33556893, RUNTIME_ITEM_TYPE_QUEST_N, 127) == 1); /* Orbe do Dragao */

    /* Itens com 4 digitos oficiais mantem 9999 (Fragmento Luminoso) */
    assert(ItemStackRuleMaxStackFor(5000, 0, 9999) == 9999);

    /* Placa de Honra */
    assert(ItemStackRuleMaxStackFor(682, 0, 0) == 999);
    assert(ItemStackRuleMaxStackFor(682, 0, 127) == 999);

    printf("PASS item stack rule\n");
    return 0;
}
