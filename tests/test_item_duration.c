#include "RuntimeLib/Runtime.h"
#include "WorldSvr/ClientProtocol.h"
#include "WorldSvr/RemoteServices.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

_Static_assert(sizeof(C2S_DATA_EXPIRE_ITEM) == 21, "C2S 422 size");
_Static_assert(offsetof(C2S_DATA_EXPIRE_ITEM, Storage) == 18, "C2S 422 storage");
_Static_assert(sizeof(S2C_DATA_EXPIRE_ITEM) == 43, "S2C 422 size");
_Static_assert(offsetof(S2C_DATA_EXPIRE_ITEM, Result) == 6, "S2C 422 result");
_Static_assert(offsetof(C2S_DATA_MOVE_INVENTORY_ITEM, WarehouseCardSlot) == 30, "EP42 move card slot");
_Static_assert(offsetof(C2S_DATA_SWAP_INVENTORY_ITEM, WarehouseCardSlot) == 46, "EP42 swap card slot");
_Static_assert(offsetof(C2S_DATA_WAREHOUSE_CURRENCY_DEPOSIT, WarehouseCardSlot) == 14, "EP42 currency card slot");

static void TestRemoteCardInventoryDuration(void) {
    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    assert(runtime);
    struct _RTCharacterInventoryInfo inventory = {0};
    const Int32 ids[] = {943, 1275, 2335, 1542, 4080};
    runtime->ItemDataCount = sizeof(ids) / sizeof(ids[0]);
    for (Int32 index = 0; index < runtime->ItemDataCount; index++) {
        runtime->ItemData[index].ItemID = ids[index];
        runtime->ItemData[index].ItemType = index ? RUNTIME_ITEM_TYPE_REMOTE_SHOP2 : RUNTIME_ITEM_TYPE_REMOTE_SHOP;
        runtime->ItemData[index].Options[0] = index;
        struct _RTItemSlot card = { .Item.ID = ids[index], .SlotIndex = (UInt16)index };
        card.ItemDuration.Serial = RTItemDurationWord(12, 7);
        const UInt32 originalDuration = card.ItemDuration.Serial;
        assert(RTInventorySetSlot(runtime, &inventory, &card));
        const UInt32 expected = index == 4 ? originalDuration : RTItemDurationWord(31, 0);
        assert(card.ItemDuration.Serial == expected && inventory.Slots[index].ItemDuration.Serial == expected);
    }
    RTCharacterRef character = calloc(1, sizeof(*character));
    assert(character);
    character->ClientVersion = 681;
    character->InventoryInfo = inventory;
    assert(RemoteServiceInInventory(runtime, character, RT_REMOTE_SERVICE_SHOP));
    assert(RemoteServiceInInventory(runtime, character, RT_REMOTE_SERVICE_AGENT_SHOP));
    assert(WarehouseAccessAllows(runtime, character, WAREHOUSE_ACCESS_REMOTE_CARD, 2));
    assert(!WarehouseAccessAllows(runtime, character, WAREHOUSE_ACCESS_REMOTE_CARD, 3));
    assert(!WarehouseAccessAllows(runtime, character, WAREHOUSE_ACCESS_REMOTE_CARD, 512));
    assert(RTInventoryClearSlot(runtime, &character->InventoryInfo, 2));
    assert(!WarehouseAccessAllows(runtime, character, WAREHOUSE_ACCESS_REMOTE_CARD, 2));
    assert(WarehouseAccessAllows(runtime, character, 0, 0));
    free(character);
    free(runtime);
}

/* Item com validade em dias e tipo "permanente" (31) ou vazio (0) virava duracao contraditoria (permanente + data): pacotes da
 * Loja Cash com 6/8/9 dias (07/11, itens tipo 177 com 0xFF0A6D9A travaram o inventario). Agora usa o menor tipo que cobre os
 * dias (tabela de minutos do cliente: 9 = 1 dia ... 25 = 365 dias) e mantem a data exata. */
int main(void) {
    assert(RTItemDurationIndexForDays(1) == 9 && RTItemDurationIndexForDays(3) == 10 && RTItemDurationIndexForDays(5) == 11);
    assert(RTItemDurationIndexForDays(6) == 12 && RTItemDurationIndexForDays(7) == 12 && RTItemDurationIndexForDays(8) == 13);
    assert(RTItemDurationIndexForDays(9) == 13 && RTItemDurationIndexForDays(30) == 17 && RTItemDurationIndexForDays(365) == 25);
    assert(RTItemDurationIndexForDays(400) == 25 && RTItemDurationIndexForDays(0) == 31);

    RTItemDuration word;
    word.Serial = RTItemDurationWord(31, 6);
    assert(word.DurationIndex == 12 && word.Year != 0);           /* era 31 + data */
    word.Serial = RTItemDurationWord(0, 8);
    assert(word.DurationIndex == 13 && word.Year != 0);           /* evento: 0 + data */
    word.Serial = RTItemDurationWord(31, 0);
    assert(word.Serial == 0xF8000000u);                           /* permanente de verdade: sem data */
    word.Serial = RTItemDurationWord(12, 7);
    assert(word.DurationIndex == 12 && word.Year != 0);           /* ja correto: nao muda */

    /* Baú do Juliano, 07/11/2026 19:41 BRT = 22:41 UTC. */
    assert(!RTItemDurationIsExpired((RTItemDuration){.Serial = 0x75333d9au}, 1794091259));
    assert(RTItemDurationIsExpired((RTItemDuration){.Serial = 0x75333d9au}, 1794091260));
    assert(!RTItemDurationIsExpired((RTItemDuration){.Serial = 0xf8000000u}, 1794091260));
    assert(!RTItemDurationIsExpired((RTItemDuration){.Serial = 0x0000001fu}, 1794091260));
    assert(!RTItemDurationIsExpired((RTItemDuration){.Serial = 14u << 27}, 1794091260));
    assert(!RTItemDurationIsExpired((RTItemDuration){.Serial = 0x05333d9au}, 1794091260));

    TestRemoteCardInventoryDuration();
    printf("PASS item duration\n");
    return 0;
}
