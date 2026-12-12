#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "RuntimeLib/RuntimeLib.h"
#include "RuntimeLib/Character.h"
#include "RuntimeLib/ForceWing.h"
#include "RuntimeLib/Myth.h"
#include "MythInitialize.h"
#include "CharacterSpawn.h"

static void SetupSkillData(RTRuntimeRef Runtime) {
    Runtime->CharacterSkillDataCount = 2;

    RTCharacterSkillDataRef S0 = &Runtime->CharacterSkillData[0];
    S0->SkillID = 130;
    S0->SkillLevelCount = 3;
    S0->SkillLevels[0] = (struct _RTSkillLevelData){ .SkillID = 130, .Index = 1, .SkillRank = 1, .SkillRankPoint = 0, .StartLevel = 1, .EndLevel = 1, .SkillPoint = 0, .TrainPrice = 1752, .UntrainPrice = 262 };
    S0->SkillLevels[1] = (struct _RTSkillLevelData){ .SkillID = 130, .Index = 2, .SkillRank = 1, .SkillRankPoint = 4, .StartLevel = 2, .EndLevel = 9, .SkillPoint = 1, .TrainPrice = 0, .UntrainPrice = 767 };
    S0->SkillLevels[2] = (struct _RTSkillLevelData){ .SkillID = 130, .Index = 3, .SkillRank = 2, .SkillRankPoint = 0, .StartLevel = 10, .EndLevel = 12, .SkillPoint = 1, .TrainPrice = 0, .UntrainPrice = 1031 };
    for (Int32 i = 0; i < 3; i++) S0->SkillLevels[i].BattleStyles[2] = 1;

    RTCharacterSkillDataRef S1 = &Runtime->CharacterSkillData[1];
    S1->SkillID = 131;
    S1->SkillLevelCount = 1;
    S1->SkillLevels[0] = (struct _RTSkillLevelData){ .SkillID = 131, .Index = 1, .SkillRank = 1, .SkillRankPoint = 0, .StartLevel = 1, .EndLevel = 20, .SkillPoint = 1, .TrainPrice = 100, .UntrainPrice = 50 };
    S1->SkillLevels[0].BattleStyles[2] = 1;
}

static void TestSkillRegressAndSlotCompaction(void) {
    RTRuntimeRef Runtime = calloc(1, sizeof(struct _RTRuntime));
    RTRuntimeDataContextRef Context = calloc(1, sizeof(struct _RTRuntimeDataContext));
    RTCharacterRef Character = calloc(1, sizeof(struct _RTCharacter));
    assert(Runtime && Context && Character);
    Runtime->Context = Context;
    SetupSkillData(Runtime);

    Character->Info.Style.BattleStyle = 3;
    Character->Info.Skill.Rank = 3;
    Character->Info.Skill.Level = 50;
    Character->Info.Skill.Point = 10;
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 50000;

    Character->SkillSlotInfo.Count = 3;
    Character->SkillSlotInfo.Skills[0] = (struct _RTSkillSlot){ .ID = 130, .Level = 10, .Index = 2 };
    Character->SkillSlotInfo.Skills[1] = (struct _RTSkillSlot){ .ID = 131, .Level = 5,  .Index = 3 };
    Character->SkillSlotInfo.Skills[2] = (struct _RTSkillSlot){ .ID = 131, .Level = 9,  .Index = 4 };

    /* Regress partial: Lv.10 -> Lv.9 pays UntrainPrice(1031) and refunds SkillPoint(1) */
    assert(RTCharacterChangeSkillLevel(Runtime, Character, 130, 2, 10, 9));
    assert(Character->SkillSlotInfo.Skills[0].Level == 9);
    assert(Character->Info.Skill.Point == 11);
    assert(Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 50000 - 1031);

    /* Insufficient Alz fails cleanly without mutating slot or points */
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 10;
    assert(!RTCharacterChangeSkillLevel(Runtime, Character, 130, 2, 9, 8));
    assert(Character->SkillSlotInfo.Skills[0].Level == 9);
    assert(Character->Info.Skill.Point == 11);

    /* Regress to 0 removes slot 0 and shifts BOTH trailing slots (index 3 and 4) intact */
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 10000;
    assert(RTCharacterChangeSkillLevel(Runtime, Character, 130, 2, 9, 0));
    assert(Character->SkillSlotInfo.Count == 2);
    assert(Character->SkillSlotInfo.Skills[0].ID == 131 && Character->SkillSlotInfo.Skills[0].Index == 3 && Character->SkillSlotInfo.Skills[0].Level == 5);
    assert(Character->SkillSlotInfo.Skills[1].ID == 131 && Character->SkillSlotInfo.Skills[1].Index == 4 && Character->SkillSlotInfo.Skills[1].Level == 9);
    assert(Character->Info.Skill.Point == 11 + 8 * 1);

    free(Character);
    free(Context);
    free(Runtime);
    printf("[PASS] Skill regress partial, full removal to lv0, and slot compaction\n");
}

static void TestMythInitializeSpawnAndExp(void) {
    struct _RTCharacterMythInfo Myth = { 0 };
    Myth.Level = 12;
    Myth.Exp = 9876543210ULL;
    Myth.Points = 25;
    Myth.HolyPower = 300;
    Myth.RebirthCount = 2;
    Myth.UnlockedLockGroup = 2;
    Myth.StigmaGrade = 2;
    Myth.SlotCount = 2;
    Myth.Slots[0] = (struct _RTMythSlot){ .SlotIndex = 1, .PageIndex = 1, .Tier = 3, .Grade = 2, .ForceID = 4, .Value = 15 };
    Myth.Slots[1] = (struct _RTMythSlot){ .SlotIndex = 2, .PageIndex = 1, .Tier = 1, .Grade = 1, .ForceID = 5, .Value = 7 };

    UInt8 Frame[0x34c3 + 128];
    memset(Frame, 0, sizeof(Frame));
    ((PacketRef)Frame)->Length = 0x34c3;

    UInt32 NewLen = MythWriteInitialize(NULL, &Myth, Frame, 0x34c3, sizeof(Frame));
    assert(NewLen == 0x34c3 + 32U);

    Int32 OutRebirth = 0, OutHoly = 0, OutLevel = 0, OutPoints = 0;
    UInt64 OutExp = 0;
    memcpy(&OutRebirth, Frame + 0x2fc0, 4);
    memcpy(&OutHoly, Frame + 0x2fc4, 4);
    memcpy(&OutLevel, Frame + 0x2fc8, 4);
    memcpy(&OutExp, Frame + 0x2fcc, 8);
    memcpy(&OutPoints, Frame + 0x2fd4, 4);
    assert(OutRebirth == 2);
    assert(OutHoly == 300);
    assert(OutLevel == 12);
    assert(OutExp == 9876543210ULL);
    assert(OutPoints == 25);
    assert(Frame[0x2fd8] == 2);
    assert(Frame[0x2fe9] == 2);
    assert(Frame[0x34c3] == 1 && Frame[0x34c3 + 1] == 1 && Frame[0x34c3 + 2] == 3 && Frame[0x34c3 + 3] == 2);
    assert(Frame[0x34c3 + 16] == 1 && Frame[0x34c3 + 17] == 2);

    /* Spawn S2C 200 */
    RTCharacterRef Character = calloc(1, sizeof(struct _RTCharacter));
    assert(Character);
    Character->ID.Serial = 1;
    Character->Info.Style.BattleStyle = 1;
    Character->MythInfo = Myth;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 200;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level = 100;
    UInt8 Spawn[1024];
    UInt32 SpawnLen = Ep42BuildCharacterSpawn(1, "Juliano", Character, Spawn, sizeof(Spawn));
    assert(SpawnLen > 0);
    Int32 SpawnRebirth = 0, SpawnHoly = 0, SpawnMythLv = 0;
    memcpy(&SpawnRebirth, Spawn + 8 + 0x0e, 4);
    memcpy(&SpawnHoly, Spawn + 8 + 0x12, 4);
    memcpy(&SpawnMythLv, Spawn + 8 + 0x16, 4);
    assert(SpawnRebirth == 2 && SpawnHoly == 300 && SpawnMythLv == 12);

    /* Character with MythInfo.Level >= 1 gains Myth EXP even without quest flag 3663 */
    RTRuntimeRef Runtime = calloc(1, sizeof(struct _RTRuntime));
    RTRuntimeDataContextRef Context = calloc(1, sizeof(struct _RTRuntimeDataContext));
    assert(Runtime && Context);
    Runtime->Context = Context;
    for (Int32 i = 0; i <= RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX; i++) {
        Runtime->BattleStyleLevelFormulaData[i].BaseHP = 100;
    }
    Context->MythExpCount = 2;
    Context->MythExpList[0] = (struct _RTDataMythExp){ .Level = 1, .RequiredExp = 1000, .Points = 3 };
    Context->MythExpList[1] = (struct _RTDataMythExp){ .Level = 2, .RequiredExp = 2000, .Points = 3 };

    Character->MythInfo.Level = 1;
    Character->MythInfo.Exp = 0;
    Character->MythInfo.Points = 3;
    RTCharacterAddMythExp(Runtime, Character, 1500);
    assert(Character->MythInfo.Level == 2);
    assert(Character->MythInfo.Exp == 1500);
    assert(Character->MythInfo.Points == 6);

    free(Context);
    free(Runtime);
    free(Character);
    printf("[PASS] Myth S2C 142, S2C 200, and MXP progression\n");
}

static void TestForceWingSyncAndSpPotion(void) {
    RTRuntimeRef Runtime = calloc(1, sizeof(struct _RTRuntime));
    RTRuntimeDataContextRef Context = calloc(1, sizeof(struct _RTRuntimeDataContext));
    RTCharacterRef Character = calloc(1, sizeof(struct _RTCharacter));
    assert(Runtime && Context && Character);
    Runtime->Context = Context;
    Runtime->Config.ForceWingExpMultiplier = 100;

    Character->ForceWingInfo.Info.Grade = 2;
    Character->ForceWingInfo.Info.Level = 5;
    Character->ForceWingInfo.Info.Exp = 100;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level = 100;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Exp = 171569450ULL;

    RTCharacterSyncForceWingLevel(Character);
    assert(Character->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level == 5);
    assert(Character->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Exp == 100);

    assert(RTCharacterAddCombatWingExp(Runtime, Character, 500, 10));
    assert(Character->ForceWingInfo.Info.Exp == 600);
    assert(Character->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Exp == 600);

    RTCharacterAddWingExp(Runtime, Character, 400);
    assert(Character->ForceWingInfo.Info.Exp == 1000);
    assert(Character->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Exp == 1000);

    /* SP potion works in BM3/Aura state even at full SP */
    Character->BattleModeTimestamp = 12345;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_MAX] = 35000;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 35000;
    RTCharacterAddSPPotion(Runtime, Character, 5000);
    assert(Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] == 35000);

    free(Character);
    free(Context);
    free(Runtime);
    printf("[PASS] ForceWing progression sync & Fury SP potion\n");
}

static void TestForceWingMissingArrivalSlots(void) {
    RTRuntimeRef Runtime = calloc(1, sizeof(*Runtime));
    RTRuntimeDataContextRef Context = calloc(1, sizeof(*Context));
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Runtime && Context && Character);
    Runtime->Context = Context;
    Character->Info.Style.BattleStyle = 1;
    Character->ForceWingInfo.Info.Grade = 6;
    Character->ForceWingInfo.Info.Level = 100;
    Character->ForceWingInfo.Info.ArrivalSkillSlots[0].ForceEffectIndex[0] = 39;
    Character->ForceWingInfo.Info.ArrivalSkillSlots[1].SlotIndex = 1;
    Character->ForceWingInfo.Info.ArrivalSkillSlots[1].ForceEffectIndex[0] = 39;

    const UInt32 Materials[] = {33556818, 33556818, 33557013, 33557014, 33557015, 33557013};
    Runtime->ItemDataCount = 4;
    const UInt32 DistinctMaterials[] = {33556818, 33557013, 33557014, 33557015};
    for (Int32 Index = 0; Index < Runtime->ItemDataCount; Index++) {
        Runtime->ItemData[Index].ItemID = DistinctMaterials[Index];
        Runtime->ItemData[Index].MaxStackSize = 999;
    }
    Context->ForceWingSkillCount = 6;
    Context->ForceWingSkillGroupCount = 2;
    for (Int32 Index = 0; Index < 6; Index++) {
        Context->ForceWingSkillList[Index] = (struct _RTDataForceWingSkill){
            .SlotIndex = Index, .Grade = Index + 1,
            .MaterialItemID = Materials[Index], .MaterialItemCount = 2,
            .ForceCodeGroup1 = 1, .ForceCodeGroup2 = 2
        };
    }
    for (Int32 Index = 0; Index < 2; Index++) {
        RTDataForceWingSkillGroupRef Group = &Context->ForceWingSkillGroupList[Index];
        Group->Group = Index + 1;
        Group->ForceWingSkillGroupDetailCount = 1;
        RTDataForceWingSkillGroupDetailRef Detail = &Group->ForceWingSkillGroupDetailList[0];
        Detail->ForceEffectIndex = 39 + Index;
        Detail->ForceWingSkillGroupDetailOptionCount = 1;
        Detail->ForceWingSkillGroupDetailOptionList[0].ForceEffectGrade = 1;
        Detail->ForceWingSkillGroupDetailOptionList[0].Rate = RUNTIME_CHARACTER_MAX_FORCE_WING_ARRIVAL_STATS_RATE;
    }

    UInt16 InventorySlot = 0;
    for (UInt8 Index = 2; Index < 6; Index++) {
        struct _RTItemSlot Material = { .SlotIndex = InventorySlot, .ItemOptions = 5 };
        Material.Item.ID = Materials[Index];
        assert(RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Material));
        assert(RTCharacterForceWingRollArrivalSkill(Runtime, Character, Index, 1, &InventorySlot));
        RTForceWingArrivalSkillSlotRef Slot = &Character->ForceWingInfo.Info.ArrivalSkillSlots[Index];
        assert(Slot->SlotIndex == Index && Slot->ForceEffectIndex[0] == 39 && Slot->ForceEffectIndex[1] == 40);
        assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, InventorySlot)->ItemOptions == 3);
        assert(RTCharacterForceWingChangeArrivalSkill(Runtime, Character));
        assert(!RTCharacterForceWingRestoreArrivalSkill(Runtime, Character));

        Context->ForceWingSkillGroupList[0].ForceWingSkillGroupDetailList[0].ForceEffectIndex = 41;
        assert(RTCharacterForceWingRollArrivalSkill(Runtime, Character, Index, 1, &InventorySlot));
        assert(Slot->ForceEffectIndex[0] == 41);
        assert(RTCharacterForceWingRestoreArrivalSkill(Runtime, Character));
        assert(Slot->SlotIndex == Index && Slot->ForceEffectIndex[0] == 39);
        Context->ForceWingSkillGroupList[0].ForceWingSkillGroupDetailList[0].ForceEffectIndex = 39;
        assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, InventorySlot)->ItemOptions == 1);
        RTInventoryClearSlot(Runtime, &Character->InventoryInfo, InventorySlot);
    }
    assert(!RTForceWingInitializeArrivalSlots(Context, &Character->ForceWingInfo.Info));
    assert(Character->ForceWingInfo.Info.ArrivalSkillSlots[0].ForceEffectIndex[0] == 39);
    assert(Character->ForceWingInfo.Info.ArrivalSkillSlots[1].ForceEffectIndex[0] == 39);
    Character->ForceWingInfo.Info.Grade = 5;
    struct _RTItemSlot Material = { .SlotIndex = InventorySlot, .ItemOptions = 2 };
    Material.Item.ID = Materials[5];
    assert(RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Material));
    assert(!RTCharacterForceWingRollArrivalSkill(Runtime, Character, 5, 1, &InventorySlot));
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, InventorySlot)->ItemOptions == 2);

    free(Character);
    free(Context);
    free(Runtime);
}

int main(void) {
    TestSkillRegressAndSlotCompaction();
    TestMythInitializeSpawnAndExp();
    TestForceWingSyncAndSpPotion();
    TestForceWingMissingArrivalSlots();
    return 0;
}
