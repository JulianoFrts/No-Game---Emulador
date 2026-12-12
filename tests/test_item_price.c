#include "WorldSvr/ItemPrice.h"
#include "WorldSvr/ClientProtocol.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>

/* Precos do tooltip conferidos no oficial (21/11/2026) e o S2C 464 de 416 bytes da captura 20261121-115808 */
int main(void) {
    assert(sizeof(S2C_DATA_GET_SERVER_ENVIRONMENT) == 416);
    assert(offsetof(S2C_DATA_GET_SERVER_ENVIRONMENT, ItemPriceDiscount) == 412);
    assert(offsetof(S2C_DATA_GET_SERVER_ENVIRONMENT, Unknown411) == 411);

    /* Quimono de Paladio (MN) +3: base 109.350, 2/3 slots (opcoes com os 4 bits altos = 2) -> 74.844 */
    UInt64 Quimono = 33557106ULL | (3ULL << 13);
    assert(ItemPriceEquipment(109350, Quimono, 0x20000000ULL) == 74844);
    /* Sapatilha de Mithril (MN) +1: base 43.740 -> 19.051 */
    UInt64 Sapatilha = 33557100ULL | (1ULL << 13);
    assert(ItemPriceEquipment(43740, Sapatilha, 0x20000000ULL) == 19051);
    /* Armadura de Paladio do Artesao (GA) +0, 1 slot extra: 109.350 * (1 + 1/45) * 0,4 */
    assert(ItemPriceEquipment(109350, 33556021ULL, 0x100000A2ULL) == 44712);

    struct _RTItemData Potion = { .ItemType = 1, .BuyPrice = 10, .MaxStackSize = 127 };
    assert(ItemPriceSell(&Potion, 1, 0, 50) == 500);
    struct _RTItemData Suit = { .ItemType = 8, .BuyPrice = 109350, .MaxStackSize = 0 };
    assert(ItemPriceSell(&Suit, Quimono, 0x20000000ULL, 1) == 74844);
    puts("item_price ok");
    return 0;
}
