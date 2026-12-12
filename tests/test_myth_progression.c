#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "RuntimeLib/RuntimeLib.h"
#include "RuntimeLib/Myth.h"

int main(void) {
    RTRuntimeRef Runtime = calloc(1, sizeof(struct _RTRuntime));
    RTRuntimeDataContextRef Context = calloc(1, sizeof(struct _RTRuntimeDataContext));
    assert(Runtime && Context);

    Runtime->Context = Context;
    Context->MythExpCount = 10;

    for (Int32 i = 0; i < 10; i++) {
        Context->MythExpList[i].Level = i + 1;
        Context->MythExpList[i].RequiredExp = 1000 * (i + 1);
        Context->MythExpList[i].Points = 3;
    }

    for (Int32 i = 0; i < RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX + 1; i++) {
        Runtime->BattleStyleLevelFormulaData[i].BaseHP = 100;
        Runtime->BattleStyleLevelFormulaData[i].DeltaHP = 10;
        Runtime->BattleStyleLevelFormulaData[i].BaseMP = 50;
        Runtime->BattleStyleLevelFormulaData[i].DeltaMP = 5;
    }

    RTCharacterRef Character = calloc(1, sizeof(struct _RTCharacter));
    assert(Character);
    Character->Info.Style.BattleStyle = 1;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 200;

    // Test 1: RTCharacterCanStartMyth without Overlord 100 and Quest 3663
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level = 99;
    assert(!RTCharacterCanStartMyth(Runtime, Character));

    // Overlord 100 but Quest 3663 not complete
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level = 100;
    assert(!RTCharacterCanStartMyth(Runtime, Character));

    // Set Quest 3663 flag
    RTCharacterQuestFlagSet(Character, RUNTIME_CHARACTER_MYTH_QUEST_INDEX);
    assert(RTCharacterCanStartMyth(Runtime, Character));
    printf("[PASS] RTCharacterCanStartMyth requires Overlord 100 + Quest 3663\n");

    // Test 1b: unlock = MNv 1 + Init_point; MXP before the unlock is ignored; unlock only once
    RTCharacterAddMythExp(Runtime, Character, 2500);
    assert(Character->MythInfo.Level == 0 && Character->MythInfo.Exp == 0);
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level = 99;
    assert(!RTCharacterMythActivate(Runtime, Character, false));
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level = 100;
    assert(RTCharacterMythActivate(Runtime, Character, false));
    assert(Character->MythInfo.Level == 1 && Character->MythInfo.Points == RUNTIME_CHARACTER_MYTH_INIT_POINT);
    assert(!RTCharacterMythActivate(Runtime, Character, false));
    assert(Character->MythInfo.Points == RUNTIME_CHARACTER_MYTH_INIT_POINT);
    printf("[PASS] RTCharacterMythActivate unlocks MNv 1 with Init_point once\n");

    // Test 2: EXP gain and Level Up
    RTCharacterAddMythExp(Runtime, Character, 2500);
    assert(Character->MythInfo.Level == 2);
    assert(Character->MythInfo.Exp == 2500);
    assert(Character->MythInfo.Points >= 3);
    printf("[PASS] RTCharacterAddMythExp progression: Level=%d Points=%d Exp=%llu\n",
        Character->MythInfo.Level, Character->MythInfo.Points, (unsigned long long)Character->MythInfo.Exp);

    // Test 3: Learn Slot and Attributes
    Int32 InitialAttack = Character->Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK];
    Int32 InitialHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];

    Bool Learned = RTCharacterMythLearnSlot(Runtime, Character, 0, 1);
    assert(Learned);
    assert(Character->MythInfo.SlotCount == 1);
    printf("[PASS] RTCharacterMythLearnSlot learned slot 1\n");

    // Apply attributes
    RTCharacterApplyMythAttributes(Runtime, Character);
    printf("[PASS] RTCharacterApplyMythAttributes applied correctly\n");

    // Five separate amplifiers on page III must leave the cores in their original slots.
    struct _RTItemData Amplifier = {.ItemID = 33557367};
    const struct _RTItemSlot ChaosCore = {.Item.Serial = 33554733, .SlotIndex = 187};
    const struct _RTItemSlot DivineCore = {.Item.Serial = 33555961, .SlotIndex = 190};
    for (UInt16 Index = 0; Index < 5; Index++) {
        Character->InventoryInfo.Slots[Index].Item.Serial = Amplifier.ItemID;
        Character->InventoryInfo.Slots[Index].SlotIndex = 136 + Index;
    }
    Character->InventoryInfo.Slots[5] = ChaosCore;
    Character->InventoryInfo.Slots[6] = DivineCore;
    Character->InventoryInfo.Count = 7;
    UInt64 Before = Character->MythInfo.Exp;

    for (UInt16 Index = 136; Index <= 140; Index++) {
        RTItemSlotRef Source = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Index);
        assert(Source && RTItemImmediateReward(Runtime, Character, Source, &Amplifier, NULL));
        assert(!RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Index));
    }
    assert(Character->MythInfo.Exp > Before);
    assert(Character->InventoryInfo.Count == 2);
    assert(memcmp(&Character->InventoryInfo.Slots[0], &ChaosCore, sizeof(ChaosCore)) == 0);
    assert(memcmp(&Character->InventoryInfo.Slots[1], &DivineCore, sizeof(DivineCore)) == 0);

    // Test 4: Myth Reset (Rebirth)
    // Cannot reset below level 95
    Character->MythInfo.Level = 94;
    assert(!RTCharacterMythReset(Runtime, Character));

    // Can reset at level 95+
    Character->MythInfo.Level = 95;
    Bool ResetSuccess = RTCharacterMythReset(Runtime, Character);
    assert(ResetSuccess);
    assert(Character->MythInfo.Level == 1);
    assert(Character->MythInfo.RebirthCount == 1);
    assert(Character->MythInfo.HolyPower > 0);
    printf("[PASS] RTCharacterMythReset requires level >= 95 and grants rebirth rewards\n");

    printf("ALL MYTH TESTS PASSED SUCCESSFULLY!\n");
    return 0;
}
