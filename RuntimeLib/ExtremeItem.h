#pragma once

#include "Base.h"
#include "Item.h"

EXTERN_C_BEGIN

/* Aprimoramento Extremo (C2S/S2C 2309) e Kit de Reparos (2310). Codigos que o cliente EP42 le (0x1408CEE50 e 0x1408D037C). */
enum {
    RUNTIME_EXTREME_RESULT_ERROR    = 0,
    RUNTIME_EXTREME_RESULT_SUCCESS  = 3, /* +1 nivel */
    RUNTIME_EXTREME_RESULT_RESET    = 4, /* falhou: o Extremo volta a 0 */
    RUNTIME_EXTREME_RESULT_DAMAGED  = 5, /* falhou: a peca fica danificada e nao pode ser equipada ate o reparo */
    RUNTIME_EXTREME_RESULT_NO_CORES = 6,
    RUNTIME_EXTREME_RESULT_NO_ALZ   = 7,
};

enum {
    RUNTIME_REPAIR_RESULT_ERROR     = 1,
    RUNTIME_REPAIR_RESULT_SUCCESS   = 2,
    RUNTIME_REPAIR_RESULT_FAILED    = 3, /* so o kit some */
    RUNTIME_REPAIR_RESULT_DESTROYED = 4, /* o kit e a peca somem */
};

/* Maior nivel Extremo da peca; 0 = nao aceita */
Int32 RTExtremeItemMaxLevel(RTItemDataRef Data);

/* Alz e inventario so mudam nos resultados SUCCESS, RESET e DAMAGED. OutChance: sucesso em centesimos de % (para o log). */
UInt8 RTExtremeUpgradeItem(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 TargetSlotIndex,
    UInt16 CoreSlotCount,
    const UInt16* CoreSlotIndices,
    Int32* Seed,
    Int32* OutChance
);

UInt8 RTExtremeRepairItem(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 TargetSlotIndex,
    UInt16 KitSlotIndex,
    Int32* Seed
);

EXTERN_C_END
