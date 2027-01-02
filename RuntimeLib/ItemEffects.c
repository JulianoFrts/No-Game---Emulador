#include "Constants.h"
#include "Character.h"
#include "Equipment.h"
#include "Buff.h"
#include "Runtime.h"
#include "MagicTech.h"
#include "ItemEffectsData.h"
#include "EnchantExtendData.h"
#include <string.h>
#include <stdlib.h>

/* Combat attributes granted by equipped items (EP42 profile): base item parameters, common and epic options, extreme,
 * divine and chaos upgrades. Tables come from the client data (generate-item-effects.mjs). The ordinary refine
 * bonus (Enchant) and set effects are not applied yet. */

/* When set, effects are not applied to the attributes: only the flat HP (codes 1/60) and MP (code 2) are summed here. The
 * client adds the same equipment HP/MP itself on top of the base values of INITIALIZE, so the server must count them
 * with exactly the same item reading to keep the maximum equal (otherwise the bar shows half of the maximum). */
static Int64* sResourceSums = NULL;
static const char* sSource = "set"; /* diagnostic label of the HP source being applied */

static Void ApplyEffect(RTCharacterRef Character, Int32 Code, Int64 Value) {
    Code = RTCanonicalForceCode(Code);
    if (sResourceSums) {
        if (Code == 1 || Code == 60 || Code == 2) LogMessageFormat(LOG_LEVEL_INFO, "Equipment resource effect: source=%s code=%d value=%lld", sSource, Code, (long long)Value);
        if (Code == 1 || Code == 60) sResourceSums[0] += Value;
        else if (Code == 2) sResourceSums[1] += Value;
        return;
    }
    RTApplyForceEffect(Character->Attributes.Values, Code, Value);
}

/* Family of the option table (forcecore_option) for an item type. Numbered tables (earring, bracelet, bike) are chosen by
 * the nearest table not above the item grade, the same inference the panel uses. */
static const struct _RTItemEffectFamily* FindFamily(const char* Name) {
    for (size_t Index = 0; Index < sizeof(kRTItemEffectFamilies) / sizeof(kRTItemEffectFamilies[0]); Index++) {
        if (!strcmp(kRTItemEffectFamilies[Index].Name, Name)) return &kRTItemEffectFamilies[Index];
    }
    return NULL;
}

static const struct _RTItemEffectFamily* FindGradedFamily(const char* Prefix, Int32 Grade) {
    const struct _RTItemEffectFamily* Best = NULL;
    Int32 BestTier = -1, LowestTier = INT32_MAX;
    const struct _RTItemEffectFamily* Lowest = NULL;
    size_t Length = strlen(Prefix);
    for (size_t Index = 0; Index < sizeof(kRTItemEffectFamilies) / sizeof(kRTItemEffectFamilies[0]); Index++) {
        const char* Name = kRTItemEffectFamilies[Index].Name;
        if (strncmp(Name, Prefix, Length) || Name[Length] != '_') continue;
        Int32 Tier = atoi(Name + Length + 1);
        if (Tier <= Grade && Tier > BestTier) { BestTier = Tier; Best = &kRTItemEffectFamilies[Index]; }
        if (Tier < LowestTier) { LowestTier = Tier; Lowest = &kRTItemEffectFamilies[Index]; }
    }
    return Best ? Best : Lowest;
}

static const struct _RTItemEffectFamily* OptionFamilyOfItem(Int32 Type, Int32 Grade) {
    switch (Type) {
    case 5: case 6: case 131: return FindFamily("1H");
    case 7: return FindFamily("2H");
    case 8: return FindFamily("SUIT");
    case 9: return FindFamily("GLOVE");
    case 10: return FindFamily("BOOT");
    case 11: case 12: case 146: return FindFamily("HELM");
    case 15: return FindFamily("RING");
    case 16: return FindFamily("AMULET");
    case 17: return FindFamily("EPULET");
    case 54: case 144: case 190: return FindGradedFamily("EMBLEM", Grade);
    case 78: return FindFamily("BELT");
    case RUNTIME_ITEM_TYPE_CHARM: return FindFamily("CHARM");
    case 183: return FindFamily("BROOCH");
    case 32: return FindGradedFamily("EARRING", Grade);
    case 33: return FindGradedFamily("BRACELET", Grade);
    case 22: return FindGradedFamily("BIKE", Grade);
    default: return NULL;
    }
}

/* Family key used by the extreme/divine tables */
static const char* UpgradeFamilyOfItem(Int32 Type) {
    switch (Type) {
    case 5: return "MG";
    case 6: return "1H";
    case 7: return "2H";
    case 8: return "SUIT";
    case 9: return "GLOVE";
    case 10: return "BOOT";
    case 11: case 12: return "HELM";
    case 22: return "BIKE";
    case 131: return "CHAKRAM";
    default: return NULL;
    }
}

static Int32 SlotValue(Int32 Code, Int32 Count, Int32 Grade) {
    if (Grade < 1 || Grade > 15) return 0;
    for (size_t Index = 0; Index < sizeof(kRTItemEffectSlotValues) / sizeof(kRTItemEffectSlotValues[0]); Index++) {
        if (kRTItemEffectSlotValues[Index].Code == Code && kRTItemEffectSlotValues[Index].Count == Count) return kRTItemEffectSlotValues[Index].Values[Grade];
    }
    return 0;
}

static Int32 RareValue(Int32 Code, Int32 Level, Int32 Grade) {
    if (Grade < 1 || Grade > 15) return 0;
    for (size_t Index = 0; Index < sizeof(kRTItemEffectRareValues) / sizeof(kRTItemEffectRareValues[0]); Index++) {
        if (kRTItemEffectRareValues[Index].Code == Code && kRTItemEffectRareValues[Index].Level == Level) return kRTItemEffectRareValues[Index].Values[Grade];
    }
    return 0;
}

/* Epic/unique options of ItemOptions, checked against the game tooltips (06/11 screenshots, official codes of capture
 * 20261106-211213; editor/src/domain/item-options.mjs uses the same rule):
 *   one byte per option: index in the item's option family (bits 0-3), level 1..7 (bits 4-6), bit 7 = rolled option
 *   (orange line; 0 = fixed, blue line); weapons/armor use byte 0 only (bytes 1-2 are the slot options) with the value
 *   from rare_code_equip, grade column or Uniquegrade<N> for unique items; accessories hold up to 4 options (bytes 0-3)
 *   valued by rare_code_etc (ACSY, UniqueACSY for unique items) by grade 1..14. */
static Int32 UniqueGradeOfItem(Int32 ItemID) {
    ItemID &= RUNTIME_ITEM_MASK_INDEX;
    for (size_t Index = 0; Index < sizeof(kRTItemEffectUniqueItems) / sizeof(kRTItemEffectUniqueItems[0]); Index++) {
        if (kRTItemEffectUniqueItems[Index].ItemID == ItemID) return kRTItemEffectUniqueItems[Index].UniqueGrade;
    }
    return 0;
}

Int32 RTItemOptionRollCount(Int32 ItemID, Int32 Type) {
    // Minesta charm options are supplied by the recipe or reward.
    if (Type == RUNTIME_ITEM_TYPE_CHARM) return 0;
    if (!OptionFamilyOfItem(Type, 0)) return 0;
    return UniqueGradeOfItem(ItemID) > 0 ? 3 : 1;
}

static Int32 RareUniqueValue(Int32 Code, Int32 Level, Int32 UniqueGrade) {
    if (UniqueGrade < 1 || UniqueGrade > 2) return 0;
    for (size_t Index = 0; Index < sizeof(kRTItemEffectRareUnique) / sizeof(kRTItemEffectRareUnique[0]); Index++) {
        if (kRTItemEffectRareUnique[Index].Code == Code && kRTItemEffectRareUnique[Index].Level == Level) return kRTItemEffectRareUnique[Index].Values[UniqueGrade];
    }
    return 0;
}

static Int32 AccessoryOptionValue(Int32 Code, Int32 Level, Int32 Grade, Bool Unique) {
    Int32 Column = Grade < 1 ? 1 : (Grade > 14 ? 14 : Grade);
    for (size_t Index = 0; Index < sizeof(kRTItemEffectAccessoryValues) / sizeof(kRTItemEffectAccessoryValues[0]); Index++) {
        const struct _RTItemEffectAccessoryValue* Row = &kRTItemEffectAccessoryValues[Index];
        if (Row->Code == Code && Row->Level == Level) return Unique ? Row->Unique[Column] : Row->Values[Column];
    }
    return 0;
}

static Bool IsAccessoryOptionType(Int32 Type) {
    return Type == 15 || Type == 16 || Type == 17 || Type == 32 || Type == 33 || Type == 78 ||
        Type == RUNTIME_ITEM_TYPE_CHARM || Type == 183;
}

static const struct _RTItemEffectFamily* OptionFamilyOfItem(Int32 Type, Int32 Grade);

Int32 RTItemOptionEffects(Int32 ItemID, Int32 Type, Int32 Grade, UInt64 ItemOptions, Int32* Codes, Int32* Values, Int32 Capacity) {
    const struct _RTItemEffectFamily* Family = OptionFamilyOfItem(Type, Grade);
    if (!Family) return 0;
    Int32 UniqueGrade = UniqueGradeOfItem(ItemID), Count = 0;
    Bool Accessory = IsAccessoryOptionType(Type);
    /* Accessory: 4 options (bytes 0-3); unique weapon/armor: 3 "Opcao Unica" (bytes 0-2, official Drei Frame glove and
       greaves screenshots, no slot options); other weapon/armor: the epic option in byte 0 */
    Int32 Positions = Accessory ? 4 : (UniqueGrade ? 3 : 1);
    for (Int32 Position = 0; Position < Positions; Position++) {
        Int32 Byte = (Int32)((ItemOptions >> (Position * 8)) & 255), OptionIndex = Byte & 15, Level = (Byte >> 4) & 7;
        if (!OptionIndex || !Level) continue;
        /* Arma e armadura comuns: sem o bit 7 o byte 0 e uma opcao de slot (indice, quantos slots << 4), como no cliente (0x1409DEB5C) */
        if (!Accessory && !UniqueGrade && !(Byte & 0x80)) continue;
        Int32 Code = Family->Codes[OptionIndex];
        if (!Code) continue;
        Int32 Value = Accessory ? AccessoryOptionValue(Code, Level, Grade, UniqueGrade > 0)
            : (UniqueGrade ? RareUniqueValue(Code, Level, UniqueGrade) : RareValue(Code, Level, Grade));
        if (Count < Capacity) { Codes[Count] = Code; Values[Count] = Value; }
        Count++;
    }
    return Count < Capacity ? Count : Capacity;
}

Int32 RTItemOptionPositions(Int32 ItemID, Int32 Type, Int32 Grade) {
    if (!OptionFamilyOfItem(Type, Grade)) return 0;
    return IsAccessoryOptionType(Type) ? 4 : (UniqueGradeOfItem(ItemID) ? 3 : 1);
}

Int32 RTItemOptionCatalog(Int32 ItemID, Int32 Type, Int32 Grade, Int32 OptionIndex, Int32 SlotValues[3], Int32 LevelValues[7]) {
    memset(SlotValues, 0, sizeof(Int32) * 3);
    memset(LevelValues, 0, sizeof(Int32) * 7);
    const struct _RTItemEffectFamily* Family = OptionFamilyOfItem(Type, Grade);
    if (!Family || OptionIndex < 1 || OptionIndex > 15 || !Family->Codes[OptionIndex]) return 0;
    Int32 Code = Family->Codes[OptionIndex], UniqueGrade = UniqueGradeOfItem(ItemID);
    Bool Accessory = IsAccessoryOptionType(Type);
    for (Int32 Count = 1; !Accessory && !UniqueGrade && Count <= 3; Count++) SlotValues[Count - 1] = SlotValue(Code, Count, Grade);
    for (Int32 Level = 1; Level <= 7; Level++) {
        LevelValues[Level - 1] = Accessory ? AccessoryOptionValue(Code, Level, Grade, UniqueGrade > 0)
            : (UniqueGrade ? RareUniqueValue(Code, Level, UniqueGrade) : RareValue(Code, Level, Grade));
    }
    return Code;
}

/* Normal refine (Enchant.enc). Calibrated with three screenshots of the EP42 character window (a 2H weapon of grade 15 at
 * refine 0, 10 and 20): up to level 10 the bonus is a*L + b*L*(L-1)/2 (the magic attack matches exactly, attack and attack
 * rate differ by 10) and from level 11 to 20 the gain per level is half of the first ten levels' average (attack 480 -> 720,
 * attack rate 1380 -> 2100 in the client, 2070 here). Accessories are not part of Enchant.enc. */
static Bool sItemHasHP = true; /* armor without base HP gets no HP from the refine either */
static Bool IsArmorUpgradeFamily(const char* Family) {
    return !strcmp(Family, "SUIT") || !strcmp(Family, "GLOVE") || !strcmp(Family, "BOOT") || !strcmp(Family, "HELM");
}
static Void ApplyRefine(RTCharacterRef Character, const char* UpgradeFamily, Int32 Grade, Int32 Level) {
    if (Level < 1) return;
    for (size_t Row = 0; Row < sizeof(kRTEnchantRows) / sizeof(kRTEnchantRows[0]); Row++) {
        const struct _RTEnchantRow* R = &kRTEnchantRows[Row];
        if (Grade < R->GradeMin || Grade > R->GradeMax || strcmp(R->Family, UpgradeFamily)) continue;
        Int64 Base10 = (Int64)R->A * 10 + (Int64)R->B * 45;
        Int64 Total = (Level <= 10) ? (Int64)R->A * Level + (Int64)R->B * Level * (Level - 1) / 2
                                    : Base10 + Base10 * (Level - 10) / 20;
        if (IsArmorUpgradeFamily(UpgradeFamily) && Level > 10) {
            /* Armor (EP42 tooltips of Dragonium +15/+20 and Novato +20): the client's value at +15 is 17*a + 30*b for every
               grade row (HP 372, defense 260 and evasion 247 for the grade 14-16 helmet); +11..+14 are interpolated. */
            Int64 At15 = (Int64)R->A * 17 + (Int64)R->B * 30;
            Total = (Level >= 15) ? At15 : Base10 + (At15 - Base10) * (Level - 10) / 5;
        }
        if (!sItemHasHP && RTCanonicalForceCode(R->Code) == 1) continue;
        ApplyEffect(Character, R->Code, Total);
    }

    /* Levels 16..20 of armor use the extend=1 rows of Enchant.enc: a*n + b*n*(n+1)/2 + c with n = level - 15
       (the same helmet gains +120 defense, +95 evasion and +15 ignore penetration from +15 to +20) */
    if (IsArmorUpgradeFamily(UpgradeFamily) && Level > 15) {
        Int64 N = MIN(Level, 20) - 15;
        for (size_t Row = 0; Row < sizeof(kRTEnchantExtendRows) / sizeof(kRTEnchantExtendRows[0]); Row++) {
            const struct _RTEnchantExtendRow* R = &kRTEnchantExtendRows[Row];
            if (Grade < R->GradeMin || Grade > R->GradeMax || strcmp(R->Family, UpgradeFamily)) continue;
            if (!sItemHasHP && RTCanonicalForceCode(R->Code) == 1) continue;
            ApplyEffect(Character, R->Code, (Int64)R->A * N + (Int64)R->B * N * (N + 1) / 2 + R->C);
        }
    }
}

/* Set effects (seteffect.enc, base sets): when N pieces of a set are equipped, its option grants flat effects */
static Void ApplySetEffects(RTRuntimeRef Runtime, RTCharacterRef Character) {
    UInt32 Equipped[RUNTIME_CHARACTER_MAX_EQUIPMENT_COUNT];
    UInt32 EquippedCount = 0;
    for (UInt32 Index = 0; Index < Character->EquipmentInfo.Count && Index < RUNTIME_CHARACTER_MAX_EQUIPMENT_COUNT; Index++) {
        RTItemSlotRef Slot = &Character->EquipmentInfo.Slots[Index];
        RTItemDataRef Item = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
        if (!Item || Item->MinLevel > Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level) continue;
        Equipped[EquippedCount++] = (UInt32)Slot->Item.ID & (UInt32)RUNTIME_ITEM_MASK_INDEX;
    }

    for (size_t SetIndex = 0; SetIndex < sizeof(kRTSetEffectSets) / sizeof(kRTSetEffectSets[0]); SetIndex++) {
        const struct _RTSetEffectSet* Set = &kRTSetEffectSets[SetIndex];
        Int32 Matches = 0;
        for (UInt32 Piece = 0; Piece < EquippedCount; Piece++) {
            for (Int32 Item = 0; Item < Set->ItemTotal; Item++) {
                if ((UInt32)kRTSetEffectItems[Set->FirstItem + Item] == Equipped[Piece]) { Matches += 1; break; }
            }
        }
        if (Matches < Set->ItemCount) continue;
        for (size_t Value = 0; Value < sizeof(kRTSetEffectValues) / sizeof(kRTSetEffectValues[0]); Value++) {
            const struct _RTSetEffectValue* Effect = &kRTSetEffectValues[Value];
            if (Effect->Option == Set->Option && Effect->Type == 1) ApplyEffect(Character, Effect->Code, Effect->Value);
        }
        if (!sResourceSums) LogMessageFormat(LOG_LEVEL_INFO, "Set effect applied: set=%d pieces=%d option=%d", Set->Index, Matches, (Int32)Set->Option);
    }
}

static Void ApplyAllItemEffects(RTRuntimeRef Runtime, RTCharacterRef Character);

Void RTEquipmentApplyCombatAttributes(RTRuntimeRef Runtime, RTCharacterRef Character) {
    if (Character->ClientVersion != 681) return;
    sResourceSums = NULL;
    ApplyAllItemEffects(Runtime, Character);
}

/* Flat HP and MP granted by all equipped items (item parameters, options, refine, extreme, divine, chaos, sets) */
Void RTEquipmentResourceTotals(RTRuntimeRef Runtime, RTCharacterRef Character, Int64* HP, Int64* MP) {
    Int64 Sums[2] = { 0, 0 };
    *HP = 0; *MP = 0;
    if (Character->ClientVersion != 681) return;
    sResourceSums = Sums;
    ApplyAllItemEffects(Runtime, Character);
    sResourceSums = NULL;
    *HP = Sums[0]; *MP = Sums[1];
}

/* Item Artesao/Mestre, como o cliente le (0x1409DEB5C): byte com o bit 7 = opcao pronta do meister.enc (numero nos 7 bits baixos); os
 * outros sao opcoes de slot (indice, quantos slots << 4) e o primeiro vazio encerra. Do quarto byte so vale o indice, em 1 slot: os 4
 * bits altos dele sao os slots abertos. */
static Void ApplyCraftOptions(RTRuntimeRef Runtime, RTCharacterRef Character, RTItemDataRef Item, UInt64 Raw) {
    const struct _RTItemEffectFamily* Family = OptionFamilyOfItem(Item->ItemType, Item->Grade);
    RTDataMasterCraftRef Craft = Runtime->Context ? RTRuntimeDataMasterCraftGet(Runtime->Context, Item->CraftGrade) : NULL;
    for (Int32 Position = 0; Position < 4; Position++) {
        Int32 Byte = (Int32)((Raw >> (Position * 8)) & 255);
        if (Position == 3) Byte = (Byte & 15) | 0x10;
        if (Byte & 0x80) {
            for (Int32 Index = 0; Craft && Index < Craft->MasterCraftOptionCount; Index++) {
                RTDataMasterCraftOptionRef Option = &Craft->MasterCraftOptionList[Index];
                if (Option->OptionID != (Byte & 0x7F)) continue;
                for (Int32 Force = 0; Force < Option->MasterCraftForceCount; Force++) {
                    ApplyEffect(Character, Option->MasterCraftForceList[Force].Code, Option->MasterCraftForceList[Force].Value);
                }
                break;
            }
            continue;
        }
        if (!(Byte & 15)) break;
        Int32 Code = Family ? Family->Codes[Byte & 15] : 0;
        if (Code) ApplyEffect(Character, Code, SlotValue(Code, Byte >> 4, Item->Grade));
    }
}

/* Arma do Legado. O cliente mostra os bonus do grupo 7 do Linkweapon.enc (ataque 1000/300, critico 150/15, amplificacao 30/10). Aqui o
 * ataque, a precisao, o critico e a amplificacao sao maiores, a pedido do usuario: uma arma de nivel 200 com +20, Extremo 7 e Divino 15 da
 * 2839 de ataque, 4683 de precisao e 158% de dano critico, e a do Legado tem que valer a troca. So no mapa da guerra. */
static Void ApplyLegacyWeapon(RTRuntimeRef Runtime, RTCharacterRef Character) {
    if (!Runtime->Config.LegacyWeaponWorldID || Character->Info.Position.WorldID != Runtime->Config.LegacyWeaponWorldID) return;
    static const struct { Int32 Code; Int32 Sword; Int32 Magic; } kBonus[] = {
        { 3, 4000, 1500 },   /* ataque */
        { 4, 1500, 4000 },   /* ataque magico */
        { 5, 600, 600 },     /* defesa */
        { 6, 6500, 6500 },   /* precisao */
        { 8, 200, 200 },     /* dano critico */
        { 9, 40, 40 },       /* taxa critica */
        { 30, 50, 20 },      /* amplificacao de espada */
        { 32, 20, 50 },      /* amplificacao magica */
        { 34, 4, 4 },        /* absorver HP */
        { 35, 4, 4 },        /* absorver MP */
        { 79, 1600, 1600 },  /* acerto */
        { 113, 500, 500 },   /* penetracao */
    };
    const Int32 BattleStyle = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
    /* As classes em que o cliente da o ataque maior na magia: BS 3, 4, 8 e 9 */
    const Bool Magic = BattleStyle == 3 || BattleStyle == 4 || BattleStyle == 8 || BattleStyle == 9;
    for (size_t Index = 0; Index < sizeof(kBonus) / sizeof(kBonus[0]); Index++) {
        ApplyEffect(Character, kBonus[Index].Code, Magic ? kBonus[Index].Magic : kBonus[Index].Sword);
    }
}

static Void ApplyAllItemEffects(RTRuntimeRef Runtime, RTCharacterRef Character) {
    sSource = "set";
    ApplySetEffects(Runtime, Character);

    Bool LegacyApplied = false;
    for (UInt32 Index = 0; Index < Character->EquipmentInfo.Count && Index < RUNTIME_CHARACTER_MAX_EQUIPMENT_COUNT; Index++) {
        RTItemSlotRef Slot = &Character->EquipmentInfo.Slots[Index];
        if (RTItemIsLegacyWeapon(Slot->Item)) {
            if (!LegacyApplied) ApplyLegacyWeapon(Runtime, Character);
            LegacyApplied = true;
            continue;
        }
        RTItemDataRef Item = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
        if (!Item || Item->MinLevel > Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level) continue;

        Int32 Type = Item->ItemType, Grade = Item->Grade;
        Int64 ResourceBefore[2] = { sResourceSums ? sResourceSums[0] : 0, sResourceSums ? sResourceSums[1] : 0 };
        Int32 Before[8] = {
            Character->Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK], Character->Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK_RATE],
            Character->Attributes.Values[RUNTIME_ATTRIBUTE_ACCURACY], Character->Attributes.Values[RUNTIME_ATTRIBUTE_CRITICAL_RATE],
            Character->Attributes.Values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE], Character->Attributes.Values[RUNTIME_ATTRIBUTE_SWORD_SKILL_AMP],
            Character->Attributes.Values[RUNTIME_ATTRIBUTE_PENETRATION], Character->Attributes.Values[RUNTIME_ATTRIBUTE_DEFENSE]
        };

        sSource = "base";
        sItemHasHP = !(Type >= 8 && Type <= 12) || Item->Options[0] > 0;
        /* Base parameters of the item record (the same layout the panel tooltip reads) */
        if (Type == 5 || Type == 6 || Type == 7 || Type == 131) {
            const Int32 Codes[3] = { 3, 4, 6 };
            for (Int32 Param = 0; Param < 3; Param++) if (Item->Options[Param] > 0) ApplyEffect(Character, Codes[Param], Item->Options[Param]);
        } else if (Type >= 8 && Type <= 12) {
            /* Armor parameters are HP, evasion and defense, in that order (Novato helmet: 0,22,48 shows no HP, evasion 138 and defense 164 with the same +20 refine; Dragonium: 445,243,475) */
            const Int32 Codes[3] = { 1, 7, 5 };
            for (Int32 Param = 0; Param < 3; Param++) if (Item->Options[Param] > 0) ApplyEffect(Character, Codes[Param], Item->Options[Param]);
        } else if (Type == 15 || Type == 16 || Type == 17 || Type == 32 || Type == 33 || Type == 78 || Type == 117 || Type == 140 || Type == 149 || Type == 155 || Type == 183) {
            /* Belts, talismans, effectors and arcana share the accessory layout: (code, value) pairs at 0, 4, 6, 8, 10 (tooltips: Cornalina HP +50, Arcana da Ordem HP +100, Talisman of Amethyst HP +50) */
            const Int32 Offsets[5] = { 0, 4, 6, 8, 10 };
            for (Int32 Pair = 0; Pair < 5; Pair++) {
                Int32 Code = Item->Options[Offsets[Pair]], Value = Item->Options[Offsets[Pair] + 1];
                if (Code > 0 && Value > 0) ApplyEffect(Character, Code, Value);
            }
        }

        sSource = "option";
        /* Common (slot) and epic options coded in ItemOptions */
        const struct _RTItemEffectFamily* Family = Item->CraftGrade > 0 ? NULL : OptionFamilyOfItem(Type, Grade);
        UInt64 Raw = Slot->ItemOptions;
        if (Item->CraftGrade > 0) ApplyCraftOptions(Runtime, Character, Item, Raw);
        if (Family) {
            /* Epic/unique options: byte 0 (weapons/armor) or bytes 0-3 (accessories), see RTItemOptionEffects */
            Int32 OptionCodes[4] = { 0 }, OptionValues[4] = { 0 };
            Int32 OptionCount = RTItemOptionEffects((Int32)Slot->Item.ID, Type, Grade, Raw, OptionCodes, OptionValues, 4);
            for (Int32 Option = 0; Option < OptionCount; Option++) {
                if (OptionValues[Option]) ApplyEffect(Character, OptionCodes[Option], OptionValues[Option]);
            }
            /* Accessories and unique items have no slot options: their next bytes are options too */
            if (IsAccessoryOptionType(Type) || UniqueGradeOfItem((Int32)Slot->Item.ID)) Family = NULL;
        }
        if (Family) {
            Int32 Slots = (Int32)((Raw >> 28) & 15);
            Int32 Used = 0;
            /* Sem opcao epica as de slot comecam no byte 0 */
            for (Int32 Group = 0; Group < 3; Group++) {
                Int32 Byte = (Int32)((Raw >> (Group * 8)) & 255), Count = Byte >> 4, Option = Byte & 15;
                if (!Option || !Count || (Group == 0 && (Byte & 0x80))) continue;
                Used += Count;
                Int32 Code = Family->Codes[Option];
                if (Code) ApplyEffect(Character, Code, SlotValue(Code, Count, Grade));
            }
            Int32 Last = (Int32)((Raw >> 24) & 15);
            if (Last && Slots > Used) {
                Int32 Code = Family->Codes[Last];
                if (Code) ApplyEffect(Character, Code, SlotValue(Code, Slots - Used, Grade));
            }
        }

        /* Extreme and divine upgrades */
        const char* UpgradeFamily = UpgradeFamilyOfItem(Type);
        if (UpgradeFamily) {
            sSource = "refine";
            ApplyRefine(Character, UpgradeFamily, Grade, (Int32)Slot->Item.UpgradeLevel);
            sSource = "extreme";
            Int32 Extreme = (Int32)Slot->Item.ExtremeLevel, Divine = (Int32)Slot->Item.DivineLevel;
            if (Extreme > 0) {
                for (size_t Row = 0; Row < sizeof(kRTItemEffectExtreme) / sizeof(kRTItemEffectExtreme[0]); Row++) {
                    const struct _RTItemEffectRow* R = &kRTItemEffectExtreme[Row];
                    if (R->Grade == Grade && R->Level == Extreme && !strcmp(R->Family, UpgradeFamily)) ApplyEffect(Character, R->Code, R->Value);
                }
            }
            sSource = "divine";
            if (Divine > 0) {
                for (size_t Row = 0; Row < sizeof(kRTItemEffectDivine) / sizeof(kRTItemEffectDivine[0]); Row++) {
                    const struct _RTItemEffectRow* R = &kRTItemEffectDivine[Row];
                    if (R->Grade == Grade && R->Level == Divine && !strcmp(R->Family, UpgradeFamily)) ApplyEffect(Character, R->Code, R->Value);
                }
            }
        }

        sSource = "chaos";
        /* Chaos upgrade of the item, by refine level */
        Int32 Upgrade = (Int32)Slot->Item.UpgradeLevel;
        if (Upgrade >= 0) { /* chaos items show their level 0 effects too (Talisma do Caos e Ruina: HP +120 without refine) */
            UInt32 BaseID = (UInt32)Slot->Item.ID & (UInt32)RUNTIME_ITEM_MASK_INDEX;
            for (size_t Row = 0; Row < sizeof(kRTItemEffectChaos) / sizeof(kRTItemEffectChaos[0]); Row++) {
                const struct _RTItemEffectChaosRow* R = &kRTItemEffectChaos[Row];
                if ((UInt32)R->ItemID == BaseID && R->Level == Upgrade) ApplyEffect(Character, R->Code, R->Value);
            }
        }

        if (Type == RUNTIME_MAGICTECH_ITEM_TYPE) {
            sSource = "magictech";
            Int32 MagicCodes[8] = { 0 };
            Int32 MagicValues[8] = { 0 };
            Int32 MagicCount = RTMagicTechGetItemEffects(
                (UInt32)Slot->Item.ID, Type, Grade, Slot->ItemOptions, MagicCodes, MagicValues, 8);
            for (Int32 M = 0; M < MagicCount; M++) {
                if (MagicValues[M] != 0) ApplyEffect(Character, MagicCodes[M], MagicValues[M]);
            }
        }

        // Diagnostic (temporary): flat HP/MP each equipped item adds to the maximum (compare with the client bar)
        if (sResourceSums && ServerOptionsGet()->LogItems) LogMessageFormat(LOG_LEVEL_ERROR,
            "Equipment HP: slot=%d id=%u type=%d grade=%d refine=%d extreme=%d divine=%d options=%llx hp=%lld mp=%lld total_hp=%lld param=%d,%d,%d,%d,%d,%d",
            (Int32)Slot->SlotIndex, (UInt32)Slot->Item.ID & (UInt32)RUNTIME_ITEM_MASK_INDEX, Type, Grade, (Int32)Slot->Item.UpgradeLevel,
            (Int32)Slot->Item.ExtremeLevel, (Int32)Slot->Item.DivineLevel, (unsigned long long)Slot->ItemOptions,
            (long long)(sResourceSums[0] - ResourceBefore[0]), (long long)(sResourceSums[1] - ResourceBefore[1]), (long long)sResourceSums[0],
            Item->Options[0], Item->Options[1], Item->Options[2], Item->Options[3], Item->Options[4], Item->Options[5]);

        // Diagnostic (temporary): contribution of each equipped item
        if (!sResourceSums) LogMessageFormat(LOG_LEVEL_INFO,
            "Item effects: slot=%d id=%u type=%d grade=%d refine=%d extreme=%d divine=%d options=%llx atk+%d rate+%d acc+%d crit+%d critdmg+%d amp+%d pen+%d def+%d",
            (Int32)Slot->SlotIndex, (UInt32)Slot->Item.ID & (UInt32)RUNTIME_ITEM_MASK_INDEX, Type, Grade, (Int32)Slot->Item.UpgradeLevel,
            (Int32)Slot->Item.ExtremeLevel, (Int32)Slot->Item.DivineLevel, (unsigned long long)Slot->ItemOptions,
            Character->Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK] - Before[0], Character->Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK_RATE] - Before[1],
            Character->Attributes.Values[RUNTIME_ATTRIBUTE_ACCURACY] - Before[2], Character->Attributes.Values[RUNTIME_ATTRIBUTE_CRITICAL_RATE] - Before[3],
            Character->Attributes.Values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE] - Before[4], Character->Attributes.Values[RUNTIME_ATTRIBUTE_SWORD_SKILL_AMP] - Before[5],
            Character->Attributes.Values[RUNTIME_ATTRIBUTE_PENETRATION] - Before[6], Character->Attributes.Values[RUNTIME_ATTRIBUTE_DEFENSE] - Before[7]);
    }
}
