#include "WorldSvr/CashShopQuantity.h"
#include <assert.h>
#include <stdio.h>

/* C2S 2567 CASHSHOP_BUY: a QTD da janela chega em SlotCount (log 20261107 00:48: QTD 11/18/1 => slots=11/18/1;
   o cliente reserva um slot livre do inventario por unidade, receptor sub_1408F5FCC). */
int main(void) {
    assert(CashShopBuyQuantity(1) == 1);
    assert(CashShopBuyQuantity(11) == 11);
    assert(CashShopBuyQuantity(18) == 18);
    assert(CashShopBuyQuantity(CASHSHOP_BUY_MAX_QUANTITY) == CASHSHOP_BUY_MAX_QUANTITY);
    assert(CashShopBuyQuantity(0) == -1);                                   /* pedido invalido */
    assert(CashShopBuyQuantity(CASHSHOP_BUY_MAX_QUANTITY + 1) == -1);       /* alem do array Slots[100] */

    UInt64 total = 0;
    assert(CashShopBuyTotal(1, 31, &total) && total == 31);                 /* Gema Arcana x 31 da janela */
    assert(CashShopBuyTotal(160, 18, &total) && total == 2880);
    assert(CashShopBuyTotal(0, 50, &total) && total == 0);                  /* item gratis */
    assert(CashShopBuyTotal(0xFFFFFFFFu, 100, &total) && total == 0xFFFFFFFFull * 100);
    assert(!CashShopBuyTotal(10, -1, &total));

    /* limite por conta: ja comprou 3 de 5 => cabem 2, nao 3 */
    assert(CashShopBuyWithinLimit(5, 3, 2));
    assert(!CashShopBuyWithinLimit(5, 3, 3));
    assert(CashShopBuyWithinLimit(0, 999, 100));                            /* 0 = sem limite */

    printf("PASS cashshop quantity\n");
    return 0;
}
