#pragma once

#include "Base.h"
#include "RuntimeLib/Runtime.h"

EXTERN_C_BEGIN

/* Inventario temporario (resultados de cubos e da extracao ainda nao recolhidos) salvo em characters.temporary_inventory_data.
 * O INITIALIZE nao manda o temporario ao cliente, entao no login os itens salvos voltam para os primeiros slots livres do
 * inventario (ate SlotLimit, as abas liberadas); o que nao couber continua salvo no temporario. Retorna quantos itens voltaram. */
Int32 TemporaryInventoryRestore(
    RTRuntimeRef Runtime,
    RTCharacterInventoryInfoRef Inventory,
    RTCharacterInventoryInfoRef Temporary,
    Int32 SlotLimit
);

EXTERN_C_END
