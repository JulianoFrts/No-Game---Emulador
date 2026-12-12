#include "WorldSvr/OnAwakenedAura.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void SetupAuraMockRuntime(RTRuntimeRef Runtime, RTCharacterRef Character) {
    memset(Character, 0, sizeof(*Character));
    Character->ID.EntityIndex = 1;
    Character->ID.EntityType = RUNTIME_ENTITY_TYPE_CHARACTER;
    Character->ID.WorldIndex = 1;
    Character->ClientVersion = 681;
    Character->Info.Style.BattleStyle = 1;
    Character->Info.Style.BattleRank = 1;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 1;

    for (Int32 Index = 0; Index < RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX + 1; Index++) {
        Runtime->BattleStyleLevelFormulaData[Index].BaseHP = 100;
        Runtime->BattleStyleLevelFormulaData[Index].DeltaHP = 10;
        Runtime->BattleStyleLevelFormulaData[Index].BaseMP = 50;
        Runtime->BattleStyleLevelFormulaData[Index].DeltaMP = 5;
    }

    RTWorldRef World = &Runtime->Worlds[0];
    World->WorldIndex = 1;
    World->Type = RUNTIME_WORLD_TYPE_GLOBAL;
    Runtime->WorldCount = 1;

    // Register Awakening material items used across Categories 1 and 4.
    Runtime->ItemDataCount = 3;
    Runtime->ItemData[0].ItemID = 33556182; // Livro de Tecnica (Aura do Fogo)
    Runtime->ItemData[0].MaxStackSize = 1;
    Runtime->ItemData[1].ItemID = 33556183; // Livro de Tecnica (Aura do Gelo)
    Runtime->ItemData[1].MaxStackSize = 1;
    Runtime->ItemData[2].ItemID = 33556879; // Fruta Dourada do Troglo
    Runtime->ItemData[2].MaxStackSize = 999;
}

static void TestSlotDefsAndPointTiers(void) {
    const struct _RTAwakenedAuraSlotDef* Slot11 = RTAwakenedAuraFindSlotDef(1, 1);
    assert(Slot11 && Slot11->MaxLevel == 5 && Slot11->ReqLevelSum == 0);
    assert(Slot11->MaterialItemID[0] == 33556182U && Slot11->MaterialCount[0] == 1);
    assert(Slot11->MaterialItemID[1] == 33556879U && Slot11->MaterialCount[1] == 10);

    const struct _RTAwakenedAuraSlotDef* Slot110 = RTAwakenedAuraFindSlotDef(1, 10);
    assert(Slot110 && Slot110->MaxLevel == 1 && Slot110->ForceID == 138);
    assert(Slot110->MaterialItemID[0] == 33556182U && Slot110->MaterialCount[0] == 4);
    assert(Slot110->MaterialItemID[1] == 33556879U && Slot110->MaterialCount[1] == 50);

    const struct _RTAwakenedAuraOptionDef* Opt431 = RTAwakenedAuraFindOptionDef(4, 3, 1);
    assert(Opt431 && Opt431->ForceID == 1 && Opt431->NeedPoint == 1 && Opt431->Value == 5);

    assert(RTAwakenedAuraEarnedPointsForTime(0) == 0);
    assert(RTAwakenedAuraEarnedPointsForTime(299) == 0);
    assert(RTAwakenedAuraEarnedPointsForTime(300) == 1);
    assert(RTAwakenedAuraEarnedPointsForTime(RUNTIME_AWAKENED_AURA_MAX_TIME) == RUNTIME_AWAKENED_AURA_MAX_POINTS);

    struct _RTCharacterAwakenedAuraInfo Info = { 0 };
    Bool PointsChanged = false;
    assert(RTAwakenedAuraAdvanceTime(&Info, 299, &PointsChanged));
    assert(!PointsChanged && Info.Points == 0 && Info.AccumulatedTime == 299);
    assert(RTAwakenedAuraAdvanceTime(&Info, 1, &PointsChanged));
    assert(PointsChanged && Info.Points == 1 && Info.AccumulatedTime == 300);
    assert(RTAwakenedAuraAdvanceTime(&Info, RUNTIME_AWAKENED_AURA_MAX_TIME, &PointsChanged));
    assert(PointsChanged && Info.Points == RUNTIME_AWAKENED_AURA_MAX_POINTS);
    assert(Info.AccumulatedTime == RUNTIME_AWAKENED_AURA_MAX_TIME);
    assert(!RTAwakenedAuraAdvanceTime(&Info, 10, &PointsChanged));
}

static void TestSlotOpenPrerequisitesAndMaterials(RTRuntimeRef Runtime, RTCharacterRef Character) {
    memset(&Character->AwakenedAuraInfo, 0, sizeof(Character->AwakenedAuraInfo));
    memset(&Character->InventoryInfo, 0, sizeof(Character->InventoryInfo));

    struct _RTItemSlot Book = { 0 };
    Book.Item.ID = 33556182U;
    Book.SlotIndex = 0;
    RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Book);

    struct _RTItemSlot Fruit = { 0 };
    Fruit.Item.ID = 33556879U;
    Fruit.ItemOptions = 25;
    Fruit.SlotIndex = 1;
    RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Fruit);

    // Slot (1,2) requires (1,1) open and summed to level 5 first.
    UInt16 Slots[2] = { 0, 1 };
    assert(!RTAwakenedAuraOpenSlot(Runtime, Character, 1, 2, 1, 1, Slots));

    // Duplicate slot indices must be rejected.
    UInt16 DupSlots[2] = { 0, 0 };
    assert(!RTAwakenedAuraOpenSlot(Runtime, Character, 1, 1, 1, 1, DupSlots));

    // Opening (1,1) consumes 1 book and 10 fruits, leaving 15 fruits in slot 1.
    assert(RTAwakenedAuraOpenSlot(Runtime, Character, 1, 1, 1, 1, Slots));
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 0) == NULL);
    RTItemSlotRef RemainingFruit = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 1);
    assert(RemainingFruit && RemainingFruit->ItemOptions == 15);

    const struct _RTAwakenedAuraSlot* Opened = RTAwakenedAuraFindSlotConst(&Character->AwakenedAuraInfo, 1, 1);
    assert(Opened && Opened->IsOpen == 1 && Opened->Level == 0);
}

static void TestLevelUpAttributesBonusAndReset(RTRuntimeRef Runtime, RTCharacterRef Character) {
    memset(&Character->AwakenedAuraInfo, 0, sizeof(Character->AwakenedAuraInfo));
    memset(&Character->InventoryInfo, 0, sizeof(Character->InventoryInfo));
    RTCharacterInitializeAttributes(Runtime, Character);
    Int32 BaselineHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];

    // Setup open Category 4 Slot 3 (ForceID 1 = HP) and Slot 10 (unlocks Cat 4 bonus: +15 HP on slot 3).
    Character->AwakenedAuraInfo.Loaded = true;
    Character->AwakenedAuraInfo.AccumulatedTime = 600; // 2 earned points
    Character->AwakenedAuraInfo.Points = 2;
    Character->AwakenedAuraInfo.SlotCount = 2;
    Character->AwakenedAuraInfo.Slots[0] = (struct _RTAwakenedAuraSlot){ 4, 3, 1, 0 };
    Character->AwakenedAuraInfo.Slots[1] = (struct _RTAwakenedAuraSlot){ 4, 10, 1, 0 };

    assert(RTAwakenedAuraLevelUpSlot(Runtime, Character, 4, 3));
    assert(Character->AwakenedAuraInfo.Points == 1);
    assert(Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] == BaselineHP + 5);
    assert(!RTAwakenedAuraIsBonusActive(&Character->AwakenedAuraInfo, 4));

    // Not enough points to level (4,10) yet (needs 8 while Points == 1); advancing 2400s gives +8 pts.
    assert(!RTAwakenedAuraLevelUpSlot(Runtime, Character, 4, 10));
    Bool Changed = false;
    assert(RTAwakenedAuraAdvanceTime(&Character->AwakenedAuraInfo, 2400, &Changed)); // total 3000s = 10 earned -> +8 pts -> 9 pts
    assert(Changed && Character->AwakenedAuraInfo.Points == 9);
    // Reset category 4 clears the 1 leveled slot (4,3) and restores all 10 earned points.
    assert(RTAwakenedAuraReset(&Character->AwakenedAuraInfo, 4) == 1);
    assert(Character->AwakenedAuraInfo.Points == 10);
    assert(Character->AwakenedAuraInfo.Slots[0].IsOpen == 1 && Character->AwakenedAuraInfo.Slots[0].Level == 0);

    assert(RTAwakenedAuraLevelUpSlot(Runtime, Character, 4, 3));  // 1 pt -> +5 HP
    assert(RTAwakenedAuraLevelUpSlot(Runtime, Character, 4, 10)); // 8 pts -> activates Cat 4 bonus (+15 HP on slot 3)
    assert(RTAwakenedAuraIsBonusActive(&Character->AwakenedAuraInfo, 4));
    assert(Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] == BaselineHP + 5 + 15);
    assert(Character->AwakenedAuraInfo.Points == 1);

    // Resetting another category must leave Category 4 untouched.
    assert(RTAwakenedAuraReset(&Character->AwakenedAuraInfo, 1) == 0);
    assert(Character->AwakenedAuraInfo.Points == 1);

    // Resetting Category 0 restores all points from Earned(3000s) = 10.
    assert(RTAwakenedAuraReset(&Character->AwakenedAuraInfo, 0) == 2);
    assert(Character->AwakenedAuraInfo.Points == 10);
    RTCharacterInitializeAttributes(Runtime, Character);
    assert(Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] == BaselineHP);
}

static void TestInitializeSerialization(void) {
    struct _RTCharacterAwakenedAuraInfo Info = { 0 };
    Info.Points = 7;
    Info.AccumulatedTime = 1234;
    Info.SlotCount = 2;
    Info.Slots[0] = (struct _RTAwakenedAuraSlot){ 1, 1, 1, 3 };
    Info.Slots[1] = (struct _RTAwakenedAuraSlot){ 2, 1, 1, 1 };

    UInt8 Frame[9200] = { 0 };
    UInt32 NewLen = AwakenedAuraWriteInitialize(&Info, Frame, 8891, sizeof(Frame));
    assert(NewLen == 8899);

    UInt32 PointsOut = 0;
    UInt32 TimeOut = 0;
    memcpy(&PointsOut, Frame + 8882, sizeof(UInt32));
    memcpy(&TimeOut, Frame + 8886, sizeof(UInt32));
    assert(PointsOut == 7);
    assert(TimeOut == 1234);
    assert(Frame[8890] == 2);

    struct _RTAwakenedAuraSlot OutSlots[2] = { 0 };
    memcpy(OutSlots, Frame + 8891, sizeof(OutSlots));
    assert(OutSlots[0].Category == 1 && OutSlots[0].SlotIndex == 1 && OutSlots[0].IsOpen == 1 && OutSlots[0].Level == 3);
    assert(OutSlots[1].Category == 2 && OutSlots[1].SlotIndex == 1 && OutSlots[1].IsOpen == 1 && OutSlots[1].Level == 1);
    assert(((PacketRef)Frame)->Length == 8899);
}

int main(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Runtime && Character);
    SetupAuraMockRuntime(Runtime, Character);

    TestSlotDefsAndPointTiers();
    TestSlotOpenPrerequisitesAndMaterials(Runtime, Character);
    TestLevelUpAttributesBonusAndReset(Runtime, Character);
    TestInitializeSerialization();

    free(Character);
    RTRuntimeDestroy(Runtime);
    printf("ALL AWAKENED AURA TESTS PASSED!\n");
    return 0;
}
