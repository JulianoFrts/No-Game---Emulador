#pragma once

#include "Base.h"
#include "RuntimeLib/Item.h"

/* Maximo por pilha do servidor.
 * No cliente moderno (EP28/EP31/EP42), consumiveis, pocoes e pedras de retorno sao vendidos
 * em pacotes de 1, 50, 200 e 500 no NPC, e nucleos de aprimoramento/forca sao vendidos em pacotes
 * de 1, 10 e 100, permitindo empilhamento ate 999.
 * Itens de missao continuam respeitando o limite seguro de 7 bits (0x7F = 127).
 * Itens que ja possuem 4 digitos oficiais (>= 9999, ex: Fragmento Luminoso) sao preservados. */
static inline Int32 ItemStackRuleMaxStackFor(Int32 ItemID, UInt32 ItemType, Int32 ClientMaxStack) {
    if (ClientMaxStack >= 9999) return ClientMaxStack;

    /* Orbe do Dragao: o cliente exige as opcoes exatas (sem contagem), entao nao empilha */
    if (ItemID == RUNTIME_ITEM_DRAGON_ORB_ID) return 1;

    if (ItemType == RUNTIME_ITEM_TYPE_QUEST_S || ItemType == RUNTIME_ITEM_TYPE_QUEST_N) {
        return ClientMaxStack > 0 ? MIN(ClientMaxStack, 127) : 127;
    }

    /* Pocao de buff tipo 27: a quantidade so tem 7 bits, o valor do buff fica acima (cliente EP42 0x1409E5223) */
    if (ItemType == RUNTIME_ITEM_TYPE_POTION_SPECIAL) {
        return ClientMaxStack > 0 ? MIN(ClientMaxStack, 127) : 127;
    }

    if (ItemID == 682) return 999;

    /* Nucleos seguem o arquivo do cliente: forcar 999 gravava a quantidade nas opcoes e o Pedido mostrava 0/5 com os nucleos no
       inventario (30/12). Para juntar varios num slot existe o Set de Nucleo. */
    if (RTItemTypeIsCore(ItemType) && ClientMaxStack <= 1) return 1;

    /* Medalha de Merito: uma por slot, avaliada ou nao (limite 0 no item.enc do EP42). As opcoes dela sao o grau e as avaliacoes, entao juntar
       duas sumia com uma e trocava o grau da outra. */
    if (ItemType == RUNTIME_ITEM_TYPE_MERITORIOUS_MEDAL) return 1;

    switch (ItemType) {
    case RUNTIME_ITEM_TYPE_POTION:
    case RUNTIME_ITEM_TYPE_POTION_STACKABLE:
    case RUNTIME_ITEM_TYPE_POTION_N:
    case RUNTIME_ITEM_TYPE_MULTIBUFF_POTION:
    case RUNTIME_ITEM_TYPE_MULTIBUFF_POTION_N:
    case RUNTIME_ITEM_TYPE_POTION_BUFF_SKILL:
    case RUNTIME_ITEM_TYPE_POTION_OF_WAR:
    case RUNTIME_ITEM_TYPE_RESURRECTION_POTION:
    case RUNTIME_ITEM_TYPE_CURE_POTION:
    case RUNTIME_ITEM_TYPE_RETURN_STONE:
    case RUNTIME_ITEM_TYPE_WARP_STONE:
    case RUNTIME_ITEM_TYPE_RETURN_CORE:
    case RUNTIME_ITEM_TYPE_UPGRADE_CORE:
    case RUNTIME_ITEM_TYPE_FORCE_CORE:
    /* Nucleo do Caos (132) nao empilha: um por slot, Options 0, como o Divino (Medalha de Honra pede 10 slots, breaklee
       HONOR_MEDAL_UNLOCK_SLOT; o Set de Nucleo do Caos existe por isso) */
    case RUNTIME_ITEM_TYPE_EXTREME_CORE:
    case RUNTIME_ITEM_TYPE_REPAIR_CORE:
    case RUNTIME_ITEM_TYPE_BIKE_UPGRADE_CORE:
    case RUNTIME_ITEM_TYPE_BIKE_FORCE_CORE:
    case RUNTIME_ITEM_TYPE_CORE_ENHANCER:
    case RUNTIME_ITEM_TYPE_ANIMA_GEM:
    case RUNTIME_ITEM_TYPE_FORCE_GEM:
    case RUNTIME_ITEM_TYPE_OPTION_SCROLL_PROTECTER:
    case RUNTIME_ITEM_TYPE_SLOT_CONVERTER:
    case RUNTIME_ITEM_TYPE_EPIC_CONVERTER:
    case RUNTIME_ITEM_TYPE_BINDING_CONVERTER:
    case RUNTIME_ITEM_TYPE_GROUP_BINDING_CONVERTER:
    case RUNTIME_ITEM_TYPE_EPIC_BOOSTER:
    case RUNTIME_ITEM_TYPE_ITEM_OPTION_REMOVER:
    case RUNTIME_ITEM_TYPE_MERITORIOUS_MEDAL_AUXILIARY_ITEM:
    case RUNTIME_ITEM_TYPE_WAR_COIN:
    case RUNTIME_ITEM_TYPE_UPGRADE_TOKEN:
    case RUNTIME_ITEM_TYPE_BOSS_ARENA_TOKEN:
        return 999;

    default:
        break;
    }

    if (ClientMaxStack > 1) {
        return 999;
    }

    return ClientMaxStack;
}

static inline Int32 ItemStackRuleMaxStack(Int32 ClientMaxStack) {
    if (ClientMaxStack >= 9999) return ClientMaxStack;
    if (ClientMaxStack > 1) return 999;
    return ClientMaxStack;
}
