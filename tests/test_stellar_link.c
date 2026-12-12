#include "stellar_fixture.h"
#include "RuntimeLib/StellarLink.h"
#include "RuntimeLib/Character.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>

static Bool draw(Void* context, UInt32 bound, UInt32* ticket) {
    unsigned* step=context; assert(bound); *ticket=0; ++*step; return true;
}
static Bool fail_draw(Void* context, UInt32 bound, UInt32* ticket) { return false; }

Bool RTRuntimeDataContextLoadArchive(RTRuntimeDataContextRef Context, Archive* Archive);

int main(int argc, char** argv) {
    if (argc == 3) {
        RTRuntimeRef runtime=calloc(1,sizeof(*runtime));runtime->Context=RTRuntimeDataContextCreate();
        for (int i=1;i<3;i++) {
            Archive archive;ArchiveLoadEmpty(&archive);
            assert(ArchiveLoadFromFile(&archive,argv[i],false));
            assert(RTRuntimeDataContextLoadArchive(runtime->Context,&archive));ArchiveUnload(&archive);
        }
        assert(runtime->Context->StellarRateRuleCount==25);
        assert(runtime->Context->StellarValuePoolCount==300);
        assert(RTStellarLinkValidateRates(runtime->Context,runtime->Context));
        struct _RTStellarLinkInfo state={.Loaded=true};
        struct _RTCharacterInventoryInfo inv={0},next={0};inv.Count=1;
        inv.Slots[0].Item.ID=33557332;inv.Slots[0].SlotIndex=230;inv.Slots[0].ItemOptions=10;
        struct _RTStellarLinkRequest req={.Group=1,.Line=1,.MaterialCount=4,.MaterialSlotCount=1,.MaterialSlots={230}};
        struct _RTStellarLinkChange change={.Inventory=&next};unsigned calls=0;
        assert(RTStellarLinkPrepare(runtime,&state,&inv,&req,0,draw,&calls,&change));
        assert(calls==3 && change.State.Count==1 && next.Slots[0].ItemOptions==6);
        /* Unlock all 40 real slots in sequence, reroll, then convert every
         * line to each color without rerolling its force or value. */
        state=change.State; inv=next;
        inv.Slots[0].ItemOptions=1000000;
        for (Int32 l=0;l<5;l++) {
            RTDataStellarSetLineRef line=&runtime->Context->StellarSetGroupList[0].StellarSetLineList[l];
            req.Line=line->ID;
            req.MaterialCount=runtime->Context->StellarGroupList[0].StellarLineList[l].StellarGradeList[0].ItemCount;
            Int32 size=line->StellarSetGradeList[0].RequiredCount;
            for (Int32 s=l==0 ? 1 : 0;s<size;s++) {
                req.Slot=s;
                assert(RTStellarLinkPrepare(runtime,&state,&inv,&req,0,draw,&calls,&change));
                state=change.State;inv=next;
            }
        }
        assert(state.Count==40 && RTStellarLinkValidate(runtime->Context,&state));
        for (Int32 i=0;i<40;i++) {
            struct _RTStellarLinkSlot saved=state.Slots[i];
            req.Line=saved.Line;req.Slot=saved.Slot;req.Transform=true;
            for (UInt8 grade=1;grade<=5;grade++) {
                req.Grade=grade;inv.Count=1;inv.Slots[0].SlotIndex=230;
                inv.Slots[0].Item.ID=33557331;inv.Slots[0].ItemOptions=1000000;
                assert(RTStellarLinkPrepare(runtime,&state,&inv,&req,0,fail_draw,NULL,&change));
                assert(change.Result.Grade==grade && change.Result.ForceID==saved.ForceID &&
                    change.Result.Value==saved.Value && change.Result.ValueType==saved.ValueType);
                state=change.State;
            }
        }
        struct _RTStellarLinkInfo gap=state;
        memmove(gap.Slots,gap.Slots+4,(gap.Count-4)*sizeof gap.Slots[0]);gap.Count-=4;
        assert(!RTStellarLinkValidate(runtime->Context,&gap));
        /* Exact catalog bonuses for each uniform color across all five
         * lines; use HP regeneration to keep slot effects separate. */
        const Int32 normal[]={1,2,3,6,14},defense[]={9,18,30,45,105};
        const Int32 pvp[]={1,2,3,4,9},ampResist[]={1,2,3,6,12};
        const Int32 attack[]={10,20,35,55,120},reduction[]={5,10,18,30,70};
        const Int32 critical[]={2,4,8,13,30},penetrationResist[]={9,18,30,45,100};
        for (Int32 grade=1;grade<=5;grade++) {
            for (Int32 i=0;i<40;i++) { state.Slots[i].Grade=grade;state.Slots[i].ForceID=37;state.Slots[i].Value=1; }
            Int32 attrs[RUNTIME_ATTRIBUTE_COUNT]={0};
            RTStellarLinkApplyAttributes(runtime->Context,&state,attrs);
            assert(attrs[RUNTIME_ATTRIBUTE_AUTO_HEAL_HP]==40);
            assert(attrs[RUNTIME_ATTRIBUTE_NORMAL_ATTACK_DAMAGE_UP]==normal[grade-1]);
            assert(attrs[RUNTIME_ATTRIBUTE_DEFENSE]==defense[grade-1]);
            assert(attrs[RUNTIME_ATTRIBUTE_PVP_SKILL_AMP]==pvp[grade-1]);
            assert(attrs[RUNTIME_ATTRIBUTE_RESIST_SKILL_AMP]==ampResist[grade-1]);
            assert(attrs[RUNTIME_ATTRIBUTE_ATTACK]==attack[grade-1] && attrs[RUNTIME_ATTRIBUTE_MAGIC_ATTACK]==attack[grade-1]);
            assert(attrs[RUNTIME_ATTRIBUTE_DAMAGE_REDUCTION]==reduction[grade-1]);
            assert(attrs[RUNTIME_ATTRIBUTE_PVP_CRITICAL_DAMAGE]==critical[grade-1]);
            assert(attrs[RUNTIME_ATTRIBUTE_RESIST_CRITICAL_DAMAGE]==critical[grade-1]);
            assert(attrs[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE]==critical[grade-1]);
            assert(attrs[RUNTIME_ATTRIBUTE_IGNORE_PENETRATION]==penetrationResist[grade-1]);
        }
        /* Startup must reject a profile that can make any paid draw fail. */
        runtime->Context->StellarGradePoolList[0].StellarGradeDrawList[0].Weight=-1;
        assert(!RTStellarLinkValidateRates(runtime->Context,runtime->Context));
        RTRuntimeDataContextDestroy(runtime->Context);free(runtime);puts("real stellar rate profile: OK");return 0;
    }
    RTRuntimeRef rt=StellarTestRuntime();
    RTRuntimeDataContextRef d=rt->Context;
    struct _RTStellarLinkInfo current={.Loaded=true};
    struct _RTCharacterInventoryInfo inv={0},next={0};
    inv.Count=1;inv.Slots[0].Item.ID=33557332;inv.Slots[0].SlotIndex=230;inv.Slots[0].ItemOptions=10;
    struct _RTStellarLinkRequest req={.Group=1,.Line=1,.MaterialCount=4,.MaterialSlotCount=1,.MaterialSlots={230}};
    struct _RTStellarLinkChange change={.Inventory=&next};
    unsigned calls=0;
    assert(RTStellarLinkPrepare(rt,&current,&inv,&req,0,draw,&calls,&change));
    assert(calls==3 && current.Count==0 && inv.Slots[0].ItemOptions==10);
    assert(change.State.Count==1 && change.Result.Grade==3 && change.Result.ForceID==156 && change.Result.Value==3);
    assert(next.Slots[0].ItemOptions==6);
    assert(RTStellarLinkValidate(d,&change.State));
    current=change.State;
    struct _RTCharacterInventoryInfo before=next;
    assert(!RTStellarLinkPrepare(rt,&current,&inv,&req,0,fail_draw,NULL,&change));
    assert(!memcmp(&next,&before,sizeof next));
    req.Slot=2;assert(!RTStellarLinkPrepare(rt,&current,&inv,&req,0,draw,&calls,&change));
    req.Slot=0;req.MaterialSlotCount=2;req.MaterialSlots[1]=230;
    assert(!RTStellarLinkPrepare(rt,&current,&inv,&req,0,draw,&calls,&change));
    req.MaterialSlotCount=1;inv.Slots[0].ItemOptions=3;
    assert(!RTStellarLinkPrepare(rt,&current,&inv,&req,0,draw,&calls,&change));
    inv.Slots[0].ItemOptions=10;
    for (int i=1;i<4;i++) { req.Slot=i;assert(RTStellarLinkPrepare(rt,&current,&inv,&req,0,draw,&calls,&change));current=change.State; }
    Int32 attrs[RUNTIME_ATTRIBUTE_COUNT]={0};
    RTStellarLinkApplyAttributes(d,&current,attrs);
    assert(attrs[RUNTIME_ATTRIBUTE_HP_MAX]==10);
    assert(attrs[RUNTIME_ATTRIBUTE_PVE_DAMAGE_REDUCTION]==12);
    UInt32 savedForce=current.Slots[0].ForceID;
    current.Slots[0].ForceID=45;
    assert(RTStellarLinkStatBonus(d,&current,RUNTIME_CHARACTER_STAT_STR)==3);
    assert(RTStellarLinkStatBonus(d,&current,RUNTIME_CHARACTER_STAT_INT)==0);
    current.Slots[0].ForceID=47;
    assert(RTStellarLinkStatBonus(d,&current,RUNTIME_CHARACTER_STAT_DEX)==3);
    current.Slots[0].ForceID=savedForce;

    d->StellarConversionGroupCount=1;d->StellarConversionGroupList[0].ID=1;
    d->StellarConversionGroupList[0].StellarConversionLineCount=1;
    RTDataStellarConversionLineRef conversion=&d->StellarConversionGroupList[0].StellarConversionLineList[0];
    conversion->ID=1;conversion->StellarConversionGradeCount=1;
    conversion->StellarConversionGradeList[0]=(struct _RTDataStellarConversionGrade){2,33557331,2};
    req.Transform=true;req.Slot=0;req.Grade=2;inv.Slots[0].Item.ID=33557331;inv.Slots[0].ItemOptions=2;
    assert(RTStellarLinkPrepare(rt,&current,&inv,&req,0,fail_draw,NULL,&change));
    assert(change.State.Count==4 && change.Result.Grade==2 && change.Result.ForceID==156 && change.Result.Value==3);
    assert(next.Count==0); /* exactly one cost, no option/value reroll */
    memset(attrs,0,sizeof attrs);RTStellarLinkApplyAttributes(d,&change.State,attrs);
    assert(attrs[RUNTIME_ATTRIBUTE_HP_MAX]==0);
    current.Slots[1].Slot=0;assert(!RTStellarLinkValidate(d,&current));

    /* Stellar Force unit test: Craft -> Equip -> BuffRoll -> Star Fall attributes */
    d->StellarCrystalMaterialCount = 1;
    d->StellarCrystalMaterialList[0] = (struct _RTDataStellarCrystalMaterial){ .Grade = 0, .ItemID = 33558492 };
    d->StellarCrystalCraftCount = 1;
    d->StellarCrystalCraftList[0] = (struct _RTDataStellarCrystalCraft){ .Grade = 0, .CraftCount = 0, .MaterialCost = 50 };
    d->StellarCrystalOptionCount = 1;
    d->StellarCrystalOptionList[0] = (struct _RTDataStellarCrystalOption){ .Grade = 0, .OptionID = 1, .OptionLevel = 1, .ForceID = 1, .Value = 12.5f, .ValueType = 1, .JewelGrade = 7 };
    d->StellarJewelLevelCount = 1;
    d->StellarJewelLevelList[0] = (struct _RTDataStellarJewelLevel){ .Grade = 7, .ForceLevel = 50 };
    d->StellarForceLimitCount = 1;
    d->StellarForceLimitList[0] = (struct _RTDataStellarForceLimit){ .MaxLevel = 250 };
    d->StellarForceBuffCount = 1;
    d->StellarForceBuffList[0] = (struct _RTDataStellarForceBuff){ .SkillID = 715, .MaterialID = 33558492 };
    d->StellarBuffSlotCount = 1;
    d->StellarBuffSlotList[0] = (struct _RTDataStellarBuffSlot){ .Slot = 0, .RequiredLevelSum = 45, .SkillCost = 20, .OpenCost = 100 };
    d->StellarBuffOptionCount = 1;
    d->StellarBuffOptionList[0] = (struct _RTDataStellarBuffOption){ .Slot = 0, .OptionID = 1, .Grade = 1, .ForceID = 1, .Value = 200.0f, .ValueType = 1 };

    struct _RTStellarForceInfo sf = { .Loaded = true };
    for (int b = 0; b < RUNTIME_STELLAR_FORCE_BUFF_SLOTS; b++) sf.BuffSlots[b].Slot = (UInt8)b;
    memset(&inv, 0, sizeof inv);
    inv.Count = 2;
    inv.Slots[0] = (struct _RTItemSlot){ .SlotIndex = 0, .Item = { .ID = 33558487 }, .ItemOptions = 0 };
    inv.Slots[1] = (struct _RTItemSlot){ .SlotIndex = 1, .Item = { .ID = 33558492 }, .ItemOptions = 500 };

    struct _RTStellarForceChange sfChange = { .Inventory = &next };
    UInt16 matSlot = 1;
    UInt8 sfRes = 0;
    assert(RTStellarForcePrepareCraft(rt, &sf, &inv, 0, 1, &matSlot, 0, draw, &calls, &sfChange, &sfRes));
    assert(sfRes == RUNTIME_STELLAR_FORCE_RESULT_SUCCESS && sfChange.NewItemOptions == (1ULL | (1ULL << 6)));
    inv = next; sf = sfChange.State;
    assert(RTStellarForcePrepareEquip(rt, &sf, &inv, 3066, 0, 0, 0, 0, &sfChange, &sfRes));
    inv = next; sf = sfChange.State;
    assert(RTStellarForceGetPresetLevelSum(rt, &sf, 0) == 50);
    assert(RTStellarForcePrepareBuffRoll(rt, &sf, &inv, 0, 1, &matSlot, 0, draw, &calls, &sfChange, &sfRes));
    sf = sfChange.State;
    memset(attrs, 0, sizeof attrs);
    RTStellarForceApplyAttributes(rt, &sf, attrs, 1000);
    assert(attrs[RUNTIME_ATTRIBUTE_HP_MAX] == 12);
    sf.StarFallUntil = 2000;
    memset(attrs, 0, sizeof attrs);
    RTStellarForceApplyAttributes(rt, &sf, attrs, 1000);
    assert(attrs[RUNTIME_ATTRIBUTE_HP_MAX] == 212);

    RTRuntimeDataContextDestroy(d);free(rt);puts("stellar link: OK");return 0;
}
