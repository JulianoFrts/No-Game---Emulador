#include "Character.h"
#include "Inventory.h"
#include "MeritMastery.h"
#include "MeritRules.h"
#include "Runtime.h"
#include "Buff.h"
#include "CoreLib/ServerOptions.h"

/* Merito: regras do breaklee (RuntimeLib/MeritMastery.c) reescritas. Corrigido em relacao a ele: acesso nulo no pre-requisito, Diamante
   gravando os pontos na pagina da Platina, taxa 39 no pool de trofeus (o EP36 diz 390), atributos que nunca eram aplicados. */

static Int32 MeritSeed;

static Int32 MeritRandom(Int32 Max) {
    if (!MeritSeed) MeritSeed = (Int32)GetTimestamp();
    return RandomRange(&MeritSeed, 0, Max - 1);
}

Bool RTMeritMasteryFind(RTRuntimeRef Runtime, Int32 MasteryIndex, Int32 *Grade, Int32 *Category, Int32 *MaxLevel, Int32 *PreMasteryIndex, Int32 *PreMasteryLevel) {
    if (!Runtime || !Runtime->Context) return false;
    for (Int32 CategoryIndex = 0; CategoryIndex < Runtime->Context->MeritMasteryCategoryCount; CategoryIndex++) {
        RTDataMeritMasteryCategoryRef Data = &Runtime->Context->MeritMasteryCategoryList[CategoryIndex];
        for (Int32 Index = 0; Index < Data->MeritMasteryBaseCount; Index++) {
            RTDataMeritMasteryBaseRef Base = &Data->MeritMasteryBaseList[Index];
            if (Base->MasteryIndex != MasteryIndex) continue;
            if (Grade) *Grade = Data->Grade;
            if (Category) *Category = Data->Index;
            if (MaxLevel) *MaxLevel = Base->MaxLevel;
            if (PreMasteryIndex) *PreMasteryIndex = Base->PreMasteryIndex;
            if (PreMasteryLevel) *PreMasteryLevel = Base->PreMasteryMinLevel;
            return true;
        }
    }
    return false;
}

static RTDataMeritMasteryCategoryRef MeritCategoryData(RTRuntimeRef Runtime, Int32 Category) {
    for (Int32 Index = 0; Index < Runtime->Context->MeritMasteryCategoryCount; Index++) {
        if (Runtime->Context->MeritMasteryCategoryList[Index].Index == Category) return &Runtime->Context->MeritMasteryCategoryList[Index];
    }
    return NULL;
}

Int32 RTMeritMasteryRequiredPoints(RTRuntimeRef Runtime, Int32 MasteryIndex, Int32 CurrentLevel, Int32 TargetLevel) {
    RTDataMeritMasteryValueRef Value = RTRuntimeDataMeritMasteryValueGet(Runtime->Context, MasteryIndex);
    if (!Value) return -1;
    Int32 Points = 0;
    for (Int32 Index = 0; Index < Value->MeritMasteryValueLevelCount; Index++) {
        RTDataMeritMasteryValueLevelRef Level = &Value->MeritMasteryValueLevelList[Index];
        if (Level->MasteryLevel <= CurrentLevel || Level->MasteryLevel > TargetLevel) continue;
        Points += Level->RequiredMeritPoints;
    }
    return Points;
}

RTMeritExtendedInfoRef RTCharacterMeritExtended(RTCharacterRef Character, Int32 Grade) {
    if (!Character || Grade < RUNTIME_MERIT_GRADE_PLATINUM || Grade > RUNTIME_MERIT_GRADE_DIAMOND) return NULL;
    return &Character->MeritInfo.Extended[Grade - 1];
}

static struct _RTMeritMemorizeSlot* MeritActivePage(RTMeritExtendedInfoRef Info) {
    for (Int32 Index = 0; Index < Info->MemorizeCount; Index++) {
        if (Info->Memorize[Index].MemorizeIndex == Info->ActiveMemorizeIndex) return &Info->Memorize[Index];
    }
    return NULL;
}

Int32 RTCharacterMeritPagePoints(RTMeritExtendedInfoRef Info) {
    struct _RTMeritMemorizeSlot* Page = Info ? MeritActivePage(Info) : NULL;
    return Page ? Page->Points : 0;
}

static struct _RTMeritMasterySlot* MeritExtendedSlot(RTMeritExtendedInfoRef Info, Int32 MemorizeIndex, Int32 MasteryIndex) {
    for (Int32 Index = 0; Index < Info->MasteryCount; Index++) {
        if (Info->Masteries[Index].MemorizeIndex == MemorizeIndex && Info->Masteries[Index].Index == MasteryIndex) return &Info->Masteries[Index];
    }
    return NULL;
}

static struct _RTMeritGoldSlot* MeritGoldSlot(RTCharacterRef Character, Int32 MasteryIndex) {
    for (Int32 Index = 0; Index < Character->MeritInfo.GoldSlotCount; Index++) {
        if (Character->MeritInfo.GoldSlots[Index].Index == MasteryIndex) return &Character->MeritInfo.GoldSlots[Index];
    }
    return NULL;
}

Int32 RTCharacterMeritLevel(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 MasteryIndex) {
    Int32 Grade = -1;
    if (!RTMeritMasteryFind(Runtime, MasteryIndex, &Grade, NULL, NULL, NULL, NULL)) return 0;
    if (Grade == RUNTIME_MERIT_GRADE_GOLD) {
        struct _RTMeritGoldSlot* Slot = MeritGoldSlot(Character, MasteryIndex);
        return Slot ? Slot->Level : 0;
    }
    RTMeritExtendedInfoRef Info = RTCharacterMeritExtended(Character, Grade);
    struct _RTMeritMasterySlot* Slot = Info ? MeritExtendedSlot(Info, Info->ActiveMemorizeIndex, MasteryIndex) : NULL;
    return Slot ? Slot->Level : 0;
}

/* Pontos ganhos ao passar de Current para Target na tabela do grau (cada faixa concluida da reward_meritpoint); MaxScore = teto */
static Int32 MeritFormulaReward(RTRuntimeRef Runtime, Int32 Grade, Int32 Current, Int32 *Target, Int32 *MaxScore) {
    Int32 Count = 0, Reward = 0, Top = 0;
    for (Int32 Index = 0;; Index++) {
        Int32 Max, Points;
        if (Grade == RUNTIME_MERIT_GRADE_GOLD) {
            Count = Runtime->Context->GoldMeritScoreFormulaCount;
            if (Index >= Count) break;
            Max = Runtime->Context->GoldMeritScoreFormulaList[Index].MaxScore;
            Points = Runtime->Context->GoldMeritScoreFormulaList[Index].RewardPoints;
        } else if (Grade == RUNTIME_MERIT_GRADE_PLATINUM) {
            Count = Runtime->Context->PlatinumMeritScoreFormulaCount;
            if (Index >= Count) break;
            Max = Runtime->Context->PlatinumMeritScoreFormulaList[Index].MaxScore;
            Points = Runtime->Context->PlatinumMeritScoreFormulaList[Index].RewardPoints;
        } else {
            Count = Runtime->Context->DiamondMeritScoreFormulaCount;
            if (Index >= Count) break;
            Max = Runtime->Context->DiamondMeritScoreFormulaList[Index].MaxScore;
            Points = Runtime->Context->DiamondMeritScoreFormulaList[Index].RewardPoints;
        }
        if (Max > Top) Top = Max;
        if (Max > Current && Max <= *Target) Reward += Points;
    }
    if (Top > 0 && *Target > Top) *Target = Top;
    if (MaxScore) *MaxScore = Top;
    return Reward;
}

Void RTCharacterMeritAddExp(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Exp) {
    if (!Runtime || !Runtime->Context || !Character || Exp <= 0) return;
    Int32 Grade = Character->MeritInfo.Extended[1].IsEnabled ? RUNTIME_MERIT_GRADE_DIAMOND :
        Character->MeritInfo.Extended[0].IsEnabled ? RUNTIME_MERIT_GRADE_PLATINUM : RUNTIME_MERIT_GRADE_GOLD;
    if (Grade == RUNTIME_MERIT_GRADE_GOLD) {
        Int32 Target = Character->MeritInfo.GoldExp + Exp;
        Int32 Reward = MeritFormulaReward(Runtime, Grade, Character->MeritInfo.GoldExp, &Target, NULL);
        Character->MeritInfo.GoldExp = Target;
        Character->MeritInfo.GoldPoints += Reward;
    } else {
        RTMeritExtendedInfoRef Info = RTCharacterMeritExtended(Character, Grade);
        Int32 Target = Info->Exp + Exp;
        Int32 Reward = MeritFormulaReward(Runtime, Grade, Info->Exp, &Target, NULL);
        Info->Exp = Target;
        Info->Points += Reward;
        // Cada pagina tem a sua distribuicao: todas recebem os pontos novos
        for (Int32 Index = 0; Index < Info->MemorizeCount; Index++) Info->Memorize[Index].Points += Reward;
    }
    Character->MeritInfo.Dirty = true;
}

Bool RTCharacterMeritTrain(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 MasteryIndex, Int32 TargetLevel, Int32 *Remaining, const char **Reason) {
    const char *Unused;
    Int32 UnusedPoints;
    if (!Reason) Reason = &Unused;
    if (!Remaining) Remaining = &UnusedPoints;
    *Remaining = 0;
    Int32 Grade = -1, MaxLevel = 0, PreIndex = 0, PreLevel = 0;
    if (!RTMeritMasteryFind(Runtime, MasteryIndex, &Grade, NULL, &MaxLevel, &PreIndex, &PreLevel)) { *Reason = "mastery_data_missing"; return false; }
    if (TargetLevel < 1 || TargetLevel > MaxLevel) { *Reason = "invalid_level"; return false; }
    if (PreIndex > 0 && PreLevel > 0 && RTCharacterMeritLevel(Runtime, Character, PreIndex) < PreLevel) { *Reason = "pre_mastery_level"; return false; }

    if (Grade == RUNTIME_MERIT_GRADE_GOLD) {
        struct _RTMeritGoldSlot *Slot = MeritGoldSlot(Character, MasteryIndex);
        Int32 CurrentLevel = Slot ? Slot->Level : 0;
        *Remaining = Character->MeritInfo.GoldPoints;
        if (TargetLevel <= CurrentLevel) { *Reason = "already_trained"; return false; }
        Int32 Required = RTMeritMasteryRequiredPoints(Runtime, MasteryIndex, CurrentLevel, TargetLevel);
        if (Required < 0) { *Reason = "value_data_missing"; return false; }
        if (Required > Character->MeritInfo.GoldPoints) { *Reason = "not_enough_points"; return false; }
        if (!Slot) {
            if (Character->MeritInfo.GoldSlotCount >= RUNTIME_CHARACTER_MAX_GOLD_MERIT_SLOT_COUNT) { *Reason = "slot_capacity"; return false; }
            Slot = &Character->MeritInfo.GoldSlots[Character->MeritInfo.GoldSlotCount++];
            Slot->Index = MasteryIndex;
        }
        Slot->Level = TargetLevel;
        Character->MeritInfo.GoldPoints -= Required;
        *Remaining = Character->MeritInfo.GoldPoints;
    } else {
        RTMeritExtendedInfoRef Info = RTCharacterMeritExtended(Character, Grade);
        if (!Info || !Info->IsEnabled) { *Reason = "grade_locked"; return false; }
        Bool Unlocked = false;
        for (Int32 Index = 0; Index < Info->UnlockedCount; Index++) if (Info->Unlocked[Index].MasteryIndex == MasteryIndex) Unlocked = true;
        if (!Unlocked) { *Reason = "slot_locked"; return false; }
        struct _RTMeritMemorizeSlot *Page = MeritActivePage(Info);
        if (!Page) { *Reason = "page_missing"; return false; }
        struct _RTMeritMasterySlot *Slot = MeritExtendedSlot(Info, Info->ActiveMemorizeIndex, MasteryIndex);
        Int32 CurrentLevel = Slot ? Slot->Level : 0;
        *Remaining = Page->Points;
        if (TargetLevel <= CurrentLevel) { *Reason = "already_trained"; return false; }
        Int32 Required = RTMeritMasteryRequiredPoints(Runtime, MasteryIndex, CurrentLevel, TargetLevel);
        if (Required < 0) { *Reason = "value_data_missing"; return false; }
        if (Required > Page->Points) { *Reason = "not_enough_points"; return false; }
        if (!Slot) {
            if (Info->MasteryCount >= RUNTIME_MERIT_MAX_SLOT_COUNT) { *Reason = "slot_capacity"; return false; }
            Slot = &Info->Masteries[Info->MasteryCount++];
            Slot->MemorizeIndex = Info->ActiveMemorizeIndex;
            Slot->Index = MasteryIndex;
        }
        Slot->Level = TargetLevel;
        Page->Points -= Required;
        *Remaining = Page->Points;
    }
    Character->MeritInfo.Dirty = true;
    RTCharacterInitializeAttributes(Runtime, Character);
    return true;
}

static Bool MeritConsume(RTRuntimeRef Runtime, RTCharacterRef Character, UInt64 ItemID, Int64 Count, UInt16 SlotCount, UInt16 *Slots) {
    if (ItemID <= 0 || Count <= 0) return true;
    if (!RTInventoryCanConsumeStackableItems(Runtime, &Character->InventoryInfo, ItemID, Count, SlotCount, Slots)) return false;
    RTInventoryConsumeStackableItems(Runtime, &Character->InventoryInfo, ItemID, Count, SlotCount, Slots);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    return true;
}

Bool RTCharacterMeritGradeUp(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Grade, UInt16 SlotCount, UInt16 *Slots, const char **Reason) {
    const char *Unused;
    if (!Reason) Reason = &Unused;
    RTMeritExtendedInfoRef Info = RTCharacterMeritExtended(Character, Grade);
    if (!Info) { *Reason = "invalid_grade"; return false; }
    if (Info->IsEnabled) { *Reason = "already_enabled"; return false; }
    // O grau anterior precisa estar no teto da pontuacao
    Int32 MaxScore = 0, Probe = 0;
    MeritFormulaReward(Runtime, Grade - 1, 0, &Probe, &MaxScore);
    Int32 PreviousExp = (Grade == RUNTIME_MERIT_GRADE_PLATINUM) ? Character->MeritInfo.GoldExp : Character->MeritInfo.Extended[0].Exp;
    if (Grade == RUNTIME_MERIT_GRADE_DIAMOND && !Character->MeritInfo.Extended[0].IsEnabled) { *Reason = "platinum_locked"; return false; }
    if (PreviousExp < MaxScore) { *Reason = "previous_grade_not_max"; return false; }

    RTDataMeritMasteryGradeRef Material = RTRuntimeDataMeritMasteryGradeGet(Runtime->Context, Grade);
    if (!Material) { *Reason = "material_data_missing"; return false; }
    if (Character->Info.Honor.Exp < (UInt64)Material->RequiredWexp) { *Reason = "not_enough_wexp"; return false; }
    if (!MeritConsume(Runtime, Character, Material->RequiredItemID, (Int64)Material->RequiredItemCount, SlotCount, Slots)) { *Reason = "missing_items"; return false; }
    Character->Info.Honor.Exp -= Material->RequiredWexp;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;

    memset(Info, 0, sizeof(*Info));
    Info->IsEnabled = 1;
    Info->ActiveMemorizeIndex = 1;
    Info->OpenSlotMasteryIndex = 0;
    Info->MemorizeCount = RUNTIME_MERIT_DEFAULT_MEMORIZE_COUNT;
    for (Int32 Index = 0; Index < Info->MemorizeCount; Index++) Info->Memorize[Index].MemorizeIndex = (UInt8)(Index + 1);
    Character->MeritInfo.Dirty = true;
    return true;
}

/* Maestrias (tipo 0/1) ja treinadas na pagina ativa dentro da categoria: escolhe a linha do SlotOpen_Material */
static Int32 MeritTrainedInCategory(RTMeritExtendedInfoRef Info, RTDataMeritMasteryCategoryRef Category) {
    Int32 Count = 0;
    for (Int32 Index = 0; Index < Info->MasteryCount; Index++) {
        if (Info->Masteries[Index].MemorizeIndex != Info->ActiveMemorizeIndex || Info->Masteries[Index].Level < 1) continue;
        for (Int32 Base = 0; Base < Category->MeritMasteryBaseCount; Base++) {
            if (Category->MeritMasteryBaseList[Base].MasteryType > 1) continue;
            if (Category->MeritMasteryBaseList[Base].MasteryIndex == Info->Masteries[Index].Index) Count++;
        }
    }
    return Count;
}

static Int32 MeritOpenedInCategory(RTMeritExtendedInfoRef Info, RTDataMeritMasteryCategoryRef Category) {
    Int32 Count = 0;
    for (Int32 Index = 0; Index < Info->UnlockedCount; Index++) {
        for (Int32 Base = 0; Base < Category->MeritMasteryBaseCount; Base++) {
            if (Category->MeritMasteryBaseList[Base].MasteryIndex == Info->Unlocked[Index].MasteryIndex) Count++;
        }
    }
    return Count;
}

Bool RTCharacterMeritOpenSlot(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Grade, Int32 MasteryIndex, UInt16 Count1, UInt16 *Slots1, UInt16 Count2, UInt16 *Slots2, const char **Reason) {
    const char *Unused;
    if (!Reason) Reason = &Unused;
    RTMeritExtendedInfoRef Info = RTCharacterMeritExtended(Character, Grade);
    if (!Info || !Info->IsEnabled) { *Reason = "grade_locked"; return false; }
    Int32 Opened[3];
    RTCharacterMeritUpdateOpenSlot(Runtime, Character, Grade, Opened);
    if (Info->OpenSlotMasteryIndex > 0) { *Reason = "already_opening"; return false; }
    for (Int32 Index = 0; Index < Info->UnlockedCount; Index++) if (Info->Unlocked[Index].MasteryIndex == MasteryIndex) { *Reason = "already_open"; return false; }
    Int32 MasteryGrade = -1, CategoryIndex = 0;
    if (!RTMeritMasteryFind(Runtime, MasteryIndex, &MasteryGrade, &CategoryIndex, NULL, NULL, NULL) || MasteryGrade != Grade) { *Reason = "mastery_data_missing"; return false; }
    RTDataMeritMasteryCategoryRef Category = MeritCategoryData(Runtime, CategoryIndex);
    if (!Category) { *Reason = "category_missing"; return false; }
    Int32 Trained = MeritTrainedInCategory(Info, Category);
    Int32 OpenedCount = MeritOpenedInCategory(Info, Category);
    RTDataMeritMasterySlotOpenCategoryRef SlotOpen = RTRuntimeDataMeritMasterySlotOpenCategoryGet(Runtime->Context, CategoryIndex);
    RTDataMeritMasterySlotOpenMaterialRef Material1 = SlotOpen ? RTRuntimeDataMeritMasterySlotOpenMaterialGet(SlotOpen, Trained, 0) : NULL;
    RTDataMeritMasterySlotOpenMaterialRef Material2 = SlotOpen ? RTRuntimeDataMeritMasterySlotOpenMaterialGet(SlotOpen, Trained, 1) : NULL;
    RTDataMeritMasterySlotOpenTimeRef OpenTime = RTRuntimeDataMeritMasterySlotOpenTimeGet(Runtime->Context, CategoryIndex, OpenedCount);
    if (!Material1 || !Material2 || !OpenTime) { *Reason = "slot_open_data_missing"; return false; }
    if (Material1->RequiredItemID > 0 && !RTInventoryCanConsumeStackableItems(Runtime, &Character->InventoryInfo, Material1->RequiredItemID, (Int64)Material1->RequiredItemCount, Count1, Slots1)) { *Reason = "missing_items_1"; return false; }
    if (Material2->RequiredItemID > 0 && !RTInventoryCanConsumeStackableItems(Runtime, &Character->InventoryInfo, Material2->RequiredItemID, (Int64)Material2->RequiredItemCount, Count2, Slots2)) { *Reason = "missing_items_2"; return false; }
    MeritConsume(Runtime, Character, Material1->RequiredItemID, (Int64)Material1->RequiredItemCount, Count1, Slots1);
    MeritConsume(Runtime, Character, Material2->RequiredItemID, (Int64)Material2->RequiredItemCount, Count2, Slots2);
    Info->OpenSlotMasteryIndex = MasteryIndex;
    Info->OpenSlotUnlockTime = (Int64)GetTimestamp() + (Int64)OpenTime->OpenTime;
    Character->MeritInfo.Dirty = true;
    return true;
}

Bool RTCharacterMeritOpenSlotCancel(RTCharacterRef Character, Int32 Grade, Int32 MasteryIndex) {
    RTMeritExtendedInfoRef Info = RTCharacterMeritExtended(Character, Grade);
    if (!Info || Info->OpenSlotMasteryIndex <= 0 || Info->OpenSlotMasteryIndex != MasteryIndex) return false;
    Info->OpenSlotMasteryIndex = 0;
    Info->OpenSlotUnlockTime = 0;
    Character->MeritInfo.Dirty = true;
    return true;
}

static Void MeritUnlock(RTMeritExtendedInfoRef Info, Int32 MasteryIndex) {
    for (Int32 Index = 0; Index < Info->UnlockedCount; Index++) if (Info->Unlocked[Index].MasteryIndex == MasteryIndex) return;
    if (Info->UnlockedCount < RUNTIME_MERIT_MAX_SLOT_COUNT) Info->Unlocked[Info->UnlockedCount++].MasteryIndex = MasteryIndex;
}

Int32 RTCharacterMeritUpdateOpenSlot(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Grade, Int32 *Opened) {
    RTMeritExtendedInfoRef Info = RTCharacterMeritExtended(Character, Grade);
    if (!Info || !Info->IsEnabled || Info->OpenSlotMasteryIndex <= 0 || Info->OpenSlotUnlockTime > (Int64)GetTimestamp()) return 0;
    Int32 Count = 0;
    Int32 MasteryIndex = Info->OpenSlotMasteryIndex;
    // Diamante: as maestrias do mesmo grupo (MasteryIndex_Group) abrem juntas
    if (Grade == RUNTIME_MERIT_GRADE_DIAMOND) {
        Int32 CategoryIndex = 0;
        RTMeritMasteryFind(Runtime, MasteryIndex, NULL, &CategoryIndex, NULL, NULL, NULL);
        RTDataMeritMasteryGroupRef Group = RTRuntimeDataMeritMasteryGroupGet(Runtime->Context, RUNTIME_MERIT_GRADE_DIAMOND, CategoryIndex);
        Bool InGroup = false;
        for (Int32 Index = 0; Group && Index < 3; Index++) if (Group->MasteryIndex[Index] == MasteryIndex) InGroup = true;
        if (InGroup) {
            for (Int32 Index = 0; Index < 3; Index++) {
                if (Group->MasteryIndex[Index] <= 0) continue;
                MeritUnlock(Info, Group->MasteryIndex[Index]);
                Opened[Count++] = Group->MasteryIndex[Index];
            }
        }
    }
    if (Count == 0) {
        MeritUnlock(Info, MasteryIndex);
        Opened[Count++] = MasteryIndex;
    }
    Info->OpenSlotMasteryIndex = 0;
    Info->OpenSlotUnlockTime = 0;
    Character->MeritInfo.Dirty = true;
    return Count;
}

Bool RTCharacterMeritSetPage(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Grade, Int32 MemorizeIndex) {
    RTMeritExtendedInfoRef Info = RTCharacterMeritExtended(Character, Grade);
    if (!Info || !Info->IsEnabled) return false;
    for (Int32 Index = 0; Index < Info->MemorizeCount; Index++) {
        if (Info->Memorize[Index].MemorizeIndex != MemorizeIndex) continue;
        Info->ActiveMemorizeIndex = (UInt8)MemorizeIndex;
        Character->MeritInfo.Dirty = true;
        RTCharacterInitializeAttributes(Runtime, Character);
        return true;
    }
    return false;
}

Bool RTCharacterMeritExtendPage(RTCharacterRef Character, Int32 Grade, const char **Reason) {
    const char *Unused;
    if (!Reason) Reason = &Unused;
    RTMeritExtendedInfoRef Info = RTCharacterMeritExtended(Character, Grade);
    if (!Info || !Info->IsEnabled) { *Reason = "grade_locked"; return false; }
    if (Info->MemorizeCount >= RUNTIME_MERIT_MAX_MEMORIZE_COUNT) { *Reason = "page_limit"; return false; }
    if (Info->MemorizeCount < RUNTIME_MERIT_DEFAULT_MEMORIZE_COUNT) { *Reason = "page_missing"; return false; }
    struct _RTMeritMemorizeSlot *Page = &Info->Memorize[Info->MemorizeCount];
    Info->MemorizeCount += 1;
    Page->MemorizeIndex = (UInt8)Info->MemorizeCount;
    Page->Points = Info->Points;
    // No login o cliente mostra 3 + este valor
    Info->ExtendedMemorizeCount = (UInt8)(Info->MemorizeCount - RUNTIME_MERIT_DEFAULT_MEMORIZE_COUNT);
    Character->MeritInfo.Dirty = true;
    return true;
}

static Void MeritRollSpecial(Int32 Grade, struct _RTMeritSpecialSlot *Slot, Int32 *RewardExp) {
    Slot->Index = 0;
    Slot->Grade = 0;
    Int32 Roll = MeritRandom(100000);
    Int32 Offset = 0;
    for (Int32 Index = 0; Index < (Int32)(sizeof(kMeritSpecialPool) / sizeof(kMeritSpecialPool[0])); Index++) {
        const MeritSpecialRow *Row = &kMeritSpecialPool[Index];
        if (Row->Grade != Grade || Row->Category != Slot->Category) continue;
        Offset += Row->Rate;
        if (Roll < Offset) {
            Slot->Index = Row->Index;
            Slot->Grade = Row->MasteryGrade;
            if (RewardExp) *RewardExp += Row->RewardExp;
            return;
        }
    }
}

Bool RTCharacterMeritGrantSpecial(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Grade, Int32 Category, UInt16 SlotCount, UInt16 *Slots, struct _RTMeritSpecialSlot *Result, const char **Reason) {
    const char *Unused;
    if (!Reason) Reason = &Unused;
    RTMeritExtendedInfoRef Info = RTCharacterMeritExtended(Character, Grade);
    if (!Info || !Info->IsEnabled) { *Reason = "grade_locked"; return false; }
    Int32 Wanted = (Grade == RUNTIME_MERIT_GRADE_PLATINUM) ? 2 : 3;
    Bool HasPool = false;
    for (Int32 Index = 0; Index < (Int32)(sizeof(kMeritSpecialPool) / sizeof(kMeritSpecialPool[0])); Index++) {
        if (kMeritSpecialPool[Index].Grade == Grade && kMeritSpecialPool[Index].Category == Category) HasPool = true;
    }
    if (!HasPool) { *Reason = "special_pool_missing"; return false; }
    RTDataMeritMasterySpecialMasteryMaterialRef Material = RTRuntimeDataMeritMasterySpecialMasteryMaterialGet(Runtime->Context, Grade);
    if (!Material) { *Reason = "material_data_missing"; return false; }
    if (Character->Info.Honor.Exp < (UInt64)Material->RequiredWexp) { *Reason = "not_enough_wexp"; return false; }

    struct _RTMeritSpecialSlot *Found[3] = { NULL, NULL, NULL };
    Int32 FoundCount = 0;
    for (Int32 Index = 0; Index < Info->SpecialCount && FoundCount < Wanted; Index++) {
        if (Info->Specials[Index].MemorizeIndex == Info->ActiveMemorizeIndex && Info->Specials[Index].Category == Category) Found[FoundCount++] = &Info->Specials[Index];
    }
    if (Info->SpecialCount + (Wanted - FoundCount) > RUNTIME_MERIT_MAX_SPECIAL_SLOT_COUNT) { *Reason = "special_capacity"; return false; }
    if (!MeritConsume(Runtime, Character, Material->RequiredItemID, (Int64)Material->RequiredItemCount, SlotCount, Slots)) { *Reason = "missing_items"; return false; }
    Character->Info.Honor.Exp -= Material->RequiredWexp;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;

    while (FoundCount < Wanted) {
        struct _RTMeritSpecialSlot *Slot = &Info->Specials[Info->SpecialCount++];
        memset(Slot, 0, sizeof(*Slot));
        Slot->MemorizeIndex = Info->ActiveMemorizeIndex;
        Slot->Category = Category;
        Found[FoundCount++] = Slot;
    }
    Int32 RewardExp = 0;
    for (Int32 Index = 0; Index < Wanted; Index++) {
        MeritRollSpecial(Grade, Found[Index], &RewardExp);
        if (Result) Result[Index] = *Found[Index];
    }
    Info->SpecialMasteryExp += RewardExp;
    Character->MeritInfo.Dirty = true;
    RTCharacterInitializeAttributes(Runtime, Character);
    return true;
}

/* ---- Medalhas (item tipo 134). item.enc: opcao[0] nacao, [4] tipo do trofeu, [6] avaliacoes maximas. Opcoes do item: grau nos 16 bits
   baixos, avaliacoes feitas nos 16 seguintes (breaklee RTItemOptions.MeritMedal) ---- */

#define MERIT_MEDAL_GRADE(Options) ((Int32)((Options) & 0xFFFF))
#define MERIT_MEDAL_EVALUATIONS(Options) ((Int32)(((Options) >> 16) & 0xFFFF))
#define MERIT_MEDAL_OPTIONS(Grade, Evaluations) ((((UInt64)(Evaluations) & 0xFFFF) << 16) | ((UInt64)(Grade) & 0xFFFF))
#define MERIT_ITEM_BINDING_MASK (RUNTIME_ITEM_MASK_ACCOUNT_BINDING | RUNTIME_ITEM_MASK_CHARACTER_BINDING | RUNTIME_ITEM_MASK_TRADABLE_BINDING)

static RTItemSlotRef MeritMedalSlot(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SlotIndex, RTItemDataRef *Data) {
    RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex);
    RTItemDataRef Item = Slot ? RTRuntimeGetItemDataByIndex(Runtime, (Int32)Slot->Item.ID) : NULL;
    if (!Item || Item->ItemType != RUNTIME_ITEM_TYPE_MERIT_MEDAL) return NULL;
    // Medalha de nacao (opcao[0] 1 Capella, 2 Procyon) so para quem e daquela nacao; o tipo 3 (sem nacao) e o GM passam
    if (Item->Options[0] > 0 && Character->Nation != 3 && Item->Options[0] != Character->Nation) return NULL;
    *Data = Item;
    return Slot;
}

/* Item do trofeu (tipo, grau, nacao) no [TrophyEvaluation_List] do EP36; o tipo 3 nao tem nacao (0) */
static Int32 MeritTrophyItem(Int32 Type, Int32 Grade, Int32 Nation) {
    for (Int32 Pass = 0; Pass < 2; Pass++) {
        for (Int32 Index = 0; Index < (Int32)(sizeof(kMeritTrophyList) / sizeof(kMeritTrophyList[0])); Index++) {
            const MeritTrophyRow *Row = &kMeritTrophyList[Index];
            if (Row->Type == Type && Row->Grade == Grade && Row->Nation == (Pass == 0 ? Nation : 0)) return Row->ItemID;
        }
    }
    return 0;
}

static Int32 MeritMedalNation(RTCharacterRef Character, RTItemDataRef Data) {
    if (Data->Options[0] > 0) return Data->Options[0];
    return Character->Nation;
}

Bool RTCharacterMeritMedalEvaluate(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SlotIndex, const char **Reason) {
    const char *Unused;
    if (!Reason) Reason = &Unused;
    RTItemDataRef Data = NULL;
    RTItemSlotRef Slot = MeritMedalSlot(Runtime, Character, SlotIndex, &Data);
    if (!Slot) { *Reason = "not_a_medal"; return false; }
    Int32 Type = Data->Options[4];
    Int32 Done = MERIT_MEDAL_EVALUATIONS(Slot->ItemOptions);
    if (Data->Options[6] > 0 && Done >= Data->Options[6]) { *Reason = "max_evaluations"; return false; }
    const MeritTrophyRateRow *Rates = NULL;
    for (Int32 Index = 0; Index < (Int32)(sizeof(kMeritTrophyRates) / sizeof(kMeritTrophyRates[0])); Index++) {
        if (kMeritTrophyRates[Index].Type == Type && kMeritTrophyRates[Index].EvaluationCount == Done + 1) Rates = &kMeritTrophyRates[Index];
    }
    if (!Rates) { *Reason = "rate_data_missing"; return false; }
    RTDataMeritMedalEvaluationFeeRef Fee = RTRuntimeDataMeritMedalEvaluationFeeGet(Runtime->Context, Type, Done + 1);
    Int32 RequiredWexp = Fee ? Fee->RequiredWexp : 0;
    if (Character->Info.Honor.Exp < (UInt64)RequiredWexp) { *Reason = "not_enough_wexp"; return false; }

    /* Pesos em milionesimos. [Merit] MedalRareBoost (decisao do usuario 15/11: 3) multiplica a fatia dos graus 4 a 8 e encolhe a dos
       graus 1 a 3 na mesma proporcao para fechar 100% */
    Int64 Low = 0, High = 0, Weights[8];
    for (Int32 Index = 0; Index < 8; Index++) {
        if (Index < 3) Low += Rates->Rates[Index]; else High += Rates->Rates[Index];
    }
    Int64 Total = Low + High;
    if (Total <= 0) { *Reason = "rate_data_empty"; return false; }
    Int64 Boost = (Int64)ServerOptionsGet()->MeritMedalRareBoost;
    Int64 NewHigh = High * (Boost < 1 ? 1 : Boost);
    if (NewHigh > Total || Low == 0) NewHigh = Total;
    for (Int32 Index = 0; Index < 8; Index++) {
        Int64 Weight = Rates->Rates[Index];
        Weights[Index] = Index < 3 ? (Low > 0 ? Weight * (Total - NewHigh) * 1000000 / (Low * Total) : 0)
                                   : (High > 0 ? Weight * NewHigh * 1000000 / (High * Total) : 0);
    }
    Int64 Sum = 0;
    for (Int32 Index = 0; Index < 8; Index++) Sum += Weights[Index];
    if (Sum <= 0) { *Reason = "rate_data_empty"; return false; }
    Int64 Roll = MeritRandom((Int32)Sum), Offset = 0;
    Int32 Grade = 0;
    for (Int32 Index = 0; Index < 8 && !Grade; Index++) {
        Offset += Weights[Index];
        if (Roll < Offset) Grade = Index + 1;
    }
    Int32 ItemID = MeritTrophyItem(Type, Grade, MeritMedalNation(Character, Data));
    if (!ItemID) { *Reason = "trophy_item_missing"; return false; }

    Character->Info.Honor.Exp -= RequiredWexp;
    Slot->Item.Serial = (UInt64)(UInt32)ItemID | (Slot->Item.Serial & MERIT_ITEM_BINDING_MASK);
    Slot->ItemOptions = MERIT_MEDAL_OPTIONS(Grade, Done + 1);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_INVENTORY;
    return true;
}

Bool RTCharacterMeritMedalReset(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SlotIndex, const char **Reason) {
    const char *Unused;
    if (!Reason) Reason = &Unused;
    RTItemDataRef Data = NULL;
    RTItemSlotRef Slot = MeritMedalSlot(Runtime, Character, SlotIndex, &Data);
    if (!Slot) { *Reason = "not_a_medal"; return false; }
    if (MERIT_MEDAL_GRADE(Slot->ItemOptions) < 1) { *Reason = "not_evaluated"; return false; }
    Int32 ItemID = MeritTrophyItem(Data->Options[4], 0, MeritMedalNation(Character, Data));
    if (!ItemID) { *Reason = "trophy_item_missing"; return false; }
    Slot->Item.Serial = (UInt64)(UInt32)ItemID | (Slot->Item.Serial & MERIT_ITEM_BINDING_MASK);
    Slot->ItemOptions = MERIT_MEDAL_OPTIONS(0, MERIT_MEDAL_EVALUATIONS(Slot->ItemOptions));
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    return true;
}

Bool RTCharacterMeritMedalRegister(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SlotCount, UInt32 *Slots, const char **Reason) {
    const char *Unused;
    if (!Reason) Reason = &Unused;
    if (SlotCount < 1) { *Reason = "no_medals"; return false; }
    Int32 Score = 0;
    Int64 Honor = 0;
    for (Int32 Index = 0; Index < SlotCount; Index++) {
        RTItemDataRef Data = NULL;
        RTItemSlotRef Slot = MeritMedalSlot(Runtime, Character, (Int32)Slots[Index], &Data);
        if (!Slot) { *Reason = "not_a_medal"; return false; }
        for (Int32 Other = 0; Other < Index; Other++) if (Slots[Other] == Slots[Index]) { *Reason = "duplicate_slot"; return false; }
        /* O grau vem do proprio item (Luz/Tempestade Gladiador ... Deus = grau 1 ... 8 no item.enc); as opcoes podem nao ter o contador
           de avaliacoes (medalha avaliada vinda de drop ou do editor), entao ele nao e exigido (15/11: Reportar recusava 330 medalhas) */
        Int32 Grade = Data->Grade > 0 ? Data->Grade : MERIT_MEDAL_GRADE(Slot->ItemOptions);
        if (Grade < 1 || Grade > 8) {
            LogMessageFormat(LOG_LEVEL_ERROR, "MERIT register medal without grade: slot=%u item=%llu options=%llu", Slots[Index],
                (unsigned long long)Slot->Item.Serial, (unsigned long long)Slot->ItemOptions);
            *Reason = "not_evaluated";
            return false;
        }
        RTDataMeritMedalRewardScoreRef RewardScore = RTRuntimeDataMeritMedalRewardScoreGet(Runtime->Context, Grade);
        if (RewardScore) Score += RewardScore->RewardScore;
        RTDataMeritMedalRewardHonorRef RewardHonor = RTRuntimeDataMeritMedalRewardHonorGet(Runtime->Context, Data->Options[4], Grade);
        Int32 Rank = (Int32)Character->Info.Honor.Rank - 10;
        if (RewardHonor && Rank >= 0 && Rank <= 20) {
            const Int32 *Ranks = &RewardHonor->HonorRank10;
            Honor += Ranks[Rank];
        }
    }
    for (Int32 Index = 0; Index < SlotCount; Index++) RTInventoryClearSlot(Runtime, &Character->InventoryInfo, (Int32)Slots[Index]);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    RTCharacterMeritAddExp(Runtime, Character, Score);
    if (Honor > 0) {
        RTCharacterAddHonorPoint(Runtime, Character, Honor);
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    }
    return true;
}

static Bool MeritResetMatches(RTRuntimeRef Runtime, Int32 Grade, Int32 Category, Int32 MasteryIndex) {
    Int32 MasteryGrade = -1, MasteryCategory = 0;
    if (!RTMeritMasteryFind(Runtime, MasteryIndex, &MasteryGrade, &MasteryCategory, NULL, NULL, NULL) || MasteryGrade != Grade) return false;
    if (Category <= 0) return true;
    if (Grade == RUNTIME_MERIT_GRADE_DIAMOND) return MasteryCategory >= Category && MasteryCategory < Category + 4;
    return MasteryCategory == Category;
}

Int32 RTCharacterMeritReset(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Grade, Int32 Category, Int32 *Refunded) {
    Int32 Removed = 0, Points = 0;
    if (Grade == RUNTIME_MERIT_GRADE_GOLD) {
        for (Int32 Index = Character->MeritInfo.GoldSlotCount - 1; Index >= 0; Index--) {
            struct _RTMeritGoldSlot *Slot = &Character->MeritInfo.GoldSlots[Index];
            if (Slot->Level < 1 || !MeritResetMatches(Runtime, Grade, Category, Slot->Index)) continue;
            Int32 Spent = RTMeritMasteryRequiredPoints(Runtime, Slot->Index, 0, Slot->Level);
            Points += Spent > 0 ? Spent : 0;
            /* Fica com nivel 0 em vez de sair da lista: o cliente so sobrescreve no login as maestrias que recebe e manteria o nivel antigo
               de uma que sumiu (15/11: arvore continuava 5/5 depois do reset) */
            Slot->Level = 0;
            Removed++;
        }
        Character->MeritInfo.GoldPoints += Points;
    } else {
        RTMeritExtendedInfoRef Info = RTCharacterMeritExtended(Character, Grade);
        struct _RTMeritMemorizeSlot *Page = Info ? MeritActivePage(Info) : NULL;
        if (!Info || !Info->IsEnabled || !Page) { if (Refunded) *Refunded = 0; return 0; }
        for (Int32 Index = Info->MasteryCount - 1; Index >= 0; Index--) {
            struct _RTMeritMasterySlot *Slot = &Info->Masteries[Index];
            if (Slot->Level < 1 || Slot->MemorizeIndex != Info->ActiveMemorizeIndex || !MeritResetMatches(Runtime, Grade, Category, Slot->Index)) continue;
            Int32 Spent = RTMeritMasteryRequiredPoints(Runtime, Slot->Index, 0, Slot->Level);
            Points += Spent > 0 ? Spent : 0;
            Slot->Level = 0;
            Removed++;
        }
        Page->Points += Points;
    }
    if (Refunded) *Refunded = Points;
    Character->MeritInfo.Dirty = true;
    RTCharacterInitializeAttributes(Runtime, Character);
    return Removed;
}

Bool RTMeritMedalIsTransformItem(UInt32 ItemID) {
    for (Int32 Index = 0; Index < (Int32)(sizeof(kMeritTrophyTransform) / sizeof(kMeritTrophyTransform[0])); Index++) {
        if ((UInt32)kMeritTrophyTransform[Index].UseItemID == (ItemID & (UInt32)RUNTIME_ITEM_MASK_INDEX)) return true;
    }
    return false;
}

Bool RTCharacterMeritMedalTransform(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 UseSlotIndex, Int32 TargetSlotIndex, const char **Reason) {
    const char *Unused;
    if (!Reason) Reason = &Unused;
    RTItemSlotRef UseSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, UseSlotIndex);
    RTItemDataRef Data = NULL;
    RTItemSlotRef Target = MeritMedalSlot(Runtime, Character, TargetSlotIndex, &Data);
    if (!UseSlot) { *Reason = "use_item_missing"; return false; }
    if (!Target) { *Reason = "target_not_medal"; return false; }
    UInt32 UseID = (UInt32)UseSlot->Item.ID & (UInt32)RUNTIME_ITEM_MASK_INDEX;
    UInt32 TargetID = (UInt32)Target->Item.ID & (UInt32)RUNTIME_ITEM_MASK_INDEX;
    const MeritTransformRow *Row = NULL;
    for (Int32 Index = 0; Index < (Int32)(sizeof(kMeritTrophyTransform) / sizeof(kMeritTrophyTransform[0])); Index++) {
        if ((UInt32)kMeritTrophyTransform[Index].UseItemID == UseID && (UInt32)kMeritTrophyTransform[Index].TargetItemID == TargetID) Row = &kMeritTrophyTransform[Index];
    }
    if (!Row) { *Reason = "no_transform"; return false; }
    // Medalha nova sem avaliacao; o vinculo da medalha antiga continua
    Target->Item.Serial = (UInt64)(UInt32)Row->ResultItemID | (Target->Item.Serial & MERIT_ITEM_BINDING_MASK);
    Target->ItemOptions = MERIT_MEDAL_OPTIONS(0, 0);
    UInt64 Count = UseSlot->ItemOptions > 0 ? UseSlot->ItemOptions : 1;
    if (Count > 1) UseSlot->ItemOptions = Count - 1;
    else RTInventoryClearSlot(Runtime, &Character->InventoryInfo, UseSlotIndex);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    return true;
}

static Void MeritApplyForce(RTCharacterRef Character, Int32 ForceCode, Int32 Value) {
    if (ForceCode <= 0 || Value == 0) return;
    // Mesmo tratamento das maestrias do Overlord: 1 e 2 sao HP/MP maximos direto
    if (ForceCode == 1) Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] += Value;
    else if (ForceCode == 2) Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] += Value;
    else RTApplyForceEffect(Character->Attributes.Values, ForceCode, Value);
}

static Void MeritApplyMastery(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 MasteryIndex, Int32 MasteryLevel) {
    if (MasteryLevel < 1) return;
    RTDataMeritMasteryValueRef Value = RTRuntimeDataMeritMasteryValueGet(Runtime->Context, MasteryIndex);
    if (!Value) return;
    for (Int32 Index = 0; Index < Value->MeritMasteryValueLevelCount; Index++) {
        RTDataMeritMasteryValueLevelRef Level = &Value->MeritMasteryValueLevelList[Index];
        if (Level->MasteryLevel != MasteryLevel) continue;
        MeritApplyForce(Character, Level->BaseForceEffectIndex, Level->BaseForceValue);
        MeritApplyForce(Character, Level->BonusForceEffectIndex, Level->BonusForceValue);
        break;
    }
}

/* Ouro inteiro + pagina ativa da Platina e do Diamante (maestrias e maestria especial pelo SpecialMastery_Value) */
Void RTCharacterApplyMeritAttributes(RTRuntimeRef Runtime, RTCharacterRef Character) {
    if (!Runtime || !Runtime->Context || !Character) return;
    for (Int32 Index = 0; Index < Character->MeritInfo.GoldSlotCount; Index++) {
        MeritApplyMastery(Runtime, Character, Character->MeritInfo.GoldSlots[Index].Index, Character->MeritInfo.GoldSlots[Index].Level);
    }
    for (Int32 Grade = RUNTIME_MERIT_GRADE_PLATINUM; Grade <= RUNTIME_MERIT_GRADE_DIAMOND; Grade++) {
        RTMeritExtendedInfoRef Info = RTCharacterMeritExtended(Character, Grade);
        if (!Info->IsEnabled) continue;
        for (Int32 Index = 0; Index < Info->MasteryCount; Index++) {
            if (Info->Masteries[Index].MemorizeIndex != Info->ActiveMemorizeIndex) continue;
            MeritApplyMastery(Runtime, Character, Info->Masteries[Index].Index, Info->Masteries[Index].Level);
        }
        for (Int32 Index = 0; Index < Info->SpecialCount; Index++) {
            struct _RTMeritSpecialSlot *Slot = &Info->Specials[Index];
            if (Slot->MemorizeIndex != Info->ActiveMemorizeIndex || Slot->Index <= 0) continue;
            for (Int32 Row = 0; Row < Runtime->Context->MeritMasterySpecialMasteryValueCount; Row++) {
                RTDataMeritMasterySpecialMasteryValueRef Value = &Runtime->Context->MeritMasterySpecialMasteryValueList[Row];
                if (Value->Category != Slot->Category || Value->MasteryIndex != Slot->Index || Value->MasteryGrade != Slot->Grade) continue;
                MeritApplyForce(Character, Value->ForceEffectIndex, Value->ForceEffectValue);
                break;
            }
        }
    }
}
