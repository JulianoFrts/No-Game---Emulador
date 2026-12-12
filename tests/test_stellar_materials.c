#include "WorldSvr/ShopPayment.h"
#include <assert.h>
#include <stdio.h>

static struct _RTItemData material={.ItemType=RUNTIME_ITEM_TYPE_UPGRADE_CORE,.MaxStackSize=9999};
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef rt,Int32 id) {
    return (id&RUNTIME_ITEM_MASK_INDEX)==33557335 ? &material : NULL;
}
int main(void) {
    RTRuntimeRef rt=calloc(1,sizeof(*rt));
    struct _RTCharacterInventoryInfo inventory={.Count=2},next={0};
    inventory.Slots[0]=(struct _RTItemSlot){.Item.Serial=RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER|33557335,.ItemOptions=600,.SlotIndex=9};
    inventory.Slots[1]=(struct _RTItemSlot){.Item.ID=33557335,.ItemOptions=600,.SlotIndex=10};
    S2C_DATA_ITEM_PRICE_INDEX payments[2]={{.SlotIndexItemPrice=9,.AmountItemPrice=600},{.SlotIndexItemPrice=10,.AmountItemPrice=400}};
    /* Existing shop pool 179: 1000 luminous fragments per Selena purchase. */
    assert(!ShopPrepareTokenPayment(rt,&inventory,179,1,NULL,0,0,&next));
    assert(ShopPrepareTokenPayment(rt,&inventory,179,1,payments,2,0,&next));
    assert(next.Count==1 && next.Slots[0].SlotIndex==10 && next.Slots[0].ItemOptions==200);
    assert(inventory.Count==2 && inventory.Slots[0].ItemOptions==600);
    assert(!ShopPrepareTokenPayment(rt,&inventory,179,2,payments,2,0,&next)); /* copies multiply cost */
    payments[1].AmountItemPrice=399;assert(!ShopPrepareTokenPayment(rt,&inventory,179,1,payments,2,0,&next));
    payments[1].AmountItemPrice=401;assert(!ShopPrepareTokenPayment(rt,&inventory,179,1,payments,2,0,&next));
    payments[1].AmountItemPrice=400;payments[1].SlotIndexItemPrice=9;
    assert(!ShopPrepareTokenPayment(rt,&inventory,179,1,payments,2,0,&next));
    payments[1].SlotIndexItemPrice=10;inventory.Slots[1].Item.ID=2702;
    assert(!ShopPrepareTokenPayment(rt,&inventory,179,1,payments,2,0,&next));
    free(rt);puts("stellar Selena exchange: exact authoritative cost, duplicate rejection and no free purchase: OK");return 0;
}
