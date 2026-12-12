#include "RuntimeLib/Runtime.h"
#include "RuntimeLib/Inventory.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void SetupMockRuntime(RTRuntimeRef Runtime, RTCharacterRef Character) {
    memset(Character, 0, sizeof(*Character));
    Character->ID.EntityIndex = 1;
    Character->ID.EntityType = RUNTIME_ENTITY_TYPE_CHARACTER;
    Character->ID.WorldIndex = 1;
    Character->ClientVersion = 681;
    Character->Info.Style.BattleStyle = 1;
    Character->Info.Style.BattleRank = 1;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 20;
    Character->Info.Position.WorldID = 1;

    // Create World 1
    RTWorldRef World = &Runtime->Worlds[0];
    World->WorldIndex = 1;
    World->Type = 1;
    Runtime->WorldCount = 1;

    // Setup Levels
    Runtime->Levels[0].Level = 20;
    Runtime->Levels[0].Exp = 1000000000000ULL;
    Runtime->Levels[1].Level = 21;
    Runtime->LevelCount = 2;

    // Create NPC at (10, 10)
    RTNpcRef Npc = &Runtime->Npcs[0];
    Npc->WorldID = 1;
    Npc->ID = 10;
    Npc->X = 10;
    Npc->Y = 10;
    Runtime->NpcCount = 1;

    Character->Movement.PositionCurrent.X = 10;
    Character->Movement.PositionCurrent.Y = 10;
}

static void TestQuestSkillRewardAstralBoard(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Runtime && Character);
    SetupMockRuntime(Runtime, Character);

    // Setup Quest 561 ("Licenca de Prancha Astral")
    RTQuestDataRef Quest = &Runtime->QuestData[0];
    memset(Quest, 0, sizeof(*Quest));
    Quest->Index = 561;
    Quest->ID = 561;
    Quest->Type = 0;
    Quest->Reward[0] = 176000; // Exp
    Quest->Reward[2] = 452;    // Skill 452: Prancha Astral
    Quest->Reward[5] = 20000;  // Skill Exp
    Quest->NpcSet.Count = 1;
    Quest->NpcSet.Npcs[0].WorldID = 1;
    Quest->NpcSet.Npcs[0].NpcID = 10;
    Quest->NpcSet.Npcs[0].ActionType = 6; // Clear NPC action
    Runtime->QuestDataCount = 1;

    // Set Quest in Character slot 0
    Character->QuestSlotInfo.Count = 1;
    Character->QuestSlotInfo.QuestSlot[0].QuestIndex = 561;
    Character->QuestSlotInfo.QuestSlot[0].NpcActionIndex = 0;

    assert(!RTCharacterGetSkillSlotBySkillID(Runtime, Character, 452));

    UInt64 ResultExp = 0;
    UInt32 ResultSkillExp = 0;
    Bool Cleared = RTCharacterQuestClear(
        Runtime,
        Character,
        561,
        0,
        0,
        0,
        &ResultExp,
        &ResultSkillExp
    );

    assert(Cleared);
    assert(ResultExp == 176000);
    assert(ResultSkillExp == 20000);

    // Verify Skill 452 was learned directly
    RTSkillSlotRef SkillSlot = RTCharacterGetSkillSlotBySkillID(Runtime, Character, 452);
    assert(SkillSlot != NULL);
    assert(SkillSlot->ID == 452);
    assert(SkillSlot->Level == 1);
    assert(Character->SyncMask & RUNTIME_CHARACTER_SYNC_SKILLSLOT);

    // Verify quest flag marked
    assert(RTCharacterQuestFlagIsSet(Character, 561));

    printf("PASS: TestQuestSkillRewardAstralBoard\n");
    free(Character);
}

static void TestQuestAlzAndAxpReward(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Runtime && Character);
    SetupMockRuntime(Runtime, Character);

    RTQuestDataRef Quest = &Runtime->QuestData[0];
    memset(Quest, 0, sizeof(*Quest));
    Quest->Index = 100;
    Quest->ID = 100;
    Quest->Type = 0;
    Quest->Reward[1] = 500000; // Alz
    Quest->Reward[6] = 25000;  // AXP
    Quest->NpcSet.Count = 1;
    Quest->NpcSet.Npcs[0].WorldID = 1;
    Quest->NpcSet.Npcs[0].NpcID = 10;
    Quest->NpcSet.Npcs[0].ActionType = 6;
    Runtime->QuestDataCount = 1;

    Character->QuestSlotInfo.Count = 1;
    Character->QuestSlotInfo.QuestSlot[0].QuestIndex = 100;
    Character->QuestSlotInfo.QuestSlot[0].NpcActionIndex = 0;

    UInt64 ResultExp = 0;
    UInt32 ResultSkillExp = 0;
    Bool Cleared = RTCharacterQuestClear(
        Runtime,
        Character,
        100,
        0,
        0,
        0,
        &ResultExp,
        &ResultSkillExp
    );

    assert(Cleared);
    assert(Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 500000);
    assert(Character->Info.Ability.Exp == 25000);

    printf("PASS: TestQuestAlzAndAxpReward\n");
    free(Character);
}

static void TestQuestItemRewardInventoryFullBlocks(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Runtime && Character);
    SetupMockRuntime(Runtime, Character);

    // Setup item data
    RTItemDataRef ItemData = &Runtime->ItemData[0];
    memset(ItemData, 0, sizeof(*ItemData));
    ItemData->ItemID = 1001;
    ItemData->ItemType = RUNTIME_ITEM_TYPE_POTION_N;
    Runtime->ItemDataCount = 1;

    // Setup Reward Item Set
    RTQuestRewardItemSetDataRef ItemSet = &Runtime->QuestRewardItemSetData[0];
    ItemSet->ID = 50;
    ItemSet->Count = 1;
    ItemSet->Items[0].BattleStyleIndex = 1;
    ItemSet->Items[0].Index = 0;
    ItemSet->Items[0].ItemID[0] = 1001;
    ItemSet->Items[0].ItemID[1] = 0;
    ItemSet->Items[0].ItemDuration = 0;
    Runtime->QuestRewardItemSetDataCount = 1;

    // Setup Quest
    RTQuestDataRef Quest = &Runtime->QuestData[0];
    memset(Quest, 0, sizeof(*Quest));
    Quest->Index = 200;
    Quest->ID = 200;
    Quest->Type = 0;
    Quest->Reward[3] = 50; // ItemSet 50
    Quest->NpcSet.Count = 1;
    Quest->NpcSet.Npcs[0].WorldID = 1;
    Quest->NpcSet.Npcs[0].NpcID = 10;
    Quest->NpcSet.Npcs[0].ActionType = 6;
    Runtime->QuestDataCount = 1;

    // Fill inventory completely
    for (Int32 i = 0; i < RUNTIME_INVENTORY_PAGE_SIZE * RUNTIME_INVENTORY_PAGE_COUNT; i++) {
        struct _RTItemSlot Slot = {0};
        Slot.SlotIndex = i;
        Slot.Item.ID = 1001;
        assert(RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Slot));
    }
    assert(Character->InventoryInfo.Count == RUNTIME_INVENTORY_PAGE_SIZE * RUNTIME_INVENTORY_PAGE_COUNT);

    Character->QuestSlotInfo.Count = 1;
    Character->QuestSlotInfo.QuestSlot[0].QuestIndex = 200;
    Character->QuestSlotInfo.QuestSlot[0].NpcActionIndex = 0;

    UInt64 ResultExp = 0;
    UInt32 ResultSkillExp = 0;
    // Attempt clear with full inventory -> MUST FAIL and block completion
    Bool Cleared = RTCharacterQuestClear(
        Runtime,
        Character,
        200,
        0,
        0,
        0,
        &ResultExp,
        &ResultSkillExp
    );

    assert(!Cleared);
    assert(Character->QuestSlotInfo.Count == 1);
    assert(!RTCharacterQuestFlagIsSet(Character, 200));

    // Free 1 slot in inventory
    assert(RTInventoryClearSlot(Runtime, &Character->InventoryInfo, 0));

    // Retry clear -> now it MUST SUCCEED
    Cleared = RTCharacterQuestClear(
        Runtime,
        Character,
        200,
        0,
        0,
        0,
        &ResultExp,
        &ResultSkillExp
    );

    assert(Cleared);
    assert(Character->QuestSlotInfo.Count == 0);
    assert(RTCharacterQuestFlagIsSet(Character, 200));

    printf("PASS: TestQuestItemRewardInventoryFullBlocks\n");
    free(Character);
}

static void TestBattleRankUpSkillGrantOrder(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Runtime && Character);
    SetupMockRuntime(Runtime, Character);

    Character->Info.Style.BattleStyle = 1;
    Character->Info.Style.BattleRank = 1;

    // Setup BattleStyleRankFormulaData for Rank 1 and Rank 2
    RTBattleStyleRankFormulaDataRef Formula = &Runtime->BattleStyleRankFormulaData[0];
    Formula->BattleStyleIndex = 1;
    Formula->RankCount = 3;

    RTBattleStyleRankDataRef Rank1 = &Formula->Ranks[0];
    memset(Rank1, 0, sizeof(*Rank1));
    Rank1->Level = 1;
    Rank1->SkillIndex[0] = 419; // Skill ID 419: Combo
    Rank1->SkillSlot[0] = 37;  // Slot 37

    RTBattleStyleRankDataRef Rank2 = &Formula->Ranks[1];
    memset(Rank2, 0, sizeof(*Rank2));
    Rank2->Level = 2;

    assert(!RTCharacterGetSkillSlotBySkillID(Runtime, Character, 419));

    Bool RankedUp = RTCharacterBattleRankUp(Runtime, Character);
    assert(RankedUp);
    assert(Character->Info.Style.BattleRank == 2);

    // Verify Skill ID is 419 and slot is 37
    RTSkillSlotRef Skill = RTCharacterGetSkillSlotBySkillID(Runtime, Character, 419);
    assert(Skill != NULL);
    assert(Skill->ID == 419);
    assert(Skill->Index == 37);
    assert(Skill->Level == 1);

    printf("PASS: TestBattleRankUpSkillGrantOrder\n");
    free(Character);
}

static void TestQuest561FullActionSequenceAndClear(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Runtime && Character);
    SetupMockRuntime(Runtime, Character);

    // Setup Quest 561 ("Licenca de Prancha Astral") with exact NPC structure:
    // Npcs[0]: order=0, action_type=5 (BEGIN)
    // Npcs[1]: order=1, action_type=0 (GIVE)
    // Npcs[2]: order=2, action_type=0 (GIVE)
    // Npcs[3]: order=3, action_type=1 (TAKE)
    // Npcs[4]: order=3, action_type=1 (TAKE)
    // Npcs[5]: order=4, action_type=6 (CLEAR)
    RTQuestDataRef Quest = &Runtime->QuestData[0];
    memset(Quest, 0, sizeof(*Quest));
    Quest->Index = 561;
    Quest->ID = 561;
    Quest->Type = 0;
    Quest->Reward[0] = 176000; // Exp
    Quest->Reward[2] = 452;    // Skill 452: Prancha Astral
    Quest->Reward[5] = 20000;  // Skill Exp
    Quest->Condition.MaxLevel = 200;
    Quest->Condition.MaxHonorRank = 100;
    Quest->Condition.MaxOverlordLevel = 100;
    Quest->Condition.RelatedQuestID = -1;
    Quest->NpcSet.ID = 561;
    Quest->NpcSet.Count = 6;

    // Begin NPC
    Quest->NpcSet.Npcs[0].Index = 0;
    Quest->NpcSet.Npcs[0].WorldID = 1;
    Quest->NpcSet.Npcs[0].NpcID = 10;
    Quest->NpcSet.Npcs[0].NpcActionOrder = 0;
    Quest->NpcSet.Npcs[0].ActionType = RUNTIME_QUEST_ACTION_TYPE_BEGIN;

    // Step 1 NPC
    Quest->NpcSet.Npcs[1].Index = 1;
    Quest->NpcSet.Npcs[1].WorldID = 1;
    Quest->NpcSet.Npcs[1].NpcID = 10;
    Quest->NpcSet.Npcs[1].NpcActionOrder = 1;
    Quest->NpcSet.Npcs[1].ActionType = 0;

    // Step 2 NPC
    Quest->NpcSet.Npcs[2].Index = 2;
    Quest->NpcSet.Npcs[2].WorldID = 1;
    Quest->NpcSet.Npcs[2].NpcID = 10;
    Quest->NpcSet.Npcs[2].NpcActionOrder = 2;
    Quest->NpcSet.Npcs[2].ActionType = 0;

    // Step 3 NPCs (Two take actions for order 3!)
    Quest->NpcSet.Npcs[3].Index = 3;
    Quest->NpcSet.Npcs[3].WorldID = 1;
    Quest->NpcSet.Npcs[3].NpcID = 10;
    Quest->NpcSet.Npcs[3].NpcActionOrder = 3;
    Quest->NpcSet.Npcs[3].ActionType = 1;

    Quest->NpcSet.Npcs[4].Index = 4;
    Quest->NpcSet.Npcs[4].WorldID = 1;
    Quest->NpcSet.Npcs[4].NpcID = 10;
    Quest->NpcSet.Npcs[4].NpcActionOrder = 3;
    Quest->NpcSet.Npcs[4].ActionType = 1;

    // Step 4 Clear NPC
    Quest->NpcSet.Npcs[5].Index = 5;
    Quest->NpcSet.Npcs[5].WorldID = 1;
    Quest->NpcSet.Npcs[5].NpcID = 10;
    Quest->NpcSet.Npcs[5].NpcActionOrder = 4;
    Quest->NpcSet.Npcs[5].ActionType = RUNTIME_QUEST_ACTION_TYPE_END;

    Quest->QuestBeginNpcIndex = 0;
    Runtime->QuestDataCount = 1;

    // Begin quest
    Bool Begun = RTCharacterQuestBegin(Runtime, Character, 561, 0);
    assert(Begun);
    assert(Character->QuestSlotInfo.Count == 1);
    assert(Character->QuestSlotInfo.QuestSlot[0].NpcActionIndex == 1);

    // Action 1
    Bool Act1 = RTCharacterQuestAction(Runtime, Character, 561, 561, 0, 1, 0);
    assert(Act1);
    assert(Character->QuestSlotInfo.QuestSlot[0].NpcActionIndex == 2);

    // Action 2
    Bool Act2 = RTCharacterQuestAction(Runtime, Character, 561, 561, 0, 2, 0);
    assert(Act2);
    assert(Character->QuestSlotInfo.QuestSlot[0].NpcActionIndex == 3);

    // Action 3: Client sends batch with 2 actions for order 3!
    Bool Act3_part1 = RTCharacterQuestAction(Runtime, Character, 561, 561, 0, 3, 0);
    assert(Act3_part1);
    Bool Act3_part2 = RTCharacterQuestAction(Runtime, Character, 561, 561, 0, 3, 0);
    assert(Act3_part2);
    assert(Character->QuestSlotInfo.QuestSlot[0].NpcActionIndex == 4);

    // Now Clear Quest at step 4
    UInt64 ResultExp = 0;
    UInt32 ResultSkillExp = 0;
    Bool Cleared = RTCharacterQuestClear(
        Runtime,
        Character,
        561,
        0,
        0,
        0,
        &ResultExp,
        &ResultSkillExp
    );
    assert(Cleared);
    assert(Character->QuestSlotInfo.Count == 0);
    assert(ResultExp == 176000);
    assert(ResultSkillExp == 20000);

    // Verify Skill 452 placed in Special Techniques slot (>= 70)
    RTSkillSlotRef Skill = RTCharacterGetSkillSlotBySkillID(Runtime, Character, 452);
    assert(Skill != NULL);
    assert(Skill->ID == 452);
    assert(Skill->Index >= 70 && Skill->Index < 100);

    printf("PASS: TestQuest561FullActionSequenceAndClear\n");
    free(Character);
}

static void TestOverlordProgression(void) {
    RTRuntimeRef runtime = RTRuntimeCreate(NULL, NULL);
    static struct _RTCharacter character;
    struct _RTCharacterLevel* base = &character.Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC];
    struct _RTCharacterLevel* overlord = &character.Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD];
    runtime->Levels[0].Level = 200;
    runtime->Levels[0].Exp = 1;
    runtime->LevelCount = 1;
    runtime->Context->OverlordMasteryStartCount = 1;
    runtime->Context->OverlordMasteryStartList[0].RequiredLevel = 200;
    runtime->Context->OverlordMasteryStartList[0].Points = 1;
    runtime->Context->OverlordMasteryExpCount = 100;
    for (Int32 i = 0; i < 100; i++) {
        runtime->Context->OverlordMasteryExpList[i] = (struct _RTDataOverlordMasteryExp){
            .Level = i + 1, .RequiredExp = 100, .AccumulatedExp = (i + 1) * 100, .Points = 2};
    }
    runtime->Context->OverlordMasteryExpList[99].AccumulatedExp = 1;
    runtime->Context->MythStartCount = 1;
    runtime->Context->MythStartList[0].RequiredOverlordLevel = 100;
    runtime->Context->MythStartList[0].RequiredQuestIndex = 3663;
    base->Level = 200;
    base->Exp = 1000;
    RTCharacterAddExp(runtime, &character, 99);
    assert(base->Exp == 1000 && overlord->Level == 1 && overlord->Exp == 99);
    RTCharacterAddExp(runtime, &character, 1);
    assert(overlord->Level == 2 && overlord->Exp == 100);
    assert(RTCharacterGetOverlordEarnedPoints(runtime, overlord->Level) == 3);
    assert(!RTCharacterCanStartMyth(runtime, &character));
    RTCharacterAddExp(runtime, &character, UINT64_MAX);
    assert(overlord->Level == 100 && overlord->Exp == 9900);
    RTCharacterAddExp(runtime, &character, 100);
    assert(overlord->Level == 100 && overlord->Exp == 9900);
    assert(character.SyncMask & RUNTIME_CHARACTER_SYNC_INFO);
    assert(!RTCharacterCanStartMyth(runtime, &character));
    RTCharacterQuestFlagSet(&character, 3663);
    assert(RTCharacterCanStartMyth(runtime, &character));
    runtime->Config.ForceWingExpMultiplier = 500;
    struct _RTCharacterLevel* wing = &character.Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING];
    assert(!RTCharacterAddCombatWingExp(runtime, &character, 100, 10));
    wing->Level = 1;
    character.PremiumExpiredAt = 20;
    character.PremiumForceWingExpPercent = 50;
    assert(RTCharacterAddCombatWingExp(runtime, &character, 100, 10) && wing->Exp == 750);
    assert(RTCharacterAddCombatWingExp(runtime, &character, 100, 20) && wing->Exp == 1250);
    assert(RTCharacterAddCombatWingExp(runtime, &character, UINT64_MAX, 20) && wing->Exp == INT64_MAX);
    assert(!RTCharacterAddCombatWingExp(runtime, &character, 100, 20));
    RTRuntimeDestroy(runtime);
}

static void TestProgressionClientFiles(const char* directory) {
    RTRuntimeDataContextRef context = RTRuntimeDataContextCreate();
    assert(RTRuntimeDataContextLoad(context, directory));
    assert(context->OverlordMasteryStartCount == 1 && context->OverlordMasteryStartList[0].RequiredLevel == 200);
    assert(context->OverlordMasteryExpCount == 100);
    assert(RTRuntimeDataOverlordMasteryExpGet(context, 99)->AccumulatedExp == 12168740000000ULL);
    assert(context->MythStartCount == 1 && context->MythStartList[0].RequiredQuestIndex == 3663);
    assert(context->MythStartList[0].RequiredOverlordLevel == 100 && context->MythExpCount == 100);
    RTRuntimeDataContextDestroy(context);
}

static void TestQuest3662UnshiftedShopItemConsume(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Runtime && Character);
    SetupMockRuntime(Runtime, Character);

    Runtime->ItemDataCount = 1;
    Runtime->ItemData[0].ItemID = 34081622U & RUNTIME_ITEM_MASK_INDEX;
    Runtime->ItemData[0].ItemType = RUNTIME_ITEM_TYPE_QUEST_N;
    Runtime->ItemData[0].MaxStackSize = 127;

    RTQuestDataRef Quest = &Runtime->QuestData[0];
    memset(Quest, 0, sizeof(*Quest));
    Quest->Index = 3662;
    Quest->ID = 3662;
    Quest->NpcSet.ID = 1;
    Quest->NpcSet.Count = 1;
    Quest->NpcSet.Npcs[0] = (struct _RTQuestNpcData){
        .Index = 0,
        .WorldID = 1,
        .NpcID = 7,
        .NpcActionOrder = 0,
        .ActionType = RUNTIME_QUEST_ACTION_TYPE_TAKE,
        .Value = 34081622,
        .ValueOption = 2202,
        .ValueCount = 1,
    };
    Runtime->QuestDataCount = 1;

    Character->QuestSlotInfo.Count = 1;
    Character->QuestSlotInfo.QuestSlot[0].QuestIndex = 3662;
    Character->QuestSlotInfo.QuestSlot[0].NpcActionIndex = 0;

    // Case 1: Shop item stored with raw unshifted option 2202 (Hampric shop in Desert Lament).
    struct _RTItemSlot ShopSlot = { 0 };
    ShopSlot.Item.ID = 34081622U;
    ShopSlot.ItemOptions = 2202;
    ShopSlot.SlotIndex = 0;
    RTInventorySetSlot(Runtime, &Character->InventoryInfo, &ShopSlot);
    assert(RTCharacterQuestAction(Runtime, Character, 3662, 1, 0, 0, 0));
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 0) == NULL);

    // Case 2: Shifted quest-option stack created on QUEST_BEGIN (RTQuestItemOptions(2202, 1)).
    Character->QuestSlotInfo.QuestSlot[0].NpcActionIndex = 0;
    struct _RTItemSlot ShiftedSlot = { 0 };
    ShiftedSlot.Item.ID = 34081622U;
    ShiftedSlot.ItemOptions = RTQuestItemOptions(2202, 1);
    ShiftedSlot.SlotIndex = 0;
    RTInventorySetSlot(Runtime, &Character->InventoryInfo, &ShiftedSlot);
    assert(RTCharacterQuestAction(Runtime, Character, 3662, 1, 0, 0, 0));
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 0) == NULL);

    free(Character);
    RTRuntimeDestroy(Runtime);
}

static void TestDungeonTreasureQuestRestartsAndRepeats(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Runtime && Character);
    SetupMockRuntime(Runtime, Character);

    RTQuestDataRef Quest = &Runtime->QuestData[0];
    memset(Quest, 0, sizeof(*Quest));
    Quest->Index = 3648;
    Quest->ID = 3648;
    Quest->Condition.MaxLevel = 200;
    Quest->Condition.MinHonorRank = -21;
    Quest->Condition.MaxHonorRank = 31;
    Quest->Condition.MaxOverlordLevel = 100;
    Quest->Condition.RelatedQuestID = -1;
    Quest->QuestBeginNpcIndex = 0;
    Quest->NpcSet.Count = 2;
    Quest->NpcSet.Npcs[1].NpcActionOrder = 1;
    Runtime->QuestDataCount = 1;

    /* sobra no slot 0, outra missao no slot 1, flag antiga gravada */
    Character->QuestSlotInfo.Count = 2;
    Character->QuestSlotInfo.QuestSlot[0].QuestIndex = 3648;
    Character->QuestSlotInfo.QuestSlot[0].NpcActionIndex = 2;
    Character->QuestSlotInfo.QuestSlot[1].QuestIndex = 259;
    RTCharacterQuestFlagSet(Character, 3648);

    assert(RTCharacterQuestBegin(Runtime, Character, 3648, 0));
    assert(Character->QuestSlotInfo.Count == 2);
    assert(Character->QuestSlotInfo.QuestSlot[0].NpcActionIndex == 1);
    assert(Character->QuestSlotInfo.QuestSlot[1].QuestIndex == 259);

    /* sem sobra, com o slot pedido ocupado: entra no fim */
    Character->QuestSlotInfo.Count = 1;
    Character->QuestSlotInfo.QuestSlot[0].QuestIndex = 259;
    memset(&Character->QuestSlotInfo.QuestSlot[1], 0, sizeof(Character->QuestSlotInfo.QuestSlot[1]));
    assert(RTCharacterQuestBegin(Runtime, Character, 3648, 0));
    assert(Character->QuestSlotInfo.Count == 2);
    assert(Character->QuestSlotInfo.QuestSlot[0].QuestIndex == 259);
    assert(Character->QuestSlotInfo.QuestSlot[1].QuestIndex == 3648);

    /* Orbe do Dragao: o cliente compara as opcoes cruas (2192); a forma deslocada do drop de quest volta para o id */
    struct _RTItemData Orb = {.ItemID = 33556893, .ItemType = RUNTIME_ITEM_TYPE_QUEST_N, .MaxStackSize = 1};
    assert(RTItemNormalizeOptions(&Orb, 2192) == 2192);
    assert(RTItemNormalizeOptions(&Orb, RTQuestItemOptions(2192, 1)) == 2192);

    printf("PASS: TestDungeonTreasureQuestRestartsAndRepeats\n");
    free(Character);
}

static void TestLoneWeaponChangesHand(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    assert(Runtime);
    Runtime->ItemData[0] = (struct _RTItemData){ .ItemID = 1, .ItemType = RUNTIME_ITEM_TYPE_FORCE_CONTROLLER };
    Runtime->ItemData[1] = (struct _RTItemData){ .ItemID = 2, .ItemType = RUNTIME_ITEM_TYPE_WEAPON_ONE_HAND };
    Runtime->ItemData[2] = (struct _RTItemData){ .ItemID = 3, .ItemType = RUNTIME_ITEM_TYPE_CHAKRAM };
    Runtime->ItemDataCount = 3;

    RTCharacterEquipmentInfoRef Equipment = calloc(1, sizeof(*Equipment));
    assert(Equipment);
    Equipment->Count = 1;

    /* Orbe sozinho na mao direita vai para a esquerda; ja na esquerda, fica */
    Equipment->Slots[0].Item.ID = 1;
    Equipment->Slots[0].SlotIndex = RUNTIME_EQUIPMENT_SLOT_INDEX_WEAPON_RIGHT;
    assert(RTEquipmentNormalizeWeaponHands(Runtime, Equipment));
    assert(Equipment->Slots[0].SlotIndex == RUNTIME_EQUIPMENT_SLOT_INDEX_WEAPON_LEFT);
    assert(!RTEquipmentNormalizeWeaponHands(Runtime, Equipment));

    /* Espada ou Chakram sozinhos na mao esquerda vao para a direita */
    for (Int32 ItemID = 2; ItemID <= 3; ItemID += 1) {
        Equipment->Slots[0].Item.ID = ItemID;
        Equipment->Slots[0].SlotIndex = RUNTIME_EQUIPMENT_SLOT_INDEX_WEAPON_LEFT;
        assert(RTEquipmentNormalizeWeaponHands(Runtime, Equipment));
        assert(Equipment->Slots[0].SlotIndex == RUNTIME_EQUIPMENT_SLOT_INDEX_WEAPON_RIGHT);
        assert(!RTEquipmentNormalizeWeaponHands(Runtime, Equipment));
    }

    /* com as duas maos ocupadas nada muda */
    Equipment->Count = 2;
    Equipment->Slots[0].Item.ID = 1;
    Equipment->Slots[1].Item.ID = 2;
    Equipment->Slots[1].SlotIndex = RUNTIME_EQUIPMENT_SLOT_INDEX_WEAPON_LEFT;
    assert(!RTEquipmentNormalizeWeaponHands(Runtime, Equipment));

    printf("PASS: TestLoneWeaponChangesHand\n");
    free(Equipment);
    RTRuntimeDestroy(Runtime);
}

int main(int argc, char** argv) {
    TestLoneWeaponChangesHand();
    TestDungeonTreasureQuestRestartsAndRepeats();
    if (argc == 2) TestProgressionClientFiles(argv[1]);
    TestOverlordProgression();
    setbuf(stdout, NULL);
    printf("Running TestQuestSkillRewardAstralBoard...\n");
    TestQuestSkillRewardAstralBoard();
    printf("Running TestQuestAlzAndAxpReward...\n");
    TestQuestAlzAndAxpReward();
    printf("Running TestQuestItemRewardInventoryFullBlocks...\n");
    TestQuestItemRewardInventoryFullBlocks();
    printf("Running TestBattleRankUpSkillGrantOrder...\n");
    TestBattleRankUpSkillGrantOrder();
    printf("Running TestQuest561FullActionSequenceAndClear...\n");
    TestQuest561FullActionSequenceAndClear();
    printf("Running TestQuest3662UnshiftedShopItemConsume...\n");
    TestQuest3662UnshiftedShopItemConsume();
    RTRuntimeRef runtime = RTRuntimeCreate(NULL, NULL);
    RTCharacterRef character = calloc(1, sizeof(*character));
    assert(runtime && character);
    SetupMockRuntime(runtime, character);
    RTQuestDataRef quest = &runtime->QuestData[0];
    quest->ID = 3368;
    quest->Reward[0] = 1219972;
    quest->Reward[1] = 10;
    quest->NpcSet.Count = 1;
    quest->NpcSet.Npcs[0] = (struct _RTQuestNpcData){ .WorldID = 1, .NpcID = 10,
        .ActionType = RUNTIME_QUEST_ACTION_TYPE_END };
    runtime->QuestDataCount = 1;
    character->QuestSlotInfo.Count = 1;
    character->QuestSlotInfo.QuestSlot[0].QuestIndex = 3368;
    character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 21;
    character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp = 1000000000010ULL;
    UInt64 exp = 0;
    UInt32 skillExp = 0;
    assert(RTCharacterQuestClear(runtime, character, 3368, 0, 0, 0, &exp, &skillExp));
    assert(exp == 0);
    assert(character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp == 1000000000010ULL);
    assert(character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 10);
    assert(RTCharacterQuestFlagIsSet(character, 3368));
    assert(!RTCharacterQuestClear(runtime, character, 3368, 0, 0, 0, &exp, &skillExp));
    assert(character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 10);
    free(character);
    runtime->Levels[0] = (struct _RTLevel){ .Level = 1, .Exp = 100 };
    runtime->Levels[1] = (struct _RTLevel){ .Level = 2, .Exp = 50 };
    assert(RTRuntimeLimitQuestExp(runtime, 1, 90, 30) == 10);
    assert(RTRuntimeLimitQuestExp(runtime, 1, 90, 5) == 5);
    assert(RTRuntimeLimitQuestExp(runtime, 2, 100, UINT64_MAX) == 0);
    printf("ALL QUEST REWARD TESTS PASSED!\n");
    return 0;
}
