#include "StellarLink.h"
#include "Runtime.h"
#include "Character.h"
#include "Inventory.h"
#include "Buff.h"

static Int32 LineSize(RTRuntimeDataContextRef d, Int32 group, Int32 line) {
    for (Int32 g=0;g<d->StellarSetGroupCount;g++) {
        RTDataStellarSetGroupRef set=&d->StellarSetGroupList[g];
        if (set->ID!=group) continue;
        for (Int32 l=0;l<set->StellarSetLineCount;l++) {
            RTDataStellarSetLineRef row=&set->StellarSetLineList[l];
            if (row->ID!=line || !row->StellarSetGradeCount) continue;
            Int32 count=row->StellarSetGradeList[0].RequiredCount;
            if (count<=0 || count>RUNTIME_STELLAR_MAX_SLOTS) return 0;
            for (Int32 i=1;i<row->StellarSetGradeCount;i++) if (row->StellarSetGradeList[i].RequiredCount!=count) return 0;
            return count;
        }
    }
    return 0;
}

static Int32 Find(const struct _RTStellarLinkInfo* info, UInt8 group, UInt8 line, UInt8 slot) {
    for (Int32 i=0;i<info->Count;i++) if (info->Slots[i].Group==group && info->Slots[i].Line==line && info->Slots[i].Slot==slot) return i;
    return -1;
}

Bool RTStellarLinkValidate(RTRuntimeDataContextRef d, const struct _RTStellarLinkInfo* info) {
    if (!d || !info || !info->Loaded || info->Count>RUNTIME_STELLAR_MAX_SLOTS || info->Revision>INT64_MAX) return false;
    for (Int32 i=0;i<info->Count;i++) {
        const struct _RTStellarLinkSlot* s=&info->Slots[i];
        if (!s->Group || !s->Line || s->Slot>=LineSize(d,s->Group,s->Line) || !s->Grade || s->Grade>5 ||
            !s->ForceID || s->ForceID>INT32_MAX || s->Value<0 || s->ValueType<1 || s->ValueType>2) return false;
        if (Find(info,s->Group,s->Line,s->Slot)!=i) return false;
        for (Int32 j=0;j<s->Slot;j++) if (Find(info,s->Group,s->Line,(UInt8)j)<0) return false;
        RTDataStellarGroupRef group=RTRuntimeDataStellarGroupGet(d,s->Group);
        if (!group || !RTRuntimeDataStellarLineGet(group,s->Line)) return false;
        for (Int32 l=0;l<group->StellarLineCount;l++) {
            Int32 previous=group->StellarLineList[l].ID;
            if (previous>=s->Line) continue;
            Int32 count=LineSize(d,s->Group,previous);
            if (!count) return false;
            for (Int32 j=0;j<count;j++) if (Find(info,s->Group,(UInt8)previous,(UInt8)j)<0) return false;
        }
    }
    return true;
}

Bool RTStellarLinkValidateRates(RTRuntimeDataContextRef d,RTRuntimeDataContextRef rates) {
    if (!d || !rates || !d->StellarGroupCount || !rates->StellarRateRuleCount) return false;
#define CHECK_POOL(Name,Child,Check) \
    for (Int32 p=0;p<rates->Name##Count;p++) { \
        RTData##Name##Ref pool=&rates->Name##List[p];UInt64 total=0; \
        if (pool->ID<=0 || !pool->Child##Count) return false; \
        for (Int32 j=0;j<p;j++) if (rates->Name##List[j].ID==pool->ID) return false; \
        for (Int32 e=0;e<pool->Child##Count;e++) { \
            RTData##Child##Ref entry=&pool->Child##List[e]; \
            if (entry->Weight<0 || !(Check)) return false; \
            total+=(UInt32)entry->Weight; \
        } \
        if (!total || total>UINT32_MAX) return false; \
    }
    CHECK_POOL(StellarGradePool,StellarGradeDraw,entry->Grade>=1 && entry->Grade<=5);
    CHECK_POOL(StellarValuePool,StellarValueDraw,entry->Value>=0 && entry->ValueType>=1 && entry->ValueType<=2);
    CHECK_POOL(StellarOptionPool,StellarOptionDraw,entry->ForceID>0 && entry->ValueType>=1 && entry->ValueType<=2 && RTRuntimeDataStellarValuePoolGet(rates,entry->ValuePool));
#undef CHECK_POOL
    for (Int32 p=0;p<rates->StellarOptionPoolCount;p++) {
        RTDataStellarOptionPoolRef pool=&rates->StellarOptionPoolList[p];
        for (Int32 e=0;e<pool->StellarOptionDrawCount;e++) {
            RTDataStellarOptionDrawRef option=&pool->StellarOptionDrawList[e];
            RTDataStellarValuePoolRef values=RTRuntimeDataStellarValuePoolGet(rates,option->ValuePool);
            for (Int32 v=0;v<values->StellarValueDrawCount;v++)
                if (values->StellarValueDrawList[v].ValueType!=option->ValueType) return false;
        }
    }
    for (Int32 r=0;r<rates->StellarRateRuleCount;r++) {
        RTDataStellarRateRuleRef rule=&rates->StellarRateRuleList[r];
        RTDataStellarGroupRef group=RTRuntimeDataStellarGroupGet(d,rule->Group);
        RTDataStellarLineRef line=group ? RTRuntimeDataStellarLineGet(group,rule->Line) : NULL;
        Bool matches=false;
        for (Int32 i=0;line && i<line->StellarGradeCount;i++)
            if (line->StellarGradeList[i].ItemCount==rule->MaterialCount && line->StellarGradeList[i].ForcePoolID==rule->OptionPool) matches=true;
        if (!matches || !RTRuntimeDataStellarGradePoolGet(rates,rule->GradePool) || !RTRuntimeDataStellarOptionPoolGet(rates,rule->OptionPool)) return false;
        for (Int32 j=0;j<r;j++) {
            RTDataStellarRateRuleRef other=&rates->StellarRateRuleList[j];
            if (other->Group==rule->Group && other->Line==rule->Line && other->MaterialCount==rule->MaterialCount) return false;
        }
    }
    for (Int32 g=0;g<d->StellarGroupCount;g++) for (Int32 l=0;l<d->StellarGroupList[g].StellarLineCount;l++) {
        RTDataStellarGroupRef group=&d->StellarGroupList[g];RTDataStellarLineRef line=&group->StellarLineList[l];
        for (Int32 c=0;c<line->StellarGradeCount;c++) {
            Bool found=false;
            for (Int32 r=0;r<rates->StellarRateRuleCount;r++) {
                RTDataStellarRateRuleRef rule=&rates->StellarRateRuleList[r];
                if (rule->Group==group->ID && rule->Line==line->ID && rule->MaterialCount==line->StellarGradeList[c].ItemCount) found=true;
            }
            if (!found) return false;
        }
    }
    return true;
}

/* Pools have bounded, nonnegative integer weights. Ticket never equals total. */
#define SELECT_DRAW(Pool, Child, Selected) do { \
    UInt64 total=0; \
    for (Int32 i=0;i<(Pool)->Child##Count;i++) { \
        if ((Pool)->Child##List[i].Weight<0) return false; \
        total+=(UInt32)(Pool)->Child##List[i].Weight; \
    } \
    UInt32 ticket=0; \
    if (!total || total>UINT32_MAX || !draw || !draw(drawContext,(UInt32)total,&ticket) || ticket>=total) return false; \
    UInt64 cursor=0; \
    for (Int32 i=0;i<(Pool)->Child##Count;i++) { \
        cursor+=(UInt32)(Pool)->Child##List[i].Weight; \
        if (ticket<cursor) { (Selected)=&(Pool)->Child##List[i];break; } \
    } \
    if (!(Selected)) return false; \
} while(0)

static Bool Roll(RTRuntimeDataContextRef d, const struct _RTStellarLinkRequest* req,
    RTStellarDraw draw, Void* drawContext, struct _RTStellarLinkSlot* slot) {
    RTDataStellarRateRuleRef rule=NULL;
    for (Int32 i=0;i<d->StellarRateRuleCount;i++) {
        RTDataStellarRateRuleRef r=&d->StellarRateRuleList[i];
        if (r->Group==req->Group && r->Line==req->Line && r->MaterialCount==req->MaterialCount) {
            if (rule) return false;rule=r;
        }
    }
    if (!rule) return false;
    RTDataStellarGradePoolRef grades=RTRuntimeDataStellarGradePoolGet(d,rule->GradePool);
    RTDataStellarOptionPoolRef options=RTRuntimeDataStellarOptionPoolGet(d,rule->OptionPool);
    if (!grades || !options) return false;
    RTDataStellarGradeDrawRef grade=NULL;SELECT_DRAW(grades,StellarGradeDraw,grade);
    RTDataStellarOptionDrawRef option=NULL;SELECT_DRAW(options,StellarOptionDraw,option);
    RTDataStellarValuePoolRef values=RTRuntimeDataStellarValuePoolGet(d,option->ValuePool);
    if (!values) return false;
    RTDataStellarValueDrawRef value=NULL;SELECT_DRAW(values,StellarValueDraw,value);
    if (grade->Grade<1 || grade->Grade>5 || option->ForceID<1 || value->Value<0 ||
        option->ValueType!=value->ValueType || value->ValueType<1 || value->ValueType>2) return false;
    slot->Grade=(UInt8)grade->Grade;slot->ForceID=option->ForceID;slot->Value=value->Value;slot->ValueType=value->ValueType;
    return true;
}

static Bool Refuse(UInt32* error,UInt32 code) { if (error) *error=code;return false; }

Bool RTStellarLinkPrepareDetailed(RTRuntimeRef rt, const struct _RTStellarLinkInfo* current,
    RTCharacterInventoryInfoRef inventory, const struct _RTStellarLinkRequest* req,
    Int64 now, RTStellarDraw draw, Void* drawContext, struct _RTStellarLinkChange* change,UInt32* error) {
    if (error) *error=RUNTIME_STELLAR_INVALID_REQUEST;
    if (!rt || !rt->Context || !req || !inventory || !change || !change->Inventory || change->Inventory==inventory ||
        !RTStellarLinkValidate(rt->Context,current) || current->Revision==INT64_MAX ||
        inventory->Count>RUNTIME_INVENTORY_TOTAL_SIZE || !req->MaterialSlotCount || req->MaterialSlotCount>RUNTIME_INVENTORY_TOTAL_SIZE) return false;
    RTRuntimeDataContextRef d=rt->Context;
    RTDataStellarGroupRef group=RTRuntimeDataStellarGroupGet(d,req->Group);
    if (!group) return Refuse(error,RUNTIME_STELLAR_INVALID_GROUP);
    RTDataStellarLineRef line=group ? RTRuntimeDataStellarLineGet(group,req->Line) : NULL;
    if (!line) return Refuse(error,RUNTIME_STELLAR_INVALID_LINE);
    if (req->Transform && (req->Grade<1 || req->Grade>5)) return Refuse(error,RUNTIME_STELLAR_INVALID_LINK);
    Int32 size=LineSize(d,req->Group,req->Line);
    if (!size || req->Slot>=size) return Refuse(error,RUNTIME_STELLAR_INVALID_SLOT);
    for (Int32 s=0;s<req->Slot;s++) if (Find(current,req->Group,req->Line,(UInt8)s)<0) return Refuse(error,RUNTIME_STELLAR_INVALID_SLOT);
    for (Int32 l=0;l<group->StellarLineCount;l++) {
        Int32 previous=group->StellarLineList[l].ID;
        if (previous>=req->Line) continue;
        Int32 count=LineSize(d,req->Group,previous);
        if (!count) return false;
        for (Int32 s=0;s<count;s++) if (Find(current,req->Group,(UInt8)previous,(UInt8)s)<0) return Refuse(error,RUNTIME_STELLAR_INVALID_SLOT);
    }
    Int32 index=Find(current,req->Group,req->Line,req->Slot);
    if (index<0 && (req->Transform || current->Count==RUNTIME_STELLAR_MAX_SLOTS)) return Refuse(error,RUNTIME_STELLAR_INVALID_SLOT);
    Int32 itemID=0,needed=0;
    if (req->Transform) {
        for (Int32 g=0;g<d->StellarConversionGroupCount;g++) {
            RTDataStellarConversionGroupRef set=&d->StellarConversionGroupList[g];if (set->ID!=req->Group) continue;
            for (Int32 l=0;l<set->StellarConversionLineCount;l++) {
                RTDataStellarConversionLineRef row=&set->StellarConversionLineList[l];if (row->ID!=req->Line) continue;
                for (Int32 i=0;i<row->StellarConversionGradeCount;i++) if (row->StellarConversionGradeList[i].Grade==req->Grade) {
                    itemID=row->StellarConversionGradeList[i].ItemID;needed=row->StellarConversionGradeList[i].ItemCount;
                }
            }
        }
    } else {
        for (Int32 i=0;i<line->StellarGradeCount;i++) if (line->StellarGradeList[i].ItemCount==req->MaterialCount) {
            itemID=line->StellarGradeList[i].ItemID;needed=line->StellarGradeList[i].ItemCount;
        }
    }
    if (itemID<=0 || needed<=0) return Refuse(error,RUNTIME_STELLAR_INVALID_MATERIAL);
    UInt64 available=0;
    for (UInt32 i=0;i<req->MaterialSlotCount;i++) {
        if (req->MaterialSlots[i]>=RUNTIME_INVENTORY_TOTAL_SIZE) return false;
        for (UInt32 j=0;j<i;j++) if (req->MaterialSlots[i]==req->MaterialSlots[j]) return false;
        RTItemSlotRef item=RTInventoryGetSlot(rt,inventory,req->MaterialSlots[i]);
        if (!item || (item->Item.ID&RUNTIME_ITEM_MASK_INDEX)!=((UInt32)itemID&RUNTIME_ITEM_MASK_INDEX) ||
            item->ItemOptions>INT64_MAX || RTItemDurationIsExpired(item->ItemDuration,now)) return Refuse(error,RUNTIME_STELLAR_INVALID_MATERIAL);
        available+=(item->ItemOptions ? item->ItemOptions : 1)-(req->KeepOneUnit ? 1 : 0);
        if (available>INT64_MAX) return false;
    }
    if (available<(UInt32)needed) return Refuse(error,RUNTIME_STELLAR_MATERIAL_SHORTAGE);
    struct _RTStellarLinkInfo next=*current;
    if (index<0) index=next.Count++;
    struct _RTStellarLinkSlot slot=index<current->Count ? current->Slots[index] : (struct _RTStellarLinkSlot){0};
    slot.Group=req->Group;slot.Line=req->Line;slot.Slot=req->Slot;
    if (req->Transform) slot.Grade=req->Grade;
    else if (!Roll(d,req,draw,drawContext,&slot)) return Refuse(error,RUNTIME_STELLAR_TRY_AGAIN);
    next.Slots[index]=slot;
    if (!RTStellarLinkValidate(d,&next)) return false;
    struct _RTCharacterInventoryInfo consumed=*inventory;
    UInt64 remaining=needed;
    for (UInt32 i=0;i<req->MaterialSlotCount && remaining;i++) {
        RTItemSlotRef item=RTInventoryGetSlot(rt,&consumed,req->MaterialSlots[i]);
        UInt64 quantity=item->ItemOptions ? item->ItemOptions : 1;
        UInt64 take=MIN(remaining,quantity-(req->KeepOneUnit ? 1 : 0));remaining-=take;
        if (!take) continue;
        if (quantity==take) {
            RTInventoryClearSlot(rt,&consumed,item->SlotIndex);
            memset(&consumed.Slots[consumed.Count],0,sizeof(consumed.Slots[0]));
        } else item->ItemOptions=quantity-take;
    }
    *change->Inventory=consumed;change->State=next;change->Result=slot;
    if (error) *error=RUNTIME_STELLAR_SUCCESS;return true;
}

Bool RTStellarLinkPrepare(RTRuntimeRef rt,const struct _RTStellarLinkInfo* current,
    RTCharacterInventoryInfoRef inventory,const struct _RTStellarLinkRequest* req,
    Int64 now,RTStellarDraw draw,Void* drawContext,struct _RTStellarLinkChange* change) {
    return RTStellarLinkPrepareDetailed(rt,current,inventory,req,now,draw,drawContext,change,NULL);
}

static Void Apply(Int32* attrs, Int32 force, Int32 value) {
    if (force==1) attrs[RUNTIME_ATTRIBUTE_HP_MAX]+=value;
    else if (force==2) attrs[RUNTIME_ATTRIBUTE_MP_MAX]+=value;
    else if (force>0) RTApplyForceEffect(attrs,force,value);
}

Int32 RTStellarLinkStatBonus(RTRuntimeDataContextRef d, const struct _RTStellarLinkInfo* info, Int32 stat) {
    if (!RTStellarLinkValidate(d,info)) return 0;
    /* Existing Force enum: 45 STR, 46 INT, 47 DEX. Compute effective stats
     * before class slopes, without adding the bonus to persisted base stats. */
    Int32 force=stat==RUNTIME_CHARACTER_STAT_STR ? 45 : stat==RUNTIME_CHARACTER_STAT_INT ? 46 :
        stat==RUNTIME_CHARACTER_STAT_DEX ? 47 : 0;
    if (!force) return 0;
    Int64 value=0;
    for (Int32 i=0;i<info->Count;i++) if (info->Slots[i].ForceID==force) value+=info->Slots[i].Value;
    return (Int32)MIN(value,INT32_MAX);
}

Void RTStellarLinkApplyAttributes(RTRuntimeDataContextRef d, const struct _RTStellarLinkInfo* info, Int32* attrs) {
    if (!attrs || !RTStellarLinkValidate(d,info)) return;
    for (Int32 i=0;i<info->Count;i++) Apply(attrs,info->Slots[i].ForceID,info->Slots[i].Value);
    for (Int32 g=0;g<d->StellarSetGroupCount;g++) {
        RTDataStellarSetGroupRef group=&d->StellarSetGroupList[g];
        for (Int32 l=0;l<group->StellarSetLineCount;l++) {
            RTDataStellarSetLineRef line=&group->StellarSetLineList[l];
            Int32 size=LineSize(d,group->ID,line->ID),grade=0;Bool same=size>0;
            for (Int32 s=0;s<size;s++) {
                Int32 index=Find(info,group->ID,line->ID,(UInt8)s);
                if (index<0 || (grade && grade!=info->Slots[index].Grade)) { same=false;break; }
                grade=info->Slots[index].Grade;
            }
            if (!same) continue;
            for (Int32 i=0;i<line->StellarSetGradeCount;i++) if (line->StellarSetGradeList[i].Grade==grade) {
                Apply(attrs,line->StellarSetGradeList[i].ForceID1,line->StellarSetGradeList[i].ForceValue1);
                Apply(attrs,line->StellarSetGradeList[i].ForceID2,line->StellarSetGradeList[i].ForceValue2);
            }
        }
    }
}

static RTDataStellarCrystalOptionRef FindCrystalOption(RTRuntimeDataContextRef d, Int32 grade, Int32 optID, Int32 optLevel) {
    if (!d) return NULL;
    for (Int32 i = 0; i < d->StellarCrystalOptionCount; i++) {
        RTDataStellarCrystalOptionRef row = &d->StellarCrystalOptionList[i];
        if (row->Grade == grade && row->OptionID == optID && row->OptionLevel == optLevel) return row;
    }
    return NULL;
}

static RTDataStellarBuffOptionRef FindBuffOption(RTRuntimeDataContextRef d, Int32 slot, Int32 optID, Int32 optGrade) {
    if (!d) return NULL;
    for (Int32 i = 0; i < d->StellarBuffOptionCount; i++) {
        RTDataStellarBuffOptionRef row = &d->StellarBuffOptionList[i];
        if (row->Slot == slot && row->OptionID == optID && row->Grade == optGrade) return row;
    }
    return NULL;
}

Bool RTStellarForceGetCrystalGrade(RTRuntimeRef rt, UInt32 itemID, Int32* outGrade) {
    if (!itemID || !outGrade) return false;
    if (rt) {
        RTItemDataRef data = RTRuntimeGetItemDataByIndex(rt, itemID);
        if (data) {
            if (data->ItemType != 198 || data->Options[0] < 0 || data->Options[0] > 4) return false;
            *outGrade = data->Options[0];
            return true;
        }
    }
    UInt32 baseIdx = itemID & 0xFFFF;
    if (baseIdx >= 4055 && baseIdx <= 4059) {
        *outGrade = (Int32)(baseIdx - 4055);
        return true;
    }
    return false;
}

Int32 RTStellarForceGetCrystalLevel(RTRuntimeDataContextRef d, Int32 grade, UInt64 itemOptions) {
    if (!d || grade < 0 || grade > 4) return 0;
    Int32 optID = (Int32)(itemOptions & 0x3F);
    if (optID < 1 || optID > 19) return 0;
    Int32 totalLevel = 0;
    for (Int32 j = 0; j < RUNTIME_STELLAR_FORCE_MAX_CRAFT_COUNT; j++) {
        Int32 optLev = (Int32)((itemOptions >> (6 + 4 * j)) & 0xF);
        if (optLev <= 0) break;
        RTDataStellarCrystalOptionRef opt = FindCrystalOption(d, grade, optID, optLev);
        if (!opt) continue;
        RTDataStellarJewelLevelRef jewel = RTRuntimeDataStellarJewelLevelGet(d, opt->JewelGrade);
        if (jewel && jewel->ForceLevel > 0) totalLevel += jewel->ForceLevel;
    }
    return totalLevel;
}

Int32 RTStellarForceGetPresetLevelSum(RTRuntimeRef rt, const struct _RTStellarForceInfo* info, UInt32 presetIndex) {
    if (!rt || !rt->Context || !info || presetIndex >= RUNTIME_STELLAR_FORCE_PRESET_COUNT) return 0;
    Int32 sum = 0;
    for (Int32 s = 0; s < RUNTIME_STELLAR_FORCE_CRYSTAL_SLOTS; s++) {
        const struct _RTStellarForceCrystalSlot* slot = &info->Presets[presetIndex][s];
        if (!slot->ItemID) continue;
        Int32 grade = 0;
        if (!RTStellarForceGetCrystalGrade(rt, (UInt32)slot->ItemID, &grade)) continue;
        sum += RTStellarForceGetCrystalLevel(rt->Context, grade, slot->ItemOptions);
    }
    Int32 maxLimit = rt->Context->StellarForceLimitCount > 0 ? rt->Context->StellarForceLimitList[0].MaxLevel : 250;
    if (sum > maxLimit) sum = maxLimit;
    return sum;
}

Bool RTStellarForceValidate(RTRuntimeRef rt, const struct _RTStellarForceInfo* info) {
    if (!rt || !rt->Context || !info || !info->Loaded || info->Revision > INT64_MAX ||
        info->ActivePreset >= RUNTIME_STELLAR_FORCE_PRESET_COUNT) return false;
    for (Int32 p = 0; p < RUNTIME_STELLAR_FORCE_PRESET_COUNT; p++) {
        for (Int32 s = 0; s < RUNTIME_STELLAR_FORCE_CRYSTAL_SLOTS; s++) {
            const struct _RTStellarForceCrystalSlot* slot = &info->Presets[p][s];
            if (!slot->ItemID) continue;
            Int32 grade = 0;
            if (!RTStellarForceGetCrystalGrade(rt, (UInt32)slot->ItemID, &grade)) return false;
            Int32 optID = (Int32)(slot->ItemOptions & 0x3F);
            if (optID < 1 || optID > 19) return false;
        }
    }
    for (Int32 b = 0; b < RUNTIME_STELLAR_FORCE_BUFF_SLOTS; b++) {
        const struct _RTStellarForceBuffSlot* buff = &info->BuffSlots[b];
        if (buff->Slot != (UInt8)b) return false;
        if (buff->OptionID == 0 && buff->OptionGrade == 0) continue;
        if (buff->OptionID < 1 || buff->OptionID > 8 || buff->OptionGrade < 1 || buff->OptionGrade > 10) return false;
        if (!FindBuffOption(rt->Context, b, buff->OptionID, buff->OptionGrade)) return false;
    }
    return true;
}

static Bool ConsumeMaterialSlots(
    RTRuntimeRef rt,
    const struct _RTCharacterInventoryInfo* inventory,
    Int32 materialID,
    Int32 needed,
    Int32 forbiddenSlot,
    UInt32 materialSlotCount,
    const UInt16* materialSlots,
    Int64 now,
    struct _RTCharacterInventoryInfo* outInventory,
    UInt8* outResult
) {
    if (materialID <= 0 || needed <= 0 || !materialSlotCount || materialSlotCount > RUNTIME_INVENTORY_TOTAL_SIZE || !materialSlots) {
        if (outResult) *outResult = RUNTIME_STELLAR_FORCE_RESULT_FAIL;
        return false;
    }
    UInt64 available = 0;
    for (UInt32 i = 0; i < materialSlotCount; i++) {
        if (materialSlots[i] >= RUNTIME_INVENTORY_TOTAL_SIZE || (Int32)materialSlots[i] == forbiddenSlot) {
            if (outResult) *outResult = RUNTIME_STELLAR_FORCE_RESULT_FAIL;
            return false;
        }
        for (UInt32 j = 0; j < i; j++) {
            if (materialSlots[j] == materialSlots[i]) {
                if (outResult) *outResult = RUNTIME_STELLAR_FORCE_RESULT_FAIL;
                return false;
            }
        }
        RTItemSlotRef item = RTInventoryGetSlot(rt, (RTCharacterInventoryInfoRef)inventory, materialSlots[i]);
        if (!item || (item->Item.ID & RUNTIME_ITEM_MASK_INDEX) != ((UInt32)materialID & RUNTIME_ITEM_MASK_INDEX) ||
            item->ItemOptions > INT64_MAX || RTItemDurationIsExpired(item->ItemDuration, now)) {
            if (outResult) *outResult = RUNTIME_STELLAR_FORCE_RESULT_NOT_ENOUGH_COST;
            return false;
        }
        available += item->ItemOptions ? item->ItemOptions : 1;
        if (available > INT64_MAX) return false;
    }
    if (available < (UInt64)needed) {
        if (outResult) *outResult = RUNTIME_STELLAR_FORCE_RESULT_NOT_ENOUGH_COST;
        return false;
    }
    struct _RTCharacterInventoryInfo consumed = *inventory;
    UInt64 remaining = (UInt64)needed;
    for (UInt32 i = 0; i < materialSlotCount && remaining > 0; i++) {
        RTItemSlotRef item = RTInventoryGetSlot(rt, &consumed, materialSlots[i]);
        UInt64 quantity = item->ItemOptions ? item->ItemOptions : 1;
        UInt64 take = MIN(remaining, quantity);
        remaining -= take;
        if (quantity == take) {
            RTInventoryClearSlot(rt, &consumed, item->SlotIndex);
            memset(&consumed.Slots[consumed.Count], 0, sizeof(consumed.Slots[0]));
        } else {
            item->ItemOptions = quantity - take;
        }
    }
    *outInventory = consumed;
    return true;
}

static Int32 DrawWeighted(Int32 count, const Int32* ids, const Int32* weights, Int32 fallbackMin, Int32 fallbackMax, RTStellarDraw draw, Void* drawContext) {
    if (!draw) return -1;
    if (count > 0) {
        UInt64 total = 0;
        for (Int32 i = 0; i < count; i++) {
            if (weights[i] < 0) return -1;
            total += (UInt32)weights[i];
        }
        UInt32 ticket = 0;
        if (!total || total > UINT32_MAX || !draw(drawContext, (UInt32)total, &ticket) || ticket >= total) return -1;
        UInt64 cursor = 0;
        for (Int32 i = 0; i < count; i++) {
            cursor += (UInt32)weights[i];
            if (ticket < cursor) return ids[i];
        }
        return -1;
    }
    UInt32 span = (UInt32)(fallbackMax - fallbackMin + 1);
    UInt32 ticket = 0;
    if (!draw(drawContext, span, &ticket) || ticket >= span) return -1;
    return fallbackMin + (Int32)ticket;
}

Bool RTStellarForcePrepareCraft(
    RTRuntimeRef rt,
    const struct _RTStellarForceInfo* current,
    RTCharacterInventoryInfoRef inventory,
    UInt16 crystalInventorySlot,
    UInt32 materialSlotCount,
    const UInt16* materialSlots,
    Int64 now,
    RTStellarDraw draw,
    Void* drawContext,
    struct _RTStellarForceChange* change,
    UInt8* outResult
) {
    if (outResult) *outResult = RUNTIME_STELLAR_FORCE_RESULT_FAIL;
    if (!rt || !rt->Context || !current || !inventory || !change || !change->Inventory ||
        change->Inventory == inventory || !RTStellarForceValidate(rt, current) ||
        current->Revision == INT64_MAX || crystalInventorySlot >= RUNTIME_INVENTORY_TOTAL_SIZE) return false;

    RTRuntimeDataContextRef d = rt->Context;
    RTItemSlotRef crystal = RTInventoryGetSlot(rt, inventory, crystalInventorySlot);
    Int32 grade = 0;
    if (!crystal || !RTStellarForceGetCrystalGrade(rt, crystal->Item.ID, &grade) ||
        RTItemDurationIsExpired(crystal->ItemDuration, now)) {
        if (outResult) *outResult = RUNTIME_STELLAR_FORCE_RESULT_UPGRADE_CONDITION;
        return false;
    }

    Int32 optID = (Int32)(crystal->ItemOptions & 0x3F);
    Int32 craftCount = 0;
    for (Int32 j = 0; j < RUNTIME_STELLAR_FORCE_MAX_CRAFT_COUNT; j++) {
        Int32 lev = (Int32)((crystal->ItemOptions >> (6 + 4 * j)) & 0xF);
        if (lev > 0) {
            if (j != craftCount) return false;
            craftCount++;
        }
    }
    if (craftCount >= RUNTIME_STELLAR_FORCE_MAX_CRAFT_COUNT || (craftCount > 0 && (optID < 1 || optID > 19))) {
        if (outResult) *outResult = RUNTIME_STELLAR_FORCE_RESULT_UPGRADE_CONDITION;
        return false;
    }

    RTDataStellarCrystalMaterialRef mat = RTRuntimeDataStellarCrystalMaterialGet(d, grade);
    RTDataStellarCrystalCraftRef craft = RTRuntimeDataStellarCrystalCraftGet(d, grade, craftCount);
    if (!mat || !craft || mat->ItemID <= 0 || craft->MaterialCost <= 0) return false;

    struct _RTCharacterInventoryInfo nextInv;
    if (!ConsumeMaterialSlots(rt, inventory, mat->ItemID, craft->MaterialCost, (Int32)crystalInventorySlot,
            materialSlotCount, materialSlots, now, &nextInv, outResult)) {
        return false;
    }

    if (craftCount == 0) {
        Int32 ids[32], weights[32];
        for (Int32 i = 0; i < d->StellarCrystalOptionDrawCount && i < 32; i++) {
            ids[i] = d->StellarCrystalOptionDrawList[i].OptionID;
            weights[i] = d->StellarCrystalOptionDrawList[i].Weight;
        }
        optID = DrawWeighted(d->StellarCrystalOptionDrawCount, ids, weights, 1, 19, draw, drawContext);
        if (optID < 1 || optID > 19) return false;
    }

    Int32 levIds[16], levWeights[16];
    for (Int32 i = 0; i < d->StellarCrystalLevelDrawCount && i < 16; i++) {
        levIds[i] = d->StellarCrystalLevelDrawList[i].Level;
        levWeights[i] = d->StellarCrystalLevelDrawList[i].Weight;
    }
    Int32 optLev = DrawWeighted(d->StellarCrystalLevelDrawCount, levIds, levWeights, 1, 10, draw, drawContext);
    if (optLev < 1 || optLev > 10 || !FindCrystalOption(d, grade, optID, optLev)) return false;

    RTItemSlotRef updatedCrystal = RTInventoryGetSlot(rt, &nextInv, crystalInventorySlot);
    if (!updatedCrystal) return false;
    UInt64 newOpts = updatedCrystal->ItemOptions;
    newOpts = (newOpts & ~0x3FULL) | ((UInt64)optID & 0x3FULL);
    Int32 shift = 6 + 4 * craftCount;
    newOpts = (newOpts & ~(0xFULL << shift)) | (((UInt64)optLev & 0xFULL) << shift);
    updatedCrystal->ItemOptions = newOpts;

    *change->Inventory = nextInv;
    change->State = *current;
    change->NewItemOptions = newOpts;
    if (outResult) *outResult = RUNTIME_STELLAR_FORCE_RESULT_SUCCESS;
    return true;
}

Bool RTStellarForcePrepareBuffRoll(
    RTRuntimeRef rt,
    const struct _RTStellarForceInfo* current,
    RTCharacterInventoryInfoRef inventory,
    UInt16 buffSlot,
    UInt32 materialSlotCount,
    const UInt16* materialSlots,
    Int64 now,
    RTStellarDraw draw,
    Void* drawContext,
    struct _RTStellarForceChange* change,
    UInt8* outResult
) {
    if (outResult) *outResult = RUNTIME_STELLAR_FORCE_RESULT_FAIL;
    if (!rt || !rt->Context || !current || !inventory || !change || !change->Inventory ||
        change->Inventory == inventory || !RTStellarForceValidate(rt, current) ||
        current->Revision == INT64_MAX || buffSlot >= RUNTIME_STELLAR_FORCE_BUFF_SLOTS) return false;

    RTRuntimeDataContextRef d = rt->Context;
    RTDataStellarBuffSlotRef slotDef = RTRuntimeDataStellarBuffSlotGet(d, (Int32)buffSlot);
    if (!slotDef || d->StellarForceBuffCount < 1) return false;
    Int32 materialID = d->StellarForceBuffList[0].MaterialID;

    Int32 levelSum = RTStellarForceGetPresetLevelSum(rt, current, current->ActivePreset);
    if (current->BuffSlots[buffSlot].OptionID == 0 && levelSum < slotDef->RequiredLevelSum) {
        if (outResult) *outResult = RUNTIME_STELLAR_FORCE_RESULT_ROLL_CONDITION;
        return false;
    }

    struct _RTCharacterInventoryInfo nextInv;
    if (!ConsumeMaterialSlots(rt, inventory, materialID, slotDef->OpenCost, -1,
            materialSlotCount, materialSlots, now, &nextInv, outResult)) {
        return false;
    }

    Int32 optIds[16], optWeights[16];
    for (Int32 i = 0; i < d->StellarBuffOptionDrawCount && i < 16; i++) {
        optIds[i] = d->StellarBuffOptionDrawList[i].OptionID;
        optWeights[i] = d->StellarBuffOptionDrawList[i].Weight;
    }
    Int32 optID = DrawWeighted(d->StellarBuffOptionDrawCount, optIds, optWeights, 1, 8, draw, drawContext);

    Int32 gradeIds[16], gradeWeights[16];
    for (Int32 i = 0; i < d->StellarBuffGradeDrawCount && i < 16; i++) {
        gradeIds[i] = d->StellarBuffGradeDrawList[i].Grade;
        gradeWeights[i] = d->StellarBuffGradeDrawList[i].Weight;
    }
    Int32 optGrade = DrawWeighted(d->StellarBuffGradeDrawCount, gradeIds, gradeWeights, 1, 10, draw, drawContext);
    if (optID < 1 || optID > 8 || optGrade < 1 || optGrade > 10 ||
        !FindBuffOption(d, (Int32)buffSlot, optID, optGrade)) return false;

    struct _RTStellarForceInfo nextState = *current;
    nextState.BuffSlots[buffSlot].Slot = (UInt8)buffSlot;
    nextState.BuffSlots[buffSlot].OptionID = (UInt8)optID;
    nextState.BuffSlots[buffSlot].OptionGrade = (UInt8)optGrade;
    if (!RTStellarForceValidate(rt, &nextState)) return false;

    *change->Inventory = nextInv;
    change->State = nextState;
    change->RolledBuff = nextState.BuffSlots[buffSlot];
    if (outResult) *outResult = RUNTIME_STELLAR_FORCE_RESULT_SUCCESS;
    return true;
}

Bool RTStellarForcePrepareEquip(
    RTRuntimeRef rt,
    const struct _RTStellarForceInfo* current,
    RTCharacterInventoryInfoRef inventory,
    UInt16 command,
    UInt32 presetIndex,
    UInt16 crystalSlot,
    UInt16 inventorySlot,
    Int64 now,
    struct _RTStellarForceChange* change,
    UInt8* outResult
) {
    if (outResult) *outResult = RUNTIME_STELLAR_FORCE_RESULT_FAIL;
    if (!rt || !rt->Context || !current || !inventory || !change || !change->Inventory ||
        change->Inventory == inventory || !RTStellarForceValidate(rt, current) ||
        current->Revision == INT64_MAX || presetIndex >= RUNTIME_STELLAR_FORCE_PRESET_COUNT ||
        crystalSlot >= RUNTIME_STELLAR_FORCE_CRYSTAL_SLOTS || inventorySlot >= RUNTIME_INVENTORY_TOTAL_SIZE) return false;

    struct _RTCharacterInventoryInfo nextInv = *inventory;
    struct _RTStellarForceInfo nextState = *current;
    struct _RTStellarForceCrystalSlot* equipped = &nextState.Presets[presetIndex][crystalSlot];
    RTItemSlotRef invItem = RTInventoryGetSlot(rt, &nextInv, inventorySlot);

    if (command == 3066) { /* Equip */
        Int32 grade = 0;
        if (equipped->ItemID != 0 || !invItem || !RTStellarForceGetCrystalGrade(rt, invItem->Item.ID, &grade) ||
            (invItem->ItemOptions & 0x3F) < 1 || RTItemDurationIsExpired(invItem->ItemDuration, now)) return false;
        equipped->ItemID = invItem->Item.ID;
        equipped->ItemSerial = invItem->ItemDuration.Serial;
        equipped->ItemOptions = invItem->ItemOptions;
        RTInventoryClearSlot(rt, &nextInv, inventorySlot);
        memset(&nextInv.Slots[nextInv.Count], 0, sizeof(nextInv.Slots[0]));
    } else if (command == 3067) { /* Unequip */
        if (equipped->ItemID == 0 || invItem != NULL) return false;
        struct _RTItemSlot newSlot = { 0 };
        newSlot.SlotIndex = inventorySlot;
        newSlot.Item.ID = (UInt32)equipped->ItemID;
        newSlot.ItemDuration.Serial = equipped->ItemSerial;
        newSlot.ItemOptions = equipped->ItemOptions;
        if (!RTInventorySetSlot(rt, &nextInv, &newSlot)) return false;
        memset(equipped, 0, sizeof(*equipped));
    } else if (command == 3068) { /* Swap */
        Int32 grade = 0;
        if (equipped->ItemID == 0 || !invItem || !RTStellarForceGetCrystalGrade(rt, invItem->Item.ID, &grade) ||
            (invItem->ItemOptions & 0x3F) < 1 || RTItemDurationIsExpired(invItem->ItemDuration, now)) return false;
        struct _RTStellarForceCrystalSlot prev = *equipped;
        equipped->ItemID = invItem->Item.ID;
        equipped->ItemSerial = invItem->ItemDuration.Serial;
        equipped->ItemOptions = invItem->ItemOptions;
        invItem->Item.ID = (UInt32)prev.ItemID;
        invItem->ItemDuration.Serial = prev.ItemSerial;
        invItem->ItemOptions = prev.ItemOptions;
    } else {
        return false;
    }

    if (!RTStellarForceValidate(rt, &nextState)) return false;
    *change->Inventory = nextInv;
    change->State = nextState;
    if (outResult) *outResult = RUNTIME_STELLAR_FORCE_RESULT_SUCCESS;
    return true;
}

Bool RTStellarForcePreparePresetSwitch(
    RTRuntimeRef rt,
    const struct _RTStellarForceInfo* current,
    RTCharacterInventoryInfoRef inventory,
    UInt32 presetIndex,
    struct _RTStellarForceChange* change,
    UInt8* outResult
) {
    if (outResult) *outResult = RUNTIME_STELLAR_FORCE_RESULT_PRESET_CHANGE;
    if (!rt || !rt->Context || !current || !inventory || !change || !change->Inventory ||
        change->Inventory == inventory || !RTStellarForceValidate(rt, current) ||
        current->Revision == INT64_MAX || presetIndex >= RUNTIME_STELLAR_FORCE_PRESET_COUNT) return false;

    struct _RTStellarForceInfo nextState = *current;
    nextState.ActivePreset = presetIndex;
    *change->Inventory = *inventory;
    change->State = nextState;
    if (outResult) *outResult = RUNTIME_STELLAR_FORCE_RESULT_SUCCESS;
    return true;
}

static Void AccumulateStellarForceOptions(
    RTRuntimeRef rt,
    const struct _RTStellarForceInfo* info,
    Timestamp nowMs,
    double forceTotals[256]
) {
    memset(forceTotals, 0, sizeof(double) * 256);
    if (!RTStellarForceValidate(rt, info)) return;
    RTRuntimeDataContextRef d = rt->Context;
    UInt32 preset = info->ActivePreset;
    for (Int32 s = 0; s < RUNTIME_STELLAR_FORCE_CRYSTAL_SLOTS; s++) {
        const struct _RTStellarForceCrystalSlot* slot = &info->Presets[preset][s];
        if (!slot->ItemID) continue;
        Int32 grade = 0;
        if (!RTStellarForceGetCrystalGrade(rt, (UInt32)slot->ItemID, &grade)) continue;
        Int32 optID = (Int32)(slot->ItemOptions & 0x3F);
        for (Int32 j = 0; j < RUNTIME_STELLAR_FORCE_MAX_CRAFT_COUNT; j++) {
            Int32 optLev = (Int32)((slot->ItemOptions >> (6 + 4 * j)) & 0xF);
            if (optLev <= 0) break;
            RTDataStellarCrystalOptionRef opt = FindCrystalOption(d, grade, optID, optLev);
            if (opt && opt->ForceID > 0 && opt->ForceID < 256) {
                forceTotals[opt->ForceID] += (double)opt->Value;
            }
        }
    }
    if (info->StarFallUntil > nowMs) {
        Int32 levelSum = RTStellarForceGetPresetLevelSum(rt, info, preset);
        for (Int32 b = 0; b < RUNTIME_STELLAR_FORCE_BUFF_SLOTS; b++) {
            const struct _RTStellarForceBuffSlot* buff = &info->BuffSlots[b];
            if (!buff->OptionID || !buff->OptionGrade) continue;
            RTDataStellarBuffSlotRef slotDef = RTRuntimeDataStellarBuffSlotGet(d, b);
            if (!slotDef || levelSum < slotDef->RequiredLevelSum) continue;
            RTDataStellarBuffOptionRef opt = FindBuffOption(d, b, buff->OptionID, buff->OptionGrade);
            if (opt && opt->ForceID > 0 && opt->ForceID < 256) {
                forceTotals[opt->ForceID] += (double)opt->Value;
            }
        }
    }
}

Int32 RTStellarForceStatBonus(RTRuntimeRef rt, const struct _RTStellarForceInfo* info, Int32 stat, Timestamp nowMs) {
    Int32 force = stat == RUNTIME_CHARACTER_STAT_STR ? 45 : stat == RUNTIME_CHARACTER_STAT_INT ? 46 :
        stat == RUNTIME_CHARACTER_STAT_DEX ? 47 : 0;
    if (!force) return 0;
    double totals[256];
    AccumulateStellarForceOptions(rt, info, nowMs, totals);
    return (Int32)totals[force];
}

Void RTStellarForceApplyAttributes(RTRuntimeRef rt, const struct _RTStellarForceInfo* info, Int32* attrs, Timestamp nowMs) {
    if (!attrs || !RTStellarForceValidate(rt, info)) return;
    double totals[256];
    AccumulateStellarForceOptions(rt, info, nowMs, totals);
    for (Int32 force = 1; force < 256; force++) {
        Int32 value = (Int32)totals[force];
        if (value > 0) Apply(attrs, force, value);
    }
}
