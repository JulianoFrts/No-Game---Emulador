#include "Mercenary.h"
#include "Runtime.h"
#include "Character.h"
#include "Inventory.h"
#include "World.h"

static const struct _RTMercenaryOwnedSlot* Find(const struct _RTMercenaryInfo* s,UInt32 id) {
    for (Int32 i=0;i<s->Count;i++) if (s->Slots[i].ID==id) return &s->Slots[i];return NULL;
}
static Bool ValidProgress(RTDataMercenaryDefinitionRef def,UInt8 grade,UInt8 level) {
    if (!def || !grade || !level) return false;
    for (Int32 g=0;g<def->MercenaryGradeCount;g++) if (def->MercenaryGradeList[g].Grade==grade) {
        RTDataMercenaryGradeRef row=&def->MercenaryGradeList[g];
        for (Int32 l=0;l<row->MercenaryLevelCount;l++) if (row->MercenaryLevelList[l].Level==level) return true;
    }
    return false;
}
Bool RTMercenaryValidate(RTRuntimeDataContextRef d,const struct _RTMercenaryInfo* state) {
    if (!d || !state || !state->Loaded || state->Count>RUNTIME_MERCENARY_MAX_OWNED || state->Revision>INT64_MAX) return false;
    for (Int32 i=0;i<state->Count;i++) {
        const struct _RTMercenaryOwnedSlot* slot=&state->Slots[i];
        if (!ValidProgress(RTRuntimeDataMercenaryDefinitionGet(d,(Int32)slot->ID),slot->Grade,slot->Level) || Find(state,slot->ID)!=slot) return false;
    }
    for (Int32 i=0;i<RUNTIME_MERCENARY_FAMILIARITY_GROUPS;i++) if (state->Familiarity[i].Grade>5) return false;
    return true;
}
static Bool Take(RTRuntimeRef rt,RTCharacterInventoryInfoRef inventory,UInt16 index,UInt32 itemID,
    UInt64 amount,Int64 now,RTCharacterInventoryInfoRef output) {
    if (!inventory || !output || output==inventory || inventory->Count>RUNTIME_INVENTORY_TOTAL_SIZE || index>=RUNTIME_INVENTORY_TOTAL_SIZE) return false;
    RTItemSlotRef slot=RTInventoryGetSlot(rt,inventory,index);
    if (!slot || (slot->Item.ID&RUNTIME_ITEM_MASK_INDEX)!=(itemID&RUNTIME_ITEM_MASK_INDEX) ||
        slot->ItemOptions>INT64_MAX || RTItemDurationIsExpired(slot->ItemDuration,now)) return false;
    UInt64 quantity=slot->ItemOptions ? slot->ItemOptions : 1;
    if (!amount || quantity<amount) return false;
    struct _RTCharacterInventoryInfo next=*inventory;
    slot=RTInventoryGetSlot(rt,&next,index);
    if (quantity==amount) { RTInventoryClearSlot(rt,&next,index);memset(&next.Slots[next.Count],0,sizeof(next.Slots[0])); }
    else slot->ItemOptions=quantity-amount;
    *output=next;return true;
}
UInt32 RTMercenaryPrepareRegistration(RTRuntimeRef rt,const struct _RTMercenaryInfo* state,
    RTCharacterInventoryInfoRef inventory,UInt16 index,Int64 now,struct _RTMercenaryChange* change) {
    if (!rt || !change || !change->Inventory || change->Inventory==inventory || !RTMercenaryValidate(rt->Context,state) ||
        state->Count==RUNTIME_MERCENARY_MAX_OWNED || state->Revision==INT64_MAX || !inventory ||
        inventory->Count>RUNTIME_INVENTORY_TOTAL_SIZE || index>=RUNTIME_INVENTORY_TOTAL_SIZE) return 1;
    RTItemSlotRef slot=RTInventoryGetSlot(rt,inventory,index);if (!slot) return 1;
    RTItemDataRef item=RTRuntimeGetItemDataByIndex(rt,slot->Item.ID);
    if (!item || item->ItemType!=RUNTIME_ITEM_TYPE_MERCENARY_CARD) return 1;
    RTDataMercenaryDefinitionRef def=NULL;
    for (Int32 i=0;i<rt->Context->MercenaryDefinitionCount;i++) if
        ((rt->Context->MercenaryDefinitionList[i].CardItemID&RUNTIME_ITEM_MASK_INDEX)==(slot->Item.ID&RUNTIME_ITEM_MASK_INDEX)) {
        if (def) return 1;def=&rt->Context->MercenaryDefinitionList[i];
    }
    if (!def) return 1;
    if (Find(state,def->ID)) return 30002;
    /* EP42 tooltip 0x1406E76C4 and 0x1406FBAEC: high byte is grade,
     * low byte is level; zero denotes the new base card (1/1). These
     * options are progression, never a stack quantity. */
    UInt8 grade=1,level=1;
    if (slot->ItemOptions) {
        if (slot->ItemOptions>0xffff) return 1;
        grade=(UInt8)(slot->ItemOptions>>8);level=(UInt8)slot->ItemOptions;
    }
    if (!ValidProgress(def,grade,level) || RTItemDurationIsExpired(slot->ItemDuration,now)) return 1;
    struct _RTMercenaryInfo next=*state;
    struct _RTMercenaryOwnedSlot added={(UInt32)def->ID,grade,level};next.Slots[next.Count++]=added;
    struct _RTCharacterInventoryInfo prepared=*inventory;
    if (!RTInventoryClearSlot(rt,&prepared,index)) return 1;
    memset(&prepared.Slots[prepared.Count],0,sizeof prepared.Slots[0]);
    *change->Inventory=prepared;change->State=next;change->Result=added;return 0;
}
UInt32 RTMercenaryPrepareSummon(RTRuntimeRef rt,const struct _RTMercenaryInfo* state,
    const struct _RTMercenaryActiveInfo* active,RTCharacterInventoryInfoRef inventory,UInt32 id,UInt16 materialSlot,
    RTWorldRef world,Int32 level,Timestamp now,Int64 nowSeconds,struct _RTMercenaryChange* change) {
    if (!rt || !active || !change || !change->Inventory || !RTMercenaryValidate(rt->Context,state) ||
        state->Revision==INT64_MAX) return RUNTIME_MERCENARY_SUMMON_FAILED;
    if (!world || world->Closed || (world->Type!=RUNTIME_WORLD_TYPE_DUNGEON && world->Type!=RUNTIME_WORLD_TYPE_QUEST_DUNGEON))
        return RUNTIME_MERCENARY_SUMMON_NOT_DUNGEON;
    const struct _RTMercenaryOwnedSlot* owned=Find(state,id);
    RTDataMercenaryDefinitionRef def=RTRuntimeDataMercenaryDefinitionGet(rt->Context,(Int32)id);
    if (!owned || !def) return RUNTIME_MERCENARY_SUMMON_NOT_REGISTERED;
    if (level<def->RequiredLevel) return RUNTIME_MERCENARY_SUMMON_LOW_LEVEL;
    if (def->DurationMs<=0 || now>INT64_MAX-def->DurationMs || rt->Context->MercenarySummonItemCount!=1) return RUNTIME_MERCENARY_SUMMON_FAILED;
    /* Captura oficial 20261120-203229: Yuan (7), Arionell (8) e o 14, todos categoria 2, invocados juntos com sucesso; a mesma
       categoria nao barra. So o mesmo mercenario duas vezes e recusado (codigo 11, msg 1906 do cliente). */
    for (Int32 i=0;i<active->Count;i++) if (active->Slots[i].ID==id) return RUNTIME_MERCENARY_SUMMON_SAME_CATEGORY;
    if (active->Count>=RUNTIME_MERCENARY_MAX_ACTIVE) return RUNTIME_MERCENARY_SUMMON_PARTY_FULL;
    struct _RTMercenaryActiveInfo next=*active;
    struct _RTMercenaryActiveSlot invocation={0};invocation.ID=id;invocation.Grade=owned->Grade;invocation.Level=owned->Level;
    for (UInt8 slot=0;slot<RUNTIME_MERCENARY_MAX_ACTIVE;slot++) {
        Bool used=false;
        for (Int32 i=0;i<active->Count;i++) if (active->Slots[i].PartySlot==slot) used=true;
        if (!used) { invocation.PartySlot=slot;break; }
    }
    invocation.SummonedAt=now;invocation.ExpiresAt=now+def->DurationMs;invocation.World=world;next.Slots[next.Count++]=invocation;
    if (!Take(rt,inventory,materialSlot,rt->Context->MercenarySummonItemList[0].ItemID,1,nowSeconds,change->Inventory))
        return RUNTIME_MERCENARY_SUMMON_WRONG_ITEM;
    change->State=*state;change->Active=next;change->Result=*owned;return RUNTIME_MERCENARY_SUMMON_SUCCESS;
}
Bool RTMercenaryReceive(struct _RTMercenaryReceivedInfo* info,UInt32 owner,UInt32 id,UInt8 level,UInt32 buff,
    Timestamp expires,Timestamp now,Bool* inserted) {
    if (!info || !owner || !id || !buff || expires<=now) return false;
    struct _RTMercenaryReceivedEffect* empty=NULL;
    for (UInt32 i=0;i<RUNTIME_MERCENARY_MAX_RECEIVED;i++) {
        struct _RTMercenaryReceivedEffect* e=&info->Effects[i];
        if (e->BuffID && e->OwnerIndex==owner && e->MercenaryID==id && e->BuffID==buff) {
            e->Level=level;e->ExpiresAt=expires;if (inserted) *inserted=false;return true;
        }
        if (!empty && (!e->BuffID || e->ExpiresAt<=now)) empty=e;
    }
    if (!empty) return false;
    *empty=(struct _RTMercenaryReceivedEffect){owner,id,level,buff,expires};if (inserted) *inserted=true;return true;
}
UInt32 RTMercenaryRevokeReceived(struct _RTMercenaryReceivedInfo* info,UInt32 owner,UInt32 id) {
    if (!info || !owner) return 0;UInt32 removed=0;
    for (UInt32 i=0;i<RUNTIME_MERCENARY_MAX_RECEIVED;i++) {
        struct _RTMercenaryReceivedEffect* e=&info->Effects[i];
        if (e->BuffID && e->OwnerIndex==owner && (!id || e->MercenaryID==id)) { memset(e,0,sizeof *e);removed++; }
    }
    return removed;
}
Bool RTMercenaryRemoveActive(struct _RTMercenaryActiveInfo* active,UInt32 id) {
    if (!active || active->Count>RUNTIME_MERCENARY_MAX_ACTIVE) return false;
    for (Int32 i=0;i<active->Count;i++) if (active->Slots[i].ID==id) {
        memmove(&active->Slots[i],&active->Slots[i+1],(active->Count-i-1)*sizeof(active->Slots[0]));
        memset(&active->Slots[--active->Count],0,sizeof(active->Slots[0]));return true;
    }
    return false;
}
