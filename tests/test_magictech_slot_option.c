#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <RuntimeLib/RuntimeLib.h>
#include <RuntimeLib/MagicTech.h>
#include <RuntimeLib/SlotEpicUpgrade.h>
#include <RuntimeLib/ForceCoreOption.h>
#include "ClientProtocol.h"

_Static_assert(sizeof(C2S_DATA_ARTIFACT_ASSEMBLE) == 13, "C2S 3030 size");
_Static_assert(sizeof(S2C_DATA_ARTIFACT_ASSEMBLE) == 11, "S2C 3030 size");
_Static_assert(sizeof(C2S_DATA_ARTIFACT_TUNING) == 17, "C2S 3031 header size");
_Static_assert(sizeof(S2C_DATA_ARTIFACT_TUNING) == 11, "S2C 3031 size");
_Static_assert(sizeof(C2S_DATA_ARTIFACT_TUNING_CONFIRM) == 14, "C2S 3032 size");
_Static_assert(sizeof(S2C_DATA_ARTIFACT_TUNING_CONFIRM) == 10, "S2C 3032 size");
_Static_assert(sizeof(C2S_DATA_ARTIFACT_UPGRADE) == 14, "C2S 3033 size");
_Static_assert(sizeof(S2C_DATA_ARTIFACT_UPGRADE) == 10, "S2C 3033 size");
_Static_assert(sizeof(C2S_DATA_ADD_FORCE_SLOT_OPTION) == 67, "C2S 280 size");
_Static_assert(sizeof(S2C_DATA_ADD_FORCE_SLOT_OPTION) == 16, "S2C 280 size");

static void AddItemDef(
    RTRuntimeRef Runtime,
    Int32 ItemID,
    Int32 ItemType,
    Int32 Grade,
    UInt8 EnchantCodeLink,
    Int32 MaxStackSize,
    Int32 Opt0,
    Int32 Opt4,
    Int32 Opt5,
    Int32 Opt6,
    Int32 Opt9
) {
    assert(Runtime->ItemDataCount < RUNTIME_MEMORY_MAX_ITEM_DATA_COUNT);
    RTItemDataRef Data = &Runtime->ItemData[Runtime->ItemDataCount++];
    memset(Data, 0, sizeof(*Data));
    Data->ItemID = ItemID;
    Data->ItemType = ItemType;
    Data->Grade = Grade;
    Data->EnchantCodeLink = EnchantCodeLink;
    Data->MaxStackSize = MaxStackSize;
    Data->ClientMaxStackSize = MaxStackSize;
    Data->Width = 1;
    Data->Height = 1;
    Data->Options[0] = Opt0;
    Data->Options[4] = Opt4;
    Data->Options[5] = Opt5;
    Data->Options[6] = Opt6;
    Data->Options[9] = Opt9;
}

static void SetInvSlot(
    RTCharacterRef Character,
    UInt16 SlotIndex,
    UInt32 ItemID,
    UInt64 ItemOptions,
    UInt8 UpgradeLevel
) {
    RTCharacterInventoryInfoRef Inv = &Character->InventoryInfo;
    for (Int32 i = 0; i < Inv->Count; i++) {
        if (Inv->Slots[i].SlotIndex == SlotIndex) {
            Inv->Slots[i].Item.Serial = 0;
            Inv->Slots[i].Item.ID = ItemID;
            Inv->Slots[i].Item.UpgradeLevel = UpgradeLevel;
            Inv->Slots[i].ItemOptions = ItemOptions;
            Inv->Slots[i].ItemDuration.Serial = 0;
            return;
        }
    }
    RTItemSlotRef Slot = &Inv->Slots[Inv->Count++];
    memset(Slot, 0, sizeof(*Slot));
    Slot->SlotIndex = SlotIndex;
    Slot->Item.ID = ItemID;
    Slot->Item.UpgradeLevel = UpgradeLevel;
    Slot->ItemOptions = ItemOptions;
}

static RTCharacterRef AllocTestCharacter(void) {
    RTCharacterRef Character = calloc(1, sizeof(struct _RTCharacter));
    assert(Character != NULL);
    Character->ClientVersion = 681;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 200;
    return Character;
}

static void TestMagicTechFlow(void) {
    RTRuntimeRef Runtime = calloc(1, sizeof(struct _RTRuntime));
    RTCharacterRef Character = AllocTestCharacter();
    assert(Runtime != NULL);

    AddItemDef(Runtime, 33558178, 192, 1, 0, 0, 0, 0, 0, 0, 0);
    AddItemDef(Runtime, 33558179, 192, 2, 0, 0, 0, 0, 0, 0, 0);
    AddItemDef(Runtime, 33558180, 192, 3, 0, 0, 0, 0, 0, 0, 0);
    AddItemDef(Runtime, 33558181, 176, 1, 0, 9999, 0, 0, 0, 0, 0);

    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 5000000LL;
    SetInvSlot(Character, 0, 33558178, 0, 0);

    Int32 Seed = 12345;
    UInt8 OptID = 0;
    /* Insufficient Alz (need 10M for G1) */
    assert(RTMagicTechAssemble(Runtime, Character, 0, 0, &Seed, &OptID) == 6);

    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 2000000000LL;
    assert(RTMagicTechAssemble(Runtime, Character, 0, 0, &Seed, &OptID) == 1);
    assert(OptID >= 1 && OptID <= 5);
    assert(Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 2000000000LL - 10000000LL);

    /* Double-assemble refused */
    UInt8 OptID2 = 0;
    assert(RTMagicTechAssemble(Runtime, Character, 0, 0, &Seed, &OptID2) == 7);
    /* Assemble slot 1 succeeds */
    assert(RTMagicTechAssemble(Runtime, Character, 0, 1, &Seed, &OptID2) == 1);
    /* Invalid slot index 2 refused */
    assert(RTMagicTechAssemble(Runtime, Character, 0, 2, &Seed, &OptID2) == 7);

    /* Upgrade assemble slot 0 until Lv5 (MaxLv for G1) */
    Int32 SawFail = 0;
    for (Int32 iter = 0; iter < 500; iter++) {
        RTItemSlotRef Art = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 0);
        Int32 CurLv = (Int32)((Art->ItemOptions >> 24) & 0x0FULL);
        if (CurLv >= 5) break;
        Int64 AlzBefore = (Int64)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
        Int32 Res = RTMagicTechUpgrade(Runtime, Character, 0, 0, 0, &Seed);
        assert(Res == 1 || Res == 2);
        assert((Int64)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < AlzBefore);
        Int32 AfterLv = (Int32)((Art->ItemOptions >> 24) & 0x0FULL);
        if (Res == 1) assert(AfterLv == CurLv + 1);
        else { assert(AfterLv == CurLv); SawFail = 1; }
    }
    assert(SawFail == 1);
    assert(RTMagicTechUpgrade(Runtime, Character, 0, 0, 0, &Seed) == 8);

    /* Test duplicate MaterialSlots rejected when sum < 160 */
    SetInvSlot(Character, 1, 33558181, 100, 0);
    SetInvSlot(Character, 2, 33558181, 70, 0);
    const UInt16 DupSlots[2] = { 1, 1 };
    assert(RTMagicTechTuning(Runtime, Character, 0, 0, DupSlots, 2, &Seed, &OptID2) == 10);

    /* Valid tuning across two stacks: consumes 160 (slot1 cleared, slot2 has 10 left) */
    const UInt16 SplitSlots[2] = { 1, 2 };
    UInt8 RolledOpt = 0;
    assert(RTMagicTechTuning(Runtime, Character, 0, 0, SplitSlots, 2, &Seed, &RolledOpt) == 1);
    assert(RolledOpt >= 1 && RolledOpt <= 5 && RolledOpt != OptID);
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 1) == NULL);
    RTItemSlotRef RemMat = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 2);
    assert(RemMat != NULL && RemMat->ItemOptions == 10);

    /* Confirm Apply=1 keeps Lv5 and changes OptID */
    assert(RTMagicTechTuningConfirm(Runtime, Character, 0, 0, 1) == 1);
    RTItemSlotRef Art = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 0);
    assert(((Art->ItemOptions >> 24) & 0xFFU) == (UInt8)((RolledOpt << 4) | 5U));

    /* Equip G3 Artifact (unique + assemble) and verify combat stats */
    UInt64 G3Opts = 0;
    G3Opts |= (UInt64)((1 << 4) | 7);              /* Unique 0: FID=163 PVE Penetration Lv7 -> 30 */
    G3Opts |= ((UInt64)((2 << 4) | 7)) << 24;      /* Assemble 0: FID=203 PVE Add Damage Lv7 -> 60 */
    Character->EquipmentInfo.Slots[0].SlotIndex = 0;
    Character->EquipmentInfo.Slots[0].Item.ID = 33558180;
    Character->EquipmentInfo.Slots[0].ItemOptions = G3Opts;
    Character->EquipmentInfo.Count = 1;

    Int32 Codes[8] = { 0 }, Vals[8] = { 0 };
    Int32 Cnt = RTMagicTechGetItemEffects(33558180, 192, 3, G3Opts, Codes, Vals, 8);
    assert(Cnt == 2 && Codes[0] == 163 && Vals[0] == 30 && Codes[1] == 203 && Vals[1] == 60);
    memset(&Character->Attributes, 0, sizeof(Character->Attributes));
    RTEquipmentApplyCombatAttributes(Runtime, Character);
    assert(Character->Attributes.Values[RUNTIME_ATTRIBUTE_PVE_PENETRATION] >= 30);
    assert(Character->Attributes.Values[RUNTIME_ATTRIBUTE_PVE_ADD_DAMAGE] >= 60);

    /* Burn tuning count to 7, verify 8th blocked, then reset with Gem service helper */
    for (Int32 t = 1; t < 7; t++) {
        SetInvSlot(Character, 3, 33558181, 160, 0);
        const UInt16 OneSlot[1] = { 3 };
        assert(RTMagicTechTuning(Runtime, Character, 0, 0, OneSlot, 1, &Seed, &RolledOpt) == 1);
        assert(RTMagicTechTuningConfirm(Runtime, Character, 0, 0, 0) == 1);
    }
    SetInvSlot(Character, 3, 33558181, 160, 0);
    const UInt16 OneSlot[1] = { 3 };
    assert(RTMagicTechTuning(Runtime, Character, 0, 0, OneSlot, 1, &Seed, &RolledOpt) == 9);
    assert(RTMagicTechResetTuningCount(Runtime, Character, 0, 0) == true);
    assert(RTMagicTechTuning(Runtime, Character, 0, 0, OneSlot, 1, &Seed, &RolledOpt) == 1);

    free(Character);
    free(Runtime);
}

static void TestSlotAndEpicConverters(void) {
    RTRuntimeRef Runtime = calloc(1, sizeof(struct _RTRuntime));
    RTCharacterRef Character = AllocTestCharacter();
    assert(Runtime != NULL);

    AddItemDef(Runtime, 637, 29, 4, 4, 0, 1, 0, 0, 0, 0);        /* Slot Extender Low */
    AddItemDef(Runtime, 2664, 99, 4, 4, 0, 1, 0, 0, 0, 0);       /* Bike Extender Low */
    AddItemDef(Runtime, 33555267, 118, 1, 1, 0, 190, 0, 3, 800, 0); /* Emblem1 Slot Conv */
    AddItemDef(Runtime, 33556584, 119, 14, 14, 0, 22, 7, 2, 1000, 59); /* QW7 Epic Conv OptGroup=59 (FID=98 -> idx 5) */
    AddItemDef(Runtime, 33554737, 119, 5, 14, 0, 22, 7, 2, 1000, 31);  /* Bike Epic Reset */
    AddItemDef(Runtime, 33555748, 119, 11, 11, 0, 22, 7, 2, 1000, 18); /* PW5 legacy FID 97 (empty idx on BIKE_11) */

    AddItemDef(Runtime, 1001, 6, 4, 0, 0, 0, 0, 0, 0, 0);        /* Grade 4 Blade */
    AddItemDef(Runtime, 1002, 6, 11, 0, 0, 0, 0, 0, 0, 0);       /* Grade 11 Blade */
    AddItemDef(Runtime, 437, 22, 5, 0, 0, 0, 0, 0, 0, 0);        /* Blue Bike G5 */
    AddItemDef(Runtime, 3132, 22, 11, 0, 0, 0, 0, 0, 0, 0);      /* PW5 G11 */
    AddItemDef(Runtime, 33556550, 22, 14, 0, 0, 0, 0, 0, 0, 0);  /* QW7 G14 */
    AddItemDef(Runtime, 33558050, 190, 1, 0, 0, 0, 0, 0, 0, 0);  /* Insignia da Vida */

    Int32 Seed = 777;
    Bool Consumed = false;

    /* Grade 4 weapon extended from 1 -> 2 -> 3, refuses 4 and refuses Grade 11 */
    SetInvSlot(Character, 0, 1001, (1ULL << 28), 0);
    SetInvSlot(Character, 1, 637, 0, 0);
    assert(RTSlotExtendApply(Runtime, Character, 1, 0, &Seed, &Consumed) && Consumed);
    assert(((RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 0)->ItemOptions >> 28) & 0xF) == 2);
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 1) == NULL);

    SetInvSlot(Character, 1, 637, 0, 0);
    assert(RTSlotExtendApply(Runtime, Character, 1, 0, &Seed, &Consumed) && Consumed);
    assert(((RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 0)->ItemOptions >> 28) & 0xF) == 3);

    SetInvSlot(Character, 1, 637, 0, 0);
    assert(!RTSlotExtendApply(Runtime, Character, 1, 0, &Seed, &Consumed) && !Consumed);

    SetInvSlot(Character, 2, 1002, (1ULL << 28), 0);
    assert(!RTSlotExtendApply(Runtime, Character, 1, 2, &Seed, &Consumed) && !Consumed);

    /* Bike G5 extended by Bike Extender Low (enchLink 4 allows G5) */
    SetInvSlot(Character, 3, 437, (1ULL << 28), 0);
    SetInvSlot(Character, 4, 2664, 0, 0);
    assert(RTSlotExtendApply(Runtime, Character, 4, 3, &Seed, &Consumed) && Consumed);
    assert(((RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 3)->ItemOptions >> 28) & 0xF) == 2);

    /* Emblem1 Slot Converter consumes converter even on failure roll, and can extend up to 3 */
    SetInvSlot(Character, 5, 33558050, (1ULL << 28), 0);
    Int32 Extended = 0, FailedConsumed = 0;
    for (Int32 i = 0; i < 40 && (!Extended || !FailedConsumed); i++) {
        SetInvSlot(Character, 5, 33558050, (1ULL << 28), 0);
        SetInvSlot(Character, 6, 33555267, 0, 0);
        Consumed = false;
        Bool Ok = RTSlotExtendApply(Runtime, Character, 6, 5, &Seed, &Consumed);
        assert(Consumed);
        if (Ok) Extended = 1; else FailedConsumed = 1;
    }
    assert(Extended && FailedConsumed);

    /* Epic Converter on QW7 (+7, 2 slots): preserves slots & forces RareNum != 4 */
    SetInvSlot(Character, 7, 33556550, (2ULL << 28) | ((1ULL << 12) | (1ULL << 8)), 7);
    for (Int32 i = 0; i < 50; i++) {
        SetInvSlot(Character, 8, 33556584, 0, 0);
        assert(RTEpicConverterApply(Runtime, Character, 8, 7, &Seed, &Consumed) && Consumed);
        UInt64 Opts = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 7)->ItemOptions;
        UInt8 EpByte = (UInt8)(Opts & 0xFFU);
        UInt8 OptIdx = EpByte & 0x0FU;
        UInt8 RareNum = (EpByte >> 4) & 0x07U;
        assert((EpByte & 0x80U) != 0);
        assert(OptIdx == 5); /* BIKE_14 index 5 == FID 229 */
        assert(RareNum != 4 && RareNum >= 1 && RareNum <= 7);
        assert(((Opts >> 28) & 0xFU) == 2);
    }

    /* OptGroup 31 resets Epic byte preserving slot options */
    SetInvSlot(Character, 8, 33554737, 0, 0);
    assert(RTEpicConverterApply(Runtime, Character, 8, 7, &Seed, &Consumed) && Consumed);
    UInt64 ResetOpts = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 7)->ItemOptions;
    assert((ResetOpts & 0xFFULL) == 0);
    assert(((ResetOpts >> 28) & 0xFU) == 2);

    /* PW5 legacy empty slot refuses cleanly WITHOUT consuming converter */
    SetInvSlot(Character, 9, 3132, (2ULL << 28), 7);
    SetInvSlot(Character, 10, 33555748, 0, 0);
    assert(!RTEpicConverterApply(Runtime, Character, 10, 9, &Seed, &Consumed) && !Consumed);
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 10) != NULL);

    free(Character);
    free(Runtime);
}

static void TestForceCoreOptions(void) {
    RTRuntimeRef Runtime = calloc(1, sizeof(struct _RTRuntime));
    RTCharacterRef Character = AllocTestCharacter();
    assert(Runtime != NULL);

    AddItemDef(Runtime, 2001, 7, 11, 0, 0, 0, 0, 0, 0, 0);       /* 2H G11 */
    AddItemDef(Runtime, 1215, 1, 11, 13, 0, 0, 0, 0, 0, 0);      /* Force Core Highest */
    AddItemDef(Runtime, 2705, 102, 11, 13, 127, 1, 0, 0, 0, 0);  /* Weapon Option Scroll Highest */
    AddItemDef(Runtime, 3424, 115, 11, 13, 999, 1, 0, 0, 0, 0);  /* Protecter Highest */
    AddItemDef(Runtime, 2663, 98, 12, 12, 0, 0, 0, 0, 0, 0);     /* Bike Core Highest */
    AddItemDef(Runtime, 3132, 22, 11, 0, 0, 0, 0, 0, 0, 0);      /* PW5 G11 */

    /* 2H G11 +0 with 3 slots; Scroll FID=8 (1H Sword Amp) -> converted to FID=28 (2H index 4) */
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 1000000000LL;
    SetInvSlot(Character, 0, 2001, (3ULL << 28), 0);
    SetInvSlot(Character, 1, 2705, ((UInt64)8 << 7) | 2ULL, 0); /* 2 scrolls */

    /* Guarantee 100% success with 10 Force Cores (base 35% + 10*5% = 85%; find a passing seed) */
    for (Int32 s = 0; s < 10; s++) SetInvSlot(Character, (UInt16)(10 + s), 1215, 0, 0);
    Int32 Cores10[10] = { 10, 11, 12, 13, 14, 15, 16, 17, 18, 19 };

    Int32 Seed = 1;
    UInt64 OutOpts = 0;
    UInt8 Protected = 0;
    /* Wait until we hit a seed that passes once (rate 85% with 10 cores) */
    assert(RTForceCoreAddSlotOption(Runtime, Character, 0, -1, 1, -1, 10, Cores10, &Seed, &OutOpts, &Protected));
    if (OutOpts == (3ULL << 28)) {
        /* If seed failed on first try, restore scroll & cores to test pass */
        SetInvSlot(Character, 1, 2705, ((UInt64)8 << 7) | 2ULL, 0);
        for (Int32 s = 0; s < 10; s++) SetInvSlot(Character, (UInt16)(10 + s), 1215, 0, 0);
        Seed = 100;
        assert(RTForceCoreAddSlotOption(Runtime, Character, 0, -1, 1, -1, 10, Cores10, &Seed, &OutOpts, &Protected));
    }
    assert(Protected == 0);
    assert(OutOpts == ((3ULL << 28) | ((1ULL << 12) | (4ULL << 8))));
    assert(Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 1000000000LL - 7000000LL);
    assert((RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 1)->ItemOptions & 0x7FU) == 1);
    for (Int32 s = 0; s < 10; s++) assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (UInt16)(10 + s)) == NULL);

    /* Add a second identical Sword Amp using Protecter and force a fail then pass */
    RTItemSlotRef Tgt = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 0);
    Tgt->ItemOptions = (3ULL << 28) | ((1ULL << 12) | (4ULL << 8));
    Int32 SingleCore[10] = { 20 };
    Int32 SawProtSave = 0, SawMerge = 0;
    for (Int32 trySeed = 1; trySeed < 100 && (!SawProtSave || !SawMerge); trySeed++) {
        Tgt->ItemOptions = (3ULL << 28) | ((1ULL << 12) | (4ULL << 8));
        SetInvSlot(Character, 1, 2705, ((UInt64)8 << 7) | 1ULL, 0);
        SetInvSlot(Character, 2, 3424, 1, 0);
        SetInvSlot(Character, 20, 1215, 0, 0);
        Int32 S = trySeed * 97;
        assert(RTForceCoreAddSlotOption(Runtime, Character, 0, -1, 1, 2, 1, SingleCore, &S, &OutOpts, &Protected));
        assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 2) == NULL); /* Protecter consumed */
        if (OutOpts == ((3ULL << 28) | ((1ULL << 12) | (4ULL << 8)))) {
            assert(Protected == 1);
            assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 1) != NULL); /* Scroll saved! */
            SawProtSave = 1;
        } else {
            assert(Protected == 0);
            assert(OutOpts == ((3ULL << 28) | ((2ULL << 12) | (4ULL << 8)))); /* Merged count 1 -> 2 */
            assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 1) == NULL); /* Scroll spent */
            SawMerge = 1;
        }
    }
    assert(SawProtSave && SawMerge);

    /* Test Random & Catalyst roll on Bike (type=22, G11) */
    SetInvSlot(Character, 3, 3132, (2ULL << 28), 10);
    SetInvSlot(Character, 4, 3132, (2ULL << 28), 0); /* Catalyst */
    for (Int32 trySeed = 1; trySeed < 50; trySeed++) {
        SetInvSlot(Character, 4, 3132, (2ULL << 28), 0);
        for (Int32 s = 0; s < 10; s++) SetInvSlot(Character, (UInt16)(10 + s), 2663, 0, 0);
        Int32 S = trySeed * 131;
        assert(RTForceCoreAddSlotOption(Runtime, Character, 3, 4, -1, -1, 10, Cores10, &S, &OutOpts, &Protected));
        if (OutOpts != (2ULL << 28)) break;
    }
    assert(OutOpts != (2ULL << 28));
    assert(((OutOpts >> 8) & 0x0FU) >= 1 && ((OutOpts >> 8) & 0x0FU) <= 15);
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 4) == NULL);

    free(Character);
    free(Runtime);
}

int main(void) {
    TestMagicTechFlow();
    TestSlotAndEpicConverters();
    TestForceCoreOptions();
    printf("test_magictech_slot_option: ALL PASSED\n");
    return 0;
}
