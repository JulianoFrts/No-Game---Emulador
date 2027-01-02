#include "Character.h"
#include "Inventory.h"
#include "Runtime.h"

/* Habilidade da Alma (ability.enc EP42). Essencia: runa tipo 71, custo por nivel em passive_ability.cost (AP + ate dois materiais
   "item:opcao:quantidade"), valor por nivel em passive_ability.value. Karma: runa tipo 186, mesma forma em karma_ability. Combinado:
   Runa Suprema tipo 75, custo unico em blended_ability.cost (AP + "item:quantidade") e efeito com chance de ativacao. */

static Void ApplyValue(RTCharacterRef Character, Int32 ForceCode, Int32 Value) {
    if (ForceCode == 1) Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] += Value;
    else if (ForceCode == 2) Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] += Value;
    else RTApplyForceEffect(Character->Attributes.Values, ForceCode, Value);
}

Void RTCharacterApplySoulAbilityAttributes(RTRuntimeRef Runtime, RTCharacterRef Character) {
    if (!Runtime || !Runtime->Context || !Character) return;
    struct _RTCharacterSoulAbilityInfo* Info = &Character->SoulAbilityInfo;
    for (Int32 Index = 0; Index < Info->EssenceCount && Index < RUNTIME_SOUL_ABILITY_MAX_ESSENCE; Index++) {
        RTDataPassiveAbilityValueRef Value = RTRuntimeDataPassiveAbilityValueGet(Runtime->Context, (Int32)Info->Essence[Index].AbilityID);
        if (!Value) continue;
        for (Int32 Level = 0; Level < Value->PassiveAbilityValueLevelCount; Level++) {
            if (Value->PassiveAbilityValueLevelList[Level].Level != Info->Essence[Index].Level) continue;
            ApplyValue(Character, Value->ForceCode, Value->PassiveAbilityValueLevelList[Level].ForceValue);
            break;
        }
    }
    for (Int32 Index = 0; Index < Info->KarmaCount && Index < RUNTIME_SOUL_ABILITY_MAX_KARMA; Index++) {
        RTDataKarmaAbilityValueRef Value = RTRuntimeDataKarmaAbilityValueGet(Runtime->Context, Info->Karma[Index].AbilityID);
        if (!Value) continue;
        for (Int32 Level = 0; Level < Value->KarmaAbilityValueLevelCount; Level++) {
            if (Value->KarmaAbilityValueLevelList[Level].Level != Info->Karma[Index].Level) continue;
            ApplyValue(Character, Value->ForceCode, Value->KarmaAbilityValueLevelList[Level].ForceValue);
            break;
        }
    }
}

Int32 RTCharacterSoulAbilityStatBonus(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 StatIndex) {
    Int32 Force = StatIndex == RUNTIME_CHARACTER_STAT_STR ? RUNTIME_SOUL_ABILITY_FORCE_STR
        : StatIndex == RUNTIME_CHARACTER_STAT_INT ? RUNTIME_SOUL_ABILITY_FORCE_INT
        : StatIndex == RUNTIME_CHARACTER_STAT_DEX ? RUNTIME_SOUL_ABILITY_FORCE_DEX : 0;
    return Force ? RTCharacterSoulAbilityForceTotal(Runtime, Character, Force) : 0;
}

UInt32 RTCharacterSoulAbilityPercent(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Force) {
    return (UInt32)MAX(0, RTCharacterSoulAbilityForceTotal(Runtime, Character, Force));
}

Int32 RTCharacterSoulAbilityForceTotal(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Force) {
    if (!Runtime || !Runtime->Context || !Character || Force <= 0) return 0;
    struct _RTCharacterSoulAbilityInfo* Info = &Character->SoulAbilityInfo;
    Int32 Total = 0;
    for (Int32 Index = 0; Index < Info->EssenceCount && Index < RUNTIME_SOUL_ABILITY_MAX_ESSENCE; Index++) {
        RTDataPassiveAbilityValueRef Value = RTRuntimeDataPassiveAbilityValueGet(Runtime->Context, (Int32)Info->Essence[Index].AbilityID);
        if (!Value || Value->ForceCode != Force) continue;
        for (Int32 Level = 0; Level < Value->PassiveAbilityValueLevelCount; Level++) {
            if (Value->PassiveAbilityValueLevelList[Level].Level != Info->Essence[Index].Level) continue;
            Total += Value->PassiveAbilityValueLevelList[Level].ForceValue;
            break;
        }
    }
    for (Int32 Index = 0; Index < Info->KarmaCount && Index < RUNTIME_SOUL_ABILITY_MAX_KARMA; Index++) {
        RTDataKarmaAbilityValueRef Value = RTRuntimeDataKarmaAbilityValueGet(Runtime->Context, Info->Karma[Index].AbilityID);
        if (!Value || Value->ForceCode != Force) continue;
        for (Int32 Level = 0; Level < Value->KarmaAbilityValueLevelCount; Level++) {
            if (Value->KarmaAbilityValueLevelList[Level].Level != Info->Karma[Index].Level) continue;
            Total += Value->KarmaAbilityValueLevelList[Level].ForceValue;
            break;
        }
    }
    return Total;
}

/* O cliente manda os slots de todos os materiais numa lista so; a checagem do inventario exige um item por lista. Separa por
   material (Ids[k] = codigo do item, <= 0 = sem material); slot que nao e de nenhum material recusa. */
static Bool SplitMaterialSlots(RTRuntimeRef Runtime, RTCharacterRef Character, const Int32* Ids, Int32 Kinds, UInt16 MaterialCount,
    UInt16* MaterialSlots, UInt16 Split[][RUNTIME_SOUL_ABILITY_MAX_MATERIALS], UInt16* SplitCount) {
    for (Int32 Kind = 0; Kind < Kinds; Kind++) SplitCount[Kind] = 0;
    for (UInt16 Index = 0; Index < MaterialCount && Index < RUNTIME_SOUL_ABILITY_MAX_MATERIALS; Index++) {
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, MaterialSlots[Index]);
        if (!Slot) return false;
        Int32 Owner = -1;
        for (Int32 Kind = 0; Kind < Kinds && Owner < 0; Kind++)
            if (Ids[Kind] > 0 && (Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX) == ((UInt32)Ids[Kind] & RUNTIME_ITEM_MASK_INDEX)) Owner = Kind;
        if (Owner < 0) return false;
        Split[Owner][SplitCount[Owner]++] = MaterialSlots[Index];
    }
    return true;
}

/* Custo de um nivel: AP e ate dois materiais "item:opcao:quantidade" consumidos dos slots que o cliente mandou */
static Bool PayLevel(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 AP, const Int32* Item1, const Int32* Item2,
                     UInt16 MaterialCount, UInt16* MaterialSlots, Bool Consume, const char** OutReason) {
    if (Character->Info.Ability.Point < AP) { *OutReason = "ap"; return false; }
    const Int32* Items[2] = { Item1, Item2 };
    Int32 Ids[2] = { 0, 0 };
    for (Int32 Index = 0; Index < 2; Index++)
        if (Items[Index] && Items[Index][0] > 0 && Items[Index][2] > 0) Ids[Index] = Items[Index][0];
    UInt16 Split[2][RUNTIME_SOUL_ABILITY_MAX_MATERIALS], SplitCount[2];
    if ((Ids[0] || Ids[1]) && !SplitMaterialSlots(Runtime, Character, Ids, 2, MaterialCount, MaterialSlots, Split, SplitCount)) {
        *OutReason = "material"; return false;
    }
    for (Int32 Index = 0; Index < 2; Index++) {
        if (!Ids[Index]) continue;
        if (!RTInventoryCanConsumeStackableItems(Runtime, &Character->InventoryInfo, (UInt64)Ids[Index], Items[Index][2],
            SplitCount[Index], Split[Index])) { *OutReason = "material"; return false; }
    }
    if (!Consume) return true;
    for (Int32 Index = 0; Index < 2; Index++) {
        if (!Ids[Index]) continue;
        RTInventoryConsumeStackableItems(Runtime, &Character->InventoryInfo, (UInt64)Ids[Index], Items[Index][2], SplitCount[Index], Split[Index]);
    }
    Character->Info.Ability.Point -= (UInt16)AP;
    return true;
}

static RTDataPassiveAbilityCostLevelRef EssenceCost(RTRuntimeRef Runtime, UInt32 AbilityID, Int32 Level) {
    RTDataPassiveAbilityCostRef Cost = RTRuntimeDataPassiveAbilityCostGet(Runtime->Context, AbilityID);
    if (!Cost) return NULL;
    for (Int32 Index = 0; Index < Cost->PassiveAbilityCostLevelCount; Index++) {
        if (Cost->PassiveAbilityCostLevelList[Index].Level == Level) return &Cost->PassiveAbilityCostLevelList[Index];
    }
    return NULL;
}

static RTDataKarmaAbilityCostLevelRef KarmaCost(RTRuntimeRef Runtime, UInt32 AbilityID, Int32 Level) {
    RTDataKarmaAbilityCostRef Cost = RTRuntimeDataKarmaAbilityCostGet(Runtime->Context, AbilityID);
    if (!Cost) return NULL;
    for (Int32 Index = 0; Index < Cost->KarmaAbilityCostLevelCount; Index++) {
        if (Cost->KarmaAbilityCostLevelList[Index].Level == Level) return &Cost->KarmaAbilityCostLevelList[Index];
    }
    return NULL;
}

static Void ConsumeRune(RTRuntimeRef Runtime, RTCharacterRef Character, UInt16 InventorySlotIndex) {
    RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, InventorySlotIndex);
    if (!Slot) return;
    if (Slot->ItemOptions > 1) Slot->ItemOptions -= 1;
    else RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Slot->SlotIndex);
}

static Void Finish(RTRuntimeRef Runtime, RTCharacterRef Character) {
    RTCharacterInitializeAttributes(Runtime, Character);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
}

Bool RTCharacterSoulAbilityLearn(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Type, UInt16 InventorySlotIndex,
    UInt16 MaterialCount, UInt16* MaterialSlots, Int32* OutAbilityID, Int32* OutAP, const char** OutReason) {
    *OutAbilityID = 0; *OutAP = 0; *OutReason = "slot";
    RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, InventorySlotIndex);
    if (!Slot) return false;
    RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
    if (!ItemData) return false;
    UInt32 AbilityID = (UInt32)(Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX);
    struct _RTCharacterSoulAbilityInfo* Info = &Character->SoulAbilityInfo;

    if (Type == RUNTIME_SOUL_ABILITY_ESSENCE) {
        *OutReason = "item";
        if (ItemData->ItemType != RUNTIME_ITEM_TYPE_ABILITY_RUNE) return false;
        for (Int32 Index = 0; Index < Info->EssenceCount; Index++) if (Info->Essence[Index].AbilityID == AbilityID) { *OutReason = "learned"; return false; }
        *OutReason = "full";
        if (Info->EssenceCount >= MIN(RUNTIME_SOUL_ABILITY_MAX_ESSENCE, RUNTIME_SOUL_ABILITY_ESSENCE_BASE_SLOTS + Info->EssenceExtraSlots)) return false;
        RTDataPassiveAbilityCostLevelRef Cost = EssenceCost(Runtime, AbilityID, 1);
        *OutReason = "data";
        if (!Cost) return false;
        if (!PayLevel(Runtime, Character, Cost->AP, Cost->Item1, Cost->Item2, MaterialCount, MaterialSlots, true, OutReason)) return false;
        Info->Essence[Info->EssenceCount].AbilityID = AbilityID;
        Info->Essence[Info->EssenceCount].Level = 1;
        Info->Essence[Info->EssenceCount].Unknown1 = 0;
        Info->EssenceCount += 1;
        *OutAP = Cost->AP;
    } else if (Type == RUNTIME_SOUL_ABILITY_KARMA) {
        *OutReason = "item";
        if (ItemData->ItemType != RUNTIME_ITEM_TYPE_ABILITY_RUNE3) return false;
        for (Int32 Index = 0; Index < Info->KarmaCount; Index++) if (Info->Karma[Index].AbilityID == AbilityID) { *OutReason = "learned"; return false; }
        *OutReason = "full";
        if (Info->KarmaCount >= MIN(RUNTIME_SOUL_ABILITY_MAX_KARMA, RUNTIME_SOUL_ABILITY_KARMA_BASE_SLOTS + Info->KarmaExtraSlots)) return false;
        RTDataKarmaAbilityCostLevelRef Cost = KarmaCost(Runtime, AbilityID, 1);
        *OutReason = "data";
        if (!Cost) return false;
        if (!PayLevel(Runtime, Character, Cost->AP, Cost->Item1, Cost->Item2, MaterialCount, MaterialSlots, true, OutReason)) return false;
        Info->Karma[Info->KarmaCount].AbilityID = AbilityID;
        Info->Karma[Info->KarmaCount].Level = 1;
        Info->KarmaCount += 1;
        *OutAP = Cost->AP;
    } else if (Type == RUNTIME_SOUL_ABILITY_BLENDED) {
        *OutReason = "item";
        if (ItemData->ItemType != RUNTIME_ITEM_TYPE_ABILITY_RUNE2) return false;
        for (Int32 Index = 0; Index < Info->BlendedCount; Index++) if (Info->Blended[Index].AbilityID == AbilityID) { *OutReason = "learned"; return false; }
        *OutReason = "full";
        if (Info->BlendedCount >= MIN(RUNTIME_SOUL_ABILITY_MAX_BLENDED, RUNTIME_SOUL_ABILITY_BLENDED_BASE_SLOTS + Info->BlendedExtraSlots)) return false;
        RTDataBlendedAbilityCostRef Cost = RTRuntimeDataBlendedAbilityCostGet(Runtime->Context, (Int32)AbilityID);
        *OutReason = "data";
        if (!Cost) return false;
        Int32 Material[3] = { Cost->Cost[0], 0, Cost->Cost[1] };
        if (!PayLevel(Runtime, Character, Cost->AP, Material, NULL, MaterialCount, MaterialSlots, true, OutReason)) return false;
        memset(&Info->Blended[Info->BlendedCount], 0, sizeof(Info->Blended[0]));
        Info->Blended[Info->BlendedCount].AbilityID = AbilityID;
        /* Igual ao cliente no 1060 (sub_14063B920(id, lista vazia, 0)): so a primeira aprendida fica ativa */
        Info->Blended[Info->BlendedCount].Active = Info->BlendedCount == 0;
        Info->BlendedCount += 1;
        *OutAP = Cost->AP;
    } else {
        *OutReason = "type";
        return false;
    }
    ConsumeRune(Runtime, Character, InventorySlotIndex);
    *OutAbilityID = (Int32)AbilityID;
    Finish(Runtime, Character);
    return true;
}

Bool RTCharacterSoulAbilityUpgrade(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Type, UInt32 AbilityID,
    UInt16 MaterialCount, UInt16* MaterialSlots, Int32* OutAP, const char** OutReason) {
    *OutAP = 0; *OutReason = "missing";
    struct _RTCharacterSoulAbilityInfo* Info = &Character->SoulAbilityInfo;
    if (Type == RUNTIME_SOUL_ABILITY_ESSENCE) {
        for (Int32 Index = 0; Index < Info->EssenceCount; Index++) {
            if (Info->Essence[Index].AbilityID != AbilityID) continue;
            RTDataPassiveAbilityCostLevelRef Cost = EssenceCost(Runtime, AbilityID, Info->Essence[Index].Level + 1);
            *OutReason = "max";
            if (!Cost) return false;
            if (!PayLevel(Runtime, Character, Cost->AP, Cost->Item1, Cost->Item2, MaterialCount, MaterialSlots, true, OutReason)) return false;
            Info->Essence[Index].Level += 1;
            *OutAP = Cost->AP;
            Finish(Runtime, Character);
            return true;
        }
    } else if (Type == RUNTIME_SOUL_ABILITY_KARMA) {
        for (Int32 Index = 0; Index < Info->KarmaCount; Index++) {
            if (Info->Karma[Index].AbilityID != AbilityID) continue;
            RTDataKarmaAbilityCostLevelRef Cost = KarmaCost(Runtime, AbilityID, Info->Karma[Index].Level + 1);
            *OutReason = "max";
            if (!Cost) return false;
            if (!PayLevel(Runtime, Character, Cost->AP, Cost->Item1, Cost->Item2, MaterialCount, MaterialSlots, true, OutReason)) return false;
            Info->Karma[Index].Level += 1;
            *OutAP = Cost->AP;
            Finish(Runtime, Character);
            return true;
        }
    } else {
        /* A Runa Suprema nao tem nivel: cada grau (I, II, III) e uma runa propria criada no NPC */
        *OutReason = "blended";
    }
    return false;
}

/* Falso = recusa sem gastar nada. Verdadeiro = pedido aceito e materiais/Alz gastos; *OutResultItem = item criado ou 0 (falhou no sorteio). */
Bool RTCharacterSoulAbilityCraft(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 RecipeID, UInt16 ResultSlot,
    UInt16 MaterialCount, UInt16* MaterialSlots, RTSoulAbilityDraw Draw, Void* DrawContext, UInt32* OutResultItem, const char** OutReason) {
    *OutResultItem = 0; *OutReason = "recipe";
    if (!Runtime || !Character || !Draw) return false;
    RTDataBlendedAbilityRecipeRef Recipe = RTRuntimeDataBlendedAbilityRecipeGet(Runtime->Context, RecipeID);
    if (!Recipe || Recipe->ResultIndex <= 0 || Recipe->Rate <= 0 || Recipe->Rate > 100 || Recipe->Alz < 0) return false;
    RTItemDataRef ResultData = RTRuntimeGetItemDataByIndex(Runtime, Recipe->ResultIndex);
    *OutReason = "result";
    if (!ResultData || ResultData->ItemType != RUNTIME_ITEM_TYPE_ABILITY_RUNE2) return false;
    *OutReason = "slot";
    if (ResultSlot >= RUNTIME_INVENTORY_TOTAL_SIZE || RTInventoryGetSlot(Runtime, &Character->InventoryInfo, ResultSlot)) return false;
    for (UInt16 Index = 0; Index < MaterialCount; Index++) if (MaterialSlots[Index] == ResultSlot) return false;
    *OutReason = "alz";
    if (Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < (UInt64)Recipe->Alz) return false;
    const Int32* Materials[3] = { Recipe->Material1, Recipe->Material2, Recipe->Material3 };
    Int32 Ids[3] = { Recipe->Material1[0], Recipe->Material2[0], Recipe->Material3[0] };
    UInt16 Split[3][RUNTIME_SOUL_ABILITY_MAX_MATERIALS] = { 0 }, SplitCount[3] = { 0 };
    *OutReason = "material";
    if (!SplitMaterialSlots(Runtime, Character, Ids, 3, MaterialCount, MaterialSlots, Split, SplitCount)) return false;
    for (Int32 Index = 0; Index < 3; Index++) {
        if (Materials[Index][0] <= 0 || Materials[Index][1] <= 0) continue;
        if (!RTInventoryCanConsumeStackableItems(Runtime, &Character->InventoryInfo, (UInt64)Materials[Index][0], Materials[Index][1],
            SplitCount[Index], Split[Index])) return false;
    }
    UInt32 Ticket = 0;
    *OutReason = "rng";
    if (!Draw(DrawContext, 100, &Ticket) || Ticket >= 100) return false;
    for (Int32 Index = 0; Index < 3; Index++) {
        if (Materials[Index][0] <= 0 || Materials[Index][1] <= 0) continue;
        RTInventoryConsumeStackableItems(Runtime, &Character->InventoryInfo, (UInt64)Materials[Index][0], Materials[Index][1], SplitCount[Index], Split[Index]);
    }
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= (UInt64)Recipe->Alz;
    *OutReason = "failed";
    if (Ticket < (UInt32)Recipe->Rate) {
        struct _RTItemSlot Created = { 0 };
        Created.Item.ID = (UInt32)Recipe->ResultIndex;
        Created.SlotIndex = ResultSlot;
        if (RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Created)) { *OutResultItem = (UInt32)Recipe->ResultIndex; *OutReason = "ok"; }
    }
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    return true;
}

Int32 RTCharacterRollBlendedAbility(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 TargetType, RTBlendedRoll Roll, Void* RollContext,
    struct _RTBlendedActivation* Out) {
    memset(Out, 0, sizeof(*Out));
    if (!Runtime || !Character || !Roll) return 0;
    struct _RTCharacterSoulAbilityInfo* Info = &Character->SoulAbilityInfo;
    for (Int32 Index = 0; Index < Info->BlendedCount && Out->Count < RUNTIME_BLENDED_REPORT_COUNT; Index++) {
        if (!Info->Blended[Index].Active) continue;
        RTDataBlendedAbilityValueRef Value = RTRuntimeDataBlendedAbilityValueGet(Runtime->Context, (Int32)Info->Blended[Index].AbilityID);
        if (!Value || Value->ActRate <= 0 || Value->BlendedAbilityValueEffectCount < 1) continue;
        if (Value->TargetType != TargetType && Value->TargetType != RUNTIME_BLENDED_TARGET_SELF) continue;
        Int32 Ticket = Roll(RollContext, RUNTIME_BLENDED_ACT_RATE_BOUND);
        if (Ticket < 0 || Ticket >= Value->ActRate) continue;
        Out->Kinds[Out->Count++] = Info->Blended[Index].AbilityID;
        RTDataBlendedAbilityValueEffectRef Effect = &Value->BlendedAbilityValueEffectList[0];
        const Int32* Effects[4] = { Effect->Effect1, Effect->Effect2, Effect->Effect3, Effect->Effect4 };
        for (Int32 Slot = 0; Slot < 4; Slot++) {
            if (Effects[Slot][0] <= 0 || !Effects[Slot][1]) continue;
            if (Effects[Slot][0] == RUNTIME_BLENDED_FORCE_HEAL) { Out->Heal += Effects[Slot][1]; continue; }
            if (Out->ForceCount >= RUNTIME_BLENDED_MAX_FORCES) continue;
            Out->Forces[Out->ForceCount][0] = Effects[Slot][0];
            Out->Forces[Out->ForceCount][1] = Effects[Slot][1];
            Out->ForceCount++;
        }
    }
    return Out->Count;
}

Void RTBlendedActivationApply(const struct _RTBlendedActivation* Activation, Int32* AttackerValues, Int32* DefenderValues) {
    for (Int32 Index = 0; Index < Activation->ForceCount; Index++) {
        Int32 Code = Activation->Forces[Index][0], Amount = Activation->Forces[Index][1];
        if (Code == RUNTIME_BLENDED_FORCE_DEFENSE && Amount < 0) {
            if (DefenderValues) DefenderValues[RUNTIME_ATTRIBUTE_DEFENSE] = MAX(0, DefenderValues[RUNTIME_ATTRIBUTE_DEFENSE] + Amount);
            continue;
        }
        RTApplyForceEffect(AttackerValues, Code, Amount);
    }
}

Bool RTCharacterSoulAbilityRemove(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Type, UInt32 AbilityID) {
    struct _RTCharacterSoulAbilityInfo* Info = &Character->SoulAbilityInfo;
    Bool Removed = false;
    if (Type == RUNTIME_SOUL_ABILITY_ESSENCE) {
        for (Int32 Index = 0; Index < Info->EssenceCount && !Removed; Index++) {
            if (Info->Essence[Index].AbilityID != AbilityID) continue;
            memmove(&Info->Essence[Index], &Info->Essence[Index + 1], sizeof(Info->Essence[0]) * (Info->EssenceCount - Index - 1));
            Info->EssenceCount -= 1;
            Removed = true;
        }
    } else if (Type == RUNTIME_SOUL_ABILITY_BLENDED) {
        for (Int32 Index = 0; Index < Info->BlendedCount && !Removed; Index++) {
            if (Info->Blended[Index].AbilityID != AbilityID) continue;
            memmove(&Info->Blended[Index], &Info->Blended[Index + 1], sizeof(Info->Blended[0]) * (Info->BlendedCount - Index - 1));
            Info->BlendedCount -= 1;
            memset(&Info->Blended[Info->BlendedCount], 0, sizeof(Info->Blended[0]));
            Removed = true;
            /* Tirou a ativa: a primeira que sobrou passa a ser a ativa */
            Bool AnyActive = false;
            for (Int32 Other = 0; Other < Info->BlendedCount; Other++) if (Info->Blended[Other].Active) AnyActive = true;
            if (!AnyActive && Info->BlendedCount > 0) Info->Blended[0].Active = 1;
        }
    } else if (Type == RUNTIME_SOUL_ABILITY_KARMA) {
        for (Int32 Index = 0; Index < Info->KarmaCount && !Removed; Index++) {
            if (Info->Karma[Index].AbilityID != AbilityID) continue;
            memmove(&Info->Karma[Index], &Info->Karma[Index + 1], sizeof(Info->Karma[0]) * (Info->KarmaCount - Index - 1));
            Info->KarmaCount -= 1;
            Removed = true;
        }
    }
    if (Removed) Finish(Runtime, Character);
    return Removed;
}
