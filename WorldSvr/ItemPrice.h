#pragma once

#include "Base.h"
#include "RuntimeLib/Runtime.h"

EXTERN_C_BEGIN

/* Preco de um item como o tooltip "Preco" do cliente EP42 (calculo em 0x1409DE..: sub_1409E4A44 + sub_1409E4984), que e o que o
 * NPC paga na venda. Conferido com o oficial (21/11): Quimono de Paladio (MN) +3, base 109.350, 2/3 slots -> 74.844;
 * Sapatilha de Mithril (MN) +1, base 43.740 -> 19.051.
 *  - empilhaveis: base * quantidade;
 *  - armas (tipos 5..7 e 131), armaduras (8..12) e veiculo (22):
 *      v = base + base * 2^N * (A + N + B) / 45, depois v * (10000 - desconto) / 10000
 *    N = nivel de aprimoramento (bits 0x3E000 do ID, ate 15), B = 1 se os 4 bits altos das opcoes (slots extras) forem > 0,
 *    A = soma de pesos de opcoes de slot que o cliente le de outra tabela (ainda nao mapeada: 0 aqui), desconto = 6000
 *    (campo +412 do S2C 464, igual ao oficial);
 *  - os demais: base. */
#define ITEM_PRICE_DISCOUNT 6000

static inline Bool ItemPriceUsesFormula(Int32 ItemType) {
    return (ItemType >= 5 && ItemType <= 12) || ItemType == 131 || ItemType == 22;
}

static inline UInt64 ItemPriceEquipment(UInt64 Base, UInt64 ItemID, UInt64 ItemOptions) {
    Int64 Level = (Int64)((ItemID & RUNTIME_ITEM_MASK_UPGRADE_LEVEL) >> 13);
    if (Level > 15) Level = 15;
    Int64 HasSlots = (((UInt32)ItemOptions) >> 28) > 0 ? 1 : 0;
    Int64 Value = (Int64)Base + (Int64)Base * ((Int64)1 << Level) * (Level + HasSlots) / 45;
    Value = Value * (10000 - ITEM_PRICE_DISCOUNT) / 10000;
    return Value > 0 ? (UInt64)Value : 0;
}

static inline UInt64 ItemPriceSell(RTItemDataRef ItemData, UInt64 ItemID, UInt64 ItemOptions, UInt64 Quantity) {
    if (!ItemData || ItemData->BuyPrice <= 0) return 0;
    UInt64 Base = (UInt64)ItemData->BuyPrice;
    if (ItemData->MaxStackSize > 1) return Base * (Quantity ? Quantity : 1);
    if (ItemPriceUsesFormula(ItemData->ItemType)) return ItemPriceEquipment(Base, ItemID, ItemOptions);
    return Base;
}

EXTERN_C_END
