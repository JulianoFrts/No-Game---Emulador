#pragma once
#include "ClientProtocol.h"
#include "ShopPricePoolData.h"
#include "RuntimeLib/Runtime.h"
#include "RuntimeLib/Inventory.h"

static inline Bool ShopPaymentIsStackable(RTItemDataRef data) {
    /* Alinhado ao cliente EP42 (0x140A1CED4): empilhavel somente quando ClientMaxStackSize >= 2
     * (evita tratar QUEST_N como 33556337 "Joia Brilhante de Nix" opt=2180 como pilha de 4 unidades). */
    return data && RTItemClientMaxStackSize(data) > 1;
}
static inline UInt64 ShopPaymentQuantity(RTItemDataRef data,RTItemSlotRef slot) {
    if (!ShopPaymentIsStackable(data)) return 1;
    UInt64 quantity=slot->ItemOptions & RTItemStackCountMask(data->ItemType);
    return MAX(1,quantity);
}
/* O cliente EP42 (0x1404DF054) aceita todos os 7 Sets de Nucleo (tipos 171/172/173) pagando 1:1 o nucleo avulso
 * correspondente: 33556512..33556516 -> 9/10/1/1214/33556422 (Aprimoramento Baixo..Extremo), 33556517 -> 33554733 (Caos),
 * 33556518 -> 33555961 (Divino). A equivalencia so vale quando a regra pede o nucleo avulso; pools 160..166 exigem o Set exato. */
#define SHOP_ITEM_UPGRADE_CORE_LOW          9U
#define SHOP_ITEM_UPGRADE_CORE_MEDIUM       10U
#define SHOP_ITEM_UPGRADE_CORE_HIGH         1U
#define SHOP_ITEM_UPGRADE_CORE_HIGHEST      1214U
#define SHOP_ITEM_UPGRADE_CORE_ULTIMATE     33556422U
#define SHOP_ITEM_CHAOS_CORE                33554733U
#define SHOP_ITEM_DIVINE_CORE               33555961U
#define SHOP_ITEM_UPGRADE_CORE_SET_LOW      33556512U
#define SHOP_ITEM_UPGRADE_CORE_SET_MEDIUM   33556513U
#define SHOP_ITEM_UPGRADE_CORE_SET_HIGH     33556514U
#define SHOP_ITEM_UPGRADE_CORE_SET_HIGHEST  33556515U
#define SHOP_ITEM_UPGRADE_CORE_SET_ULTIMATE 33556516U
#define SHOP_ITEM_CHAOS_CORE_SET            33556517U
#define SHOP_ITEM_DIVINE_CORE_SET           33556518U
static inline UInt32 ShopCoreSetEquivalent(UInt32 itemIndex) {
    switch (itemIndex) {
    case SHOP_ITEM_UPGRADE_CORE_SET_LOW:      return SHOP_ITEM_UPGRADE_CORE_LOW;
    case SHOP_ITEM_UPGRADE_CORE_SET_MEDIUM:   return SHOP_ITEM_UPGRADE_CORE_MEDIUM;
    case SHOP_ITEM_UPGRADE_CORE_SET_HIGH:     return SHOP_ITEM_UPGRADE_CORE_HIGH;
    case SHOP_ITEM_UPGRADE_CORE_SET_HIGHEST:  return SHOP_ITEM_UPGRADE_CORE_HIGHEST;
    case SHOP_ITEM_UPGRADE_CORE_SET_ULTIMATE: return SHOP_ITEM_UPGRADE_CORE_ULTIMATE;
    case SHOP_ITEM_CHAOS_CORE_SET:            return SHOP_ITEM_CHAOS_CORE;
    case SHOP_ITEM_DIVINE_CORE_SET:           return SHOP_ITEM_DIVINE_CORE;
    default:                                  return 0;
    }
}
static inline Bool ShopPaymentMatches(RTItemDataRef data,RTItemSlotRef slot,const struct _ShopPricePoolEntry* entry) {
    UInt32 slotIndex=slot->Item.ID & RUNTIME_ITEM_MASK_INDEX;
    UInt32 entryIndex=(UInt32)entry->ItemID & RUNTIME_ITEM_MASK_INDEX;
    Bool exactMatch=(slotIndex==entryIndex);
    if (!exactMatch && ShopCoreSetEquivalent(slotIndex)!=entryIndex) return false;
    /* Cliente EP42 (0x1404DF155): nucleo avulso 1/1214 com nivel de aprimoramento > 0 nao paga preco */
    if (exactMatch && (entryIndex==SHOP_ITEM_UPGRADE_CORE_HIGH || entryIndex==SHOP_ITEM_UPGRADE_CORE_HIGHEST) &&
        slot->Item.UpgradeLevel>0) return false;
    if (ShopPaymentIsStackable(data)) {
        /* Cliente EP42 (0x1404DF0DF / 0x1404DF16E): somente tipo 102 (Force Core Order Sheet) compara a opcao deslocada (+0x190).
         * Para os demais empilhaveis (incluindo QUEST_S tipo 18 como Copia Manchada 755 e Sets 171..173), vale o ItemID. */
        if (data->ItemType==RUNTIME_ITEM_TYPE_FORCE_CORE_ORDER_SHEET) {
            return RTQuestItemGetOptions(slot->ItemOptions)==entry->ItemOptions;
        }
        return true;
    }
    return slot->ItemOptions==entry->ItemOptions;
}

/* Price rows select inventory slots; they never define the price. Every
 * required pool entry must be paid exactly, multiplied by the purchase count.
 * Only the prepared copy changes after all checks succeed. */
static inline Bool ShopPrepareTokenPayment(RTRuntimeRef runtime,RTCharacterInventoryInfoRef inventory,Int32 pool,UInt32 copies,
    const S2C_DATA_ITEM_PRICE_INDEX* rows,UInt32 count,Int64 now,RTCharacterInventoryInfoRef output) {
    if (!runtime || !inventory || !output || output==inventory || inventory->Count>RUNTIME_INVENTORY_TOTAL_SIZE ||
        pool<=0 || !copies || copies>SERVER_CHARACTER_MAX_BUY_ITEM_COUNT || !rows || !count || count>522) return false;
    const struct _ShopPricePoolEntry* rules[32];UInt64 paid[32]={0};UInt32 ruleCount=0;
    for (UInt32 i=0;i<SHOP_PRICE_POOL_ENTRY_COUNT;i++) if (kShopPricePoolEntries[i].PoolIndex==pool) {
        if (ruleCount==32 || kShopPricePoolEntries[i].ItemCount<=0) return false;
        rules[ruleCount++]=&kShopPricePoolEntries[i];
    }
    if (!ruleCount) return false;
    for (UInt32 i=0;i<count;i++) {
        if (!rows[i].AmountItemPrice) continue;
        if (rows[i].SlotIndexItemPrice>=RUNTIME_INVENTORY_TOTAL_SIZE) return false;
        for (UInt32 j=0;j<i;j++) if (rows[j].AmountItemPrice && rows[j].SlotIndexItemPrice==rows[i].SlotIndexItemPrice) return false;
        RTItemSlotRef slot=RTInventoryGetSlot(runtime,inventory,(Int32)rows[i].SlotIndexItemPrice);
        if (!slot || RTItemDurationIsExpired(slot->ItemDuration,now)) return false;
        RTItemDataRef data=RTRuntimeGetItemDataByIndex(runtime,slot->Item.ID);
        if (!data || slot->ItemOptions>INT64_MAX || ShopPaymentQuantity(data,slot)<rows[i].AmountItemPrice) return false;
        Int32 matching=-1;
        for (UInt32 r=0;r<ruleCount;r++) if (ShopPaymentMatches(data,slot,rules[r])) {
            if (matching>=0) return false;matching=(Int32)r;
        }
        if (matching<0) return false;
        paid[matching]+=rows[i].AmountItemPrice;
    }
    for (UInt32 r=0;r<ruleCount;r++) if (paid[r]!=(UInt64)(UInt32)rules[r]->ItemCount*copies) return false;
    struct _RTCharacterInventoryInfo prepared=*inventory;
    for (UInt32 i=0;i<count;i++) if (rows[i].AmountItemPrice) {
        RTItemSlotRef slot=RTInventoryGetSlot(runtime,&prepared,(Int32)rows[i].SlotIndexItemPrice);
        RTItemDataRef data=RTRuntimeGetItemDataByIndex(runtime,slot->Item.ID);
        UInt64 remaining=ShopPaymentQuantity(data,slot)-rows[i].AmountItemPrice;
        if (!remaining) {
            RTInventoryClearSlot(runtime,&prepared,(Int32)rows[i].SlotIndexItemPrice);
            memset(&prepared.Slots[prepared.Count],0,sizeof prepared.Slots[0]);
        } else slot->ItemOptions=(slot->ItemOptions & ~RTItemStackCountMask(data->ItemType)) | remaining;
    }
    *output=prepared;return true;
}
