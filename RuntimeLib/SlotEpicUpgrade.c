#include "SlotEpicUpgrade.h"
#include "EpicConverterData.h"
#include "ForceCoreOptionData.h"
#include "Character.h"
#include "Inventory.h"
#include "Runtime.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Int64 RTGetInventoryItemCount(RTItemDataRef ItemData, RTItemSlotRef Slot) {
    if (!ItemData || !Slot) return 0;
    if (ItemData->MaxStackSize <= 1) return 1;
    UInt64 Mask = RTItemStackCountMask((UInt32)ItemData->ItemType);
    UInt64 Count = Slot->ItemOptions & Mask;
    return Count > 0 ? (Int64)Count : 1;
}

Bool RTConsumeInventoryItemCount(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 SlotIndex,
    Int64 Count
) {
    if (!Runtime || !Character || Count <= 0) return false;
    RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)SlotIndex);
    if (!Slot) return false;
    RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
    if (!ItemData) return false;

    Int64 Available = RTGetInventoryItemCount(ItemData, Slot);
    if (Available < Count) return false;

    if (ItemData->MaxStackSize <= 1 || Available == Count) {
        return RTInventoryClearSlot(Runtime, &Character->InventoryInfo, (Int32)SlotIndex);
    }

    UInt64 Mask = RTItemStackCountMask((UInt32)ItemData->ItemType);
    UInt64 Metadata = Slot->ItemOptions & ~Mask;
    UInt64 Remaining = (UInt64)(Available - Count);
    Slot->ItemOptions = Metadata | (Remaining & Mask);
    return true;
}

Int32 RTNormalizeForceCoreItemType(Int32 ItemType) {
    if (ItemType == 5 || ItemType == 131) return 6;
    if (ItemType == 12 || ItemType == 146) return 11;
    if (ItemType == 54 || ItemType == 144) return 190;
    return ItemType;
}

const char* RTForceCoreOptionFamilyName(Int32 ItemType, Int32 Grade) {
    switch (ItemType) {
    case 5: case 6: case 131: return "1H";
    case 7: return "2H";
    case 8: return "SUIT";
    case 9: return "GLOVE";
    case 10: return "BOOT";
    case 11: case 12: case 146: return "HELM";
    case 17: return "EPULET";
    case 78: return "BELT";
    case 22:
        if (Grade >= 14) return "BIKE_14";
        if (Grade >= 11) return "BIKE_11";
        if (Grade >= 8) return "BIKE_8";
        return "BIKE_5";
    case 54: case 144: case 190:
        if (Grade >= 3) return "EMBLEM_3";
        if (Grade == 2) return "EMBLEM_2";
        return "EMBLEM_1";
    default:
        return NULL;
    }
}

static const struct _RTForceCoreFamilyCodes* FindFamilyCodes(const char* Name) {
    if (!Name) return NULL;
    for (size_t Index = 0; Index < sizeof(kRTForceCoreFamilies) / sizeof(kRTForceCoreFamilies[0]); Index++) {
        if (strcmp(kRTForceCoreFamilies[Index].Name, Name) == 0) {
            return &kRTForceCoreFamilies[Index];
        }
    }
    return NULL;
}

static Int32 LookupFamilyIndexByCode(const struct _RTForceCoreFamilyCodes* Family, Int32 ForceCodeID) {
    if (!Family || ForceCodeID <= 0) return 0;
    for (Int32 Idx = 1; Idx < 16; Idx++) {
        if (Family->Codes[Idx] == ForceCodeID) return Idx;
    }
    return 0;
}

static Int32 CanonicalAliasForceCode(Int32 ForceCodeID) {
    switch (ForceCodeID) {
    case 97: return 227;
    case 227: return 97;
    case 98: return 229;
    case 229: return 98;
    case 112: return 150;
    case 150: return 112;
    default: return 0;
    }
}

UInt8 RTForceCoreFindOptionIndex(
    Int32 ItemType,
    Int32 Grade,
    Int32 ForceCodeID,
    Bool AllowAlias
) {
    const struct _RTForceCoreFamilyCodes* Family = FindFamilyCodes(RTForceCoreOptionFamilyName(ItemType, Grade));
    Int32 Idx = LookupFamilyIndexByCode(Family, ForceCodeID);
    if (Idx > 0 || !AllowAlias) return (UInt8)Idx;

    Int32 Alias = CanonicalAliasForceCode(ForceCodeID);
    if (Alias > 0) Idx = LookupFamilyIndexByCode(Family, Alias);
    return (UInt8)Idx;
}

static Bool ValidateSlotPair(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 MaterialSlotIndex,
    UInt16 TargetSlotIndex,
    RTItemSlotRef* OutMaterialSlot,
    RTItemDataRef* OutMaterialData,
    RTItemSlotRef* OutTargetSlot,
    RTItemDataRef* OutTargetData
) {
    if (!Runtime || !Character || MaterialSlotIndex == TargetSlotIndex) return false;
    RTItemSlotRef MatSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)MaterialSlotIndex);
    RTItemSlotRef TgtSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)TargetSlotIndex);
    if (!MatSlot || !TgtSlot) return false;
    Timestamp Now = GetTimestamp();
    if (RTItemDurationIsExpired(MatSlot->ItemDuration, (Int64)Now)) return false;
    if (RTItemDurationIsExpired(TgtSlot->ItemDuration, (Int64)Now)) return false;
    RTItemDataRef MatData = RTRuntimeGetItemDataByIndex(Runtime, MatSlot->Item.ID);
    RTItemDataRef TgtData = RTRuntimeGetItemDataByIndex(Runtime, TgtSlot->Item.ID);
    if (!MatData || !TgtData) return false;

    *OutMaterialSlot = MatSlot;
    *OutMaterialData = MatData;
    *OutTargetSlot = TgtSlot;
    *OutTargetData = TgtData;
    return true;
}

static Bool IsSlotExtenderWeaponOrArmorType(Int32 Type) {
    switch (Type) {
    case 5: case 6: case 7: case 8: case 9: case 10: case 11: case 12:
    case RUNTIME_ITEM_TYPE_CHAKRAM:
    case RUNTIME_ITEM_TYPE_HEADGEAR3:
        return true;
    default:
        return false;
    }
}

Bool RTSlotExtendApply(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 ExtenderSlotIndex,
    UInt16 TargetSlotIndex,
    Int32* Seed,
    Bool* OutConsumed
) {
    if (OutConsumed) *OutConsumed = false;
    RTItemSlotRef ExtSlot = NULL, TgtSlot = NULL;
    RTItemDataRef ExtData = NULL, TgtData = NULL;
    if (!ValidateSlotPair(Runtime, Character, ExtenderSlotIndex, TargetSlotIndex, &ExtSlot, &ExtData, &TgtSlot, &TgtData)) {
        return false;
    }

    UInt32 CurrentSlots = (UInt32)((TgtSlot->ItemOptions >> 28) & 0x0FULL);
    Int32 MaxSlots = 3;
    Int32 RatePer1000 = 1000;

    if (ExtData->ItemType == RUNTIME_ITEM_TYPE_SLOT_EXTENDER) {
        /* Tooltip do item 1216: arma, armadura e Cartao de Moto Astral dentro da faixa de grau do extensor (11 a 13 no Altissimo) */
        if (!IsSlotExtenderWeaponOrArmorType(TgtData->ItemType) && TgtData->ItemType != 22) return false;
        if (TgtData->Grade < ExtData->Grade || TgtData->Grade > (Int32)ExtData->EnchantCodeLink) return false;
        if ((Int32)CurrentSlots >= MaxSlots) return false;
    } else if (ExtData->ItemType == RUNTIME_ITEM_TYPE_BIKE_SLOT_EXTENDER) {
        if (TgtData->ItemType != 22) return false;
        if (TgtData->Grade > (Int32)ExtData->EnchantCodeLink &&
            !(ExtData->EnchantCodeLink == 4 && TgtData->Grade <= 5)) {
            return false;
        }
        if ((Int32)CurrentSlots >= MaxSlots) return false;
    } else if (ExtData->ItemType == RUNTIME_ITEM_TYPE_SLOT_CONVERTER) {
        if (RTNormalizeForceCoreItemType(TgtData->ItemType) != ExtData->Options[0]) return false;
        if (TgtData->Grade < ExtData->Grade || TgtData->Grade > (Int32)ExtData->EnchantCodeLink) return false;
        MaxSlots = ExtData->Options[5] > 0 ? ExtData->Options[5] : 2;
        if (MaxSlots > 3) MaxSlots = 3;
        if ((Int32)CurrentSlots >= MaxSlots) return false;
        RatePer1000 = ExtData->Options[6] > 0 ? ExtData->Options[6] : 1000;
    } else {
        return false;
    }

    if (!RTConsumeInventoryItemCount(Runtime, Character, ExtenderSlotIndex, 1)) return false;
    if (OutConsumed) *OutConsumed = true;

    if (RatePer1000 < 1000) {
        Int32 DummySeed = 1;
        Int32* Rng = Seed ? Seed : &DummySeed;
        if (RandomRange(Rng, 1, 1000) > RatePer1000) return false;
    }

    TgtSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)TargetSlotIndex);
    if (!TgtSlot) return false;
    UInt64 NewSlots = (UInt64)(CurrentSlots + 1U);
    TgtSlot->ItemOptions = (TgtSlot->ItemOptions & ~(0x0FULL << 28)) | (NewSlots << 28);
    return true;
}

/* Regras do cliente EP42: alvo 0x14037CE7C/0x14037D260, nivel maximo 0x14037D168, proximo nivel como a janela mostra (3 -> 5,
   4 -> 6, senao + 1) e chance 0x140A0A968. Item de criacao (Artesao/Mestre) usa outra tabela de opcoes, ainda nao portada: recusa sem gastar. */
Bool RTEpicBoosterApply(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 BoosterSlotIndex,
    UInt16 TargetSlotIndex,
    Int32* Seed,
    Bool* OutConsumed
) {
    enum { BOOSTER_CRAFT_ONLY = 2, PROPERTY_NO_BOOST = 0x20, MIN_GRADE = 5, MIN_UPGRADE = 15, MIN_LEVEL = 3 };
    static const Int32 kSuccessPercent[8] = { 0, 0, 0, 10, 24, 24, 16, 0 };

    if (OutConsumed) *OutConsumed = false;
    RTItemSlotRef BoostSlot = NULL, TgtSlot = NULL;
    RTItemDataRef BoostData = NULL, TgtData = NULL;
    if (!ValidateSlotPair(Runtime, Character, BoosterSlotIndex, TargetSlotIndex, &BoostSlot, &BoostData, &TgtSlot, &TgtData)) return false;
    if (BoostData->ItemType != RUNTIME_ITEM_TYPE_EPIC_BOOSTER || BoostData->Options[4] == BOOSTER_CRAFT_ONLY) return false;

    Bool IsWeapon = (TgtData->ItemType >= 5 && TgtData->ItemType <= 7) || TgtData->ItemType == RUNTIME_ITEM_TYPE_CHAKRAM;
    Bool IsArmor = TgtData->ItemType >= 8 && TgtData->ItemType <= 12;
    if (!IsWeapon && !IsArmor) return false;
    if (TgtData->UniqueGrade > 0 || TgtData->CraftGrade > 0 || (TgtData->Property & PROPERTY_NO_BOOST)) return false;
    if (TgtData->Grade < MIN_GRADE || TgtData->Grade < BoostData->Grade || TgtData->Grade > (Int32)BoostData->EnchantCodeLink) return false;
    if ((Int32)TgtSlot->Item.UpgradeLevel < MIN_UPGRADE) return false;

    Int32 Level = (Int32)((TgtSlot->ItemOptions >> 4) & 7ULL);
    Int32 MaxLevel = TgtData->Grade <= 7 ? 6 : 7;
    if (!(TgtSlot->ItemOptions & 0x0FULL) || Level < MIN_LEVEL) return false;
    Int32 NextLevel = Level + (Level <= 4 ? 2 : 1);
    if (NextLevel > MaxLevel) return false;

    UInt64 NewOptions = (TgtSlot->ItemOptions & ~0x70ULL) | ((UInt64)NextLevel << 4);
    Int32 Code = 0, OldValue = 0, NewValue = 0;
    if (RTItemOptionEffects((Int32)TgtSlot->Item.ID, TgtData->ItemType, TgtData->Grade, TgtSlot->ItemOptions, &Code, &OldValue, 1) < 1 ||
        RTItemOptionEffects((Int32)TgtSlot->Item.ID, TgtData->ItemType, TgtData->Grade, NewOptions, &Code, &NewValue, 1) < 1 ||
        NewValue <= OldValue) return false;

    if (!RTConsumeInventoryItemCount(Runtime, Character, BoosterSlotIndex, 1)) return false;
    if (OutConsumed) *OutConsumed = true;

    Int32 DummySeed = 1;
    if (RandomRange(Seed ? Seed : &DummySeed, 1, 100) > kSuccessPercent[Level]) return false;

    TgtSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)TargetSlotIndex);
    if (!TgtSlot) return false;
    TgtSlot->ItemOptions = NewOptions;
    return true;
}

static const struct _RTEpicConverterGroup* FindEpicConverterGroup(Int32 OptGroup) {
    for (size_t Index = 0; Index < sizeof(kRTEpicConverterGroups) / sizeof(kRTEpicConverterGroups[0]); Index++) {
        if (kRTEpicConverterGroups[Index].OptGroup == OptGroup) return &kRTEpicConverterGroups[Index];
    }
    return NULL;
}

static Int32 RollEpicConverterLevel(const struct _RTEpicConverterGroup* Group, Int32* Seed) {
    if (!Group || Group->LevelCount <= 0) return 0;
    Int32 TotalRate = 0;
    for (Int32 i = 0; i < Group->LevelCount; i++) TotalRate += Group->Levels[i].Rate;
    if (TotalRate <= 0) return Group->Levels[0].EpicLv;

    Int32 DummySeed = 1;
    Int32* Rng = Seed ? Seed : &DummySeed;
    Int32 Roll = RandomRange(Rng, 1, TotalRate);
    Int32 Cumulative = 0;
    for (Int32 i = 0; i < Group->LevelCount; i++) {
        Cumulative += Group->Levels[i].Rate;
        if (Roll <= Cumulative) return Group->Levels[i].EpicLv;
    }
    return Group->Levels[Group->LevelCount - 1].EpicLv;
}

Bool RTEpicConverterApply(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 ConverterSlotIndex,
    UInt16 TargetSlotIndex,
    Int32* Seed,
    Bool* OutConsumed
) {
    if (OutConsumed) *OutConsumed = false;
    RTItemSlotRef ConvSlot = NULL, TgtSlot = NULL;
    RTItemDataRef ConvData = NULL, TgtData = NULL;
    if (!ValidateSlotPair(Runtime, Character, ConverterSlotIndex, TargetSlotIndex, &ConvSlot, &ConvData, &TgtSlot, &TgtData)) {
        return false;
    }
    if (ConvData->ItemType != RUNTIME_ITEM_TYPE_EPIC_CONVERTER) return false;
    if (RTNormalizeForceCoreItemType(TgtData->ItemType) != ConvData->Options[0]) return false;
    if (TgtData->Grade < ConvData->Grade || TgtData->Grade > (Int32)ConvData->EnchantCodeLink) return false;
    if ((Int32)TgtSlot->Item.UpgradeLevel < ConvData->Options[4]) return false;

    UInt32 CurrentSlots = (UInt32)((TgtSlot->ItemOptions >> 28) & 0x0FULL);
    if ((Int32)CurrentSlots < ConvData->Options[5]) return false;

    Int32 OptGroup = ConvData->Options[9];
    if (OptGroup == 31) {
        if ((TgtSlot->ItemOptions & 0xFFULL) == 0) return false;
        if (!RTConsumeInventoryItemCount(Runtime, Character, ConverterSlotIndex, 1)) return false;
        if (OutConsumed) *OutConsumed = true;
        TgtSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)TargetSlotIndex);
        if (!TgtSlot) return false;
        TgtSlot->ItemOptions &= ~0xFFULL;
        return true;
    }

    const struct _RTEpicConverterGroup* Group = FindEpicConverterGroup(OptGroup);
    if (!Group || Group->ForceCodeID <= 0 || Group->LevelCount <= 0) return false;

    UInt8 OptionIndex = RTForceCoreFindOptionIndex(TgtData->ItemType, TgtData->Grade, Group->ForceCodeID, true);
    if (OptionIndex == 0) return false;

    if (!RTConsumeInventoryItemCount(Runtime, Character, ConverterSlotIndex, 1)) return false;
    if (OutConsumed) *OutConsumed = true;

    Int32 RatePer1000 = ConvData->Options[6] > 0 ? ConvData->Options[6] : 1000;
    if (RatePer1000 < 1000) {
        Int32 DummySeed = 1;
        Int32* Rng = Seed ? Seed : &DummySeed;
        if (RandomRange(Rng, 1, 1000) > RatePer1000) return false;
    }

    TgtSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)TargetSlotIndex);
    if (!TgtSlot) return false;
    Int32 EpicLv = RollEpicConverterLevel(Group, Seed);
    Int32 RareNum = EpicLv >= 4 ? (EpicLv + 1) : EpicLv;
    if (RareNum < 1) RareNum = 1;
    if (RareNum > 7) RareNum = 7;

    UInt64 EpicByte = (UInt64)((OptionIndex & 0x0FU) | ((RareNum & 0x07U) << 4) | 0x80U);
    TgtSlot->ItemOptions = (TgtSlot->ItemOptions & ~0xFFULL) | EpicByte;
    return true;
}
