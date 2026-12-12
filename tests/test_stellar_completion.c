#include "stellar_fixture.h"
#include "RuntimeLib/Buff.h"
#include <assert.h>
#include <stdio.h>
Void CalculateFinalBattleAttributes(Int32 Type,Int32 AttackerLevel,RTBattleAttributesRef Attacker,
    Int32 DefenderLevel,RTBattleAttributesRef Defender,RTFinalBattleAttributesRef Result);

static Bool draw(Void* context,UInt32 bound,UInt32* ticket) { *ticket=0;return true; }
int main(void) {
    RTRuntimeRef rt=StellarTestRuntime();
    struct _RTStellarLinkInfo state={.Loaded=true};
    struct _RTCharacterInventoryInfo inventory={.Count=1},next={0};
    inventory.Slots[0]=(struct _RTItemSlot){.Item.ID=33557332,.ItemOptions=10,.SlotIndex=230};
    struct _RTStellarLinkRequest request={.Group=1,.Line=1,.MaterialCount=4,.MaterialSlotCount=1,.MaterialSlots={230}};
    struct _RTStellarLinkChange change={.Inventory=&next};UInt32 error=999;
    request.Group=2;assert(!RTStellarLinkPrepareDetailed(rt,&state,&inventory,&request,0,draw,NULL,&change,&error) && error==1);request.Group=1;
    request.Line=2;assert(!RTStellarLinkPrepareDetailed(rt,&state,&inventory,&request,0,draw,NULL,&change,&error) && error==2);request.Line=1;
    request.Slot=1;assert(!RTStellarLinkPrepareDetailed(rt,&state,&inventory,&request,0,draw,NULL,&change,&error) && error==3);request.Slot=0;
    request.Transform=true;request.Grade=6;
    assert(!RTStellarLinkPrepareDetailed(rt,&state,&inventory,&request,0,draw,NULL,&change,&error) && error==4);request.Transform=false;
    inventory.Slots[0].Item.ID=33557331;
    assert(!RTStellarLinkPrepareDetailed(rt,&state,&inventory,&request,0,draw,NULL,&change,&error) && error==7);inventory.Slots[0].Item.ID=33557332;
    inventory.Slots[0].ItemOptions=3;
    assert(!RTStellarLinkPrepareDetailed(rt,&state,&inventory,&request,0,draw,NULL,&change,&error) && error==8);
    assert(inventory.Slots[0].ItemOptions==3 && !state.Count && !next.Count);
    inventory.Slots[0].ItemOptions=10;
    assert(RTStellarLinkPrepareDetailed(rt,&state,&inventory,&request,0,draw,NULL,&change,&error) && !error);
    state=change.State;state.Slots[0].ForceID=37;state.Slots[0].Value=7;
    Int32 values[RUNTIME_ATTRIBUTE_COUNT]={0};RTStellarLinkApplyAttributes(rt->Context,&state,values);
    assert(values[RUNTIME_ATTRIBUTE_AUTO_HEAL_HP]==7);

    /* 172/173 are PvP All Skill Amp / Critical Damage (client force-name map
     * 0x1406D9FA0 -> words 2229/2232). They must not benefit PvE hits. */
    struct _RTBattleAttributes attacker={.IsCharacter=true},defender={.IsCharacter=true};
    RTApplyForceEffect(attacker.Values,172,9);RTApplyForceEffect(attacker.Values,173,30);
    RTApplyForceEffect(attacker.Values,132,14);RTApplyForceEffect(attacker.Values,158,25);
    RTApplyForceEffect(attacker.Values,163,40);RTApplyForceEffect(attacker.Values,155,80);
    RTApplyForceEffect(attacker.Values,156,12);RTApplyForceEffect(attacker.Values,157,15);
    attacker.Values[RUNTIME_ATTRIBUTE_ATTACK]=1000;attacker.Values[RUNTIME_ATTRIBUTE_MIN_DAMAGE]=100;
    struct _RTFinalBattleAttributes final={0};
    CalculateFinalBattleAttributes(RUNTIME_BATTLE_SKILL_TYPE_SWORD,100,&attacker,100,&defender,&final);
    assert(final.SkillAmp==9 && final.CriticalDamage==30 && final.NormalDamageAmp==14);
    defender.IsCharacter=false;
    CalculateFinalBattleAttributes(RUNTIME_BATTLE_SKILL_TYPE_SWORD,100,&attacker,100,&defender,&final);
    assert(final.SkillAmp==0 && final.CriticalDamage==0 && final.NormalDamageAmp==14);
    assert(attacker.Values[RUNTIME_ATTRIBUTE_SWORD_SKILL_AMP]==0 && attacker.Values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE]==0);

    struct _RTBattleAttributes pveAttacker=RTBattlePveAttacker(&attacker);
    struct _RTBattleAttributes pveDefender=RTBattlePveDefender(&attacker);
    assert(pveAttacker.Values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE]==25 && pveAttacker.Values[RUNTIME_ATTRIBUTE_PENETRATION]==40);
    assert(pveDefender.Values[RUNTIME_ATTRIBUTE_DEFENSE]==80 && pveDefender.Values[RUNTIME_ATTRIBUTE_DAMAGE_REDUCTION]==12 &&
        pveDefender.Values[RUNTIME_ATTRIBUTE_IGNORE_PENETRATION]==15);

    /* L1: Quest 3662 (level >= 50, battle rank >= 6, Grinding Drill 33557334 option 2202 at Chloe 4,14). */
    RTCharacterRef ch=calloc(1,sizeof(*ch));assert(ch);
    ch->ID.EntityIndex=1;ch->ID.EntityType=RUNTIME_ENTITY_TYPE_CHARACTER;ch->ID.WorldIndex=4;
    ch->ClientVersion=681;ch->Info.Position.WorldID=4;ch->Movement.PositionCurrent.X=10;ch->Movement.PositionCurrent.Y=10;
    ch->Info.Style.BattleStyle=1;ch->Info.Style.BattleRank=5;ch->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level=49;
    rt->Worlds[0]=(struct _RTWorld){.WorldIndex=4,.Type=1};rt->WorldCount=1;
    rt->Npcs[0]=(struct _RTNpc){.WorldID=4,.ID=14,.X=10,.Y=10};rt->NpcCount=1;
    rt->ItemData[0]=(struct _RTItemData){.ItemID=33557334,.ItemType=RUNTIME_ITEM_TYPE_QUEST_N,.MaxStackSize=1};rt->ItemDataCount=1;
    RTQuestDataRef q3662=&rt->QuestData[0];memset(q3662,0,sizeof(*q3662));
    q3662->ID=3662;q3662->Type=1;q3662->Condition.Level=50;q3662->Condition.MaxLevel=200;
    q3662->Condition.Class[0]=0;q3662->Condition.Class[1]=6;
    q3662->Condition.MinHonorRank=-21;q3662->Condition.MaxHonorRank=31;
    q3662->Condition.RelatedQuestID=-1;q3662->Condition.NationType=255;q3662->Condition.MaxOverlordLevel=100;
    q3662->NpcSet.ID=3662;q3662->NpcSet.Count=3;q3662->QuestBeginNpcIndex=0;
    q3662->NpcSet.Npcs[0]=(struct _RTQuestNpcData){.Index=0,.WorldID=4,.NpcID=14,.NpcActionOrder=0,.ActionType=RUNTIME_QUEST_ACTION_TYPE_BEGIN};
    q3662->NpcSet.Npcs[1]=(struct _RTQuestNpcData){.Index=1,.WorldID=4,.NpcID=14,.NpcActionOrder=1,.ActionType=RUNTIME_QUEST_ACTION_TYPE_TAKE,.Value=33557334,.ValueOption=2202,.ValueCount=0};
    q3662->NpcSet.Npcs[2]=(struct _RTQuestNpcData){.Index=2,.WorldID=4,.NpcID=14,.NpcActionOrder=2,.ActionType=RUNTIME_QUEST_ACTION_TYPE_END};
    rt->QuestDataCount=1;
    assert(!RTCharacterQuestBegin(rt,ch,3662,0));
    ch->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level=50;
    assert(!RTCharacterQuestBegin(rt,ch,3662,0));
    ch->Info.Style.BattleRank=6;
    assert(RTCharacterQuestBegin(rt,ch,3662,0));
    assert(!RTCharacterQuestAction(rt,ch,3662,3662,0,1,0));
    ch->InventoryInfo.Count=1;
    ch->InventoryInfo.Slots[0]=(struct _RTItemSlot){.Item.ID=34081622,.ItemOptions=2201,.SlotIndex=5};
    assert(!RTCharacterQuestAction(rt,ch,3662,3662,0,1,5));
    ch->InventoryInfo.Slots[0].ItemOptions=2202;
    assert(RTCharacterQuestAction(rt,ch,3662,3662,0,1,5));
    assert(ch->InventoryInfo.Count==0 && ch->QuestSlotInfo.QuestSlot[0].NpcActionIndex==2);
    UInt64 qexp=0;UInt32 qsexp=0;
    assert(RTCharacterQuestClear(rt,ch,3662,0,0,0,&qexp,&qsexp) && RTCharacterQuestFlagIsSet(ch,3662));
    ch->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX]=1000;
    RTStellarLinkApplyAttributes(rt->Context,&state,ch->Attributes.Values);
    assert(RTCharacterRegenerationHP(ch)>=7);
    free(ch);
    RTRuntimeDataContextDestroy(rt->Context);free(rt);puts("stellar native errors, quest 3662, HP regeneration, PvE and PvP isolation: OK");return 0;
}
