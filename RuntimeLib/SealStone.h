#pragma once

#include "Base.h"
#include "Item.h"

EXTERN_C_BEGIN

/* Pedras de Selamento do EP42: Divino (tipo 159, C2S 2768), Extremo (160, 2769) e Caos (168, 2787).
 * Pedra vazia (opcoes 0) tira o nivel da peca e guarda nas opcoes; pedra cheia devolve o nivel a uma peca sem nivel e some.
 * Opcoes (cliente): Divino = nivel | grau << 16 | categoria << 32; Extremo = nivel | categoria << 8;
 * Caos = nivel | grupo do chaos_upgrade << 16 | categoria << 32. */
enum {
    RUNTIME_SEAL_RESULT_ERROR,
    RUNTIME_SEAL_RESULT_SEALED,
    RUNTIME_SEAL_RESULT_RELEASED,
    RUNTIME_SEAL_RESULT_WRONG_ITEM,     /* a peca nao aceita esta pedra */
    RUNTIME_SEAL_RESULT_NO_LEVEL,       /* pedra vazia e peca sem nivel */
    RUNTIME_SEAL_RESULT_LEVEL_NOT_ZERO, /* pedra cheia e peca que ja tem nivel */
    RUNTIME_SEAL_RESULT_WRONG_CATEGORY,
    RUNTIME_SEAL_RESULT_WRONG_GRADE,
    RUNTIME_SEAL_RESULT_LEVEL_LIMIT,    /* a peca nao chega ao nivel guardado */
    RUNTIME_SEAL_RESULT_PERIODIC,       /* item com prazo */
};

/* StoneType: tipo de pedra que o pedido aceita. O inventario so muda em SEALED e RELEASED; OutOptions = opcoes novas da pedra. */
Int32 RTSealStoneUse(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 StoneType,
    Int32 TargetSlotIndex,
    Int32 StoneSlotIndex,
    UInt64* OutOptions
);

EXTERN_C_END
