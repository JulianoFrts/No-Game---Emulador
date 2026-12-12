#pragma once

#include "Base.h"

/* Quantidade da compra na Loja Cash (C2S 2567): o cliente manda a QTD da janela em SlotCount e reserva um slot
   livre do inventario por unidade em Slots[] (receptor sub_1408F5FCC soma esse total). Limite = tamanho de Slots[]. */
#define CASHSHOP_BUY_MAX_QUANTITY 100

/* QTD valida (1..100) ou -1. */
static inline Int32 CashShopBuyQuantity(UInt32 SlotCount) {
    if (SlotCount < 1 || SlotCount > CASHSHOP_BUY_MAX_QUANTITY) return -1;
    return (Int32)SlotCount;
}

/* Preco total = preco unitario x QTD (UInt32 x <= 100 sempre cabe em UInt64). */
static inline Bool CashShopBuyTotal(UInt32 UnitPrice, Int32 Quantity, UInt64* Total) {
    if (Quantity < 1 || Quantity > CASHSHOP_BUY_MAX_QUANTITY || !Total) return false;
    *Total = (UInt64)UnitPrice * (UInt64)Quantity;
    return true;
}

/* Limite de compras por conta (0 = sem limite): ja comprado + QTD nao pode passar do limite. */
static inline Bool CashShopBuyWithinLimit(UInt32 Limit, UInt32 Purchased, Int32 Quantity) {
    if (!Limit) return true;
    return (UInt64)Purchased + (UInt64)Quantity <= (UInt64)Limit;
}
