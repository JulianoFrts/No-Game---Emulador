#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "RuntimeLib/RuntimeLib.h"

/* Criar Runa Suprema (1063): receita 1 do ability.enc EP42 (rate 50, 1.000.000 Alz, 1697:1, 1692:3, 1:5, resultado 1788) */
static RTRuntimeRef CreateRuntime(Void) {
    RTRuntimeRef Runtime = calloc(1, sizeof(struct _RTRuntime));
    assert(Runtime);
    Runtime->Context = RTRuntimeDataContextCreate();
    assert(Runtime->Context);
    Runtime->Context->BlendedAbilityRecipeCount = 1;
    RTDataBlendedAbilityRecipeRef Recipe = &Runtime->Context->BlendedAbilityRecipeList[0];
    Recipe->ID = 1; Recipe->Rate = 50; Recipe->Alz = 1000000; Recipe->ResultIndex = 1788;
    Recipe->Material1[0] = 1697; Recipe->Material1[1] = 1;
    Recipe->Material2[0] = 1692; Recipe->Material2[1] = 3;
    Recipe->Material3[0] = 1;    Recipe->Material3[1] = 5;
    Int32 Ids[] = { 1697, 1692, 1, 1788 };
    Runtime->ItemDataCount = 4;
    for (Int32 Index = 0; Index < 4; Index++) { Runtime->ItemData[Index].ItemID = Ids[Index]; Runtime->ItemData[Index].MaxStackSize = 127; }
    Runtime->ItemData[3].ItemType = RUNTIME_ITEM_TYPE_ABILITY_RUNE2;
    return Runtime;
}

static Void Put(RTRuntimeRef Runtime, RTCharacterRef Character, UInt16 SlotIndex, UInt32 ItemID, UInt64 Options) {
    struct _RTItemSlot Slot = { 0 };
    Slot.Item.ID = ItemID; Slot.ItemOptions = Options; Slot.SlotIndex = SlotIndex;
    assert(RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Slot));
}

static RTCharacterRef Fresh(RTRuntimeRef Runtime) {
    RTCharacterRef Character = calloc(1, sizeof(struct _RTCharacter));
    assert(Character);
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 1500000;
    Put(Runtime, Character, 0, 1697, 0);
    Put(Runtime, Character, 1, 1692, 0); Put(Runtime, Character, 2, 1692, 0); Put(Runtime, Character, 3, 1692, 0);
    Put(Runtime, Character, 4, 1, 7); /* pilha de 7, receita pede 5 */
    return Character;
}

static UInt32 FixedTicket;
static Bool FixedDraw(Void* Context, UInt32 Bound, UInt32* Ticket) { (void)Context; assert(Bound == 100); *Ticket = FixedTicket; return true; }
static Int32 FixedRoll(Void* Context, Int32 Bound) { (void)Context; assert(Bound == 1000); return (Int32)FixedTicket; }
Void __wrap_RTCharacterInitializeAttributes(RTRuntimeRef Runtime, RTCharacterRef Character) { (void)Runtime; (void)Character; }

int main(void) {
    RTRuntimeRef Runtime = CreateRuntime();
    UInt16 Slots[] = { 4, 3, 0, 2, 1 }; /* materiais misturados, como o cliente manda */
    UInt32 Result = 0; const char* Reason = "";

    RTCharacterRef Character = Fresh(Runtime);
    FixedTicket = 49;
    assert(RTCharacterSoulAbilityCraft(Runtime, Character, 1, 10, 5, Slots, FixedDraw, NULL, &Result, &Reason));
    assert(Result == 1788 && !strcmp(Reason, "ok"));
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 10)->Item.ID == 1788);
    for (UInt16 Index = 0; Index < 4; Index++) assert(!RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Index));
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 4)->ItemOptions == 2);
    assert(Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 500000);
    puts("[PASS] craft: success creates 1788, splits mixed material slots, keeps the stack rest, charges Alz");

    Character = Fresh(Runtime);
    FixedTicket = 50;
    assert(RTCharacterSoulAbilityCraft(Runtime, Character, 1, 10, 5, Slots, FixedDraw, NULL, &Result, &Reason));
    assert(Result == 0 && !strcmp(Reason, "failed"));
    assert(!RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 10) && !RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 0));
    assert(Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 500000);
    puts("[PASS] craft: failure still spends materials and Alz (client DoAfterCraft does the same)");

    Character = Fresh(Runtime);
    UInt16 Short[] = { 4, 0, 1, 2 }; /* so 2 de 1692 */
    assert(!RTCharacterSoulAbilityCraft(Runtime, Character, 1, 10, 4, Short, FixedDraw, NULL, &Result, &Reason) && !strcmp(Reason, "material"));
    UInt16 Foreign[] = { 4, 3, 0, 2, 1, 9 };
    Put(Runtime, Character, 9, 1788, 0);
    assert(!RTCharacterSoulAbilityCraft(Runtime, Character, 1, 10, 6, Foreign, FixedDraw, NULL, &Result, &Reason) && !strcmp(Reason, "material"));
    assert(!RTCharacterSoulAbilityCraft(Runtime, Character, 1, 9, 5, Slots, FixedDraw, NULL, &Result, &Reason) && !strcmp(Reason, "slot"));
    assert(!RTCharacterSoulAbilityCraft(Runtime, Character, 1, 3, 5, Slots, FixedDraw, NULL, &Result, &Reason) && !strcmp(Reason, "slot"));
    assert(!RTCharacterSoulAbilityCraft(Runtime, Character, 2, 10, 5, Slots, FixedDraw, NULL, &Result, &Reason) && !strcmp(Reason, "recipe"));
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 999999;
    assert(!RTCharacterSoulAbilityCraft(Runtime, Character, 1, 10, 5, Slots, FixedDraw, NULL, &Result, &Reason) && !strcmp(Reason, "alz"));
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 0) && Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 999999);
    puts("[PASS] craft: refuses short/foreign material, busy result slot, unknown recipe and low Alz without spending");

    /* Ativacao (value_abilityitem EP42): 1788 r10 t1 3:140, 1791 r10 t2 3:70, 1824 r20 t3 63:100, 1827 r10 t1 5:-100 */
    struct { Int32 Index, Rate, Target, Force, Value; } Values[] = {
        { 1788, 10, 1, 3, 140 }, { 1791, 10, 2, 3, 70 }, { 1824, 20, 3, 63, 100 }, { 1827, 10, 1, 5, -100 } };
    Runtime->Context->BlendedAbilityValueCount = 4;
    for (Int32 Index = 0; Index < 4; Index++) {
        RTDataBlendedAbilityValueRef Value = &Runtime->Context->BlendedAbilityValueList[Index];
        Value->Index = Values[Index].Index; Value->ActRate = Values[Index].Rate; Value->TargetType = Values[Index].Target;
        Value->BlendedAbilityValueEffectCount = 1;
        Value->BlendedAbilityValueEffectList[0].Effect1[0] = Values[Index].Force;
        Value->BlendedAbilityValueEffectList[0].Effect1[1] = Values[Index].Value;
        Value->BlendedAbilityValueEffectList[0].Effect1[2] = 1;
    }
    Character = calloc(1, sizeof(struct _RTCharacter));
    struct _RTCharacterSoulAbilityInfo* Info = &Character->SoulAbilityInfo;
    Info->BlendedCount = 4;
    UInt32 Learned[] = { 1788, 1791, 1824, 1827 };
    for (Int32 Index = 0; Index < 4; Index++) { Info->Blended[Index].AbilityID = Learned[Index]; Info->Blended[Index].Active = 1; }
    struct _RTBlendedActivation Act;
    FixedTicket = 9; /* 9 < 10 e < 20: todas as que valem para o alvo ativam */
    assert(RTCharacterRollBlendedAbility(Runtime, Character, RUNTIME_BLENDED_TARGET_MOB, (RTBlendedRoll)FixedRoll, NULL, &Act) == 3);
    assert(Act.Kinds[0] == 1788 && Act.Kinds[1] == 1824 && Act.Kinds[2] == 1827 && Act.Heal == 100 && Act.ForceCount == 2);
    struct _RTBattleAttributes Attacker = { 0 }, Defender = { 0 };
    Attacker.Values[RUNTIME_ATTRIBUTE_ATTACK] = 1000; Defender.Values[RUNTIME_ATTRIBUTE_DEFENSE] = 60;
    RTBlendedActivationApply(&Act, Attacker.Values, Defender.Values);
    assert(Attacker.Values[RUNTIME_ATTRIBUTE_ATTACK] == 1140 && Defender.Values[RUNTIME_ATTRIBUTE_DEFENSE] == 0);
    FixedTicket = 10; /* act_rate 10 = 1%: 10/1000 ja nao ativa; 20 (2%) ainda ativa */
    assert(RTCharacterRollBlendedAbility(Runtime, Character, RUNTIME_BLENDED_TARGET_MOB, (RTBlendedRoll)FixedRoll, NULL, &Act) == 1);
    assert(Act.Kinds[0] == 1824 && Act.ForceCount == 0 && Act.Heal == 100);
    FixedTicket = 0;
    assert(RTCharacterRollBlendedAbility(Runtime, Character, RUNTIME_BLENDED_TARGET_CHARACTER, (RTBlendedRoll)FixedRoll, NULL, &Act) == 2);
    assert(Act.Kinds[0] == 1791 && Act.Kinds[1] == 1824);
    Info->Blended[0].Active = 0; Info->Blended[2].Active = 0;
    assert(RTCharacterRollBlendedAbility(Runtime, Character, RUNTIME_BLENDED_TARGET_MOB, (RTBlendedRoll)FixedRoll, NULL, &Act) == 1 && Act.Kinds[0] == 1827);
    puts("[PASS] blended activation: act_rate per mille, target filter, self heal, defense cut on target, only active runes");

    /* FOR/INT/DES (ability.enc: 1692 FOR forca 45, 1694 INT 46, 1693 DES 47) e Karma com forca 45 */
    Runtime->Context->PassiveAbilityValueCount = 3;
    Int32 StatRunes[3][2] = { { 1692, 45 }, { 1694, 46 }, { 1693, 47 } };
    for (Int32 Index = 0; Index < 3; Index++) {
        RTDataPassiveAbilityValueRef Value = &Runtime->Context->PassiveAbilityValueList[Index];
        Value->Index = StatRunes[Index][0]; Value->ForceCode = StatRunes[Index][1];
        Value->PassiveAbilityValueLevelCount = 3;
        for (Int32 Level = 0; Level < 3; Level++) {
            Value->PassiveAbilityValueLevelList[Level].Level = Level + 1;
            Value->PassiveAbilityValueLevelList[Level].ForceValue = (Level + 1) * 10;
        }
    }
    Runtime->Context->KarmaAbilityValueCount = 1;
    Runtime->Context->KarmaAbilityValueList[0].Index = 33558000; Runtime->Context->KarmaAbilityValueList[0].ForceCode = 45;
    Runtime->Context->KarmaAbilityValueList[0].KarmaAbilityValueLevelCount = 1;
    Runtime->Context->KarmaAbilityValueList[0].KarmaAbilityValueLevelList[0].Level = 1;
    Runtime->Context->KarmaAbilityValueList[0].KarmaAbilityValueLevelList[0].ForceValue = 5;
    Character = calloc(1, sizeof(struct _RTCharacter));
    Info = &Character->SoulAbilityInfo;
    Info->EssenceCount = 2;
    Info->Essence[0].AbilityID = 1692; Info->Essence[0].Level = 2;
    Info->Essence[1].AbilityID = 1693; Info->Essence[1].Level = 3;
    Info->KarmaCount = 1; Info->Karma[0].AbilityID = 33558000; Info->Karma[0].Level = 1;
    assert(RTCharacterSoulAbilityStatBonus(Runtime, Character, RUNTIME_CHARACTER_STAT_STR) == 25);
    assert(RTCharacterSoulAbilityStatBonus(Runtime, Character, RUNTIME_CHARACTER_STAT_DEX) == 30);
    assert(RTCharacterSoulAbilityStatBonus(Runtime, Character, RUNTIME_CHARACTER_STAT_INT) == 0);
    puts("[PASS] soul ability stats: FOR/DES essence levels and karma add to the base stat, INT without rune stays 0");

    /* Bonus em %: 1680 EXP (forca 107) nivel 3 = 3, 1684 quantia de Alz (43) nivel 2 = 7 (ability.enc: 2/4/7 -> aqui 10/20/30) */
    Runtime->Context->PassiveAbilityValueList[0].Index = 1680; Runtime->Context->PassiveAbilityValueList[0].ForceCode = 107;
    Runtime->Context->PassiveAbilityValueList[2].Index = 1684; Runtime->Context->PassiveAbilityValueList[2].ForceCode = 43;
    Info->Essence[0].AbilityID = 1680; Info->Essence[0].Level = 3;
    Info->Essence[1].AbilityID = 1684; Info->Essence[1].Level = 2;
    assert(RTCharacterSoulAbilityPercent(Runtime, Character, RUNTIME_SOUL_ABILITY_FORCE_EXP) == 30);
    assert(RTCharacterSoulAbilityPercent(Runtime, Character, RUNTIME_SOUL_ABILITY_FORCE_ALZ_AMOUNT) == 20);
    assert(RTCharacterSoulAbilityPercent(Runtime, Character, RUNTIME_SOUL_ABILITY_FORCE_SKILL_EXP) == 0);
    assert(RTCharacterSoulAbilityStatBonus(Runtime, Character, RUNTIME_CHARACTER_STAT_STR) == 5); /* so a Karma ficou */
    puts("[PASS] soul ability percent: EXP and Alz amount runes sum per level, missing force is 0");

    /* Regressao: PayLevel remove material antes de ConsumeRune; o slot da runa precisa ser rebuscado pelo indice */
    Runtime->ItemDataCount = 3;
    memset(Runtime->ItemData, 0, sizeof(Runtime->ItemData[0]) * 3);
    Runtime->ItemData[0].ItemID = 1214; Runtime->ItemData[0].MaxStackSize = 127;
    Runtime->ItemData[1].ItemID = 1692; Runtime->ItemData[1].ItemType = RUNTIME_ITEM_TYPE_ABILITY_RUNE; Runtime->ItemData[1].MaxStackSize = 1;
    Runtime->ItemData[2].ItemID = 1697; Runtime->ItemData[2].MaxStackSize = 127;
    Runtime->Context->PassiveAbilityCostCount = 1;
    RTDataPassiveAbilityCostRef Cost = &Runtime->Context->PassiveAbilityCostList[0];
    memset(Cost, 0, sizeof(*Cost));
    Cost->Index = 1692;
    Cost->PassiveAbilityCostLevelCount = 1;
    Cost->PassiveAbilityCostLevelList[0].Level = 1;
    Cost->PassiveAbilityCostLevelList[0].AP = 30;
    Cost->PassiveAbilityCostLevelList[0].Item1[0] = 1214;
    Cost->PassiveAbilityCostLevelList[0].Item1[2] = 1;

    Character = calloc(1, sizeof(struct _RTCharacter));
    assert(Character);
    Character->Info.Ability.Point = 100;
    Put(Runtime, Character, 5, 1214, 1);
    Put(Runtime, Character, 10, 1692, 0);
    Put(Runtime, Character, 11, 1697, 1);
    UInt16 MatSlot = 5;
    Int32 LearnedID = 0, SpentAP = 0;
    assert(RTCharacterSoulAbilityLearn(Runtime, Character, RUNTIME_SOUL_ABILITY_ESSENCE, 10, 1, &MatSlot, &LearnedID, &SpentAP, &Reason));
    assert(LearnedID == 1692 && SpentAP == 30 && Character->Info.Ability.Point == 70);
    assert(!RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 5));
    assert(!RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 10));
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 11) &&
           RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 11)->Item.ID == 1697);
    assert(Character->InventoryInfo.Count == 1 && Character->SoulAbilityInfo.EssenceCount == 1);
    puts("[PASS] soul ability learn: re-lookups rune slot after consuming earlier material slot");

    return 0;
}
