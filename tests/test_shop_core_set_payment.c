#include "WorldSvr/ShopPayment.h"
#include <assert.h>
#include <stdio.h>

/* Mocks alinhados ao ServerDataLoader (ClientMaxStackSize vindo do item.enc; MaxStackSize com ItemStackRule) */
static struct _RTItemData setUpgrade={.ItemType=171,.MaxStackSize=999,.ClientMaxStackSize=999};
static struct _RTItemData setChaos={.ItemType=172,.MaxStackSize=999,.ClientMaxStackSize=999};
static struct _RTItemData setDivine={.ItemType=173,.MaxStackSize=999,.ClientMaxStackSize=999};
static struct _RTItemData coreChaos={.ItemType=132,.MaxStackSize=0,.ClientMaxStackSize=1};
static struct _RTItemData coreDivine={.ItemType=158,.MaxStackSize=0,.ClientMaxStackSize=1};
static struct _RTItemData coreUpgrade={.ItemType=0,.MaxStackSize=999,.ClientMaxStackSize=1};
static struct _RTItemData tokenStack={.ItemType=177,.MaxStackSize=999,.ClientMaxStackSize=999};
static struct _RTItemData questS={.ItemType=18,.MaxStackSize=127,.ClientMaxStackSize=127};
static struct _RTItemData questN={.ItemType=19,.MaxStackSize=127,.ClientMaxStackSize=1};
static struct _RTItemData orderSheet={.ItemType=102,.MaxStackSize=127,.ClientMaxStackSize=127};

RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef rt,Int32 id) {
    (void)rt;
    UInt32 index=(UInt32)id&RUNTIME_ITEM_MASK_INDEX;
    switch (index) {
    case 33556512: case 33556513: case 33556514: case 33556515: case 33556516: return &setUpgrade;
    case 33556517: return &setChaos;
    case 33556518: return &setDivine;
    case 33554733: return &coreChaos;
    case 33555961: return &coreDivine;
    case 9: case 10: case 1: case 1214: case 33556422: return &coreUpgrade;
    case 33556892: return &tokenStack;
    case 755: case 33554612: case 33554613: return &questS;
    case 33556337: return &questN;
    default: return NULL;
    }
}

static void assert_core_set_equivalences(void) {
    assert(ShopCoreSetEquivalent(33556512)==9);
    assert(ShopCoreSetEquivalent(33556513)==10);
    assert(ShopCoreSetEquivalent(33556514)==1);
    assert(ShopCoreSetEquivalent(33556515)==1214);
    assert(ShopCoreSetEquivalent(33556516)==33556422);
    assert(ShopCoreSetEquivalent(33556517)==33554733);
    assert(ShopCoreSetEquivalent(33556518)==33555961);
    assert(ShopCoreSetEquivalent(1214)==0);
    assert(ShopCoreSetEquivalent(755)==0);
}

static void assert_quest_s_and_order_sheet_payments(RTRuntimeRef rt) {
    struct _RTCharacterInventoryInfo inv={.Count=4},next={0};
    inv.Slots[0]=(struct _RTItemSlot){.Item.ID=33556892,.ItemOptions=999,.SlotIndex=20};
    inv.Slots[1]=(struct _RTItemSlot){.Item.ID=755,.ItemOptions=RTQuestItemOptions(2,50),.SlotIndex=21};
    inv.Slots[2]=(struct _RTItemSlot){.Item.ID=755,.ItemOptions=RTQuestItemOptions(1,1),.SlotIndex=22};
    inv.Slots[3]=(struct _RTItemSlot){.Item.ID=33554612,.ItemOptions=RTQuestItemOptions(1,45),.SlotIndex=23};

    /* pool 155 (Pedra do Dragao): 5x 33556892 + 3x 755 (entry opt=2 sem shift vs slot opt=306) */
    S2C_DATA_ITEM_PRICE_INDEX p155[2]={{.SlotIndexItemPrice=20,.AmountItemPrice=5},{.SlotIndexItemPrice=21,.AmountItemPrice=3}};
    assert(ShopPrepareTokenPayment(rt,&inv,155,1,p155,2,0,&next));
    RTItemSlotRef s20=RTInventoryGetSlot(rt,&next,20);
    RTItemSlotRef s21=RTInventoryGetSlot(rt,&next,21);
    assert(s20 && s20->ItemOptions==994);
    assert(s21 && s21->ItemOptions==RTQuestItemOptions(2,47));

    /* pool 4 (1x 755 opt=2): aceita drop antigo QuestIndex=1 e limpa o slot zerado */
    S2C_DATA_ITEM_PRICE_INDEX p4={.SlotIndexItemPrice=22,.AmountItemPrice=1};
    assert(ShopPrepareTokenPayment(rt,&inv,4,1,&p4,1,0,&next));
    assert(RTInventoryGetSlot(rt,&next,22)==NULL);

    /* pool 1 (40x 33554612 Nucleo Lycanus opt=1): preserva QuestIndex=1 nos 5 restantes */
    S2C_DATA_ITEM_PRICE_INDEX p1={.SlotIndexItemPrice=23,.AmountItemPrice=40};
    assert(ShopPrepareTokenPayment(rt,&inv,1,1,&p1,1,0,&next));
    RTItemSlotRef s23=RTInventoryGetSlot(rt,&next,23);
    assert(s23 && s23->ItemOptions==RTQuestItemOptions(1,5));

    /* Tipo 102 (Pergaminho de Opcao): continua exigindo a opcao deslocada */
    struct _ShopPricePoolEntry sheetRule={.PoolIndex=999,.ItemID=5000,.ItemOptions=7,.ItemCount=1};
    struct _RTItemSlot sheetMatch={.Item.ID=5000,.ItemOptions=RTQuestItemOptions(7,2)};
    struct _RTItemSlot sheetWrong={.Item.ID=5000,.ItemOptions=RTQuestItemOptions(3,2)};
    assert(ShopPaymentMatches(&orderSheet,&sheetMatch,&sheetRule));
    assert(!ShopPaymentMatches(&orderSheet,&sheetWrong,&sheetRule));
}

static void assert_upgrade_sets_and_set_exchange(RTRuntimeRef rt) {
    struct _RTCharacterInventoryInfo inv={.Count=7},next={0};
    inv.Slots[0]=(struct _RTItemSlot){.Item.ID=33556515,.ItemOptions=9,.SlotIndex=30};
    inv.Slots[1]=(struct _RTItemSlot){.Item.ID=33556514,.ItemOptions=10,.SlotIndex=31};
    inv.Slots[2]=(struct _RTItemSlot){.Item.ID=1,.ItemOptions=0,.SlotIndex=32};
    inv.Slots[3]=(struct _RTItemSlot){.Item.ID=1|0x2000,.ItemOptions=0,.SlotIndex=33};
    inv.Slots[4]=(struct _RTItemSlot){.Item.ID=1214,.ItemOptions=0,.SlotIndex=34};
    inv.Slots[5]=(struct _RTItemSlot){.Item.ID=1214|0x2000,.ItemOptions=0,.SlotIndex=35};
    inv.Slots[6]=(struct _RTItemSlot){.Item.ID=33556517,.ItemOptions=5,.SlotIndex=36};
    /* Adiciona Set Divino e Nix em um segundo inventario para pool 166 e 105 */

    /* pool 183 (6x 1214): Set Altissimo 33556515 aceito, Set Alto 33556514 recusado */
    S2C_DATA_ITEM_PRICE_INDEX p183={.SlotIndexItemPrice=30,.AmountItemPrice=6};
    assert(ShopPrepareTokenPayment(rt,&inv,183,1,&p183,1,0,&next));
    RTItemSlotRef s30=RTInventoryGetSlot(rt,&next,30);
    assert(s30 && s30->ItemOptions==3);
    p183.SlotIndexItemPrice=31;
    assert(!ShopPrepareTokenPayment(rt,&inv,183,1,&p183,1,0,&next));

    /* pool 171 (3x 1): Set Alto 33556514 aceito, Set Altissimo 33556515 recusado */
    S2C_DATA_ITEM_PRICE_INDEX p171={.SlotIndexItemPrice=31,.AmountItemPrice=3};
    assert(ShopPrepareTokenPayment(rt,&inv,171,1,&p171,1,0,&next));
    RTItemSlotRef s31=RTInventoryGetSlot(rt,&next,31);
    assert(s31 && s31->ItemOptions==7);
    p171.SlotIndexItemPrice=30;
    assert(!ShopPrepareTokenPayment(rt,&inv,171,1,&p171,1,0,&next));

    /* Nucleos avulsos 1/1214 com UpgradeLevel > 0 recusados; UpgradeLevel == 0 aceito */
    S2C_DATA_ITEM_PRICE_INDEX p203={.SlotIndexItemPrice=33,.AmountItemPrice=1};
    assert(!ShopPrepareTokenPayment(rt,&inv,203,1,&p203,1,0,&next));
    p203.SlotIndexItemPrice=32;
    assert(ShopPrepareTokenPayment(rt,&inv,203,1,&p203,1,0,&next));
    assert(RTInventoryGetSlot(rt,&next,32)==NULL);

    S2C_DATA_ITEM_PRICE_INDEX p173[2]={{.SlotIndexItemPrice=34,.AmountItemPrice=1},{.SlotIndexItemPrice=35,.AmountItemPrice=1}};
    assert(!ShopPrepareTokenPayment(rt,&inv,173,1,p173,2,0,&next));

    /* Troca Set -> Nucleo avulso (pools 163, 165, 166): exige Set exato, recusa nucleo avulso */
    S2C_DATA_ITEM_PRICE_INDEX p163={.SlotIndexItemPrice=30,.AmountItemPrice=1};
    assert(ShopPrepareTokenPayment(rt,&inv,163,1,&p163,1,0,&next));
    RTItemSlotRef s30ex=RTInventoryGetSlot(rt,&next,30);
    assert(s30ex && s30ex->ItemOptions==8);
    p163.SlotIndexItemPrice=34;
    assert(!ShopPrepareTokenPayment(rt,&inv,163,1,&p163,1,0,&next));

    S2C_DATA_ITEM_PRICE_INDEX p165={.SlotIndexItemPrice=36,.AmountItemPrice=1};
    assert(ShopPrepareTokenPayment(rt,&inv,165,1,&p165,1,0,&next));
    RTItemSlotRef s36ex=RTInventoryGetSlot(rt,&next,36);
    assert(s36ex && s36ex->ItemOptions==4);
}

static void assert_quest_n_nonstack_and_chaos_divine_exchange(RTRuntimeRef rt) {
    struct _RTCharacterInventoryInfo inv={.Count=6},next={0};
    inv.Slots[0]=(struct _RTItemSlot){.Item.ID=33556337,.ItemOptions=2180,.SlotIndex=40};
    inv.Slots[1]=(struct _RTItemSlot){.Item.ID=33556337,.ItemOptions=2179,.SlotIndex=41};
    inv.Slots[2]=(struct _RTItemSlot){.Item.ID=33556517,.ItemOptions=5,.SlotIndex=42};
    inv.Slots[3]=(struct _RTItemSlot){.Item.ID=33554733,.ItemOptions=0,.SlotIndex=43};
    inv.Slots[4]=(struct _RTItemSlot){.Item.ID=33556518,.ItemOptions=4,.SlotIndex=44};
    inv.Slots[5]=(struct _RTItemSlot){.Item.ID=33555961,.ItemOptions=0,.SlotIndex=45};

    /* pool 165 recusa Nucleo do Caos avulso; pool 166 aceita Set Divino e recusa Nucleo Divino avulso */
    S2C_DATA_ITEM_PRICE_INDEX p165={.SlotIndexItemPrice=43,.AmountItemPrice=1};
    assert(!ShopPrepareTokenPayment(rt,&inv,165,1,&p165,1,0,&next));
    S2C_DATA_ITEM_PRICE_INDEX p166={.SlotIndexItemPrice=44,.AmountItemPrice=1};
    assert(ShopPrepareTokenPayment(rt,&inv,166,1,&p166,1,0,&next));
    RTItemSlotRef s44=RTInventoryGetSlot(rt,&next,44);
    assert(s44 && s44->ItemOptions==3);
    p166.SlotIndexItemPrice=45;
    assert(!ShopPrepareTokenPayment(rt,&inv,166,1,&p166,1,0,&next));

    /* pool 105 (Conversor do Caos): 1x 33556337 opt=2180 + 3x 33554733.
     * Slot 40 nao-empilhavel no cliente deve ser removido inteiro (sem sobrar opt=2179). */
    S2C_DATA_ITEM_PRICE_INDEX p105[2]={{.SlotIndexItemPrice=40,.AmountItemPrice=1},{.SlotIndexItemPrice=42,.AmountItemPrice=3}};
    assert(ShopPrepareTokenPayment(rt,&inv,105,1,p105,2,0,&next));
    assert(RTInventoryGetSlot(rt,&next,40)==NULL);
    RTItemSlotRef s42=RTInventoryGetSlot(rt,&next,42);
    assert(s42 && s42->ItemOptions==2);

    /* Joia de Nix com opcoes 2179 recusada */
    p105[0].SlotIndexItemPrice=41;
    assert(!ShopPrepareTokenPayment(rt,&inv,105,1,p105,2,0,&next));
}

int main(void) {
    RTRuntimeRef rt=calloc(1,sizeof(*rt));
    struct _RTCharacterInventoryInfo inventory={.Count=3},next={0};
    inventory.Slots[0]=(struct _RTItemSlot){.Item.ID=33556518,.ItemOptions=992,.SlotIndex=8};
    inventory.Slots[1]=(struct _RTItemSlot){.Item.ID=33556517,.ItemOptions=5,.SlotIndex=9};
    inventory.Slots[2]=(struct _RTItemSlot){.Item.ID=33554733,.ItemOptions=0,.SlotIndex=10};
    /* pool 150 = 1 Nucleo Divino: o cliente manda o slot do Set com quantidade 1 (log do canal 2, 20/11) */
    S2C_DATA_ITEM_PRICE_INDEX pay={.SlotIndexItemPrice=8,.AmountItemPrice=1};
    assert(ShopPrepareTokenPayment(rt,&inventory,150,1,&pay,1,0,&next));
    RTItemSlotRef s8=RTInventoryGetSlot(rt,&next,8);
    assert(s8 && s8->ItemOptions==991);
    /* Set do Caos nao paga Nucleo Divino */
    pay.SlotIndexItemPrice=9;
    assert(!ShopPrepareTokenPayment(rt,&inventory,150,1,&pay,1,0,&next));
    /* pool 8 = 1 Nucleo do Caos: Set do Caos ou o nucleo avulso */
    assert(ShopPrepareTokenPayment(rt,&inventory,8,1,&pay,1,0,&next));
    RTItemSlotRef s9=RTInventoryGetSlot(rt,&next,9);
    assert(s9 && s9->ItemOptions==4);
    pay.SlotIndexItemPrice=10;
    assert(ShopPrepareTokenPayment(rt,&inventory,8,1,&pay,1,0,&next) && next.Count==2);
    assert(RTInventoryGetSlot(rt,&next,10)==NULL);
    /* quantidade errada continua recusada (pool 176 pede 2 Nucleos do Caos) */
    pay.SlotIndexItemPrice=9;
    assert(!ShopPrepareTokenPayment(rt,&inventory,176,1,&pay,1,0,&next));
    pay.AmountItemPrice=2;
    assert(ShopPrepareTokenPayment(rt,&inventory,176,1,&pay,1,0,&next));
    s9=RTInventoryGetSlot(rt,&next,9);
    assert(s9 && s9->ItemOptions==3);

    assert_core_set_equivalences();
    assert_quest_s_and_order_sheet_payments(rt);
    assert_upgrade_sets_and_set_exchange(rt);
    assert_quest_n_nonstack_and_chaos_divine_exchange(rt);

    free(rt);puts("shop token payment: Core Sets, QUEST_S, set exchange and QUEST_N non-stackable: OK");return 0;
}
