#include "WorldSvr/TemporaryInventory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Inventario temporario salvo (characters.temporary_inventory_data): no login os itens voltam para os slots livres das abas
 * liberadas; o que nao cabe (ou item sem dados) continua salvo no temporario. */
static struct _RTItemData known;
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef runtime, Int32 id) {
    (void)runtime;
    return (id & RUNTIME_ITEM_MASK_INDEX) == 999 ? NULL : &known;
}

static struct _RTItemSlot Slot(Int32 index, UInt32 id) {
    struct _RTItemSlot s; memset(&s, 0, sizeof(s));
    s.Item.ID = id; s.SlotIndex = (UInt16)index;
    return s;
}

int main(void) {
    int checks = 0;
    #define CHECK(x) do { ++checks; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return EXIT_FAILURE; } } while (0)
    known.MaxStackSize = 1;
    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    static struct _RTCharacterInventoryInfo inventory, temporary;
    struct _RTItemSlot s;

    /* 1. Tres resultados de cubo salvos (temporario 128..130 = slots 640..642 do cliente); inventario com 0 e 2 ocupados */
    s = Slot(0, 1); CHECK(RTInventorySetSlot(runtime, &inventory, &s));
    s = Slot(2, 1); CHECK(RTInventorySetSlot(runtime, &inventory, &s));
    s = Slot(128, 1214); CHECK(RTInventorySetSlot(runtime, &temporary, &s));
    s = Slot(129, 1); CHECK(RTInventorySetSlot(runtime, &temporary, &s));
    s = Slot(130, 9); CHECK(RTInventorySetSlot(runtime, &temporary, &s));
    CHECK(TemporaryInventoryRestore(runtime, &inventory, &temporary, 128) == 3);
    CHECK(temporary.Count == 0 && inventory.Count == 5);
    CHECK(RTInventoryGetSlot(runtime, &inventory, 1)->Item.ID == 1214);
    CHECK(RTInventoryGetSlot(runtime, &inventory, 3)->Item.ID == 1 && RTInventoryGetSlot(runtime, &inventory, 4)->Item.ID == 9);

    /* 2. So cabe um: o outro continua salvo no temporario */
    memset(&inventory, 0, sizeof(inventory));
    memset(&temporary, 0, sizeof(temporary));
    for (Int32 i = 0; i < 4; i++) { if (i == 2) continue; s = Slot(i, 1); CHECK(RTInventorySetSlot(runtime, &inventory, &s)); }
    s = Slot(128, 5); CHECK(RTInventorySetSlot(runtime, &temporary, &s));
    s = Slot(131, 6); CHECK(RTInventorySetSlot(runtime, &temporary, &s));
    CHECK(TemporaryInventoryRestore(runtime, &inventory, &temporary, 4) == 1);
    CHECK(RTInventoryGetSlot(runtime, &inventory, 2)->Item.ID == 5);
    CHECK(temporary.Count == 1 && RTInventoryGetSlot(runtime, &temporary, 131)->Item.ID == 6);

    /* 3. Item sem dados (fora do item.enc) nao some: fica no temporario e os seguintes voltam */
    memset(&inventory, 0, sizeof(inventory));
    memset(&temporary, 0, sizeof(temporary));
    temporary.Count = 2;
    temporary.Slots[0] = Slot(128, 999);
    temporary.Slots[1] = Slot(129, 8);
    CHECK(TemporaryInventoryRestore(runtime, &inventory, &temporary, 128) == 1);
    CHECK(temporary.Count == 1 && temporary.Slots[0].Item.ID == 999);
    CHECK(RTInventoryGetSlot(runtime, &inventory, 0)->Item.ID == 8);

    /* 4. Bloco invalido (Count alem do vetor) e descartado sem ler fora */
    memset(&temporary, 0, sizeof(temporary));
    temporary.Count = RUNTIME_INVENTORY_TOTAL_SIZE + 5;
    CHECK(TemporaryInventoryRestore(runtime, &inventory, &temporary, 128) == 0 && temporary.Count == 0);

    free(runtime);
    printf("PASS temporary inventory (%d checks)\n", checks);
    return 0;
}
