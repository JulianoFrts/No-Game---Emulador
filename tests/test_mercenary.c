#include "RuntimeLib/Mercenary.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>

static struct _RTItemData card;
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef rt,Int32 id) { return id==33555575 ? &card : NULL; }

int main(void) {
    RTRuntimeRef rt=calloc(1,sizeof(*rt));rt->Context=RTRuntimeDataContextCreate();
    RTRuntimeDataContextRef d=rt->Context;
    card.ItemType=RUNTIME_ITEM_TYPE_MERCENARY_CARD;
    d->MercenaryDefinitionCount=1;
    RTDataMercenaryDefinitionRef def=&d->MercenaryDefinitionList[0];
    def->ID=7;def->CardItemID=33555575;def->RequiredLevel=100;def->DurationMs=600000;
    def->MercenaryGradeCount=1;def->MercenaryGradeList[0].Grade=1;
    def->MercenaryGradeList[0].MercenaryLevelCount=1;def->MercenaryGradeList[0].MercenaryLevelList[0].Level=1;
    d->MercenarySummonItemCount=1;d->MercenarySummonItemList[0].ItemID=33555594;
    struct _RTMercenaryInfo state={.Loaded=true};
    struct _RTCharacterInventoryInfo inventory={0},next={0};
    inventory.Count=1;inventory.Slots[0].Item.ID=33555575;inventory.Slots[0].SlotIndex=9;
    struct _RTMercenaryChange change={.Inventory=&next};
    assert(RTMercenaryPrepareRegistration(rt,&state,&inventory,9,0,&change)==0);
    assert(change.State.Count==1 && change.State.Slots[0].ID==7 && change.State.Slots[0].Grade==1);
    assert(next.Count==0 && inventory.Count==1 && state.Count==0);
    state=change.State;
    assert(RTMercenaryPrepareRegistration(rt,&state,&inventory,9,0,&change)==30002);
    assert(inventory.Count==1);
    state.Count=0;inventory.Slots[0].ItemOptions=0x0001; /* nonzero options require both grade and level */
    assert(RTMercenaryPrepareRegistration(rt,&state,&inventory,9,0,&change)!=0);
    def->MercenaryGradeCount=2;def->MercenaryGradeList[1].Grade=2;def->MercenaryGradeList[1].MercenaryLevelCount=2;
    def->MercenaryGradeList[1].MercenaryLevelList[0].Level=1;def->MercenaryGradeList[1].MercenaryLevelList[1].Level=2;
    inventory.Slots[0].ItemOptions=0x0202;
    assert(RTMercenaryPrepareRegistration(rt,&state,&inventory,9,0,&change)==0);
    assert(change.Result.Grade==2 && change.Result.Level==2 && !next.Count && inventory.Count==1);
    inventory.Slots[0].ItemOptions=0x10001;
    assert(RTMercenaryPrepareRegistration(rt,&state,&inventory,9,0,&change)!=0);
    inventory.Slots[0].ItemOptions=0;
    assert(RTMercenaryPrepareRegistration(rt,&state,&inventory,9,0,&change)==0);state=change.State;
    assert(RTMercenaryValidate(d,&state));
    inventory.Slots[0].Item.ID=33555594;inventory.Slots[0].ItemOptions=2;
    struct _RTMercenaryActiveInfo active={0};
    struct _RTWorld world={0};world.Type=RUNTIME_WORLD_TYPE_DUNGEON;
    assert(RTMercenaryPrepareSummon(rt,&state,&active,&inventory,7,9,&world,99,1000,0,&change)==RUNTIME_MERCENARY_SUMMON_LOW_LEVEL);
    assert(inventory.Slots[0].ItemOptions==2);
    assert(RTMercenaryPrepareSummon(rt,&state,&active,&inventory,7,9,&world,100,1000,0,&change)==1);
    assert(next.Slots[0].ItemOptions==1 && change.Active.Count==1 && change.Active.Slots[0].ExpiresAt==601000);
    active=change.Active;
    assert(active.Slots[0].PartySlot==0);
    assert(RTMercenaryPrepareSummon(rt,&state,&active,&inventory,7,9,&world,100,1001,0,&change)==RUNTIME_MERCENARY_SUMMON_SAME_CATEGORY);
    /* slot fixo: com o slot 0 ocupado por outro mercenario (mesma categoria ou nao), o novo vai para o 1 */
    struct _RTMercenaryActiveInfo other={.Count=1};other.Slots[0].ID=8;other.Slots[0].PartySlot=0;
    assert(RTMercenaryPrepareSummon(rt,&state,&other,&inventory,7,9,&world,100,1000,0,&change)==1);
    assert(change.Active.Count==2 && change.Active.Slots[1].ID==7 && change.Active.Slots[1].PartySlot==1);
    other.Slots[0].PartySlot=1;
    assert(RTMercenaryPrepareSummon(rt,&state,&other,&inventory,7,9,&world,100,1000,0,&change)==1 && change.Active.Slots[1].PartySlot==0);
    world.Type=RUNTIME_WORLD_TYPE_GLOBAL;
    assert(RTMercenaryPrepareSummon(rt,&state,&(struct _RTMercenaryActiveInfo){0},&inventory,7,9,&world,100,1000,0,&change)==RUNTIME_MERCENARY_SUMMON_NOT_DUNGEON);
    world.Type=RUNTIME_WORLD_TYPE_DUNGEON;
    assert(RTMercenaryPrepareSummon(rt,&state,&(struct _RTMercenaryActiveInfo){0},&inventory,8,9,&world,100,1000,0,&change)==RUNTIME_MERCENARY_SUMMON_NOT_REGISTERED);
    assert(RTMercenaryPrepareSummon(rt,&state,&(struct _RTMercenaryActiveInfo){0},&inventory,7,3,&world,100,1000,0,&change)==RUNTIME_MERCENARY_SUMMON_WRONG_ITEM);
    assert(RTMercenaryRemoveActive(&active,7) && active.Count==0);
    assert(!RTMercenaryRemoveActive(&active,7));
    RTRuntimeDataContextDestroy(d);free(rt);puts("mercenary registration/summon: OK");return 0;
}
