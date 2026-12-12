#include "WorldSvr/ItemExtraction.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Dados de item falsos: 20 = equipamento, 2702 = material empilhavel (99), 2703 = material nao empilhavel. */
static struct _RTItemData equipment, stackable, single;
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef runtime, Int32 id) {
    (void)runtime;
    switch (id & RUNTIME_ITEM_MASK_INDEX) {
    case 20: return &equipment;
    case 2702: return &stackable;
    case 2703: return &single;
    default: return NULL;
    }
}

static RTDataDestroyItemRef AddRule(RTRuntimeRef r, UInt32 item, Int32 minE, Int32 maxE, Int32 slot, Int32 epic, Int32 pool) {
    RTDataDestroyItemRef d = &r->Context->DestroyItemList[r->Context->DestroyItemCount++];
    memset(d, 0, sizeof(*d));
    d->ItemIndex = item; d->MinEnchantLevel = minE; d->MaxEnchantLevel = maxE; d->Slot = slot; d->Epic = epic;
    d->EpicLevel[0] = -1; d->EpicOption[0] = -1; d->AccountBind = -1; d->CharacterBind = -1; d->PoolID = pool;
    return d;
}

static void AddPool(RTRuntimeRef r, Int32 pool, UInt64 kind, Int32 minC, Int32 maxC) {
    RTDataDestroyItemPoolRef p = NULL;
    for (Int32 i = 0; i < r->Context->DestroyItemPoolCount; i++)
        if (r->Context->DestroyItemPoolList[i].PoolID == pool) p = &r->Context->DestroyItemPoolList[i];
    if (!p) { p = &r->Context->DestroyItemPoolList[r->Context->DestroyItemPoolCount++]; memset(p, 0, sizeof(*p)); p->PoolID = pool; }
    RTDataDestroyItemPoolResultRef res = &p->DestroyItemPoolResultList[p->DestroyItemPoolResultCount++];
    res->ItemKind = kind; res->MinCount = minC; res->MaxCount = maxC;
}

static struct _RTItemSlot Equip(Int32 slotIndex, Int32 upgrade, UInt64 options) {
    struct _RTItemSlot s; memset(&s, 0, sizeof(s));
    s.Item.ID = 20; s.Item.UpgradeLevel = upgrade; s.ItemOptions = options; s.SlotIndex = slotIndex;
    return s;
}

#define SLOTS(n) ((UInt64)(n) << 28)
#define EPIC(option, level) ((UInt64)(option) | ((UInt64)(level) << 5))

Bool RTRuntimeDataContextLoadArchive(RTRuntimeDataContextRef context,Archive* archive);

int main(int argc,char** argv) {
    if (argc==2) {
        Archive archive;ArchiveLoadEmpty(&archive);
        RTRuntimeDataContextRef context=RTRuntimeDataContextCreate();
        assert(ArchiveLoadFromFile(&archive,argv[1],true));
        assert(RTRuntimeDataContextLoadArchive(context,&archive));
        assert(context->DestroyItemCount==18070 && context->DestroyItemPoolCount==307);
        RTDataDestroyItemPoolRef pool=RTRuntimeDataDestroyItemPoolGet(context,119);
        assert(pool && pool->DestroyItemPoolResultCount==1);
        assert(pool->DestroyItemPoolResultList[0].ItemKind==(RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER|33557335));
        assert(pool->DestroyItemPoolResultList[0].MinCount==1 && pool->DestroyItemPoolResultList[0].MaxCount==1);
        ArchiveUnload(&archive);RTRuntimeDataContextDestroy(context);
        puts("real EP42 extraction catalog: 18070 rules, 307 pools, 64-bit luminous fragment serial: OK");return 0;
    }
    int checks = 0;
    #define CHECK(x) do { ++checks; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return EXIT_FAILURE; } } while (0)
    stackable.MaxStackSize = 99; single.MaxStackSize = 1; equipment.MaxStackSize = 1;

    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    runtime->Context = calloc(1, sizeof(*runtime->Context));
    assert(runtime && runtime->Context);

    /* Regras do item 20 (como nos dados reais): com slot -> pool 2; sem epica, +0 -> pool 19;
       com epica nivel 1..3 e opcao 1,2 -> pool 30; +1..+20 qualquer -> pool 41 */
    RTDataDestroyItemRef withSlot = AddRule(runtime, 20, 0, 3, 1, -1, 2);
    RTDataDestroyItemRef noEpic = AddRule(runtime, 20, 0, 0, -1, 0, 19);
    RTDataDestroyItemRef epic = AddRule(runtime, 20, 0, 20, -1, 1, 30);
    epic->EpicLevel[0] = 1; epic->EpicLevel[1] = 2; epic->EpicLevel[2] = 3;
    epic->EpicOption[0] = 1; epic->EpicOption[1] = 2;
    AddRule(runtime, 20, 1, 20, -1, -1, 41);
    AddPool(runtime, 2, 2703, 1, 1);
    AddPool(runtime, 19, 2702, 3, 3);
    AddPool(runtime, 19, 2703, 1, 1);
    AddPool(runtime, 30, 2702, 2, 2);
    AddPool(runtime, 41, 2702, 0, 0); /* pode render zero */

    /* 1. Casamento por regra */
    struct _RTItemSlot plain = Equip(0, 0, 0);
    struct _RTItemSlot slotted = Equip(0, 2, SLOTS(1));
    struct _RTItemSlot epicItem = Equip(0, 0, EPIC(2, 3));
    struct _RTItemSlot epicOther = Equip(0, 0, EPIC(5, 3));
    CHECK(!ItemExtractionRuleMatches(withSlot, &plain));     /* sem slot */
    CHECK(ItemExtractionRuleMatches(withSlot, &slotted));    /* 1 slot, +2 dentro de 0..3 */
    CHECK(ItemExtractionRuleMatches(noEpic, &plain));
    CHECK(!ItemExtractionRuleMatches(noEpic, &epicItem));    /* tem epica */
    CHECK(!ItemExtractionRuleMatches(noEpic, &slotted));     /* +2 fora de 0..0 */
    CHECK(ItemExtractionRuleMatches(epic, &epicItem));       /* opcao 2, nivel 3 nas listas */
    CHECK(!ItemExtractionRuleMatches(epic, &epicOther));     /* opcao 5 fora da lista */
    CHECK(!ItemExtractionRuleMatches(epic, &plain));         /* sem epica */
    struct _RTItemSlot bound = plain; bound.Item.ID |= RUNTIME_ITEM_MASK_CHARACTER_BINDING;
    CHECK(ItemExtractionRuleMatches(noEpic, &bound));        /* regra sem exigencia de vinculo: indice mascarado */

    /* 2. Rolagem: soma TODAS as regras que casam, agregada por tipo */
    ItemExtractionResult results[8];
    Int32 seed = 1;
    Int32 kinds = ItemExtractionRoll(runtime, &plain, &seed, results, 8);   /* so pool 19: 2702 x3 + 2703 x1 */
    CHECK(kinds == 2);
    Int32 c2702 = 0, c2703 = 0;
    for (Int32 i = 0; i < kinds; i++) { if (results[i].ItemKind == 2702) c2702 += results[i].Count; if (results[i].ItemKind == 2703) c2703 += results[i].Count; }
    CHECK(c2702 == 3 && c2703 == 1);
    kinds = ItemExtractionRoll(runtime, &slotted, &seed, results, 8);       /* pools 2 (2703) e 41 (0) */
    CHECK(kinds == 1 && results[0].ItemKind == 2703 && results[0].Count == 1);
    struct _RTItemSlot unknown = plain; unknown.Item.ID = 999;
    CHECK(ItemExtractionRoll(runtime, &unknown, &seed, results, 8) == -1); /* sem regra */
    CHECK(!ItemExtractionIsExtractable(runtime, &unknown) && ItemExtractionIsExtractable(runtime, &plain));

    /* 3. Slots: pilha por MaxStackSize, um slot por unidade senao */
    ItemExtractionResult mix[2] = { {2702, 150}, {2703, 2} };
    struct _RTItemSlot built[8];
    Int32 n = ItemExtractionBuildSlots(runtime, mix, 2, built, 8);
    CHECK(n == 4);
    CHECK(built[0].Item.ID == 2702 && built[0].ItemOptions == 99 && built[1].ItemOptions == 51);
    CHECK(built[2].Item.ID == 2703 && built[2].ItemOptions == 0 && built[3].Item.ID == 2703);
    CHECK(ItemExtractionBuildSlots(runtime, mix, 2, built, 3) == -1);     /* nao cabe */

    /* 4. Slot livre: acha o buraco ANTES do 1o item e respeita o limite */
    RTCharacterRef character = calloc(1, sizeof(*character));
    assert(character);
    struct _RTItemSlot a = Equip(5, 0, 0), b = Equip(6, 0, 0);
    RTInventorySetSlot(runtime, &character->InventoryInfo, &a);
    RTInventorySetSlot(runtime, &character->InventoryInfo, &b);
    CHECK(ItemExtractionFreeSlot(&character->InventoryInfo, ITEM_EXTRACTION_SLOT_LIMIT) == 0);
    CHECK(ItemExtractionFreeSlot(&character->InventoryInfo, 0) == -1);

    /* 5. Aplicar: remove a origem (slot 5), coloca 2702 x3 (pilha) e 2703 x1, marca sincronizacao */
    struct _RTItemSlot placed[8];
    seed = 7;
    n = ItemExtractionApply(runtime, character, 5, &seed, placed, 8);
    CHECK(n == 2);
    CHECK(RTInventoryGetSlot(runtime, &character->InventoryInfo, 6) != NULL);   /* outro item intacto */
    CHECK(RTInventoryGetSlot(runtime, &character->InventoryInfo, 5) == NULL);   /* origem removida */
    const Int32 base = ITEM_EXTRACTION_RESULT_SLOT_FIRST - RUNTIME_INVENTORY_TOTAL_SIZE;
    RTItemSlotRef s0 = RTInventoryGetSlot(runtime, &character->TemporaryInventoryInfo, base);
    CHECK(s0 && (s0->Item.ID & RUNTIME_ITEM_MASK_INDEX) == placed[0].Item.ID);
    CHECK(placed[0].Item.ID == 2702 && placed[0].ItemOptions == 3 && placed[1].Item.ID == 2703);
    /* area de resultado do protocolo (oficial): 640, 641 */
    CHECK(placed[0].SlotIndex == ITEM_EXTRACTION_RESULT_SLOT_FIRST && placed[1].SlotIndex == ITEM_EXTRACTION_RESULT_SLOT_FIRST + 1);
    CHECK(character->InventoryInfo.Count == 1 && character->TemporaryInventoryInfo.Count == 2);
    CHECK(character->SyncMask & RUNTIME_CHARACTER_SYNC_INVENTORY);

    /* 6. Sem regra ou slot vazio: -1 e nada muda */
    RTCharacterRef c2 = calloc(1, sizeof(*c2));
    struct _RTItemSlot u = Equip(3, 0, 0); u.Item.ID = 2703; /* material: sem regra */
    RTInventorySetSlot(runtime, &c2->InventoryInfo, &u);
    struct _RTCharacterInventoryInfo before = c2->InventoryInfo;
    CHECK(ItemExtractionApply(runtime, c2, 3, &seed, placed, 8) == -1);
    CHECK(ItemExtractionApply(runtime, c2, 40, &seed, placed, 8) == -1);
    CHECK(memcmp(&before, &c2->InventoryInfo, sizeof(before)) == 0 && !(c2->SyncMask & RUNTIME_CHARACTER_SYNC_INVENTORY));

    /* 7. Area de resultado com 9 dos 10 slots ocupados (resultado precisa de 2): -1 e nada muda */
    RTCharacterRef full = calloc(1, sizeof(*full));
    struct _RTItemSlot fsrc = Equip(0, 0, 0); /* +0 sem epica -> pool 19 = 2 slots */
    RTInventorySetSlot(runtime, &full->InventoryInfo, &fsrc);
    for (Int32 i = 0; i < ITEM_EXTRACTION_RESULT_SLOT_COUNT - 1; i++) {
        struct _RTItemSlot f = Equip(base + i, 5, 0);
        RTInventorySetSlot(runtime, &full->TemporaryInventoryInfo, &f);
    }
    before = full->InventoryInfo;
    struct _RTCharacterInventoryInfo tempBefore = full->TemporaryInventoryInfo;
    CHECK(ItemExtractionApply(runtime, full, 0, &seed, placed, 8) == -1);
    CHECK(memcmp(&before, &full->InventoryInfo, sizeof(before)) == 0 && !(full->SyncMask & RUNTIME_CHARACTER_SYNC_INVENTORY));
    CHECK(memcmp(&tempBefore, &full->TemporaryInventoryInfo, sizeof(tempBefore)) == 0);

    /* 8. Coleta: so troca se couber em UM slot e o item for "limpo" */
    struct _RTItemSlot out;
    struct _RTItemSlot onlySlot = Equip(0, 0, 0);   /* +0 limpo: pool 19 = 2 tipos -> nao cabe em 1 slot */
    CHECK(!ItemExtractionForLoot(runtime, &onlySlot, &seed, &out));
    runtime->Context->DestroyItemCount = 0;
    AddRule(runtime, 20, 0, 0, -1, 0, 30);           /* pool 30: 2702 x2 (pilha) */
    CHECK(ItemExtractionForLoot(runtime, &onlySlot, &seed, &out));
    CHECK(out.Item.ID == 2702 && out.ItemOptions == 2);
    struct _RTItemSlot dirty = onlySlot; dirty.Item.UpgradeLevel = 1;
    CHECK(!ItemExtractionForLoot(runtime, &dirty, &seed, &out));                /* aprimorado */
    dirty = onlySlot; dirty.ItemOptions = SLOTS(1);
    CHECK(!ItemExtractionForLoot(runtime, &dirty, &seed, &out));                /* com slot/opcao */
    dirty = onlySlot; dirty.Item.ID |= RUNTIME_ITEM_MASK_ACCOUNT_BINDING;
    CHECK(!ItemExtractionForLoot(runtime, &dirty, &seed, &out));                /* vinculado */
    dirty = onlySlot; dirty.Item.ExtremeLevel = 1;
    CHECK(!ItemExtractionForLoot(runtime, &dirty, &seed, &out));                /* extremo */
    dirty = onlySlot; dirty.Item.DivineLevel = 1;
    CHECK(!ItemExtractionForLoot(runtime, &dirty, &seed, &out));                /* divino */

    /* EP42 luminous results carry the no-account-transfer bit at 46. */
    runtime->Context->DestroyItemCount=0;AddRule(runtime,20,0,0,-1,0,900);
    AddPool(runtime,900,RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER|2702,1,1);
    CHECK(ItemExtractionRoll(runtime,&onlySlot,&seed,results,8)==1);
    CHECK(results[0].ItemKind==(RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER|2702));
    CHECK(ItemExtractionBuildSlots(runtime,results,1,&out,1)==1);
    CHECK(out.Item.Serial==(RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER|2702));

    /* ItemExtractionBuildSlots respects ClientMaxStackSize even when server MaxStackSize is boosted */
    single.ClientMaxStackSize = 1;
    single.MaxStackSize = 999;
    ItemExtractionResult singleMix[1] = { {2703, 2} };
    CHECK(ItemExtractionBuildSlots(runtime, singleMix, 1, built, 8) == 2);
    CHECK(built[0].Item.ID == 2703 && built[0].ItemOptions == 0);
    CHECK(built[1].Item.ID == 2703 && built[1].ItemOptions == 0);
    single.ClientMaxStackSize = 0;
    single.MaxStackSize = 1;

    printf("PASS %d item extraction checks\n", checks);
    free(full); free(c2); free(character); free(runtime->Context); free(runtime);
    return EXIT_SUCCESS;
}
