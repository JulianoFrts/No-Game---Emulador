#include "WorldSvr/ItemLotto.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Cubos tipo 34 (WorldSvr/ItemLotto.h). Dados falsos: 2865 = Cubo de Encantamento (Altissimo), tabela 337 x4 (opcoes 0/4/6/8),
 * 3244 = Lampada Ofuscante (tabela 376, material 3248 x4), 9 = nucleo empilhavel (99), 1 = nucleo comum. */
static struct _RTItemData cube4, lamp, stackable, single, material, broken, stack_cube;
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef runtime, Int32 id) {
    (void)runtime;
    switch (id & RUNTIME_ITEM_MASK_INDEX) {
    case 2865: return &cube4;
    case 3244: return &lamp;
    case 9: return &stackable;
    case 1: return &single;
    case 3248: return &material;
    case 4000: return &broken;
    case 2866: return &stack_cube;
    default: return NULL;
    }
}

static struct _RTItemSlot Slot(Int32 index, UInt32 id, UInt64 options) {
    struct _RTItemSlot s; memset(&s, 0, sizeof(s));
    s.Item.ID = id; s.ItemOptions = options; s.SlotIndex = (UInt16)index;
    return s;
}

int main(void) {
    int checks = 0;
    #define CHECK(x) do { ++checks; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return EXIT_FAILURE; } } while (0)
    cube4.ItemID = 2865; cube4.ItemType = RUNTIME_ITEM_TYPE_LOTTO;
    cube4.Options[0] = 337; cube4.Options[4] = 337; cube4.Options[6] = 337; cube4.Options[8] = 337;
    cube4.Options[1] = 7; cube4.Options[5] = 9; /* 2o valor do par: sem uso */
    lamp.ItemID = 3244; lamp.ItemType = RUNTIME_ITEM_TYPE_LOTTO;
    lamp.Options[0] = 376; lamp.Options[13] = 3248; lamp.Options[14] = 1; lamp.Options[15] = 4;
    broken.ItemID = 4000; broken.ItemType = RUNTIME_ITEM_TYPE_LOTTO; broken.Options[0] = 999;
    stackable.MaxStackSize = 99; single.MaxStackSize = 1; material.MaxStackSize = 99;

    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    RTCharacterRef character = calloc(1, sizeof(*character));
    assert(runtime && character);

    /* Tabela 352 (= 337 + 15): so o nucleo empilhavel tem chance; 391 (= 376 + 15): nucleo comum com duracao */
    ItemLottoReset();
    CHECK(ItemLottoAddItem(352, 1, 0, 0, 0, 0));
    CHECK(ItemLottoAddItem(352, 9, 0, 0, 0, 2147483647));
    CHECK(ItemLottoAddItem(391, 1, 0, 9, 0, 1000));
    CHECK(ItemLottoAddItem(1014, 77777, 0, 0, 0, 1000)); /* item que nao existe nos dados */
    CHECK(ItemLottoPoolCount() == 3 && ItemLottoItemCount() == 4);

    /* 1. Tabelas do item: opcoes 0/4/6/8/10, +15 */
    Int32 pools[ITEM_LOTTO_MAX_DRAWS];
    CHECK(ItemLottoPools(&cube4, pools, ITEM_LOTTO_MAX_DRAWS) == 4);
    CHECK(pools[0] == 352 && pools[1] == 352 && pools[2] == 352 && pools[3] == 352);

    /* 2. Sorteio pelo Rate: chance 0 nunca sai; empilhavel sem quantidade vira 1; duracao 9 = 1 dia (com data) */
    Int32 seed = 12345;
    for (Int32 i = 0; i < 200; i++) {
        struct _RTItemSlot out;
        CHECK(ItemLottoDraw(runtime, 352, &seed, &out));
        CHECK(out.Item.ID == 9 && out.ItemOptions == 1 && out.ItemDuration.Serial == 0);
    }
    struct _RTItemSlot timed;
    CHECK(ItemLottoDraw(runtime, 391, &seed, &timed) && timed.ItemDuration.DurationIndex == 9 && timed.ItemDuration.Year != 0);
    CHECK(!ItemLottoDraw(runtime, 500, &seed, &timed));

    /* 3. Abrir o Altissimo: o cubo some e os 4 itens vao para o inventario temporario (slots 640.. no pacote, como a extracao;
       1o teste no jogo com slots do inventario deixou a lista da janela "Usar Caixa Misteriosa" vazia) */
    struct _RTItemSlot s;
    s = Slot(5, 2865, 0); CHECK(RTInventorySetSlot(runtime, &character->InventoryInfo, &s));
    s = Slot(0, 1, 0); CHECK(RTInventorySetSlot(runtime, &character->InventoryInfo, &s));
    struct _RTItemSlot placed[ITEM_LOTTO_MAX_DRAWS];
    CHECK(ItemLottoOpen(runtime, character, 5, &seed, placed, ITEM_LOTTO_MAX_DRAWS) == 4);
    CHECK(placed[0].SlotIndex == 640 && placed[1].SlotIndex == 641 && placed[2].SlotIndex == 642 && placed[3].SlotIndex == 643);
    CHECK(character->InventoryInfo.Count == 1 && !RTInventoryGetSlot(runtime, &character->InventoryInfo, 5));
    CHECK(character->TemporaryInventoryInfo.Count == 4);
    RTItemSlotRef first = RTInventoryGetSlot(runtime, &character->TemporaryInventoryInfo, ITEM_LOTTO_TEMPORARY_FIRST);
    CHECK(first && first->Item.ID == 9 && first->ItemOptions == 1);
    CHECK(character->SyncMask & RUNTIME_CHARACTER_SYNC_INVENTORY);
    /* O cliente recolhe pela lista (origem 640 + indice) */
    CHECK(RTInventoryMoveSlot(runtime, &character->TemporaryInventoryInfo, &character->InventoryInfo, ITEM_LOTTO_TEMPORARY_FIRST, 5));
    CHECK(RTInventoryGetSlot(runtime, &character->InventoryInfo, 5)->Item.ID == 9 && character->TemporaryInventoryInfo.Count == 3);

    /* 4. Slot vazio, item que nao e cubo, tabela sem item conhecido: erro sem mexer no inventario */
    CHECK(ItemLottoOpen(runtime, character, 40, &seed, placed, ITEM_LOTTO_MAX_DRAWS) == ITEM_LOTTO_ERROR_INVALID);
    CHECK(ItemLottoOpen(runtime, character, 0, &seed, placed, ITEM_LOTTO_MAX_DRAWS) == ITEM_LOTTO_ERROR_INVALID);
    s = Slot(10, 4000, 0); CHECK(RTInventorySetSlot(runtime, &character->InventoryInfo, &s));
    CHECK(ItemLottoOpen(runtime, character, 10, &seed, placed, ITEM_LOTTO_MAX_DRAWS) == ITEM_LOTTO_ERROR_NO_POOL);
    CHECK(character->InventoryInfo.Count == 3 && RTInventoryGetSlot(runtime, &character->InventoryInfo, 10));
    CHECK(character->TemporaryInventoryInfo.Count == 3);

    /* 5. Material: sem as 4 unidades nao abre e nada muda; com uma pilha de 10 sobram 6 */
    s = Slot(20, 3244, 0); CHECK(RTInventorySetSlot(runtime, &character->InventoryInfo, &s));
    s = Slot(21, 3248, 3); CHECK(RTInventorySetSlot(runtime, &character->InventoryInfo, &s));
    CHECK(ItemLottoOpen(runtime, character, 20, &seed, placed, ITEM_LOTTO_MAX_DRAWS) == ITEM_LOTTO_ERROR_MATERIAL);
    CHECK(RTInventoryGetSlot(runtime, &character->InventoryInfo, 20) && RTInventoryGetSlot(runtime, &character->InventoryInfo, 21)->ItemOptions == 3);
    RTInventoryGetSlot(runtime, &character->InventoryInfo, 21)->ItemOptions = 10;
    CHECK(ItemLottoOpen(runtime, character, 20, &seed, placed, ITEM_LOTTO_MAX_DRAWS) == 1);
    /* indice 0 do temporario foi recolhido acima: o resultado ocupa o 1o livre (640) */
    CHECK(placed[0].SlotIndex == 640 && placed[0].Item.ID == 1 && RTInventoryGetSlot(runtime, &character->InventoryInfo, 21)->ItemOptions == 6);
    CHECK(!RTInventoryGetSlot(runtime, &character->InventoryInfo, 20));

    /* 6. Temporario sem espaco para os 4 itens (resultados nao recolhidos): erro e nada muda */
    memset(&character->InventoryInfo, 0, sizeof(character->InventoryInfo));
    memset(&character->TemporaryInventoryInfo, 0, sizeof(character->TemporaryInventoryInfo));
    s = Slot(7, 2865, 0); CHECK(RTInventorySetSlot(runtime, &character->InventoryInfo, &s));
    for (Int32 i = 0; i < ITEM_LOTTO_TEMPORARY_SLOT_COUNT; i++) {
        if (i == 5) continue;
        s = Slot(ITEM_LOTTO_TEMPORARY_FIRST + i, 1, 0); CHECK(RTInventorySetSlot(runtime, &character->TemporaryInventoryInfo, &s));
    }
    Int32 before = character->TemporaryInventoryInfo.Count;
    CHECK(ItemLottoOpen(runtime, character, 7, &seed, placed, ITEM_LOTTO_MAX_DRAWS) == ITEM_LOTTO_ERROR_NO_SPACE);
    CHECK(character->TemporaryInventoryInfo.Count == before && RTInventoryGetSlot(runtime, &character->InventoryInfo, 7)->Item.ID == 2865);

    /* 7. Caixa empilhavel (LOTTO_S): consome 1 por abertura e so limpa o slot na ultima */
    stack_cube.ItemID = 2866; stack_cube.ItemType = RUNTIME_ITEM_TYPE_LOTTO_S;
    stack_cube.MaxStackSize = 999; stack_cube.Options[0] = 376;
    memset(&character->InventoryInfo, 0, sizeof(character->InventoryInfo));
    memset(&character->TemporaryInventoryInfo, 0, sizeof(character->TemporaryInventoryInfo));
    s = Slot(15, 2866, 2); CHECK(RTInventorySetSlot(runtime, &character->InventoryInfo, &s));
    CHECK(ItemLottoOpen(runtime, character, 15, &seed, placed, ITEM_LOTTO_MAX_DRAWS) == 1);
    CHECK(RTInventoryGetSlot(runtime, &character->InventoryInfo, 15) && RTInventoryGetSlot(runtime, &character->InventoryInfo, 15)->ItemOptions == 1);
    /* Recolhe o 1o resultado temporario (slot 640) para liberar espaco */
    RTInventoryClearSlot(runtime, &character->TemporaryInventoryInfo, ITEM_LOTTO_TEMPORARY_FIRST);
    CHECK(ItemLottoOpen(runtime, character, 15, &seed, placed, ITEM_LOTTO_MAX_DRAWS) == 1);
    CHECK(!RTInventoryGetSlot(runtime, &character->InventoryInfo, 15));

    ItemLottoReset();
    free(character); free(runtime);
    printf("PASS item lotto (%d checks)\n", checks);
    return 0;
}
