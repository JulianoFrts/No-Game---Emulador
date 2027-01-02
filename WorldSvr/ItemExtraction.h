#pragma once

#include "Base.h"
#include <RuntimeLib/Runtime.h>
#include <RuntimeLib/Inventory.h>

EXTERN_C_BEGIN

/* Extracao (destroy) de itens: regras de Data/Destroy.enc. Usada pela extracao manual
   (C2S/S2C 411, OnExtractItem.c) e pela extracao na coleta (OnLoot.c). */

/* As abas liberadas nao sao controladas no servidor: materiais so vao para as 2 primeiras abas. */
#define ITEM_EXTRACTION_SLOT_LIMIT (RUNTIME_INVENTORY_PAGE_SIZE * 2)
#define ITEM_EXTRACTION_MAX_RESULTS 32
#define ITEM_EXTRACTION_MAX_SLOTS 64

typedef struct {
    UInt64 ItemKind;
    Int32 Count;
} ItemExtractionResult;

/* Regra casa com o item: tipo (indice mascarado), faixa de aprimoramento, slot (item com >= N slots),
   epica (-1 qualquer, 0 sem epica, 1 com epica cujo nivel/opcao estejam nas listas) e vinculo. */
Bool ItemExtractionRuleMatches(
    RTDataDestroyItemRef Rule,
    RTItemSlotRef Slot
);

Bool ItemExtractionIsExtractable(
    RTRuntimeRef Runtime,
    RTItemSlotRef Slot
);

/* Rola o pool de TODAS as regras que casam e agrega por tipo (contagens zeradas sao omitidas).
   Retorna a quantidade de tipos (>= 0) ou -1 se nenhuma regra casa. */
Int32 ItemExtractionRoll(
    RTRuntimeRef Runtime,
    RTItemSlotRef Slot,
    Int32* Seed,
    ItemExtractionResult* Results,
    Int32 Capacity
);

/* Converte resultados em slots de item: empilhaveis (MaxStackSize > 1) em pilhas de ate MaxStackSize
   com ItemOptions = quantidade; os demais, um slot por unidade. SlotIndex fica 0.
   Retorna a quantidade de slots ou -1 se nao couber em Capacity. */
Int32 ItemExtractionBuildSlots(
    RTRuntimeRef Runtime,
    const ItemExtractionResult* Results,
    Int32 Count,
    struct _RTItemSlot* Slots,
    Int32 Capacity
);

/* Menor indice de slot livre em [0, Limit); -1 se nao houver. */
Int32 ItemExtractionFreeSlot(
    RTCharacterInventoryInfoRef Inventory,
    Int32 Limit
);

/* Area de resultado da extracao (captura oficial 20261106-211213: S2C 411 usa slots 640..643; o cliente
   soma 51 e trata 691..700 como a janela "Resultado da Extracao de Item", sub_1408C985C). Os itens ficam
   no inventario temporario em (slot - RUNTIME_INVENTORY_TOTAL_SIZE), o mesmo mapeamento que o
   MOVE_INVENTORY_ITEM_LIST usa quando o cliente os traz para o inventario. */
#define ITEM_EXTRACTION_RESULT_SLOT_FIRST 640
#define ITEM_EXTRACTION_RESULT_SLOT_COUNT 10

/* Extrai o item do slot SourceSlotIndex do inventario: tudo ou nada. Remove a origem, coloca os
   materiais nos slots livres da area de resultado (Placed[i].SlotIndex = slot do protocolo, 640..649)
   e marca a sincronizacao do inventario. Retorna a quantidade de slots colocados (>= 0) ou -1 sem
   mudar nada. */
Int32 ItemExtractionApply(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 SourceSlotIndex,
    Int32* Seed,
    struct _RTItemSlot* Placed,
    Int32 Capacity
);

/* Extracao na coleta: so para item "limpo" (sem vinculo, sem aprimoramento, extremo ou divino e sem
   opcoes/slots) cujo resultado caiba em UM slot. Preenche Out (SlotIndex 0) e retorna true. */
Bool ItemExtractionForLoot(
    RTRuntimeRef Runtime,
    RTItemSlotRef Slot,
    Int32* Seed,
    struct _RTItemSlot* Out
);

EXTERN_C_END
