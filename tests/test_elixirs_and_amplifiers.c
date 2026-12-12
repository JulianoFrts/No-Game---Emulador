#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "RuntimeLib/RuntimeLib.h"
#include "RuntimeLib/Myth.h"

// Formatting test check
static void FormatThousandsWithComma(UInt64 Value, char* Out, size_t OutSize) {
    char Temp[64];
    snprintf(Temp, sizeof(Temp), "%llu", (unsigned long long)Value);
    int Len = (int)strlen(Temp);
    int OutIdx = 0;
    for (int i = 0; i < Len; i++) {
        if (i > 0 && (Len - i) % 3 == 0) {
            if (OutIdx + 1 < (int)OutSize) Out[OutIdx++] = ',';
        }
        if (OutIdx + 1 < (int)OutSize) Out[OutIdx++] = Temp[i];
    }
    Out[OutIdx] = '\0';
}

int main(void) {
    // 1. Test Number Formatting
    char Formatted[64] = { 0 };
    FormatThousandsWithComma(5000ULL, Formatted, sizeof(Formatted));
    assert(strcmp(Formatted, "5,000") == 0);

    FormatThousandsWithComma(237212024ULL, Formatted, sizeof(Formatted));
    assert(strcmp(Formatted, "237,212,024") == 0);

    FormatThousandsWithComma(382950ULL, Formatted, sizeof(Formatted));
    assert(strcmp(Formatted, "382,950") == 0);

    FormatThousandsWithComma(100ULL, Formatted, sizeof(Formatted));
    assert(strcmp(Formatted, "100") == 0);
    printf("[PASS] Number formatting with commas matches client expectations\n");

    // 2. Setup Runtime and Character
    RTRuntimeRef Runtime = calloc(1, sizeof(struct _RTRuntime));
    RTRuntimeDataContextRef Context = calloc(1, sizeof(struct _RTRuntimeDataContext));
    assert(Runtime && Context);
    Runtime->Context = Context;

    Context->MythExpCount = 100;
    for (Int32 i = 0; i < 100; i++) {
        Context->MythExpList[i].Level = i + 1;
        Context->MythExpList[i].RequiredExp = 10000 * (i + 1);
        Context->MythExpList[i].Points = 3;
    }

    Context->OverlordMasteryStartCount = 1;
    Context->OverlordMasteryStartList[0].RequiredLevel = 200;

    Context->OverlordMasteryExpCount = 100;
    for (Int32 i = 0; i < 100; i++) {
        Context->OverlordMasteryExpList[i].Level = i + 1;
        Context->OverlordMasteryExpList[i].AccumulatedExp = 100000000ULL * (i + 1);
    }

    for (Int32 i = 0; i <= 30; i++) {
        Context->HonorLevelFormulaList[i].Rank = i;
        Context->HonorLevelFormulaList[i].MinPoint = (Int64)i * 10000;
        Context->HonorLevelFormulaList[i].MaxPoint = (Int64)(i + 1) * 10000 - 1;
    }
    Context->HonorLevelFormulaCount = 31;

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
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level = 100;
    RTCharacterQuestFlagSet(Character, RUNTIME_CHARACTER_MYTH_QUEST_INDEX);
    Character->MythInfo.Level = 4;
    Character->MythInfo.Exp = 40000;

    // 3. Test Amplificador Mitico (IDs 33557367..33557376)
    struct _RTItemData AmpData1 = { 0 };
    AmpData1.ItemID = 33557367; // Abaixo de Nv 11
    AmpData1.ItemType = RUNTIME_ITEM_TYPE_IMMEDIATE_REWARD;

    struct _RTItemSlot AmpSlot1 = { 0 };
    AmpSlot1.SlotIndex = 0;
    AmpSlot1.Item.ID = 33557367;
    AmpSlot1.ItemOptions = 2; // 2%
    Character->InventoryInfo.Slots[0] = AmpSlot1;
    Character->InventoryInfo.Count = 1;

    // MLV 4 is < 11 -> Should succeed
    UInt64 MythExpBefore = Character->MythInfo.Exp;
    Bool Res = RTItemImmediateReward(Runtime, Character, &AmpSlot1, &AmpData1, NULL);
    assert(Res);
    assert(Character->MythInfo.Exp > MythExpBefore);
    printf("[PASS] Amplificador Mitico Nv11 used at MLV 4: Exp %llu -> %llu\n",
        (unsigned long long)MythExpBefore, (unsigned long long)Character->MythInfo.Exp);

    // If character is MLV 11, using Abaixo de Nv 11 should be rejected
    Character->MythInfo.Level = 11;
    Character->InventoryInfo.Slots[0] = AmpSlot1;
    Character->InventoryInfo.Count = 1;
    Res = RTItemImmediateReward(Runtime, Character, &AmpSlot1, &AmpData1, NULL);
    assert(!Res);
    printf("[PASS] Amplificador Mitico Nv11 rejected at MLV 11 (strict level restriction enforced)\n");

    // Abaixo de Nv 21 should succeed at MLV 11
    struct _RTItemData AmpData2 = { 0 };
    AmpData2.ItemID = 33557368; // Abaixo de Nv 21
    AmpData2.ItemType = RUNTIME_ITEM_TYPE_IMMEDIATE_REWARD;
    Res = RTItemImmediateReward(Runtime, Character, &AmpSlot1, &AmpData2, NULL);
    assert(Res);
    printf("[PASS] Amplificador Mitico Nv21 succeeded at MLV 11\n");

    // 4. Test Elixir OXP (IDs 33556954..33556963)
    struct _RTItemData OxpData1 = { 0 };
    OxpData1.ItemID = 33556954; // Nv1+
    OxpData1.ItemType = RUNTIME_ITEM_TYPE_POTION_STACKABLE;
    OxpData1.Options[0] = 13;

    struct _RTItemSlot OxpSlot = { 0 };
    OxpSlot.SlotIndex = 1;
    OxpSlot.Item.ID = 33556954;
    OxpSlot.ItemOptions = 1; // Count = 1, Amount = 0 (tests default fallback 237,212,024)
    Character->InventoryInfo.Slots[1] = OxpSlot;
    Character->InventoryInfo.Count = 2;

    // Overlord is 100 -> Should be blocked because already capped!
    Res = RTItemPotion(Runtime, Character, &OxpSlot, &OxpData1, NULL);
    assert(!Res);
    printf("[PASS] Elixir OXP blocked when Overlord Level is already 100\n");

    // Overlord level 5 -> Nv1+ should succeed with default fallback 237,212,024
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level = 5;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp = 1000000;
    UInt64 OxpBefore = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp;
    Res = RTItemPotion(Runtime, Character, &OxpSlot, &OxpData1, NULL);
    assert(Res);
    assert(Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp > OxpBefore);
    printf("[PASS] Elixir OXP Nv1+ added default fallback OXP (Exp %llu -> %llu)\n",
        (unsigned long long)OxpBefore, (unsigned long long)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp);

    // Nv11+ on Overlord level 5 -> Should be rejected!
    struct _RTItemData OxpData2 = { 0 };
    OxpData2.ItemID = 33556955; // Nv11+
    OxpData2.ItemType = RUNTIME_ITEM_TYPE_POTION_STACKABLE;
    OxpData2.Options[0] = 13;
    Character->InventoryInfo.Slots[1] = OxpSlot;
    Character->InventoryInfo.Count = 2;
    Res = RTItemPotion(Runtime, Character, &OxpSlot, &OxpData2, NULL);
    assert(!Res);
    printf("[PASS] Elixir OXP Nv11+ rejected at Overlord level 5 (strict tier restriction enforced)\n");

    // 5. Test Elixir EXP (IDs 33556964..33556984)
    struct _RTItemData ExpData1 = { 0 };
    ExpData1.ItemID = 33556964; // Nv1+
    ExpData1.ItemType = RUNTIME_ITEM_TYPE_POTION_STACKABLE;
    ExpData1.Options[0] = 2;
    ExpData1.MinLevel = 1;

    struct _RTItemSlot ExpSlot = { 0 };
    ExpSlot.SlotIndex = 2;
    ExpSlot.Item.ID = 33556964;
    ExpSlot.ItemOptions = 1; // Count = 1, Amount = 0 (tests default fallback 5,000)

    // Character Basic Level is 200 -> Should be blocked because capped!
    Res = RTItemPotion(Runtime, Character, &ExpSlot, &ExpData1, NULL);
    assert(!Res);
    printf("[PASS] Elixir EXP blocked when Character Level is already 200\n");

    // Character Basic Level is 10 -> Nv1+ should succeed with default fallback 5,000
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 10;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp = 50000;
    UInt64 ExpBefore = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
    Res = RTItemPotion(Runtime, Character, &ExpSlot, &ExpData1, NULL);
    assert(Res);
    assert(Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp == ExpBefore + 5000);
    printf("[PASS] Elixir EXP Nv1+ added default fallback 5,000 EXP (Exp %llu -> %llu)\n",
        (unsigned long long)ExpBefore, (unsigned long long)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp);

    // 6. Test Elixir Honra (IDs 33556938..33556953)
    struct _RTItemData HonorData = { 0 };
    HonorData.ItemID = 33556939; // Nv5+ (requires rank 5)
    HonorData.ItemType = RUNTIME_ITEM_TYPE_POTION_STACKABLE;
    HonorData.Options[0] = 6;

    struct _RTItemSlot HonorSlot = { 0 };
    HonorSlot.SlotIndex = 3;
    HonorSlot.Item.ID = 33556939;
    HonorSlot.ItemOptions = 1;

    Character->Info.Honor.Rank = 4;
    Res = RTItemPotion(Runtime, Character, &HonorSlot, &HonorData, NULL);
    assert(!Res);
    printf("[PASS] Elixir Honra Nv5+ rejected at Rank 4 (strict rank restriction enforced)\n");

    Character->Info.Honor.Rank = 5;
    Character->Info.Honor.Point = 50000;
    Int64 HonorBefore = Character->Info.Honor.Point;
    Res = RTItemPotion(Runtime, Character, &HonorSlot, &HonorData, NULL);
    assert(Res);
    assert(Character->Info.Honor.Point == HonorBefore + 17000);
    printf("[PASS] Elixir Honra Nv5+ added default fallback 17,000 Honor (Honor %lld -> %lld)\n",
        (long long)HonorBefore, (long long)Character->Info.Honor.Point);

    // 7. Test Force Wing EXP Elixir (ID 33556820)
    struct _RTItemData WingData = { 0 };
    WingData.ItemID = 33556820;
    WingData.ItemType = RUNTIME_ITEM_TYPE_POTION_STACKABLE;
    WingData.Options[0] = 14;

    struct _RTItemSlot WingSlot = { 0 };
    WingSlot.SlotIndex = 4;
    WingSlot.Item.ID = 33556820;
    WingSlot.ItemOptions = (5000ULL << 16) | 1ULL; // 5000 wing exp

    // Level < 130 -> blocked
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 120;
    Character->ForceWingInfo.Info.Grade = 1;
    Res = RTItemPotion(Runtime, Character, &WingSlot, &WingData, NULL);
    assert(!Res);
    printf("[PASS] Elixir Asa Arcana blocked when Basic Level < 130\n");

    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 150;
    UInt64 WingExpBefore = Character->ForceWingInfo.Info.Exp;
    Res = RTItemPotion(Runtime, Character, &WingSlot, &WingData, NULL);
    assert(Res);
    assert(Character->ForceWingInfo.Info.Exp == WingExpBefore + 5000);
    printf("[PASS] Elixir Asa Arcana added 5,000 Wing EXP (WingExp %llu -> %llu)\n",
        (unsigned long long)WingExpBefore, (unsigned long long)Character->ForceWingInfo.Info.Exp);

    printf("\nALL ELIXIR AND AMPLIFIER UNIT TESTS COMPLETED SUCCESSFULLY!\n");
    return 0;
}
