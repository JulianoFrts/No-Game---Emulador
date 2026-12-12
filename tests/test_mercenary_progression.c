#include "RuntimeLib/MercenaryProgression.h"
#include "WorldSvr/MercenaryProtocol.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>

static struct _RTItemData card={.ItemType=RUNTIME_ITEM_TYPE_MERCENARY_CARD,.Width=1,.Height=1};
static struct _RTItemData kit={.ItemType=RUNTIME_ITEM_TYPE_MERCENARY_SEAL_KIT,.Width=1,.Height=1};
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef rt,Int32 id) { return id==33555575 ? &card : id==33556177 ? &kit : NULL; }
static UInt32 ticket;static Bool rngOK=true;
static Bool draw(Void* context,UInt32 bound,UInt32* result) { assert(bound==1000);if (!rngOK) return false;*result=ticket;return true; }

int main(void) {
    RTRuntimeRef rt=calloc(1,sizeof(*rt));rt->Context=RTRuntimeDataContextCreate();
    RTRuntimeDataContextRef d=rt->Context;d->MercenaryDefinitionCount=1;
    RTDataMercenaryDefinitionRef def=&d->MercenaryDefinitionList[0];def->ID=7;def->CardItemID=33555575;def->MercenaryGradeCount=2;
    for (Int32 g=0;g<2;g++) {
        RTDataMercenaryGradeRef grade=&def->MercenaryGradeList[g];grade->Grade=g+1;grade->MercenaryLevelCount=2;
        for (Int32 l=0;l<2;l++) grade->MercenaryLevelList[l]=(struct _RTDataMercenaryLevel){.Level=l+1,.LevelItemID=67108895,.LevelItemCount=3,.SuccessRate=500};
    }
    d->MercenaryLimitCount=1;d->MercenaryLimitList[0]=(struct _RTDataMercenaryLimit){.ID=7,.MaxGrade=2,.MaxLevel=2};
    d->MercenaryPromotionCount=1;d->MercenaryPromotionList[0]=(struct _RTDataMercenaryPromotion){.ID=7,.Grade=1,.ItemID=33555560,.ItemCount=2,.SuccessRate=1000};
    d->MercenaryCreationCount=1;d->MercenaryCreationList[0]=(struct _RTDataMercenaryCreation){.ID=7,.ItemID=33555565,.ItemCount=3};
    struct _RTMercenaryInfo state={.Loaded=true,.Count=1};state.Slots[0]=(struct _RTMercenaryOwnedSlot){7,1,1};
    struct _RTCharacterInventoryInfo inventory={.Count=2},next={0};
    inventory.Slots[0]=(struct _RTItemSlot){.Item.ID=67108895,.ItemOptions=2,.SlotIndex=9};
    inventory.Slots[1]=(struct _RTItemSlot){.Item.ID=67108895,.ItemOptions=2,.SlotIndex=10};
    struct _RTMercenaryProgressRequest request={.Command=2752,.ID=7,.Count=2,.Slots={9,10}};
    struct _RTMercenaryChange change={.Inventory=&next};
    assert(RTMercenaryPrepareProgress(rt,&state,&inventory,&request,0,draw,NULL,&change)==0);
    assert(change.State.Slots[0].Level==2 && next.Count==1 && next.Slots[0].ItemOptions==1 && next.Slots[0].SlotIndex==10);
    assert(state.Slots[0].Level==1 && inventory.Count==2);
    ticket=999;assert(RTMercenaryPrepareProgress(rt,&state,&inventory,&request,0,draw,NULL,&change)==9);
    assert(change.State.Slots[0].Level==1 && next.Count==1); /* failed roll still consumes exactly three */
    struct _RTCharacterInventoryInfo before=next;
    rngOK=false;assert(RTMercenaryPrepareProgress(rt,&state,&inventory,&request,0,draw,NULL,&change)==8 && !memcmp(&before,&next,sizeof next));rngOK=true;
    request.Slots[1]=9;assert(RTMercenaryPrepareProgress(rt,&state,&inventory,&request,0,draw,NULL,&change)==8);request.Slots[1]=10;
    request.Command=2751;assert(RTMercenaryPrepareProgress(rt,&state,&inventory,&request,0,draw,NULL,&change)!=0); /* need max level */
    state.Slots[0].Level=2;inventory.Slots[0].Item.ID=inventory.Slots[1].Item.ID=33555560;ticket=0;
    assert(RTMercenaryPrepareProgress(rt,&state,&inventory,&request,0,draw,NULL,&change)==0);
    assert(change.State.Slots[0].Grade==2 && change.State.Slots[0].Level==1 && next.Count==1 && next.Slots[0].ItemOptions==2);
    state=change.State;assert(RTMercenaryPrepareProgress(rt,&state,&inventory,&request,0,draw,NULL,&change)!=0);

    /* Craft is an inventory operation; owning this mercenary doesn't consume it or add another roster entry. */
    inventory.Slots[0].Item.ID=inventory.Slots[1].Item.ID=33555565;
    request.Command=2750;request.Destination=11;
    struct _RTItemSlot result={0};
    assert(RTMercenaryPrepareCraft(rt,&state,&inventory,&request,0,&change,&result)==0);
    assert(change.State.Count==1 && next.Count==2 && result.Item.ID==33555575 && result.SlotIndex==11);
    request.Destination=10;assert(RTMercenaryPrepareCraft(rt,&state,&inventory,&request,0,&change,&result)!=0);
    request.Destination=11;state.Count=0;
    assert(RTMercenaryPrepareCraft(rt,&state,&inventory,&request,0,&change,&result)==0 && !change.State.Count);

    UInt8 frame[]={0xe2,0xb7,17,0,0,0,0,0,0xc0,10,7,2,0,9,0,10,0};
    assert(MercenaryParseProgress(frame,sizeof frame,&request) && request.Command==2752 && request.Count==2);
    frame[15]=9;assert(!MercenaryParseProgress(frame,sizeof frame,&request));frame[15]=10;
    assert(!MercenaryParseProgress(frame,sizeof frame-1,&request));
    UInt8 reply[38];assert(MercenaryBuildProgressResult(reply,sizeof reply,2752,9,NULL)==8 && MercenaryRead16(reply+6)==9);
    assert(MercenaryBuildProgressResult(reply,sizeof reply,2750,0,&result)==38 && MercenaryRead32(reply+8)==33555575);
    /* 2777 desligar: so Transcendencia, nao invocado; carta com grau<<8|nivel no slot livre e elenco diminui */
    state.Count=1;state.Slots[0]=(struct _RTMercenaryOwnedSlot){7,2,1};state.Revision=5;
    struct _RTMercenaryActiveInfo active={0};
    def->Category=1;assert(RTMercenaryPrepareUnbind(rt,&state,&active,&inventory,7,20,&change,&result)!=0); /* nao e Transcendencia */
    def->Category=RUNTIME_MERCENARY_CATEGORY_TRANSCENDENCE;
    active.Count=1;active.Slots[0].ID=7;assert(RTMercenaryPrepareUnbind(rt,&state,&active,&inventory,7,20,&change,&result)!=0); /* invocado */
    active.Count=0;
    assert(RTMercenaryPrepareUnbind(rt,&state,&active,&inventory,7,9,&change,&result)!=0);  /* slot ocupado */
    assert(RTMercenaryPrepareUnbind(rt,&state,&active,&inventory,8,20,&change,&result)!=0); /* nao possui */
    assert(RTMercenaryPrepareUnbind(rt,&state,&active,&inventory,7,20,&change,&result)==0);
    assert(!change.State.Count && result.Item.ID==33555575 && result.ItemOptions==0x0201 && result.SlotIndex==20 && next.Count==inventory.Count+1);
    assert(state.Count==1); /* entrada intacta ate o commit */
    UInt8 unbind[40];assert(MercenaryBuildUnbindResult(unbind,sizeof unbind,0,&result)==40 && !MercenaryRead32(unbind+6));
    assert(MercenaryRead32(unbind+10)==33555575 && unbind[26]==1 && unbind[27]==2 && MercenaryRead16(unbind+34)==20);
    UInt8 unbindRequest[]={0xe2,0xb7,16,0,0,0,0,0,0xd9,10,7,0,0,0,20,0};UInt32 unbindID=0;UInt16 unbindSlot=0;
    assert(MercenaryParseUnbind(unbindRequest,sizeof unbindRequest,&unbindID,&unbindSlot) && unbindID==7 && unbindSlot==20);
    assert(!MercenaryParseUnbind(unbindRequest,sizeof unbindRequest-1,&unbindID,&unbindSlot));
    /* 2778: selo = bit 28 do serial. Selar gasta um kit (tipo 166) e so vale para Transcendencia; romper nao gasta nada. */
    struct _RTCharacterInventoryInfo bag={.Count=2},out={0};UInt64 serial=0;
    bag.Slots[0]=(struct _RTItemSlot){.Item.ID=33555575,.ItemOptions=0x0201,.SlotIndex=20};
    bag.Slots[1]=(struct _RTItemSlot){.Item.ID=33556177,.ItemOptions=2,.SlotIndex=21};
    assert(RTMercenaryPrepareSeal(rt,&bag,20,0,0,&out,&serial)!=0);            /* nao selada: nada a romper */
    assert(RTMercenaryPrepareSeal(rt,&bag,20,21,0,&out,&serial)==0);
    assert(serial==(33555575ULL|RUNTIME_ITEM_MASK_MERCENARY_SEALED) && out.Count==2 && out.Slots[1].ItemOptions==1);
    assert(out.Slots[0].ItemOptions==0x0201 && bag.Slots[0].Item.Serial==33555575); /* progresso mantido; entrada intacta */
    bag=out;assert(RTMercenaryPrepareSeal(rt,&bag,20,21,0,&out,&serial)!=0);  /* ja selada */
    assert(RTMercenaryPrepareSeal(rt,&bag,20,0,0,&out,&serial)==0 && serial==33555575 && out.Slots[1].ItemOptions==1);
    def->Category=1;bag.Slots[0].Item.Serial=33555575;
    assert(RTMercenaryPrepareSeal(rt,&bag,20,21,0,&out,&serial)!=0);           /* so Transcendencia */
    def->Category=RUNTIME_MERCENARY_CATEGORY_TRANSCENDENCE;
    assert(RTMercenaryPrepareSeal(rt,&bag,21,0,0,&out,&serial)!=0);            /* alvo nao e carta */
    UInt8 sealRequest[]={0xe2,0xb7,18,0,0,0,0,0,0xda,10,20,0,0,0,21,0,0,0};UInt16 c=0,k=0;
    assert(MercenaryParseSeal(sealRequest,sizeof sealRequest,&c,&k) && c==20 && k==21);
    UInt8 sealReply[18];assert(MercenaryBuildSealResult(sealReply,sizeof sealReply,0,33555575ULL|RUNTIME_ITEM_MASK_MERCENARY_SEALED)==18);
    assert(!MercenaryRead32(sealReply+6) && MercenaryRead32(sealReply+10)==(33555575u|0x10000000u));
    RTRuntimeDataContextDestroy(d);free(rt);puts("mercenary level/rank/craft/unbind/seal atomic materials, RNG and native wire: OK");return 0;
}
