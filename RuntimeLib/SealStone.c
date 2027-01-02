#include "Character.h"
#include "ExtremeItem.h"
#include "Inventory.h"
#include "Runtime.h"
#include "SealStone.h"

#define SEAL_PROPERTY_NO_BOOST 0x20
#define SEAL_MIN_UPGRADE_LEVEL 15
#define SEAL_MAX_LEVEL 15

#define SEAL_EXTREME_MASTER 33556059 /* sela do nivel 3 ao 7 */
#define SEAL_EXTREME_NORMAL 33556063 /* so o nivel 2 */

/* Pedras do Caos que so servem em um tipo de peca; a 33556339 serve em todas */
static const struct { Int32 StoneID, ItemType; } kChaosStones[] = {
    { 33557594, RUNTIME_ITEM_TYPE_RING },
    { 33557595, RUNTIME_ITEM_TYPE_AMULET },
    { 33557596, RUNTIME_ITEM_TYPE_EPAULET },
    { 33557597, RUNTIME_ITEM_TYPE_EARRING },
    { 33557598, RUNTIME_ITEM_TYPE_BRACELET },
};

/* Categoria gravada na pedra (cliente 0x140A0D30C) */
static Int32 SealCategory(Int32 ItemType) {
    switch (ItemType) {
    case RUNTIME_ITEM_TYPE_FORCE_CONTROLLER: return 1;
    case RUNTIME_ITEM_TYPE_WEAPON_ONE_HAND: return 2;
    case RUNTIME_ITEM_TYPE_WEAPON_TWO_HAND: return 3;
    case RUNTIME_ITEM_TYPE_SUIT: return 4;
    case RUNTIME_ITEM_TYPE_GLOVES: return 5;
    case RUNTIME_ITEM_TYPE_BOOTS: return 6;
    case RUNTIME_ITEM_TYPE_HELMED1:
    case RUNTIME_ITEM_TYPE_HELMED2: return 7;
    case RUNTIME_ITEM_TYPE_RING: return 8;
    case RUNTIME_ITEM_TYPE_AMULET: return 9;
    case RUNTIME_ITEM_TYPE_EPAULET: return 10;
    default: return ItemType;
    }
}

/* O cliente compara o nome da categoria: as armas de uma mao valem entre si (0x14012A2E8) e, no Extremo, as quatro pecas de
   armadura tambem (0x140A0C294). 0 = categoria que nao recebe o nivel de volta. */
static Int32 SealCategoryGroup(Int32 Category, Bool ArmorTogether) {
    switch (Category) {
    case 1: case 2: case RUNTIME_ITEM_TYPE_CHAKRAM: return 1;
    case 3: return 3;
    case 4: case 5: case 6: case 7: return ArmorTogether ? 4 : Category;
    case RUNTIME_ITEM_TYPE_VEHICLE_BIKE: return Category;
    default: return 0;
    }
}

/* Faixas de grau que o cliente trata como iguais (0x1409ED1FC) */
static Int32 SealGradeTier(Int32 Grade) {
    if (Grade >= 8 && Grade <= 10) return 1;
    if (Grade >= 11 && Grade <= 13) return 2;
    if (Grade >= 14 && Grade <= 15) return 3;
    return 0;
}

static Bool SealItemIsPeriodic(RTItemSlotRef Slot) {
    return Slot->ItemDuration.DurationIndex != 0 && Slot->ItemDuration.DurationIndex != 31;
}

static Int32 SealDivine(RTRuntimeRef Runtime, RTItemSlotRef Target, RTItemDataRef Data, RTItemSlotRef Stone, UInt64* Options) {
    const Int32 TableType = Data->ItemType == RUNTIME_ITEM_TYPE_HELMED2 ? RUNTIME_ITEM_TYPE_HELMED1 : Data->ItemType;
    const Int32 Category = SealCategory(Data->ItemType);
    Bool Allowed = false;
    for (Int32 Index = 0; Index < Runtime->UpgradeDivineTable.MapCount; Index++) {
        const struct _RTUpgradeDivineMapEntry* Entry = &Runtime->UpgradeDivineTable.Maps[Index];
        if (Entry->Grade == Data->Grade && Entry->ItemType == TableType) Allowed = true;
    }
    if (!Allowed || !SealGradeTier(Data->Grade) || !SealCategoryGroup(Category, false) ||
        Target->Item.UpgradeLevel < SEAL_MIN_UPGRADE_LEVEL) return RUNTIME_SEAL_RESULT_WRONG_ITEM;

    if (!Stone->ItemOptions) {
        if (!Target->Item.DivineLevel) return RUNTIME_SEAL_RESULT_NO_LEVEL;
        *Options = (UInt64)Target->Item.DivineLevel | (UInt64)Data->Grade << 16 | (UInt64)Category << 32;
        Target->Item.DivineLevel = 0;
        return RUNTIME_SEAL_RESULT_SEALED;
    }

    const Int32 Level = (Int32)(Stone->ItemOptions & 0xFFFF);
    if (Level < 1 || Level > SEAL_MAX_LEVEL) return RUNTIME_SEAL_RESULT_ERROR;
    if (Target->Item.DivineLevel) return RUNTIME_SEAL_RESULT_LEVEL_NOT_ZERO;
    if (SealGradeTier((Int32)(Stone->ItemOptions >> 16 & 0xFFFF)) != SealGradeTier(Data->Grade)) return RUNTIME_SEAL_RESULT_WRONG_GRADE;
    if (SealCategoryGroup((Int32)(Stone->ItemOptions >> 32 & 0xFFFF), false) != SealCategoryGroup(Category, false))
        return RUNTIME_SEAL_RESULT_WRONG_CATEGORY;
    Target->Item.DivineLevel = (UInt64)Level;
    return RUNTIME_SEAL_RESULT_RELEASED;
}

static Int32 SealExtreme(RTItemSlotRef Target, RTItemDataRef Data, RTItemSlotRef Stone, RTItemDataRef StoneData, UInt64* Options) {
    const Int32 Category = SealCategory(Data->ItemType);
    const Int32 MaxLevel = RTExtremeItemMaxLevel(Data);
    if (MaxLevel < 1 || Target->Item.IsDamaged || !SealCategoryGroup(Category, true)) return RUNTIME_SEAL_RESULT_WRONG_ITEM;

    if (!Stone->ItemOptions) {
        const Int32 Level = (Int32)Target->Item.ExtremeLevel;
        if (Level < 1) return RUNTIME_SEAL_RESULT_NO_LEVEL;
        const Bool Matches = StoneData->ItemID == SEAL_EXTREME_NORMAL ? Level == 2 :
            StoneData->ItemID == SEAL_EXTREME_MASTER && Level >= 3 && Level <= 7;
        if (!Matches) return RUNTIME_SEAL_RESULT_WRONG_ITEM;
        *Options = (UInt64)Level | (UInt64)Category << 8;
        Target->Item.ExtremeLevel = 0;
        return RUNTIME_SEAL_RESULT_SEALED;
    }

    const Int32 Level = (Int32)(Stone->ItemOptions & 0xFF);
    if (Level < 1) return RUNTIME_SEAL_RESULT_ERROR;
    if (Target->Item.UpgradeLevel < SEAL_MIN_UPGRADE_LEVEL) return RUNTIME_SEAL_RESULT_WRONG_ITEM;
    if (Target->Item.ExtremeLevel) return RUNTIME_SEAL_RESULT_LEVEL_NOT_ZERO;
    if (Level > MaxLevel) return RUNTIME_SEAL_RESULT_LEVEL_LIMIT;
    if (SealCategoryGroup((Int32)(Stone->ItemOptions >> 8 & 0xFFFF), true) != SealCategoryGroup(Category, true))
        return RUNTIME_SEAL_RESULT_WRONG_CATEGORY;
    Target->Item.ExtremeLevel = (UInt64)Level;
    return RUNTIME_SEAL_RESULT_RELEASED;
}

static Int32 SealChaos(RTRuntimeRef Runtime, RTItemSlotRef Target, RTItemDataRef Data, RTItemSlotRef Stone, RTItemDataRef StoneData,
    UInt64* Options) {
    /* So as pecas com level_check no chaos_upgrade.enc (brinco, amuleto, bracelete e anel) aceitam a pedra */
    const Int32 ItemID = (Int32)(Target->Item.ID & RUNTIME_ITEM_MASK_INDEX);
    const struct _RTUpgradeChaosItemEntry* Chaos = NULL;
    for (Int32 Index = 0; Index < Runtime->UpgradeChaosTable.ItemCount && !Chaos; Index++) {
        if (Runtime->UpgradeChaosTable.Items[Index].ItemID == ItemID) Chaos = &Runtime->UpgradeChaosTable.Items[Index];
    }
    if (!Chaos || !Chaos->LevelCheck || Chaos->GroupID < 1) return RUNTIME_SEAL_RESULT_WRONG_ITEM;
    for (Int32 Index = 0; Index < (Int32)(sizeof(kChaosStones) / sizeof(kChaosStones[0])); Index++) {
        if (kChaosStones[Index].StoneID == StoneData->ItemID && kChaosStones[Index].ItemType != Data->ItemType)
            return RUNTIME_SEAL_RESULT_WRONG_CATEGORY;
    }

    if (!Stone->ItemOptions) {
        if (!Target->Item.UpgradeLevel) return RUNTIME_SEAL_RESULT_NO_LEVEL;
        *Options = (UInt64)Target->Item.UpgradeLevel | (UInt64)Chaos->GroupID << 16 | (UInt64)SealCategory(Data->ItemType) << 32;
        Target->Item.UpgradeLevel = 0;
        return RUNTIME_SEAL_RESULT_SEALED;
    }

    const Int32 Level = (Int32)(Stone->ItemOptions & 0xFFFF);
    if (Level < 1) return RUNTIME_SEAL_RESULT_ERROR;
    if (Target->Item.UpgradeLevel) return RUNTIME_SEAL_RESULT_LEVEL_NOT_ZERO;
    if ((Int32)(Stone->ItemOptions >> 16 & 0xFFFF) != Chaos->GroupID) return RUNTIME_SEAL_RESULT_WRONG_CATEGORY;
    if (Level > Chaos->MaxGrade) return RUNTIME_SEAL_RESULT_LEVEL_LIMIT;
    Target->Item.UpgradeLevel = (UInt64)Level;
    return RUNTIME_SEAL_RESULT_RELEASED;
}

Int32 RTSealStoneUse(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 StoneType,
    Int32 TargetSlotIndex,
    Int32 StoneSlotIndex,
    UInt64* OutOptions
) {
    *OutOptions = 0;
    RTCharacterInventoryInfoRef Inventory = &Character->InventoryInfo;
    RTItemSlotRef Target = RTInventoryGetSlot(Runtime, Inventory, TargetSlotIndex);
    RTItemSlotRef Stone = RTInventoryGetSlot(Runtime, Inventory, StoneSlotIndex);
    if (!Target || !Stone || Target == Stone) return RUNTIME_SEAL_RESULT_ERROR;

    RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Target->Item.ID);
    RTItemDataRef StoneData = RTRuntimeGetItemDataByIndex(Runtime, Stone->Item.ID);
    if (!Data || !StoneData || StoneData->ItemType != StoneType) return RUNTIME_SEAL_RESULT_ERROR;
    if ((Data->Property | StoneData->Property) & SEAL_PROPERTY_NO_BOOST) return RUNTIME_SEAL_RESULT_WRONG_ITEM;
    if (SealItemIsPeriodic(Target)) return RUNTIME_SEAL_RESULT_PERIODIC;

    UInt64 Options = 0;
    Int32 Result = RUNTIME_SEAL_RESULT_ERROR;
    switch (StoneType) {
    case RUNTIME_ITEM_TYPE_DIVINE_SEAL_STONE: Result = SealDivine(Runtime, Target, Data, Stone, &Options); break;
    case RUNTIME_ITEM_TYPE_EXTREME_SEAL_STONE: Result = SealExtreme(Target, Data, Stone, StoneData, &Options); break;
    case RUNTIME_ITEM_TYPE_CHAOS_SEAL_STONE: Result = SealChaos(Runtime, Target, Data, Stone, StoneData, &Options); break;
    }

    if (Result == RUNTIME_SEAL_RESULT_SEALED) {
        Stone->ItemOptions = Options;
        *OutOptions = Options;
    } else if (Result == RUNTIME_SEAL_RESULT_RELEASED) {
        RTInventoryClearSlot(Runtime, Inventory, StoneSlotIndex);
    }
    return Result;
}
