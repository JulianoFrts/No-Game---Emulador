#include "Character.h"
#include <stddef.h>
#include "Buff.h"
#include "Inventory.h"
#include "Myth.h"
#include "Runtime.h"

_Static_assert(offsetof(struct _RTCharacterMythInfo, UnlockedLockGroup) == RUNTIME_CHARACTER_MYTH_LEGACY_SIZE,
    "Myth legacy layout mismatch");
_Static_assert(sizeof(struct _RTCharacterMythInfo) == RUNTIME_CHARACTER_MYTH_LEGACY_SIZE + 18,
    "Myth struct size mismatch");

static Int32 MythSeed = 0;

static Int32 MythMaxLevel(RTRuntimeDataContextRef Context) {
    if (Context && Context->MythMaxInfoCount > 0 && Context->MythMaxInfoList[0].MaxLevel > 0) {
        return MIN(Context->MythMaxInfoList[0].MaxLevel, RUNTIME_CHARACTER_MAX_MYTH_LEVEL);
    }
    return RUNTIME_CHARACTER_MAX_MYTH_LEVEL;
}

static Int32 MythMaxPoint(RTRuntimeDataContextRef Context) {
    if (Context && Context->MythMaxInfoCount > 0 && Context->MythMaxInfoList[0].MaxPoint > 0) {
        return Context->MythMaxInfoList[0].MaxPoint;
    }
    return 1000;
}

Bool RTCharacterCanStartMyth(RTRuntimeRef Runtime, RTCharacterRef Character) {
    if (!Runtime || !Runtime->Context || !Character) return false;
    if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level < RUNTIME_CHARACTER_MAX_OVERLORD_LEVEL) return false;
    return RTCharacterQuestFlagIsSet(Character, RUNTIME_CHARACTER_MYTH_QUEST_INDEX);
}

static Void MythMarkDirty(RTCharacterRef Character);
static Bool MythStigmaOpen(RTRuntimeDataContextRef Context, RTCharacterRef Character);

Bool RTCharacterMythActivate(RTRuntimeRef Runtime, RTCharacterRef Character, Bool Notify) {
    if (!Runtime || !Character || Character->MythInfo.Level >= 1) return false;
    if (!RTCharacterCanStartMyth(Runtime, Character)) return false;

    Character->MythInfo.Level = 1;
    Character->MythInfo.Exp = 0;
    Character->MythInfo.Points = MIN(MythMaxPoint(Runtime->Context), Character->MythInfo.Points + RUNTIME_CHARACTER_MYTH_INIT_POINT);
    RTCharacterRecalculateMythHolyPower(Runtime, Character);
    RTCharacterInitializeAttributes(Runtime, Character);
    MythMarkDirty(Character);
    LogMessageFormat(LOG_LEVEL_INFO, "Myth unlocked: character=%d points=%d", Character->CharacterIndex, Character->MythInfo.Points);

    /* Mesmo aviso do level up: 287 tipo 28 (MNv), 2962 (MPT), 2963 (MXP) e 288 */
    if (Notify) {
        RTRuntimeBroadcastEvent(
            Runtime,
            RUNTIME_EVENT_CHARACTER_MYTH_LEVEL_UP,
            RTRuntimeGetWorldByCharacter(Runtime, Character),
            kEntityNull,
            Character->ID,
            Character->Movement.PositionCurrent.X,
            Character->Movement.PositionCurrent.Y
        );
    }
    return true;
}

/* Custo do nivel com a penalidade de repeticao (cliente 0x14021e331): ReqExp + min(Rebirth, Limit) * AddMxp * ReqExp / 1000 */
UInt64 RTCharacterGetMythScaledReqExp(RTRuntimeDataContextRef Context, Int32 Level, UInt32 RebirthCount) {
    if (!Context) return 0;
    RTDataMythExpRef Row = RTRuntimeDataMythExpGet(Context, Level);
    if (!Row || Row->RequiredExp == 0) return 0;
    if (Level >= MythMaxLevel(Context)) return Row->RequiredExp;

    UInt64 AddMxp = 10;
    UInt64 Limit = 500;
    if (Context->MythRepeatPenaltyCount > 0) {
        AddMxp = (UInt64)MAX(0, Context->MythRepeatPenaltyList[0].AddMxp);
        Limit = (UInt64)MAX(0, Context->MythRepeatPenaltyList[0].Limit);
    }
    UInt64 Effective = MIN((UInt64)RebirthCount, Limit);
    return Row->RequiredExp + (Row->RequiredExp * (Effective * AddMxp)) / 1000ULL;
}

/* MXP acumulado necessario para ESTAR em Level (soma dos custos dos niveis 1..Level-1) */
UInt64 RTCharacterGetMythCumulativeBaseExp(RTRuntimeDataContextRef Context, Int32 Level, UInt32 RebirthCount) {
    UInt64 Total = 0;
    for (Int32 Index = 1; Index < Level; Index++) {
        Total += RTCharacterGetMythScaledReqExp(Context, Index, RebirthCount);
    }
    return Total;
}

Int32 RTCharacterGetMythSlotValueType(RTRuntimeDataContextRef Context, UInt8 SlotIndex, UInt32 ForceID) {
    if (!Context) return 1;
    RTDataMythSlotValueRef Value = RTRuntimeDataMythSlotValueGet(Context, SlotIndex);
    if (!Value) return 1;
    for (Int32 Index = 0; Index < Value->MythSlotForceValueCount; Index++) {
        if ((UInt32)Value->MythSlotForceValueList[Index].ForceID == ForceID) {
            return Value->MythSlotForceValueList[Index].ValueType;
        }
    }
    return 1;
}

static struct _RTMythSlot* MythFindSlot(RTCharacterRef Character, UInt8 PageIndex, UInt8 SlotIndex) {
    for (Int32 Index = 0; Index < Character->MythInfo.SlotCount && Index < RUNTIME_CHARACTER_MAX_MYTH_SLOT_COUNT; Index++) {
        struct _RTMythSlot* Slot = &Character->MythInfo.Slots[Index];
        if (Slot->SlotIndex == SlotIndex) return Slot;
    }
    return NULL;
}

static Bool MythSlotIsLearned(RTCharacterRef Character, UInt8 PageIndex, Int32 SlotIndex) {
    if (SlotIndex <= 0) return true;
    struct _RTMythSlot* Slot = MythFindSlot(Character, PageIndex, (UInt8)SlotIndex);
    return Slot && Slot->Grade > 0;
}

Int32 RTCharacterRecalculateMythHolyPower(RTRuntimeRef Runtime, RTCharacterRef Character) {
    if (!Runtime || !Character) return 0;
    RTRuntimeDataContextRef Context = Runtime->Context;
    Int32 Total = 0;

    for (Int32 Index = 0; Index < Character->MythInfo.SlotCount && Index < RUNTIME_CHARACTER_MAX_MYTH_SLOT_COUNT; Index++) {
        struct _RTMythSlot* Slot = &Character->MythInfo.Slots[Index];
        if (Slot->Grade == 0) continue;
        Int32 Points = Slot->Tier * 20 + Slot->Grade * 10;
        if (Context && Context->MythOptTierCount > 0) {
            Points = 0;
            RTDataMythOptTierRef Tier = RTRuntimeDataMythOptTierGet(Context, Slot->Tier);
            if (Tier) {
                RTDataMythOptTierInfoRef Info = RTRuntimeDataMythOptTierInfoGet(Tier, Slot->Grade);
                if (Info) Points = Info->Point;
            }
        }
        Total += Points;
    }

    if (Context && Context->MythLockPageCount > 0) {
        RTDataMythLockPageRef Page = &Context->MythLockPageList[0];
        for (Int32 Index = 0; Index < Page->MythLockInfoCount; Index++) {
            RTDataMythLockInfoRef Lock = &Page->MythLockInfoList[Index];
            if (Lock->LockGroup <= Character->MythInfo.UnlockedLockGroup) Total += Lock->BonusScore;
        }
    }

    if (Context && Character->MythInfo.StigmaGrade > 0) {
        RTDataMythStigmaInfoRef Stigma = RTRuntimeDataMythStigmaInfoGet(Context, Character->MythInfo.StigmaGrade);
        if (Stigma) Total += Stigma->BonusPoint;
    }

    Character->MythInfo.HolyPower = Total;
    return Total;
}

static Void MythMarkDirty(RTCharacterRef Character) {
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_MYTH;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
}

Bool RTCharacterNormalizeMythState(RTRuntimeRef Runtime, RTCharacterRef Character) {
    if (!Runtime || !Runtime->Context || !Character) return false;
    if (Character->MythInfo.Level < 1) return false;

    RTRuntimeDataContextRef Context = Runtime->Context;
    Bool Changed = false;
    Int32 Level = (Int32)Character->MythInfo.Level;
    Int32 MaxLevel = MythMaxLevel(Context);
    UInt32 Rebirth = Character->MythInfo.RebirthCount;

    UInt64 BaseExp = RTCharacterGetMythCumulativeBaseExp(Context, Level, Rebirth);
    if (Level > 1 && BaseExp > 0 && Character->MythInfo.Exp < BaseExp) {
        // Formato antigo: Exp guardava apenas o resto dentro do nivel. O cliente espera MXP acumulado.
        UInt64 ReqExp = RTCharacterGetMythScaledReqExp(Context, Level, Rebirth);
        UInt64 Offset = ReqExp > 1 ? MIN(Character->MythInfo.Exp, ReqExp - 1) : 0;
        UInt64 NewExp = BaseExp + Offset;
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "Myth MXP migrated to cumulative: character=%d mlv=%d old_exp=%llu new_exp=%llu",
            Character->CharacterIndex, Level,
            (unsigned long long)Character->MythInfo.Exp, (unsigned long long)NewExp);
        Character->MythInfo.Exp = NewExp;
        Changed = true;
    }

    if (Level >= MaxLevel) {
        UInt64 MaxExp = RTCharacterGetMythCumulativeBaseExp(Context, MaxLevel, Rebirth);
        if (MaxExp > 0 && Character->MythInfo.Exp > MaxExp) {
            Character->MythInfo.Exp = MaxExp;
            Changed = true;
        }
    }

    for (Int32 Index = 0; Index < Character->MythInfo.SlotCount && Index < RUNTIME_CHARACTER_MAX_MYTH_SLOT_COUNT; Index++) {
        if (Character->MythInfo.Slots[Index].PageIndex == 1) {
            // O Myth.enc oficial usa Mastery_idx=0; o codigo antigo gravava pagina 1
            Character->MythInfo.Slots[Index].PageIndex = 0;
            Changed = true;
        }
    }

    /* Regra antiga somava EXP de Estigma antes dos 78 slots: sem Estigma aberto nao ha grau nem EXP */
    if ((Character->MythInfo.StigmaExp != 0 || Character->MythInfo.StigmaGrade != 0) && Context->MythStigmaCondCount > 0 &&
        !MythStigmaOpen(Context, Character)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Myth stigma reset (slots not complete): character=%d grade=%u exp=%d",
            Character->CharacterIndex, (UInt32)Character->MythInfo.StigmaGrade, Character->MythInfo.StigmaExp);
        Character->MythInfo.StigmaExp = 0;
        Character->MythInfo.StigmaGrade = 0;
        Changed = true;
    }

    if (Context->MythOptTierCount > 0 &&
        (Character->MythInfo.SlotCount > 0 || Character->MythInfo.UnlockedLockGroup > 0 || Character->MythInfo.StigmaGrade > 0)) {
        Int32 Before = Character->MythInfo.HolyPower;
        if (RTCharacterRecalculateMythHolyPower(Runtime, Character) != Before) Changed = true;
    }

    if (Changed) {
        MythMarkDirty(Character);
        RTCharacterInitializeAttributes(Runtime, Character);
    }
    return Changed;
}

Void RTCharacterAddMythExp(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt64 Exp
) {
    if (!Runtime || !Runtime->Context || !Character) return;
    /* MXP so depois da liberacao (missao 3663 no ONv 100, RTCharacterMythActivate) */
    if (Character->MythInfo.Level < 1 || !Exp) return;

    RTRuntimeDataContextRef Context = Runtime->Context;
    Int32 MaxLevel = MythMaxLevel(Context);
    Int32 MaxPoint = MythMaxPoint(Context);
    Bool LeveledUp = false;

    RTCharacterNormalizeMythState(Runtime, Character);

    UInt32 Rebirth = Character->MythInfo.RebirthCount;
    UInt64 MaxExp = RTCharacterGetMythCumulativeBaseExp(Context, MaxLevel, Rebirth);
    if (Character->MythInfo.Level >= MaxLevel) {
        if (MaxExp > 0 && Character->MythInfo.Exp > MaxExp) Character->MythInfo.Exp = MaxExp;
        if (!LeveledUp) return;
    } else {
        UInt64 NewExp = Character->MythInfo.Exp + Exp;
        if (MaxExp > 0 && NewExp > MaxExp) NewExp = MaxExp;
        Character->MythInfo.Exp = NewExp;
    }

    while (Character->MythInfo.Level < MaxLevel) {
        UInt64 Next = RTCharacterGetMythCumulativeBaseExp(Context, Character->MythInfo.Level + 1, Rebirth);
        if (Next == 0 || Character->MythInfo.Exp < Next) break;
        RTDataMythExpRef Row = RTRuntimeDataMythExpGet(Context, Character->MythInfo.Level);
        Int32 Gain = (Row && Row->Points > 0) ? Row->Points : 3;
        Character->MythInfo.Level++;
        Character->MythInfo.Points = MIN(MaxPoint, Character->MythInfo.Points + Gain);
        LeveledUp = true;
        LogMessageFormat(LOG_LEVEL_INFO, "Myth level up: character=%d level=%d points=%d",
            Character->CharacterIndex, Character->MythInfo.Level, Character->MythInfo.Points);
    }

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (LeveledUp) {
        RTRuntimeBroadcastEvent(
            Runtime,
            RUNTIME_EVENT_CHARACTER_MYTH_LEVEL_UP,
            World,
            kEntityNull,
            Character->ID,
            Character->Movement.PositionCurrent.X,
            Character->Movement.PositionCurrent.Y
        );
    }

    // O S2C 2929 carrega o MXP TOTAL acumulado (o cliente calcula o delta sozinho)
    RTEventData EventData = { 0 };
    EventData.Myth.Exp = Character->MythInfo.Exp;
    EventData.Myth.Level = Character->MythInfo.Level;
    RTRuntimeBroadcastEventData(
        Runtime,
        RUNTIME_EVENT_CHARACTER_MYTH_EXP,
        World,
        kEntityNull,
        Character->ID,
        Character->Movement.PositionCurrent.X,
        Character->Movement.PositionCurrent.Y,
        EventData
    );

    MythMarkDirty(Character);
}

static RTMythDraw MythDraw = NULL;
static Void* MythDrawContext = NULL;

Void RTCharacterMythSetDraw(RTMythDraw Draw, Void* Context) {
    MythDraw = Draw;
    MythDrawContext = Context;
}

static Bool MythDrawTicket(UInt32 Bound, UInt32* Ticket) {
    if (!Bound || !Ticket) return false;
    if (MythDraw) return MythDraw(MythDrawContext, Bound, Ticket) && *Ticket < Bound;
    if (!MythSeed) MythSeed = (Int32)GetTimestamp();
    *Ticket = (UInt32)RandomRange(&MythSeed, 0, (Int32)Bound - 1);
    return *Ticket < Bound;
}

static RTDataMythRollPoolRef MythRollPoolForSlot(RTRuntimeDataContextRef Rates, Int32 PageIndex, Int32 SlotIndex) {
    for (Int32 Index = 0; Index < Rates->MythRollSlotCount; Index++) {
        RTDataMythRollSlotRef Row = &Rates->MythRollSlotList[Index];
        if (Row->PageIndex == PageIndex && Row->SlotIndex == SlotIndex) {
            return RTRuntimeDataMythRollPoolGet(Rates, Row->PoolIndex);
        }
    }
    return NULL;
}

RTDataMythRollPoolRef RTCharacterMythGetRollPool(RTRuntimeDataContextRef Context, Int32 PageIndex, Int32 SlotIndex) {
    return Context ? MythRollPoolForSlot(Context, PageIndex, SlotIndex) : NULL;
}

static UInt64 MythRollPoolWeight(RTDataMythRollPoolRef Pool) {
    UInt64 Total = 0;
    for (Int32 Index = 0; Index < Pool->MythRollEntryCount; Index++) {
        if (Pool->MythRollEntryList[Index].Weight > 0) Total += (UInt64)Pool->MythRollEntryList[Index].Weight;
    }
    return Total;
}

/* Um sorteio por pool define forca, valor, tier e grau juntos (Opt_Pool oficial) */
static RTDataMythRollEntryRef MythRollEntry(RTRuntimeDataContextRef Context, Int32 PageIndex, Int32 SlotIndex) {
    RTDataMythRollPoolRef Pool = MythRollPoolForSlot(Context, PageIndex, SlotIndex);
    if (!Pool) return NULL;
    UInt64 Total = MythRollPoolWeight(Pool);
    UInt32 Ticket = 0;
    if (!Total || Total > UINT32_MAX || !MythDrawTicket((UInt32)Total, &Ticket)) return NULL;
    for (Int32 Index = 0; Index < Pool->MythRollEntryCount; Index++) {
        RTDataMythRollEntryRef Entry = &Pool->MythRollEntryList[Index];
        if (Entry->Weight <= 0) continue;
        if (Ticket < (UInt32)Entry->Weight) return Entry;
        Ticket -= (UInt32)Entry->Weight;
    }
    return NULL;
}

Bool RTCharacterMythValidateRollPool(RTRuntimeDataContextRef Data, RTRuntimeDataContextRef Rates) {
    if (!Data || !Rates || Data->MythSlotPageCount <= 0 || Rates->MythRollSlotCount <= 0) return false;
    for (Int32 Page = 0; Page < Data->MythSlotPageCount; Page++) {
        RTDataMythSlotPageRef SlotPage = &Data->MythSlotPageList[Page];
        for (Int32 Index = 0; Index < SlotPage->MythSlotInfoCount; Index++) {
            RTDataMythSlotInfoRef SlotInfo = &SlotPage->MythSlotInfoList[Index];
            RTDataMythRollPoolRef Pool = MythRollPoolForSlot(Rates, SlotPage->MasteryIndex, SlotInfo->SlotIndex);
            RTDataMythSlotValueRef SlotValue = RTRuntimeDataMythSlotValueGet(Data, SlotInfo->SlotIndex);
            if (!Pool || !SlotValue || Pool->MythRollEntryCount <= 0) return false;
            UInt64 Total = MythRollPoolWeight(Pool);
            if (!Total || Total > UINT32_MAX) return false;
            for (Int32 EntryIndex = 0; EntryIndex < Pool->MythRollEntryCount; EntryIndex++) {
                RTDataMythRollEntryRef Entry = &Pool->MythRollEntryList[EntryIndex];
                if (Entry->Weight < 0 || Entry->Grade < 1 || Entry->Grade > 255 || Entry->Tier < 1 || Entry->Tier > 255) return false;
                RTDataMythOptTierRef Tier = RTRuntimeDataMythOptTierGet(Data, Entry->Tier);
                if (!Tier || !RTRuntimeDataMythOptTierInfoGet(Tier, Entry->Grade)) return false;
                Bool Allowed = false;
                for (Int32 Force = 0; Force < SlotValue->MythSlotForceValueCount; Force++) {
                    RTDataMythSlotForceValueRef Range = &SlotValue->MythSlotForceValueList[Force];
                    if (Range->ForceID == Entry->ForceID && Range->ValueType == Entry->ValueType &&
                        Entry->Value >= Range->MinValue && Entry->Value <= Range->MaxValue) {
                        Allowed = true;
                        break;
                    }
                }
                if (!Allowed) return false;
            }
        }
    }
    return true;
}

/* Estigma aberto = todos os slots (Stigma_Cond Open_Slot, 78) ja tem propriedade */
static Bool MythStigmaOpen(RTRuntimeDataContextRef Context, RTCharacterRef Character) {
    if (!Context) return false;
    Int32 OpenSlot = Context->MythStigmaCondCount > 0 ? Context->MythStigmaCondList[0].OpenSlot : RUNTIME_CHARACTER_MAX_MYTH_SLOT_COUNT;
    Int32 Learned = 0;
    for (Int32 Index = 0; Index < Character->MythInfo.SlotCount && Index < RUNTIME_CHARACTER_MAX_MYTH_SLOT_COUNT; Index++) {
        if (Character->MythInfo.Slots[Index].PageIndex == 0 && Character->MythInfo.Slots[Index].Grade > 0) Learned++;
    }
    return OpenSlot > 0 && Learned >= OpenSlot;
}

/* So o MPT gasto depois de abrir o Estigma vira EXP de Estigma (Mr. Wormy: "after you unlocked all Myth Mastery Slots");
   Open_value e o custo de cada grau (grau 0 -> 1 = 1155, depois 74...3646; grau 150 = maximo) */
static Void MythAdvanceStigma(RTRuntimeDataContextRef Context, RTCharacterRef Character, Int32 CostPoint, Bool WasOpen) {
    if (!Context || !WasOpen || CostPoint <= 0) return;
    Character->MythInfo.StigmaExp += CostPoint;

    while (true) {
        RTDataMythStigmaInfoRef Row = RTRuntimeDataMythStigmaInfoGet(Context, Character->MythInfo.StigmaGrade);
        RTDataMythStigmaInfoRef Next = RTRuntimeDataMythStigmaInfoGet(Context, Character->MythInfo.StigmaGrade + 1);
        if (!Row || !Next || Row->OpenValue <= 0 || Character->MythInfo.StigmaExp < Row->OpenValue) break;
        Character->MythInfo.StigmaExp -= Row->OpenValue;
        Character->MythInfo.StigmaGrade++;
    }
}

Bool RTCharacterMythLearnSlot(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 PageIndex,
    UInt8 SlotIndex
) {
    if (!Runtime || !Character) return false;
    if (SlotIndex < 1 || SlotIndex > RUNTIME_CHARACTER_MAX_MYTH_SLOT_COUNT) return false;
    if (Character->MythInfo.Level < 1) return false;

    RTRuntimeDataContextRef Context = Runtime->Context;
    RTDataMythSlotPageRef SlotPage = NULL;
    if (Context && Context->MythSlotPageCount > 0) {
        SlotPage = RTRuntimeDataMythSlotPageGet(Context, PageIndex);
        if (!SlotPage) SlotPage = &Context->MythSlotPageList[0];
    }
    RTDataMythSlotInfoRef SlotInfo = SlotPage ? RTRuntimeDataMythSlotInfoGet(SlotPage, SlotIndex) : NULL;
    RTDataMythSlotValueRef SlotValue = (SlotInfo && Context) ? RTRuntimeDataMythSlotValueGet(Context, SlotIndex) : NULL;

    struct _RTMythSlot* Slot = MythFindSlot(Character, PageIndex, SlotIndex);
    Bool IsNew = Slot == NULL;

    if (SlotInfo) {
        if (!SlotValue || SlotValue->MythSlotForceValueCount <= 0) return false;
        if (SlotInfo->LockGroup > Character->MythInfo.UnlockedLockGroup) return false;
        if (!MythSlotIsLearned(Character, PageIndex, SlotInfo->PreSlot)) return false;
        if (!MythSlotIsLearned(Character, PageIndex, SlotInfo->PreSlot2)) return false;
        if (Character->MythInfo.Points < SlotInfo->CostPoint) return false;
        if (IsNew && Character->MythInfo.SlotCount >= RUNTIME_CHARACTER_MAX_MYTH_SLOT_COUNT) return false;

        /* Sem o pool oficial carregado o slot e recusado sem gastar pontos */
        RTDataMythRollEntryRef Rolled = MythRollEntry(Context, SlotPage->MasteryIndex, SlotIndex);
        if (!Rolled) return false;

        Int32 CostPoint = SlotInfo->CostPoint;
        Bool StigmaWasOpen = MythStigmaOpen(Context, Character);
        if (IsNew) {
            Slot = &Character->MythInfo.Slots[Character->MythInfo.SlotCount++];
            memset(Slot, 0, sizeof(*Slot));
            memset(&Character->MythInfo.RestoreSlot, 0, sizeof(struct _RTMythSlot));
            Character->MythInfo.HasRestoreSlot = 0;
        } else if (Slot->Grade > 0) {
            Character->MythInfo.RestoreSlot = *Slot;
            Character->MythInfo.HasRestoreSlot = 1;
        } else {
            memset(&Character->MythInfo.RestoreSlot, 0, sizeof(struct _RTMythSlot));
            Character->MythInfo.HasRestoreSlot = 0;
        }
        Character->MythInfo.Points -= CostPoint;

        Slot->PageIndex = PageIndex;
        Slot->SlotIndex = SlotIndex;
        Slot->Tier = (UInt8)Rolled->Tier;
        Slot->Grade = (UInt8)Rolled->Grade;
        Slot->ForceID = (UInt32)Rolled->ForceID;
        Slot->Value = Rolled->Value;

        MythAdvanceStigma(Context, Character, CostPoint, StigmaWasOpen);
    } else {
        // Sem Myth.enc carregado (testes leves): comportamento minimo
        Int32 CostPoint = 3;
        if (Character->MythInfo.Points < CostPoint) return false;
        if (IsNew) {
            if (Character->MythInfo.SlotCount >= RUNTIME_CHARACTER_MAX_MYTH_SLOT_COUNT) return false;
            Slot = &Character->MythInfo.Slots[Character->MythInfo.SlotCount++];
            memset(Slot, 0, sizeof(*Slot));
        }
        Character->MythInfo.Points -= CostPoint;
        Slot->PageIndex = PageIndex;
        Slot->SlotIndex = SlotIndex;
        Slot->Tier = 74;
        Slot->Grade = 1;
        Slot->ForceID = 1;
        Slot->Value = 10;
    }

    RTCharacterRecalculateMythHolyPower(Runtime, Character);
    RTCharacterInitializeAttributes(Runtime, Character);
    MythMarkDirty(Character);
    return true;
}

Bool RTCharacterMythRestoreSlot(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 RestoreFlag,
    UInt8 PageIndex,
    UInt8 SlotIndex,
    Int32 ItemSlotCount,
    const UInt16* InventorySlots
) {
    if (!Runtime || !Character || Character->MythInfo.Level < 1) return false;
    struct _RTMythSlot* Active = MythFindSlot(Character, PageIndex, SlotIndex);
    if (!Active) return false;

    if (RestoreFlag == 0) {
        Character->MythInfo.HasRestoreSlot = 0;
        memset(&Character->MythInfo.RestoreSlot, 0, sizeof(struct _RTMythSlot));
        MythMarkDirty(Character);
        return true;
    }
    if (RestoreFlag != 1) return false;

    struct _RTMythSlot* Saved = &Character->MythInfo.RestoreSlot;
    if (!Character->MythInfo.HasRestoreSlot || Saved->PageIndex != PageIndex ||
        Saved->SlotIndex != SlotIndex || Saved->Grade == 0) return false;

    RTRuntimeDataContextRef Context = Runtime->Context;
    Int32 Cost = 22;
    UInt32 ItemID = RUNTIME_CHARACTER_MYTH_RESTORE_ITEM_DEFAULT;
    if (Context) {
        RTDataMythSlotPageRef Page = Context->MythSlotPageCount > 0 ? RTRuntimeDataMythSlotPageGet(Context, PageIndex) : NULL;
        if (!Page && Context->MythSlotPageCount > 0) Page = &Context->MythSlotPageList[0];
        RTDataMythSlotInfoRef Info = Page ? RTRuntimeDataMythSlotInfoGet(Page, SlotIndex) : NULL;
        if (Info) Cost = Info->RestoreCost;
        if (Context->MythRestoreItemCount > 0 && Context->MythRestoreItemList[0].ItemID) {
            ItemID = Context->MythRestoreItemList[0].ItemID;
        }
    }

    if (ItemSlotCount <= 0 || ItemSlotCount > 16 || !InventorySlots) return false;
    UInt16 Slots[16];
    for (Int32 Index = 0; Index < ItemSlotCount; Index++) {
        for (Int32 Other = 0; Other < Index; Other++) {
            if (InventorySlots[Index] == InventorySlots[Other]) return false; // slot repetido
        }
        Slots[Index] = InventorySlots[Index];
    }

    if (!RTInventoryCanConsumeStackableItems(Runtime, &Character->InventoryInfo, ItemID, Cost, (UInt16)ItemSlotCount, Slots)) {
        return false;
    }
    RTInventoryConsumeStackableItems(Runtime, &Character->InventoryInfo, ItemID, Cost, (UInt16)ItemSlotCount, Slots);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;

    *Active = *Saved;
    Character->MythInfo.HasRestoreSlot = 0;
    memset(Saved, 0, sizeof(struct _RTMythSlot));

    RTCharacterRecalculateMythHolyPower(Runtime, Character);
    RTCharacterInitializeAttributes(Runtime, Character);
    MythMarkDirty(Character);
    return true;
}

Bool RTCharacterMythUnlockLockGroup(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 PageIndex,
    UInt8 LockGroup
) {
    if (!Runtime || !Character || Character->MythInfo.Level < 1) return false;
    if (LockGroup != Character->MythInfo.UnlockedLockGroup + 1) return false;

    RTRuntimeDataContextRef Context = Runtime->Context;
    if (!Context) return false;
    RTDataMythLockPageRef Page = Context->MythLockPageCount > 0 ? RTRuntimeDataMythLockPageGet(Context, PageIndex) : NULL;
    if (!Page && Context->MythLockPageCount > 0) Page = &Context->MythLockPageList[0];
    RTDataMythLockInfoRef Lock = Page ? RTRuntimeDataMythLockInfoGet(Page, LockGroup) : NULL;
    if (!Lock) return false;
    if (Character->MythInfo.HolyPower < Lock->OpenScore) return false;

    Character->MythInfo.UnlockedLockGroup = LockGroup;
    RTCharacterRecalculateMythHolyPower(Runtime, Character);
    RTCharacterInitializeAttributes(Runtime, Character);
    MythMarkDirty(Character);
    return true;
}

Bool RTCharacterMythReset(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
) {
    if (!Runtime || !Character) return false;
    RTRuntimeDataContextRef Context = Runtime->Context;

    Int32 MinLevel = RUNTIME_CHARACTER_MIN_MYTH_RESET_LEVEL;
    if (Context && Context->MythResetConditionCount > 0 && Context->MythResetConditionList[0].MinLevel > 0) {
        MinLevel = Context->MythResetConditionList[0].MinLevel;
    }
    if (Character->MythInfo.Level < MinLevel) return false;

    Int32 MaxPoint = MythMaxPoint(Context);
    Character->MythInfo.RebirthCount++;
    Character->MythInfo.Level = 1;
    Character->MythInfo.Exp = 0;
    Character->MythInfo.HasRestoreSlot = 0;
    memset(&Character->MythInfo.RestoreSlot, 0, sizeof(struct _RTMythSlot));

    Int32 Condition = 5;
    Int32 Bonus = 20;
    if (Context && Context->MythRepeatBonusCount > 0) {
        Condition = Context->MythRepeatBonusList[0].RepeatCondition;
        Bonus = Context->MythRepeatBonusList[0].BonusPoints;
    }
    if (Condition > 0 && (Character->MythInfo.RebirthCount % (UInt32)Condition) == 0) {
        Character->MythInfo.Points = MIN(MaxPoint, Character->MythInfo.Points + Bonus);
    }

    RTCharacterRecalculateMythHolyPower(Runtime, Character);
    RTCharacterInitializeAttributes(Runtime, Character);
    MythMarkDirty(Character);

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    RTRuntimeBroadcastEvent(
        Runtime,
        RUNTIME_EVENT_CHARACTER_MYTH_REBIRTH,
        World,
        kEntityNull,
        Character->ID,
        Character->Movement.PositionCurrent.X,
        Character->Movement.PositionCurrent.Y
    );

    LogMessageFormat(
        LOG_LEVEL_INFO,
        "Myth Reset completed: character=%d rebirths=%d points=%d holy_power=%d",
        Character->CharacterIndex,
        Character->MythInfo.RebirthCount,
        Character->MythInfo.Points,
        Character->MythInfo.HolyPower
    );
    return true;
}

static Void MythApplyForce(RTCharacterRef Character, UInt32 ForceID, Int32 Value) {
    if (!ForceID || !Value) return;
    if (ForceID == 1) {
        Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] += Value;
    } else if (ForceID == 2) {
        Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] += Value;
    } else {
        RTApplyForceEffect(Character->Attributes.Values, ForceID, Value);
    }
}

Void RTCharacterApplyMythAttributes(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
) {
    if (!Runtime || !Runtime->Context || !Character) return;
    for (Int32 i = 0; i < Character->MythInfo.SlotCount && i < RUNTIME_CHARACTER_MAX_MYTH_SLOT_COUNT; i++) {
        struct _RTMythSlot* Slot = &Character->MythInfo.Slots[i];
        if (!Slot->SlotIndex || !Slot->ForceID || !Slot->Value) continue;
        MythApplyForce(Character, Slot->ForceID, Slot->Value);
    }

    if (Character->MythInfo.Level >= 1) {
        RTRuntimeDataContextRef Context = Runtime->Context;
        for (Int32 i = 0; i < Context->MythGradeInfoCount; i++) {
            RTDataMythGradeInfoRef Grade = &Context->MythGradeInfoList[i];
            if (Character->MythInfo.HolyPower < Grade->GradePoint) continue;
            MythApplyForce(Character, (UInt32)Grade->ForceID, Grade->Value);
        }
    }
}

UInt64 RTCharacterMythExpForDungeon(
    RTRuntimeDataContextRef Context,
    Int32 DungeonID,
    Int32 HardMode,
    UInt64 Exp
) {
    if (!Context || DungeonID <= 0 || !Exp) return 0;
    for (Int32 Index = 0; Index < Context->MythMxpDungeonCount; Index++) {
        RTDataMythMxpDungeonRef Row = &Context->MythMxpDungeonList[Index];
        if (Row->DungeonID != DungeonID || Row->HardMode != (HardMode ? 1 : 0)) continue;
        if (Row->WeightExp <= 0) return 0;
        UInt64 Weight = (UInt64)Row->WeightExp;
        /* Exp x W / 100 sem estourar 64 bits (mesma ordem do oficial: quociente e resto por 100) */
        return (Exp / 100) * Weight + ((Exp % 100) * Weight) / 100;
    }
    return 0;
}

Bool RTCharacterMythValidateMxpDungeons(RTRuntimeDataContextRef Data, RTRuntimeDataContextRef Rates) {
    if (!Data || !Rates || Rates->MythMxpDungeonCount <= 0) return false;
    for (Int32 Index = 0; Index < Rates->MythMxpDungeonCount; Index++) {
        RTDataMythMxpDungeonRef Row = &Rates->MythMxpDungeonList[Index];
        if (Row->DungeonID <= 0 || Row->WeightExp <= 0 || (Row->HardMode != 0 && Row->HardMode != 1)) return false;
        for (Int32 Other = 0; Other < Index; Other++) {
            if (Rates->MythMxpDungeonList[Other].DungeonID == Row->DungeonID &&
                Rates->MythMxpDungeonList[Other].HardMode == Row->HardMode) return false;
        }
    }
    for (Int32 Mode = 0; Mode < Data->MythGetMxpModeCount; Mode++) {
        RTDataMythGetMxpModeRef Group = &Data->MythGetMxpModeList[Mode];
        for (Int32 Index = 0; Index < Group->MythGetMxpDungeonCount; Index++) {
            Bool Found = false;
            for (Int32 Row = 0; Row < Rates->MythMxpDungeonCount && !Found; Row++) {
                Found = Rates->MythMxpDungeonList[Row].DungeonID == Group->MythGetMxpDungeonList[Index].DungeonID &&
                    Rates->MythMxpDungeonList[Row].HardMode == (Group->HardMode ? 1 : 0);
            }
            if (!Found) return false;
        }
    }
    return true;
}

Void RTCharacterAddMonsterExp(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt64 Exp
) {
    if (!Runtime || !Character || !Exp) return;
    if (Character->MythInfo.Level < 1) {
        RTCharacterAddExp(Runtime, Character, Exp);
        return;
    }

    /* Mitico liberado: o abate nao gera OXP; so gera MXP dentro das dungeons do Get_Mxp.
       Modo dificil da instancia ainda nao identificado no emulador: usa a entrada do modo normal. */
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    Int32 DungeonID = World ? World->DungeonID : 0;
    UInt64 Mxp = RTCharacterMythExpForDungeon(Runtime->Context, DungeonID, 0, Exp);
    if (Mxp) RTCharacterAddMythExp(Runtime, Character, Mxp);
}
