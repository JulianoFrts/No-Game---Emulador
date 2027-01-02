#pragma once
#include "RuntimeLib/Runtime.h"
#include "RuntimeLib/Myth.h"

#define MYTH_REBIRTH_REWARD_MAX_SLOTS 64

/* Recompensa do Renascimento (Myth.enc RepeatReward: 30x Fragmento de Memoria vinculado, Kind 70368777739753).
 * Prepara a entrega sobre copias do inventario e do temporario: completa pilhas iguais, depois slots livres das abas
 * liberadas (SlotLimit) e, se faltar espaco, o inventario temporario (volta ao inventario no proximo login, ver
 * TemporaryInventory.h). Nada no personagem muda aqui; o handler so cobra e grava se isto retornar true. */
struct _MythRebirthReward {
    UInt64 ItemKind;
    Int32 Count;
    Int32 InventoryUnits;
    Int32 TemporaryUnits;
    Int32 ChangedCount;
    struct _RTItemSlot Changed[MYTH_REBIRTH_REWARD_MAX_SLOTS]; /* estado final dos slots do inventario tocados (S2C 2964) */
};

Bool MythRebirthPrepareReward(
    RTRuntimeRef Runtime,
    Int32 SlotLimit,
    RTCharacterInventoryInfoRef Inventory,
    RTCharacterInventoryInfoRef Temporary,
    struct _MythRebirthReward* Reward
);
