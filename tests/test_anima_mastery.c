#include "WorldSvr/OnAnimaMastery.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void SetupAnimaMockRuntime(RTRuntimeRef Runtime, RTCharacterRef Character) {
    memset(Character, 0, sizeof(*Character));
    Character->ID.EntityIndex = 1;
    Character->ID.EntityType = RUNTIME_ENTITY_TYPE_CHARACTER;
    Character->ID.WorldIndex = 1;
    Character->ClientVersion = 681;
    Character->Info.Style.BattleStyle = 1;
    Character->Info.Style.BattleRank = 1;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 1;

    for (Int32 i = 0; i < RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX + 1; i++) {
        Runtime->BattleStyleLevelFormulaData[i].BaseHP = 100;
        Runtime->BattleStyleLevelFormulaData[i].DeltaHP = 10;
        Runtime->BattleStyleLevelFormulaData[i].BaseMP = 50;
        Runtime->BattleStyleLevelFormulaData[i].DeltaMP = 5;
    }

    RTWorldRef World = &Runtime->Worlds[0];
    World->WorldIndex = 1;
    World->Type = RUNTIME_WORLD_TYPE_GLOBAL;
    Runtime->WorldCount = 1;

    Runtime->ItemDataCount = 7;
    Runtime->ItemData[0].ItemID = RUNTIME_ANIMA_MASTERY_ESSENCE_ITEM_ID; /* 33556435 */
    Runtime->ItemData[0].ItemType = RUNTIME_ITEM_TYPE_INGREDIENTS_S;
    Runtime->ItemData[0].MaxStackSize = 999;

    Runtime->ItemData[1].ItemID = RUNTIME_ANIMA_MASTERY_TRANSFORM_KIT_ITEM_ID; /* 3337 */
    Runtime->ItemData[1].ItemType = RUNTIME_ITEM_TYPE_PET_UNTRAIN_KIT_OPTION_SELECTIVE;
    Runtime->ItemData[1].MaxStackSize = 50;

    Runtime->ItemData[2].ItemID = RUNTIME_ANIMA_MASTERY_RESET_KIT_ITEM_ID; /* 1466 */
    Runtime->ItemData[2].ItemType = RUNTIME_ITEM_TYPE_PET_BUFF_REMOVER;
    Runtime->ItemData[2].MaxStackSize = 999;

    Runtime->ItemData[3].ItemID = RUNTIME_ANIMA_MASTERY_GEM_ITEM_ID; /* 1735 */
    Runtime->ItemData[3].ItemType = RUNTIME_ITEM_TYPE_ANIMA_GEM;
    Runtime->ItemData[3].MaxStackSize = 0;

    Runtime->ItemData[4].ItemID = 1488; /* Extraction Kit (Normal) */
    Runtime->ItemData[4].ItemType = RUNTIME_ITEM_TYPE_PET_SEAL;
    Runtime->ItemData[4].Options[0] = 0;
    Runtime->ItemData[4].MaxStackSize = 999;

    Runtime->ItemData[5].ItemID = 33556060; /* Extraction Kit (Contract) */
    Runtime->ItemData[5].ItemType = RUNTIME_ITEM_TYPE_PET_SEAL;
    Runtime->ItemData[5].Options[0] = 1;
    Runtime->ItemData[5].MaxStackSize = 999;

    Runtime->ItemData[6].ItemID = 33556062; /* Extraction Kit (Transcendence) */
    Runtime->ItemData[6].ItemType = RUNTIME_ITEM_TYPE_PET_SEAL;
    Runtime->ItemData[6].Options[0] = 3;
    Runtime->ItemData[6].MaxStackSize = 999;

    RTAnimaMasteryInitDefault(&Character->AnimaMasteryInfo);
}

static void PutInvItem(RTRuntimeRef Runtime, RTCharacterRef Character, UInt16 SlotIndex, UInt32 ItemID, UInt64 Options) {
    struct _RTItemSlot Slot = { 0 };
    Slot.Item.ID = ItemID;
    Slot.ItemOptions = Options;
    Slot.SlotIndex = SlotIndex;
    assert(RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Slot));
}

static void TestDataTablesAndDefaults(RTRuntimeRef Runtime, RTCharacterRef Character) {
    SetupAnimaMockRuntime(Runtime, Character);

    assert(Character->AnimaMasteryInfo.PresetCount == 3);
    assert(Character->AnimaMasteryInfo.StorageCount == 0);
    assert(Character->AnimaMasteryInfo.UnlockedCategoryFlags == 7);
    assert(Character->AnimaMasteryInfo.ActivePresetIndex == 0);

    const struct _RTAnimaMasteryPriceData* p0 = RTAnimaMasteryGetPrice(0);
    const struct _RTAnimaMasteryPriceData* p3 = RTAnimaMasteryGetPrice(3);
    assert(p0 && p0->OpenAlz == 0 && p0->SlotAlz == 1000000ULL && p0->NeedItemID == 33556435U && p0->NeedValue == 20);
    assert(p3 && p3->OpenAlz == 300000000ULL && p3->SlotAlz == 4000000ULL && p3->NeedItemID == 33556435U && p3->NeedValue == 35);

    const struct _RTAnimaMasteryOptionData* opt = RTAnimaMasteryGetOption(3, 1);
    assert(opt && opt->ForceID == 8 && opt->ValueType == 2 && opt->Value == 5);
}

static void TestTrainUnlockSealUnsealResetAndInitialize(RTRuntimeRef Runtime, RTCharacterRef Character) {
    SetupAnimaMockRuntime(Runtime, Character);

    /* 1. Unlock Transcendence requires 300,000,000 Alz */
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 299999999ULL;
    assert(RTAnimaMasteryUnlockCategory(Runtime, Character, 3) == RUNTIME_ANIMA_MASTERY_RESULT_UNLOCK_FAILED);
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 305000000ULL;
    assert(RTAnimaMasteryUnlockCategory(Runtime, Character, 3) == RUNTIME_ANIMA_MASTERY_RESULT_OK);
    assert(Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 5000000ULL);
    assert((Character->AnimaMasteryInfo.UnlockedCategoryFlags & 0xF) == 0xF);
    assert(RTAnimaMasteryUnlockCategory(Runtime, Character, 3) == RUNTIME_ANIMA_MASTERY_RESULT_UNLOCK_FAILED);

    /* 2. Train Normal slot 0 using split stacks of Force Essence (12 + 10 = 22 -> consumes 20) */
    PutInvItem(Runtime, Character, 0, RUNTIME_ANIMA_MASTERY_ESSENCE_ITEM_ID, 12);
    PutInvItem(Runtime, Character, 1, RUNTIME_ANIMA_MASTERY_ESSENCE_ITEM_ID, 10);
    UInt16 Mats[2] = { 0, 1 };
    UInt8 Order0 = 0;
    assert(RTAnimaMasteryTrainSlot(Runtime, Character, 0, 0, -1, 2, Mats, &Order0) == RUNTIME_ANIMA_MASTERY_RESULT_OK);
    assert(Order0 >= 1 && Order0 <= 30);
    assert(Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 4000000ULL);
    assert(RTInventoryIsSlotEmpty(Runtime, &Character->InventoryInfo, 0));
    RTItemSlotRef Rem = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 1);
    assert(Rem && Rem->ItemOptions == 2);

    /* 3. Transform slot 0 using Conversion Kit (3337) */
    PutInvItem(Runtime, Character, 2, RUNTIME_ANIMA_MASTERY_TRANSFORM_KIT_ITEM_ID, 3);
    UInt8 Order1 = 0;
    assert(RTAnimaMasteryTrainSlot(Runtime, Character, 0, 0, 2, 0, NULL, &Order1) == RUNTIME_ANIMA_MASTERY_RESULT_OK);
    assert(Order1 >= 1 && Order1 <= 30 && Order1 != Order0);
    RTItemSlotRef KitRem = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 2);
    assert(KitRem && KitRem->ItemOptions == 2);

    /* 4. Deterministic stat calculation via RTCharacterInitializeAttributes */
    RTCharacterInitializeAttributes(Runtime, Character);
    Int32 BaseHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];
    Int32 BasePen = Character->Attributes.Values[RUNTIME_ATTRIBUTE_PENETRATION];

    struct _RTAnimaMasteryStorageEntry* StorageN = RTAnimaMasteryFindStorage(&Character->AnimaMasteryInfo, 0, 0);
    assert(StorageN);
    StorageN->Orders[0] = 1;  /* Normal order 1 = HP +80 */
    StorageN->Orders[1] = 8;  /* Normal order 8 = Crit DMG +2% */
    StorageN->Orders[2] = 0;
    RTCharacterInitializeAttributes(Runtime, Character);
    assert(Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] >= BaseHP);

    /* 5. Test Sealing into 1735 Anima Gem & Unsealing into Storage Slot 2 */
    PutInvItem(Runtime, Character, 4, 33556060, 2); /* Contract Extract Kit should NOT seal Normal */
    assert(RTAnimaMasterySeal(Runtime, Character, 0, 0, 5, 4) == RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR);

    PutInvItem(Runtime, Character, 3, 1488, 2); /* Normal Extract Kit */
    assert(RTAnimaMasterySeal(Runtime, Character, 0, 0, 5, 3) == RUNTIME_ANIMA_MASTERY_RESULT_OK);
    RTItemSlotRef Gem = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 5);
    assert(Gem && (Gem->Item.ID & RUNTIME_ITEM_MASK_INDEX) == RUNTIME_ANIMA_MASTERY_GEM_ITEM_ID);
    assert(((Gem->ItemOptions >> 60) & 0xF) == 0);
    assert(((Gem->ItemOptions >> 0) & 0x3F) == 1);
    assert(((Gem->ItemOptions >> 6) & 0x3F) == 8);
    assert(RTAnimaMasteryFindStorage(&Character->AnimaMasteryInfo, 0, 0) == NULL);

    RTItemSlotRef ExtRem = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 3);
    assert(ExtRem && ExtRem->ItemOptions == 1);

    /* Unseal Gem into storage 2, switch active storage to 2, verify S2C 142 binary layout */
    assert(RTAnimaMasteryUnseal(Runtime, Character, 2, 5) == RUNTIME_ANIMA_MASTERY_RESULT_OK);
    assert(RTInventoryIsSlotEmpty(Runtime, &Character->InventoryInfo, 5));
    struct _RTAnimaMasteryStorageEntry* StorageN2 = RTAnimaMasteryFindStorage(&Character->AnimaMasteryInfo, 0, 2);
    assert(StorageN2 && StorageN2->Orders[0] == 1 && StorageN2->Orders[1] == 8);

    assert(RTAnimaMasterySetActiveStorage(Runtime, Character, 0, 2) == RUNTIME_ANIMA_MASTERY_RESULT_OK);
    assert(RTAnimaMasteryExpandPreset(&Character->AnimaMasteryInfo));
    assert(Character->AnimaMasteryInfo.PresetCount == 4);
    assert(RTAnimaMasterySetActivePreset(Runtime, Character, 3) == RUNTIME_ANIMA_MASTERY_RESULT_OK);
    assert(RTAnimaMasterySetActivePreset(Runtime, Character, 4) == RUNTIME_ANIMA_MASTERY_RESULT_PRESET_LOCKED);
    assert(RTAnimaMasterySetActivePreset(Runtime, Character, 0) == RUNTIME_ANIMA_MASTERY_RESULT_OK);

    /* S2C 142 binary layout verification */
    UInt8 Frame[16384];
    memset(Frame, 0, sizeof(Frame));
    UInt32 BaseLen = 0x34c3U;
    memcpy(Frame + 2, &BaseLen, 2);
    UInt32 OutLen = AnimaMasteryWriteInitialize(&Character->AnimaMasteryInfo, Frame, BaseLen, sizeof(Frame));
    UInt32 ExpectedAdded = 4U * 10U + 1U * 12U;
    assert(OutLen == BaseLen + ExpectedAdded);
    Int32 WirePresets = 0, WireStorages = 0, WireActive = -1;
    UInt64 WireFlags = 0;
    memcpy(&WirePresets, Frame + 0x304a, 4);
    memcpy(&WireStorages, Frame + 0x304e, 4);
    memcpy(&WireFlags, Frame + 0x3052, 8);
    memcpy(&WireActive, Frame + 0x312c, 4);
    assert(WirePresets == 4);
    assert(WireStorages == 1);
    assert(WireFlags == 15ULL);
    assert(WireActive == 0);
    /* First preset byte 0 has storage 2 << 4 | cat 0 = 0x20 */
    assert(Frame[BaseLen] == 0x20);
    /* Storage record after 4*10=40 bytes starts at BaseLen + 40 with cat=0, storage=2, order0=1, order1=8 */
    assert(Frame[BaseLen + 40] == 0);
    assert(Frame[BaseLen + 41] == 2);
    assert(Frame[BaseLen + 42] == 1);
    assert(Frame[BaseLen + 43] == 8);

    /* Penetration order 3 in Transcendence (+17) */
    struct _RTAnimaMasteryStorageEntry* StorageT = &Character->AnimaMasteryInfo.Storages[Character->AnimaMasteryInfo.StorageCount++];
    memset(StorageT, 0, sizeof(*StorageT));
    StorageT->CategoryIndex = 3;
    StorageT->StorageIndex = 0;
    StorageT->Orders[0] = 3; /* Transcendence order 3 = force 80 (Penetration) +17 */
    RTCharacterInitializeAttributes(Runtime, Character);
    assert(Character->Attributes.Values[RUNTIME_ATTRIBUTE_PENETRATION] == BasePen + 17);

    /* Reset with Kit 1466 */
    PutInvItem(Runtime, Character, 6, RUNTIME_ANIMA_MASTERY_RESET_KIT_ITEM_ID, 2);
    assert(RTAnimaMasteryResetSlot(Runtime, Character, 0, 2, 6) == RUNTIME_ANIMA_MASTERY_RESULT_OK);
    RTItemSlotRef ResetRem = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 6);
    assert(ResetRem && ResetRem->ItemOptions == 1);
    assert(RTAnimaMasteryFindStorage(&Character->AnimaMasteryInfo, 0, 2) == NULL);
}

int main(void) {
    struct _RTRuntime* Runtime = (struct _RTRuntime*)calloc(1, sizeof(struct _RTRuntime));
    struct _RTCharacter* Character = (struct _RTCharacter*)calloc(1, sizeof(struct _RTCharacter));
    assert(Runtime && Character);

    TestDataTablesAndDefaults(Runtime, Character);
    TestTrainUnlockSealUnsealResetAndInitialize(Runtime, Character);

    free(Character);
    free(Runtime);
    printf("test_anima_mastery passed\n");
    return 0;
}
