#include "Character.h"
#include "ExtremeItem.h"
#include "Inventory.h"
#include "Runtime.h"

/* Regras do limit_upgrade.enc do EP42. Cliente: sucesso% = soma dos valores dos nucleos * Factor / Base, ou 0 com a soma abaixo da
   Base (0x1405B5CA0); peca danificada% = (100 - sucesso%) * Damage / 1000 (0x1405B5558); o resto zera o Extremo (0x1405B577C). */
#define EXTREME_MAX_LEVEL 7
#define EXTREME_MAX_CORES 15
#define EXTREME_MIN_UPGRADE_LEVEL 15
#define EXTREME_CHANCE_SCALE 10000 /* 100,00% */
#define EXTREME_PROPERTY_NO_BOOST 0x20

#define EXTREME_KIT_BRONZE 33554634
#define EXTREME_KIT_SILVER 33554635
#define EXTREME_KIT_GOLD   33554636

/* Valor de cada nucleo pelo nivel dele (grau do item, 1 a 12) */
static const Int32 kCoreValues[] = { 0, 1, 2, 3, 4, 8, 10, 12, 20, 24, 36, 42, 48 };

static const struct { Int32 Factor, Cores, Base, TwoHandCores, TwoHandBase, Damage, BikeDamage; } kLevels[EXTREME_MAX_LEVEL] = {
    { 2,  2,   2,  3,   3, 700, 770 },
    { 3,  4,  12,  6,  18, 550, 605 },
    { 4,  6,  36,  9,  54, 400, 440 },
    { 5,  8,  80, 12, 120, 350, 375 },
    { 6, 10, 180, 15, 270, 250, 260 },
    { 6, 10, 180, 15, 270, 200, 200 },
    { 6, 10, 180, 15, 270, 150, 150 },
};

struct _ExtremeRule {
    Int32 Cores;
    Int32 Factor;
    Int32 Base;
    Int32 Damage;
    UInt64 AlzCost;
};

Int32 RTExtremeItemMaxLevel(RTItemDataRef Data) {
    switch (Data->ItemType) {
    case 5: case 6: case 7: case 8: case 9: case 10: case 11: case 12: case 131:
        if (Data->Grade < 8 || Data->Grade > 15) return 0;
        return MIN(EXTREME_MAX_LEVEL, Data->Grade - 7);
    case 22: /* moto */
        switch (Data->Grade) {
        case 5:  return 1;
        case 8:  return 3;
        case 11: return 5;
        case 14: return 6;
        }
        return 0;
    }
    return 0;
}

static struct _ExtremeRule ExtremeRuleOf(RTItemDataRef Data, Int32 NextLevel) {
    const Bool TwoHand = Data->ItemType == 7;
    const Bool OldBike = Data->ItemType == 22 && Data->Grade <= 11; /* a de grau 14 segue a tabela das armas de uma mao */
    struct _ExtremeRule Rule = { 0 };
    Rule.Factor = kLevels[NextLevel - 1].Factor;
    Rule.Cores = TwoHand ? kLevels[NextLevel - 1].TwoHandCores : kLevels[NextLevel - 1].Cores;
    Rule.Base = TwoHand ? kLevels[NextLevel - 1].TwoHandBase : kLevels[NextLevel - 1].Base;
    Rule.Damage = OldBike ? kLevels[NextLevel - 1].BikeDamage : kLevels[NextLevel - 1].Damage;
    Rule.AlzCost = (UInt64)NextLevel * (TwoHand || OldBike ? 20000000ULL : 10000000ULL);
    return Rule;
}

UInt8 RTExtremeUpgradeItem(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 TargetSlotIndex,
    UInt16 CoreSlotCount,
    const UInt16* CoreSlotIndices,
    Int32* Seed,
    Int32* OutChance
) {
    RTCharacterInventoryInfoRef Inventory = &Character->InventoryInfo;
    RTItemSlotRef Target = RTInventoryGetSlot(Runtime, Inventory, TargetSlotIndex);
    RTItemDataRef Data = Target ? RTRuntimeGetItemDataByIndex(Runtime, Target->Item.ID) : NULL;
    if (!Data || Target->Item.IsDamaged || Target->Item.UpgradeLevel < EXTREME_MIN_UPGRADE_LEVEL ||
        (Data->Property & EXTREME_PROPERTY_NO_BOOST)) return RUNTIME_EXTREME_RESULT_ERROR;

    const Int32 NextLevel = (Int32)Target->Item.ExtremeLevel + 1;
    if (NextLevel > RTExtremeItemMaxLevel(Data)) return RUNTIME_EXTREME_RESULT_ERROR;

    const struct _ExtremeRule Rule = ExtremeRuleOf(Data, NextLevel);
    if (CoreSlotCount != Rule.Cores) return RUNTIME_EXTREME_RESULT_NO_CORES;

    Int32 CoreValue = 0;
    for (Int32 Index = 0; Index < CoreSlotCount; Index++) {
        for (Int32 Previous = 0; Previous < Index; Previous++) {
            if (CoreSlotIndices[Previous] == CoreSlotIndices[Index]) return RUNTIME_EXTREME_RESULT_ERROR;
        }
        RTItemSlotRef Core = RTInventoryGetSlot(Runtime, Inventory, CoreSlotIndices[Index]);
        RTItemDataRef CoreData = Core ? RTRuntimeGetItemDataByIndex(Runtime, Core->Item.ID) : NULL;
        if (!CoreData || CoreData->ItemType != RUNTIME_ITEM_TYPE_EXTREME_CORE) return RUNTIME_EXTREME_RESULT_NO_CORES;
        if (CoreData->Grade < 1 || CoreData->Grade >= (Int32)(sizeof(kCoreValues) / sizeof(kCoreValues[0]))) return RUNTIME_EXTREME_RESULT_ERROR;
        /* O cliente apaga o slot inteiro de cada nucleo: pilha (que nao existe no EP42) perderia unidades na tela */
        if (Core->ItemOptions > 1) return RUNTIME_EXTREME_RESULT_ERROR;
        CoreValue += kCoreValues[CoreData->Grade];
    }

    if (Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < Rule.AlzCost) return RUNTIME_EXTREME_RESULT_NO_ALZ;

    Int32 Chance = CoreValue >= Rule.Base ? CoreValue * Rule.Factor * (EXTREME_CHANCE_SCALE / 100) / Rule.Base : 0;
    Chance = MIN(EXTREME_CHANCE_SCALE, Chance);
    if (OutChance) *OutChance = Chance;

    UInt8 Result = RUNTIME_EXTREME_RESULT_RESET;
    if (RandomRange(Seed, 0, EXTREME_CHANCE_SCALE - 1) < Chance) {
        Target->Item.ExtremeLevel = (UInt64)NextLevel;
        Result = RUNTIME_EXTREME_RESULT_SUCCESS;
    } else if (RandomRange(Seed, 0, 999) < Rule.Damage) {
        Target->Item.IsDamaged = 1;
        Result = RUNTIME_EXTREME_RESULT_DAMAGED;
    } else {
        Target->Item.ExtremeLevel = 0;
    }

    /* Depois de mexer na peca: limpar slots move a lista do inventario e o ponteiro Target deixa de valer */
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= Rule.AlzCost;
    for (Int32 Index = 0; Index < CoreSlotCount; Index++) RTInventoryClearSlot(Runtime, Inventory, CoreSlotIndices[Index]);
    return Result;
}

UInt8 RTExtremeRepairItem(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 TargetSlotIndex,
    UInt16 KitSlotIndex,
    Int32* Seed
) {
    RTCharacterInventoryInfoRef Inventory = &Character->InventoryInfo;
    RTItemSlotRef Target = RTInventoryGetSlot(Runtime, Inventory, TargetSlotIndex);
    RTItemSlotRef Kit = RTInventoryGetSlot(Runtime, Inventory, KitSlotIndex);
    if (!Target || !Kit || Target == Kit || !Target->Item.IsDamaged) return RUNTIME_REPAIR_RESULT_ERROR;

    RTItemDataRef KitData = RTRuntimeGetItemDataByIndex(Runtime, Kit->Item.ID);
    if (!KitData || KitData->ItemType != RUNTIME_ITEM_TYPE_REPAIR_CORE) return RUNTIME_REPAIR_RESULT_ERROR;

    /* Chance por mil do Item2.scp do servidor EP36 (@IDT_RCOR). So o bronzeado destroi a peca quando falha. */
    Int32 Chance = 0;
    switch (KitData->ItemID) {
    case EXTREME_KIT_BRONZE: Chance = 900; break;
    case EXTREME_KIT_SILVER: Chance = 500; break;
    case EXTREME_KIT_GOLD:   Chance = 1000; break;
    default: return RUNTIME_REPAIR_RESULT_ERROR;
    }

    UInt8 Result = RUNTIME_REPAIR_RESULT_FAILED;
    if (RandomRange(Seed, 0, 999) < Chance) {
        Target->Item.IsDamaged = 0;
        Result = RUNTIME_REPAIR_RESULT_SUCCESS;
    } else if (KitData->ItemID == EXTREME_KIT_BRONZE) {
        Result = RUNTIME_REPAIR_RESULT_DESTROYED;
    }

    if (KitData->MaxStackSize > 1 && Kit->ItemOptions > 1) Kit->ItemOptions -= 1;
    else RTInventoryClearSlot(Runtime, Inventory, KitSlotIndex);
    if (Result == RUNTIME_REPAIR_RESULT_DESTROYED) RTInventoryClearSlot(Runtime, Inventory, TargetSlotIndex);
    return Result;
}
