#include "MercenaryProgression.h"
#include "MercenaryEffects.h"
#include "Runtime.h"
#include "Inventory.h"

static Bool Materials(RTRuntimeRef rt,RTCharacterInventoryInfoRef inventory,const struct _RTMercenaryProgressRequest* request,
    UInt32 item,Int32 amount,Int64 now,RTCharacterInventoryInfoRef output) {
    if (!inventory || !output || output==inventory || inventory->Count>RUNTIME_INVENTORY_TOTAL_SIZE ||
        !request->Count || request->Count>RUNTIME_INVENTORY_TOTAL_SIZE || !item || amount<=0) return false;
    UInt64 total=0;
    for (UInt32 i=0;i<request->Count;i++) {
        if (request->Slots[i]>=RUNTIME_INVENTORY_TOTAL_SIZE) return false;
        for (UInt32 j=0;j<i;j++) if (request->Slots[i]==request->Slots[j]) return false;
        RTItemSlotRef slot=RTInventoryGetSlot(rt,inventory,request->Slots[i]);
        if (!slot || (slot->Item.ID&RUNTIME_ITEM_MASK_INDEX)!=(item&RUNTIME_ITEM_MASK_INDEX) ||
            slot->ItemOptions>INT32_MAX || RTItemDurationIsExpired(slot->ItemDuration,now)) return false;
        total+=slot->ItemOptions ? slot->ItemOptions : 1;
    }
    if (total<(UInt32)amount) return false;
    struct _RTCharacterInventoryInfo next=*inventory;UInt32 remaining=(UInt32)amount;
    for (UInt32 i=0;i<request->Count && remaining;i++) {
        RTItemSlotRef slot=RTInventoryGetSlot(rt,&next,request->Slots[i]);
        UInt32 quantity=(UInt32)(slot->ItemOptions ? slot->ItemOptions : 1),take=MIN(quantity,remaining);remaining-=take;
        if (quantity==take) { RTInventoryClearSlot(rt,&next,request->Slots[i]);memset(&next.Slots[next.Count],0,sizeof(next.Slots[0])); }
        else slot->ItemOptions=quantity-take;
    }
    *output=next;return true;
}
UInt16 RTMercenaryPrepareProgress(RTRuntimeRef rt,const struct _RTMercenaryInfo* state,
    RTCharacterInventoryInfoRef inventory,const struct _RTMercenaryProgressRequest* request,Int64 now,
    RTMercenaryDraw draw,Void* context,struct _RTMercenaryChange* change) {
    if (!rt || !request || !change || !change->Inventory || change->Inventory==inventory || !draw ||
        !RTMercenaryValidate(rt->Context,state) || state->Revision>=INT64_MAX ||
        (request->Command!=2751 && request->Command!=2752)) return 8;
    Int32 index=-1;
    for (Int32 i=0;i<state->Count;i++) if (state->Slots[i].ID==request->ID) { index=i;break; }
    if (index<0) return 8;
    struct _RTMercenaryOwnedSlot owned=state->Slots[index],next=owned;
    RTDataMercenaryLevelRef current=RTMercenaryGetLevel(rt->Context,owned.ID,owned.Grade,owned.Level);
    RTDataMercenaryLimitRef limit=RTRuntimeDataMercenaryLimitGet(rt->Context,(Int32)owned.ID);
    if (!current || !limit || limit->MaxLevel<1 || limit->MaxGrade<1) return 8;
    Int32 item=0,amount=0,rate=0;
    if (request->Command==2752) {
        if (owned.Level>=limit->MaxLevel) return 30001;
        next.Level++;item=current->LevelItemID;amount=current->LevelItemCount;rate=current->SuccessRate;
    } else {
        if (owned.Grade>=limit->MaxGrade) return 30001;
        if (owned.Level!=limit->MaxLevel) return 8;
        RTDataMercenaryPromotionRef rule=NULL;
        for (Int32 i=0;i<rt->Context->MercenaryPromotionCount;i++) {
            RTDataMercenaryPromotionRef candidate=&rt->Context->MercenaryPromotionList[i];
            if (candidate->ID==(Int32)owned.ID && candidate->Grade==owned.Grade) { if (rule) return 8;rule=candidate; }
        }
        if (!rule) return 8;
        next.Grade++;next.Level=1;item=rule->ItemID;amount=rule->ItemCount;rate=rule->SuccessRate;
    }
    if (!RTMercenaryGetLevel(rt->Context,next.ID,next.Grade,next.Level) || item<=0 || amount<=0 || rate<=0 || rate>1000) return 8;
    struct _RTCharacterInventoryInfo prepared;
    if (!Materials(rt,inventory,request,(UInt32)item,amount,now,&prepared)) return 8;
    UInt32 ticket=0;if (!draw(context,1000,&ticket) || ticket>=1000) return 8;
    struct _RTMercenaryInfo result=*state;Bool success=ticket<(UInt32)rate;
    if (success) result.Slots[index]=next;
    *change->Inventory=prepared;change->State=result;change->Result=result.Slots[index];return success ? 0 : 9;
}
UInt32 RTMercenaryPrepareUnbind(RTRuntimeRef rt,const struct _RTMercenaryInfo* state,const struct _RTMercenaryActiveInfo* active,
    RTCharacterInventoryInfoRef inventory,UInt32 id,UInt16 destination,struct _RTMercenaryChange* change,struct _RTItemSlot* result) {
    if (!rt || !active || !change || !change->Inventory || change->Inventory==inventory || !result || !inventory ||
        !RTMercenaryValidate(rt->Context,state) || state->Revision>=INT64_MAX || destination>=RUNTIME_INVENTORY_TOTAL_SIZE ||
        inventory->Count>=RUNTIME_INVENTORY_TOTAL_SIZE) return 1;
    for (Int32 i=0;i<active->Count && i<RUNTIME_MERCENARY_MAX_ACTIVE;i++) if (active->Slots[i].ID==id) return 1;
    Int32 index=-1;
    for (Int32 i=0;i<state->Count;i++) if (state->Slots[i].ID==id) { index=i;break; }
    RTDataMercenaryDefinitionRef def=RTRuntimeDataMercenaryDefinitionGet(rt->Context,(Int32)id);
    if (index<0 || !def || def->Category!=RUNTIME_MERCENARY_CATEGORY_TRANSCENDENCE) return 1;
    RTItemDataRef card=RTRuntimeGetItemDataByIndex(rt,def->CardItemID);
    if (!card || card->ItemType!=RUNTIME_ITEM_TYPE_MERCENARY_CARD || card->Width!=1 || card->Height!=1) return 1;
    struct _RTCharacterInventoryInfo prepared=*inventory;
    if (RTInventoryGetSlot(rt,&prepared,destination)) return 1;
    struct _RTItemSlot created={0};created.Item.ID=(UInt32)def->CardItemID;created.SlotIndex=destination;
    created.ItemOptions=((UInt64)state->Slots[index].Grade<<8)|state->Slots[index].Level;
    created.ItemDuration.Serial=RTItemDurationWord(31,0);
    if (!RTInventorySetSlot(rt,&prepared,&created)) return 1;
    struct _RTMercenaryInfo next=*state;
    memmove(&next.Slots[index],&next.Slots[index+1],(next.Count-index-1)*sizeof(next.Slots[0]));
    memset(&next.Slots[--next.Count],0,sizeof(next.Slots[0]));
    *change->Inventory=prepared;change->State=next;change->Result=state->Slots[index];*result=created;return 0;
}
UInt32 RTMercenaryPrepareSeal(RTRuntimeRef rt,RTCharacterInventoryInfoRef inventory,UInt16 cardSlot,UInt16 kitSlot,Int64 now,
    RTCharacterInventoryInfoRef output,UInt64* newSerial) {
    if (!rt || !inventory || !output || output==inventory || !newSerial || inventory->Count>RUNTIME_INVENTORY_TOTAL_SIZE ||
        cardSlot>=RUNTIME_INVENTORY_TOTAL_SIZE || kitSlot>=RUNTIME_INVENTORY_TOTAL_SIZE || cardSlot==kitSlot) return 1;
    struct _RTCharacterInventoryInfo next=*inventory;
    RTItemSlotRef card=RTInventoryGetSlot(rt,&next,cardSlot);if (!card || RTItemDurationIsExpired(card->ItemDuration,now)) return 1;
    UInt32 cardID=(UInt32)(card->Item.Serial&~RUNTIME_ITEM_MASK_MERCENARY_SEALED);
    RTItemDataRef cardData=RTRuntimeGetItemDataByIndex(rt,(Int32)cardID);
    if (!cardData || cardData->ItemType!=RUNTIME_ITEM_TYPE_MERCENARY_CARD) return 1;
    Bool sealed=(card->Item.Serial&RUNTIME_ITEM_MASK_MERCENARY_SEALED)!=0;
    if (!kitSlot) {
        /* Romper o selo: a carta volta ao estado normal (pode ser registrada pelo 2142) */
        if (!sealed) return 1;
        card->Item.Serial&=~RUNTIME_ITEM_MASK_MERCENARY_SEALED;
    } else {
        if (sealed) return 1;
        RTDataMercenaryDefinitionRef def=NULL;
        for (Int32 i=0;i<rt->Context->MercenaryDefinitionCount;i++)
            if ((rt->Context->MercenaryDefinitionList[i].CardItemID&RUNTIME_ITEM_MASK_INDEX)==(cardID&RUNTIME_ITEM_MASK_INDEX)) def=&rt->Context->MercenaryDefinitionList[i];
        if (!def || def->Category!=RUNTIME_MERCENARY_CATEGORY_TRANSCENDENCE) return 1;
        RTItemSlotRef kit=RTInventoryGetSlot(rt,&next,kitSlot);
        RTItemDataRef kitData=kit ? RTRuntimeGetItemDataByIndex(rt,(Int32)kit->Item.ID) : NULL;
        if (!kit || !kitData || kitData->ItemType!=RUNTIME_ITEM_TYPE_MERCENARY_SEAL_KIT || RTItemDurationIsExpired(kit->ItemDuration,now)) return 1;
        card->Item.Serial|=RUNTIME_ITEM_MASK_MERCENARY_SEALED;
        UInt64 quantity=kit->ItemOptions ? kit->ItemOptions : 1;
        if (quantity>1) kit->ItemOptions=quantity-1;
        else { RTInventoryClearSlot(rt,&next,kitSlot);memset(&next.Slots[next.Count],0,sizeof(next.Slots[0])); }
        card=RTInventoryGetSlot(rt,&next,cardSlot);if (!card) return 1;
    }
    *newSerial=card->Item.Serial;*output=next;return 0;
}
UInt16 RTMercenaryPrepareCraft(RTRuntimeRef rt,const struct _RTMercenaryInfo* state,
    RTCharacterInventoryInfoRef inventory,const struct _RTMercenaryProgressRequest* request,Int64 now,
    struct _RTMercenaryChange* change,struct _RTItemSlot* result) {
    if (!rt || !request || request->Command!=2750 || !change || !change->Inventory || change->Inventory==inventory || !result ||
        !RTMercenaryValidate(rt->Context,state) || state->Revision>=INT64_MAX || request->Destination>=RUNTIME_INVENTORY_TOTAL_SIZE) return 8;
    RTDataMercenaryCreationRef recipe=RTRuntimeDataMercenaryCreationGet(rt->Context,(Int32)request->ID);
    RTDataMercenaryDefinitionRef def=RTRuntimeDataMercenaryDefinitionGet(rt->Context,(Int32)request->ID);
    if (!recipe || !def || !RTMercenaryGetLevel(rt->Context,request->ID,1,1)) return 8;
    RTItemDataRef card=RTRuntimeGetItemDataByIndex(rt,def->CardItemID);
    if (!card || card->ItemType!=RUNTIME_ITEM_TYPE_MERCENARY_CARD || card->Width!=1 || card->Height!=1) return 8;
    struct _RTCharacterInventoryInfo prepared;
    if (!Materials(rt,inventory,request,(UInt32)recipe->ItemID,recipe->ItemCount,now,&prepared) ||
        prepared.Count>=RUNTIME_INVENTORY_TOTAL_SIZE || RTInventoryGetSlot(rt,&prepared,request->Destination)) return 8;
    struct _RTItemSlot created={0};created.Item.ID=(UInt32)def->CardItemID;created.SlotIndex=request->Destination;
    created.ItemDuration.Serial=RTItemDurationWord(31,0);
    if (!RTInventorySetSlot(rt,&prepared,&created)) return 8;
    *change->Inventory=prepared;change->State=*state;*result=created;return 0;
}
