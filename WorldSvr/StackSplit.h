#pragma once

#include "Base.h"
#include "RuntimeLib/Runtime.h"

EXTERN_C_BEGIN

/* Divide pilhas acima do limite do cliente (MaxStackSize do item) em varias pilhas dentro do limite, usando os primeiros
 * slots livres abaixo de SlotLimit. Itens de missao (quantidade codificada) nunca sao divididos. Sem slot livre, o resto
 * fica na pilha original (nada se perde). A lista sai ordenada por SlotIndex. Retorna quantas pilhas novas criou.
 * Nucleo (RTItemTypeIsCore) empilhado pela regra antiga vira um item por slot com Options 0.
 * Usado antes de enviar o inventario (entrada no mundo) e o Bau (abertura), para o cliente ja receber as pilhas certas. */
Int32 StackSplitOversized(RTRuntimeRef Runtime, struct _RTItemSlot* Slots, UInt32* Count, Int32 Capacity, Int32 SlotLimit);

EXTERN_C_END
