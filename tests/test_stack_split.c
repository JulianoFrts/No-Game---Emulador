#include "WorldSvr/StackSplit.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Pilhas acima do limite do cliente (criadas pela antiga regra de 999) sao divididas em varias pilhas dentro do limite,
 * em slots livres, antes de o servidor mandar o inventario (entrada no mundo) ou o Bau (abertura) ao cliente. */
static struct _RTItemData potion, quest, gear, chaos, elixir;
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef runtime, Int32 id) {
    (void)runtime;
    if (id == 33560916) return &elixir;
    return id == 10 ? &potion : id == 20 ? &quest : id == 30 ? &gear : id == 40 ? &chaos : NULL;
}

static struct _RTItemSlot Item(UInt32 id, UInt16 slot, UInt64 count) {
    struct _RTItemSlot v = { 0 };
    v.Item.ID = id; v.SlotIndex = slot; v.ItemOptions = count; v.ItemDuration.Serial = 77;
    return v;
}
static RTItemSlotRef At(struct _RTItemSlot* slots, UInt32 count, UInt16 slot) {
    for (UInt32 i = 0; i < count; i++) if (slots[i].SlotIndex == slot) return &slots[i];
    return NULL;
}

int main(void) {
    potion.MaxStackSize = 50; potion.ItemType = 0;
    quest.MaxStackSize = 127; quest.ItemType = RUNTIME_ITEM_TYPE_QUEST_S;
    gear.MaxStackSize = 1;
    chaos.MaxStackSize = 0; chaos.ItemType = RUNTIME_ITEM_TYPE_CHAOS_CORE;
    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    static struct _RTItemSlot slots[1024];

    /* 1. Pocao x120 (limite 50) no slot 3 => 50 no slot 3, 50 e 20 nos primeiros slots livres (0 e 2); o resto intocado */
    UInt32 count = 4;
    slots[0] = Item(10, 3, 120);
    slots[1] = Item(30, 1, 0);
    slots[2] = Item(20, 5, 387329);   /* item de missao: a quantidade e codificada de outro jeito, nunca dividir */
    slots[3] = Item(10, 6, 40);       /* dentro do limite */
    Int32 created = StackSplitOversized(runtime, slots, &count, 1024, 64);
    assert(created == 2 && count == 6);
    assert(At(slots, count, 3)->ItemOptions == 50);
    assert(At(slots, count, 0)->ItemOptions == 50 && At(slots, count, 0)->Item.ID == 10 && At(slots, count, 0)->ItemDuration.Serial == 77);
    assert(At(slots, count, 2)->ItemOptions == 20);
    assert(At(slots, count, 5)->ItemOptions == 387329 && At(slots, count, 6)->ItemOptions == 40);
    for (UInt32 i = 1; i < count; i++) assert(slots[i - 1].SlotIndex < slots[i].SlotIndex);   /* lista ordenada por slot */

    /* 2. Sem slot livre suficiente: divide o que der e o resto fica na pilha original (nada se perde) */
    count = 2;
    slots[0] = Item(10, 0, 130);
    slots[1] = Item(30, 1, 0);
    created = StackSplitOversized(runtime, slots, &count, 1024, 3);   /* so o slot 2 esta livre (limite 3) */
    assert(created == 1 && count == 3);
    assert(At(slots, count, 2)->ItemOptions == 50);
    assert(At(slots, count, 0)->ItemOptions == 80);                 /* 130 - 50; sem lugar para o resto */

    /* 3. Nada acima do limite: nao muda nada */
    count = 1;
    slots[0] = Item(10, 4, 50);
    assert(StackSplitOversized(runtime, slots, &count, 1024, 64) == 0 && count == 1 && slots[0].ItemOptions == 50);

    /* 4. Pacote de 500 do NPC / Cashshop com limite 999: NAO divide */
    potion.MaxStackSize = 999;
    count = 1;
    slots[0] = Item(10, 0, 500);
    assert(StackSplitOversized(runtime, slots, &count, 1024, 64) == 0 && count == 1 && slots[0].ItemOptions == 500);

    /* 5. Pilha de 1200 com limite 999: divide em 999 e 201 */
    count = 1;
    slots[0] = Item(10, 0, 1200);
    created = StackSplitOversized(runtime, slots, &count, 1024, 64);
    assert(created == 1 && count == 2);
    assert(At(slots, count, 0)->ItemOptions == 999);
    assert(At(slots, count, 1)->ItemOptions == 201);

    /* 6. Nucleo do Caos antigo (empilhado, Options = quantidade): vira um por slot com Options 0 */
    count = 2;
    slots[0] = Item(40, 0, 3);
    slots[1] = Item(40, 1, 1);
    created = StackSplitOversized(runtime, slots, &count, 1024, 64);
    assert(created == 2 && count == 4);
    for (UInt32 i = 0; i < count; i++) assert(slots[i].Item.ID == 40 && slots[i].ItemOptions == 0 && slots[i].SlotIndex == i);

    elixir.MaxStackSize = 999;
    elixir.ItemType = RUNTIME_ITEM_TYPE_POTION_STACKABLE;
    count = 3;
    slots[0] = Item(33560916, 0, 32768000001ULL);
    slots[1] = Item(33560916, 1, 65536000001ULL);
    slots[2] = Item(33560916, 2, 131072000001ULL);
    assert(StackSplitOversized(runtime, slots, &count, 1024, 64) == 0 && count == 3);
    assert(slots[0].ItemOptions == 32768000001ULL);
    assert(slots[1].ItemOptions == 65536000001ULL);
    assert(slots[2].ItemOptions == 131072000001ULL);

    count = 1;
    slots[0] = Item(33560916, 0, 65536000000ULL | 1200);
    assert(StackSplitOversized(runtime, slots, &count, 1024, 64) == 1 && count == 2);
    assert(slots[0].ItemOptions == (65536000000ULL | 999));
    assert(slots[1].ItemOptions == (65536000000ULL | 201));

    struct _RTItemSlot source = Item(33560916, 0, 65536000000ULL | 3);
    struct _RTItemSlot target = Item(33560916, 1, 32768000000ULL | 998);
    assert(!RTItemMergeStackOptions(&elixir, &source, &target));
    assert(target.ItemOptions == (32768000000ULL | 998));
    target.ItemOptions = 65536000000ULL | 998;
    assert(RTItemMergeStackOptions(&elixir, &source, &target));
    assert(source.ItemOptions == (65536000000ULL | 2));
    assert(target.ItemOptions == (65536000000ULL | 999));

    printf("PASS stack split\n");
    return 0;
}
