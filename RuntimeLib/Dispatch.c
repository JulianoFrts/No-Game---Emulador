#include "Dispatch.h"
#include "Character.h"
#include "Inventory.h"
#include "Runtime.h"

#define DISPATCH_GROUP_COUNT 5
#define DISPATCH_TIME_COUNT 6
#define DISPATCH_MISSION_GRADE_COUNT 9
#define DISPATCH_TYPE_COUNT 4
#define DISPATCH_ATTRIBUTE_COUNT 6

/* MissionType do Dispatch.xml */
enum { DISPATCH_TYPE_BATTLE, DISPATCH_TYPE_GATHER, DISPATCH_TYPE_RESEARCH, DISPATCH_TYPE_PRODUCTION };

/* Dispatch.xml, Grade: NeedExp */
static const Int64 kDispatchNeedExp[RUNTIME_DISPATCH_MAX_GRADE] = {
    24000, 34000, 60000, 112000, 1451520, 2494800, 2948400, 3175200, 4989600, 7600000,
    9120000, 10640000, 12160000, 15200000, 26100000, 31320000, 36540000, 41760000, 52200000, 1,
};

/* Dispatch.xml, Group e Map (3 mapas por grupo, o 5 tem so o mapa 12) */
static const struct { Int32 GradeMin, MissionCount, SlotCount, OpenService, Exp, Crystal, ExtraCrystal, ExtraRate; }
kDispatchGroups[DISPATCH_GROUP_COUNT] = {
    { 1, 4, 5, 0, 100, 10, 5, 20 },
    { 3, 5, 6, 1, 300, 20, 10, 30 },
    { 5, 6, 7, 2, 800, 40, 20, 40 },
    { 7, 6, 7, 3, 1600, 80, 40, 50 },
    { 9, 7, 7, 4, 3000, 160, 80, 60 },
};

static const struct { Int32 Seconds, Rest, Value; } kDispatchTimes[DISPATCH_TIME_COUNT] = {
    { 3600, 1800, 1 }, { 7200, 3600, 2 }, { 14400, 7200, 4 }, { 28800, 14400, 8 }, { 57600, 28800, 16 }, { 79200, 39600, 22 },
};

static const struct { Int32 PetMin, PetMax, Conditions, Reward1, Reward2, Special, BaseExp; }
kDispatchMissionGrades[DISPATCH_MISSION_GRADE_COUNT] = {
    { 1, 3, 1, 5, 0, 0, 20 }, { 2, 4, 1, 5, 0, 0, 30 }, { 2, 5, 2, 10, 5, 0, 40 },
    { 3, 5, 2, 10, 5, 0, 50 }, { 3, 5, 3, 20, 10, 2, 60 }, { 4, 5, 3, 20, 10, 3, 70 },
    { 4, 5, 4, 40, 20, 4, 80 }, { 5, 5, 4, 40, 20, 5, 90 }, { 5, 5, 4, 80, 40, 6, 100 },
};

static const struct { Int32 Bonus; UInt32 Item; } kDispatchTypes[DISPATCH_TYPE_COUNT] = {
    { 10, 33558501 }, { 5, 33558503 }, { 10, 33558502 }, { 5, 33558504 },
};

/* ConditionReward: chances (%) pelo numero de condicoes adicionais cumpridas */
static const struct { Int32 Reward1, Reward2, Special; } kDispatchConditionRates[RUNTIME_DISPATCH_CONDITION_COUNT] = {
    { 0, 0, 0 }, { 20, 0, 0 }, { 30, 10, 0 }, { 40, 20, 10 }, { 50, 30, 20 },
};

static const UInt32 kDispatchRefreshCosts[] = { 0, 200000, 400000, 800000, 1500000, 3000000 };

static Int32 DispatchClamp(Int32 Value, Int32 Max) {
    return Value < 0 ? 0 : Value > Max ? Max : Value;
}

/* Bonus do grau e do laboratorio: FCode 236 (EXP), 237 (tempo de despacho) e 238 (descanso) */
static Int32 DispatchExpBonus(const struct _RTDispatchInfo* Info) { return DispatchClamp(Info->Grade, 10) + RTDispatchLabForceCode(Info, 236); }
static Int32 DispatchTimeBonus(const struct _RTDispatchInfo* Info) { return DispatchClamp(Info->Grade - 5, 10) + RTDispatchLabForceCode(Info, 237); }
static Int32 DispatchRestBonus(const struct _RTDispatchInfo* Info) { return DispatchClamp(Info->Grade - 15, 5) + RTDispatchLabForceCode(Info, 238); }

static Int32 DispatchGroup(Int32 Map) { return Map / 3; }

/* As areas II a V abrem com os servicos 1 a 4 do laboratorio */
static Bool DispatchMapIsOpen(const struct _RTDispatchInfo* Info, Int32 Map) {
    if (Map < 0 || Map >= RUNTIME_DISPATCH_MAP_COUNT) return false;
    const Int32 Service = kDispatchGroups[DispatchGroup(Map)].OpenService;
    return !Service || RTDispatchLabService(Info, Service) > 0;
}

/* Quanto o grau das missoes pode passar do minimo da area: servicos 5 a 8 para as areas I a IV; a V nao tem (0x140119E2C) */
static Int32 DispatchMissionGradeRange(const struct _RTDispatchInfo* Info, Int32 Group) {
    return Group < 4 ? RTDispatchLabService(Info, 5 + Group) : 0;
}

/* Conta do cliente em 0x14011954C: divide antes e depois, sem perder a ordem dos arredondamentos */
static Int64 DispatchPercent(Int64 Value, Int64 Percent) {
    return Percent * (Value / 100) + Percent * (Value % 100) / 100;
}

/* 0x1401193B4 */
static Int64 DispatchReduceTime(Int64 Seconds, Int32 Percent) {
    return Seconds - Percent * (Seconds / 100) - Percent * (Seconds % 100) / 100;
}

static Int32 DispatchFindMission(const struct _RTDispatchInfo* Info, Int32 Map, Int32 Slot) {
    for (Int32 Index = 0; Index < Info->MissionCount; Index++) {
        if (Info->Missions[Index].Map == Map && Info->Missions[Index].Slot == Slot) return Index;
    }
    return -1;
}

static Void DispatchRemoveMission(struct _RTDispatchInfo* Info, Int32 Index) {
    Info->MissionCount--;
    memmove(&Info->Missions[Index], &Info->Missions[Index + 1], sizeof(Info->Missions[0]) * (Info->MissionCount - Index));
    memset(&Info->Missions[Info->MissionCount], 0, sizeof(Info->Missions[0]));
}

static Int32 DispatchCountPets(const UInt32 Pets[RUNTIME_DISPATCH_MAX_PETS]) {
    Int32 Count = 0;
    for (Int32 Index = 0; Index < RUNTIME_DISPATCH_MAX_PETS; Index++) if (Pets[Index]) Count++;
    return Count;
}

/* Atributos do pet: Options 4, 6 e 8 do item, que o cliente guarda em +632, +640 e +648 e usa em 0x1402788DC */
static Int32 DispatchCountAttribute(RTRuntimeRef Runtime, const UInt32 Pets[RUNTIME_DISPATCH_MAX_PETS], Int32 Attribute) {
    Int32 Count = 0;
    for (Int32 Index = 0; Index < RUNTIME_DISPATCH_MAX_PETS; Index++) {
        RTItemDataRef Data = Pets[Index] ? RTRuntimeGetItemDataByIndex(Runtime, (Int32)Pets[Index]) : NULL;
        if (Data && (Data->Options[4] == Attribute || Data->Options[6] == Attribute || Data->Options[8] == Attribute)) Count++;
    }
    return Count;
}

static Bool DispatchConditionIsMet(RTRuntimeRef Runtime, const struct _RTDispatchInfo* Info, const struct _RTDispatchMission* Mission,
    const UInt32 Pets[RUNTIME_DISPATCH_MAX_PETS], Int32 Condition) {
    const struct _RTDispatchCondition* Values = &Mission->Conditions[Condition];
    if (!(Mission->ConditionMask & (1 << Condition))) return false;
    switch (Condition) {
        case 0: return DispatchCountPets(Pets) >= Values->Value1;
        case 1:
        case 3: return DispatchCountAttribute(Runtime, Pets, Values->Value1) >= Values->Value2;
        case 2:
            for (Int32 Index = 0; Index < RUNTIME_DISPATCH_MAX_PETS; Index++) if (Pets[Index] == (UInt32)Values->Value1) return true;
            return false;
        default: return Info->Grade >= Values->Value1;
    }
}

Void RTDispatchReset(struct _RTDispatchInfo* Info) {
    memset(Info, 0, sizeof(*Info));
    Info->Grade = 1;
}

Bool RTDispatchValidate(const struct _RTDispatchInfo* Info) {
    if (Info->Grade < 1 || Info->Grade > RUNTIME_DISPATCH_MAX_GRADE || Info->Exp < 0 ||
        Info->Exp >= kDispatchNeedExp[Info->Grade - 1]) return false;
    if (Info->RefreshCount < 0 || Info->RefreshCount > UINT8_MAX || Info->RefreshDay < 0) return false;
    if (Info->MissionCount < 0 || Info->MissionCount > RUNTIME_DISPATCH_MAX_MISSIONS) return false;
    if (Info->RestCount < 0 || Info->RestCount > RUNTIME_DISPATCH_MAX_RESTS) return false;
    for (Int32 Index = 0; Index < RUNTIME_DISPATCH_CRYSTAL_COUNT; Index++) if (Info->Crystals[Index] < 0) return false;

    for (Int32 Index = 0; Index < Info->MissionCount; Index++) {
        const struct _RTDispatchMission* Mission = &Info->Missions[Index];
        if (Mission->Map >= RUNTIME_DISPATCH_MAP_COUNT || Mission->Slot >= kDispatchGroups[DispatchGroup(Mission->Map)].SlotCount ||
            Mission->Grade < 1 || Mission->Grade > DISPATCH_MISSION_GRADE_COUNT || Mission->Type >= DISPATCH_TYPE_COUNT ||
            Mission->TimeIndex < 1 || Mission->TimeIndex > DISPATCH_TIME_COUNT ||
            !(Mission->ConditionMask & 1) || Mission->ConditionMask >= (1 << RUNTIME_DISPATCH_CONDITION_COUNT)) return false;
        if (DispatchFindMission(Info, Mission->Map, Mission->Slot) != Index) return false;
        if (Mission->EndTime < 0 || Mission->RestEndTime < Mission->EndTime ||
            !Mission->EndTime != !DispatchCountPets(Mission->Pets)) return false;
    }
    for (Int32 Index = 0; Index < Info->RestCount; Index++) {
        if (!Info->Rests[Index].Pet || Info->Rests[Index].EndTime <= 0) return false;
    }
    return RTDispatchLabValidate(Info) && RTDispatchBuffValidate(Info) && RTDispatchShopValidate(Info);
}

Void RTDispatchUpdateTime(struct _RTDispatchInfo* Info, Int64 NowSeconds) {
    Int64 Day = (NowSeconds - RUNTIME_DISPATCH_DAY_OFFSET) / 86400;
    if (Info->RefreshDay != Day) {
        Info->RefreshDay = Day;
        Info->RefreshCount = 0;
    }
    Int32 Kept = 0;
    for (Int32 Index = 0; Index < Info->RestCount; Index++) {
        if (Info->Rests[Index].EndTime > NowSeconds) Info->Rests[Kept++] = Info->Rests[Index];
    }
    Info->RestCount = Kept;
    RTDispatchLabUpdateTime(Info, NowSeconds);
    RTDispatchBuffUpdateTime(Info, NowSeconds);
    RTDispatchShopUpdateTime(Info, NowSeconds);
}

Bool RTDispatchPetIsFree(const struct _RTDispatchInfo* Info, UInt32 Pet, Int64 NowSeconds) {
    for (Int32 Index = 0; Index < Info->MissionCount; Index++) {
        for (Int32 Slot = 0; Slot < RUNTIME_DISPATCH_MAX_PETS; Slot++) if (Info->Missions[Index].Pets[Slot] == Pet) return false;
    }
    for (Int32 Index = 0; Index < Info->RestCount; Index++) {
        if (Info->Rests[Index].Pet == Pet && Info->Rests[Index].EndTime > NowSeconds) return false;
    }
    return !RTDispatchIsSupportPet(Info, Pet);
}

/* Sorteia de 1 a Max */
static Bool DispatchRoll(const struct _RTDispatchSource* Source, Int32 Max, Int32* Value) {
    UInt32 Ticket = 0;
    if (Max < 1 || !Source->Draw(Source->Context, (UInt32)Max, &Ticket)) return false;
    *Value = (Int32)Ticket + 1;
    return true;
}

/* Cria uma missao num slot livre do mapa. As chances oficiais nao estao no cliente: tudo aqui tem a mesma chance. */
static Bool DispatchCreateMission(struct _RTDispatchInfo* Info, Int32 Map, const struct _RTDispatchSource* Source) {
    const Int32 Group = DispatchGroup(Map);
    Int32 FreeSlots[8], FreeCount = 0, Value = 0;
    if (Info->MissionCount >= RUNTIME_DISPATCH_MAX_MISSIONS) return false;
    for (Int32 Slot = 0; Slot < kDispatchGroups[Group].SlotCount; Slot++) {
        if (DispatchFindMission(Info, Map, Slot) < 0) FreeSlots[FreeCount++] = Slot;
    }

    struct _RTDispatchMission Mission = { 0 };
    Mission.Map = (UInt8)Map;
    if (!DispatchRoll(Source, FreeCount, &Value)) return false;
    Mission.Slot = (UInt8)FreeSlots[Value - 1];
    if (!DispatchRoll(Source, DispatchMissionGradeRange(Info, Group) + 1, &Value)) return false;
    Mission.Grade = (UInt8)(kDispatchGroups[Group].GradeMin + Value - 1);
    if (!DispatchRoll(Source, DISPATCH_TYPE_COUNT, &Value)) return false;
    Mission.Type = (UInt8)(Value - 1);
    if (!DispatchRoll(Source, DISPATCH_TIME_COUNT, &Value)) return false;
    Mission.TimeIndex = (UInt8)Value;

    const Int32 PetMin = kDispatchMissionGrades[Mission.Grade - 1].PetMin, PetMax = kDispatchMissionGrades[Mission.Grade - 1].PetMax;
    if (!DispatchRoll(Source, PetMax - PetMin + 1, &Value)) return false;
    const Int32 Required = PetMin + Value - 1;
    Mission.ConditionMask = 1;
    Mission.Conditions[0].Value1 = Required;

    Int32 Missing = kDispatchMissionGrades[Mission.Grade - 1].Conditions;
    for (Int32 Condition = 1; Condition < RUNTIME_DISPATCH_CONDITION_COUNT; Condition++) {
        struct _RTDispatchCondition* Values = &Mission.Conditions[Condition];
        if (!DispatchRoll(Source, RUNTIME_DISPATCH_CONDITION_COUNT - Condition, &Value)) return false;
        if (Value > Missing) continue;
        Missing--;
        Mission.ConditionMask |= (UInt8)(1 << Condition);
        switch (Condition) {
            case 1:
            case 3: {
                /* A condicao 3 usa um atributo diferente do da condicao 1 */
                const Int32 Used = Condition == 3 ? Mission.Conditions[1].Value1 : 0;
                if (!DispatchRoll(Source, DISPATCH_ATTRIBUTE_COUNT - (Used ? 1 : 0), &Value)) return false;
                Values->Value1 = Used && Value >= Used ? Value + 1 : Value;
                if (!DispatchRoll(Source, MIN(Required, 3), &Value)) return false;
                Values->Value2 = Value;
                break;
            }
            case 2:
                if (!DispatchRoll(Source, Source->PetCount, &Value)) return false;
                Values->Value1 = (Int32)Source->Pets[Value - 1];
                break;
            default:
                /* Ate 5 graus acima do atual, para a condicao continuar possivel */
                if (!DispatchRoll(Source, MIN(RUNTIME_DISPATCH_MAX_GRADE, Info->Grade + 5), &Value)) return false;
                Values->Value1 = Value;
                break;
        }
    }
    Info->Missions[Info->MissionCount++] = Mission;
    return true;
}

static Bool DispatchFillMap(struct _RTDispatchInfo* Info, Int32 Map, const struct _RTDispatchSource* Source) {
    Int32 Count = 0;
    for (Int32 Index = 0; Index < Info->MissionCount; Index++) if (Info->Missions[Index].Map == Map) Count++;
    for (; Count < kDispatchGroups[DispatchGroup(Map)].MissionCount; Count++) {
        if (!DispatchCreateMission(Info, Map, Source)) return false;
    }
    return true;
}

Bool RTDispatchFill(struct _RTDispatchInfo* Info, const struct _RTDispatchSource* Source) {
    for (Int32 Map = 0; Map < RUNTIME_DISPATCH_MAP_COUNT; Map++) {
        if (DispatchMapIsOpen(Info, Map) && !DispatchFillMap(Info, Map, Source)) return false;
    }
    return true;
}

UInt64 RTDispatchRefreshCost(const struct _RTDispatchInfo* Info) {
    const Int32 Last = (Int32)(sizeof(kDispatchRefreshCosts) / sizeof(kDispatchRefreshCosts[0])) - 1;
    return kDispatchRefreshCosts[DispatchClamp(Info->RefreshCount, Last)];
}

UInt32 RTDispatchRefresh(struct _RTDispatchInfo* Info, Int32 Map, const struct _RTDispatchSource* Source) {
    if (Map < 0 || Map >= RUNTIME_DISPATCH_MAP_COUNT) return RUNTIME_DISPATCH_INVALID;
    if (!DispatchMapIsOpen(Info, Map)) return RUNTIME_DISPATCH_MAP_LOCKED;
    Int32 Removed = 0;
    for (Int32 Index = Info->MissionCount - 1; Index >= 0; Index--) {
        if (Info->Missions[Index].Map != Map || Info->Missions[Index].EndTime) continue;
        DispatchRemoveMission(Info, Index);
        Removed++;
    }
    if (!Removed) return RUNTIME_DISPATCH_INVALID;
    if (!DispatchFillMap(Info, Map, Source)) return RUNTIME_DISPATCH_FAILED;
    if (Info->RefreshCount < UINT8_MAX) Info->RefreshCount++;
    return RUNTIME_DISPATCH_SUCCESS;
}

UInt32 RTDispatchSend(RTRuntimeRef Runtime, struct _RTDispatchInfo* Info, Int32 Map, Int32 Slot,
    const UInt32 Pets[RUNTIME_DISPATCH_MAX_PETS], Int64 NowSeconds) {
    if (!DispatchMapIsOpen(Info, Map)) return RUNTIME_DISPATCH_MAP_LOCKED;
    Int32 Found = DispatchFindMission(Info, Map, Slot);
    if (Found < 0) return RUNTIME_DISPATCH_NO_MISSION;
    struct _RTDispatchMission* Mission = &Info->Missions[Found];
    if (Mission->EndTime) return RUNTIME_DISPATCH_FAILED;

    Int32 Running = 0;
    for (Int32 Index = 0; Index < Info->MissionCount; Index++) if (Info->Missions[Index].EndTime) Running++;
    if (Running >= RUNTIME_DISPATCH_BASE_RUNNING + RTDispatchLabService(Info, 9)) return RUNTIME_DISPATCH_FAILED;

    for (Int32 Index = 0; Index < RUNTIME_DISPATCH_MAX_PETS; Index++) {
        if (!Pets[Index]) continue;
        if (!RTRuntimeGetItemDataByIndex(Runtime, (Int32)Pets[Index])) return RUNTIME_DISPATCH_PET_UNAVAILABLE;
        for (Int32 Other = 0; Other < Index; Other++) if (Pets[Other] == Pets[Index]) return RUNTIME_DISPATCH_INVALID;
        if (!RTDispatchPetIsFree(Info, Pets[Index], NowSeconds)) return RUNTIME_DISPATCH_PET_UNAVAILABLE;
    }
    if (!DispatchCountPets(Pets) || !DispatchConditionIsMet(Runtime, Info, Mission, Pets, 0)) return RUNTIME_DISPATCH_CONDITIONS;

    memcpy(Mission->Pets, Pets, sizeof(Mission->Pets));
    Mission->EndTime = NowSeconds + DispatchReduceTime(kDispatchTimes[Mission->TimeIndex - 1].Seconds, DispatchTimeBonus(Info));
    Mission->RestEndTime = Mission->EndTime + DispatchReduceTime(kDispatchTimes[Mission->TimeIndex - 1].Rest, DispatchRestBonus(Info));
    return RUNTIME_DISPATCH_SUCCESS;
}

UInt32 RTDispatchCancel(struct _RTDispatchInfo* Info, Int32 Map, Int32 Slot, Int64 NowSeconds) {
    Int32 Found = DispatchFindMission(Info, Map, Slot);
    if (Found < 0) return RUNTIME_DISPATCH_NO_MISSION;
    struct _RTDispatchMission* Mission = &Info->Missions[Found];
    if (!Mission->EndTime || Mission->EndTime <= NowSeconds) return RUNTIME_DISPATCH_INVALID;
    memset(Mission->Pets, 0, sizeof(Mission->Pets));
    Mission->EndTime = 0;
    Mission->RestEndTime = 0;
    return RUNTIME_DISPATCH_SUCCESS;
}

static Bool DispatchRestPet(struct _RTDispatchInfo* Info, UInt32 Pet, Int64 EndTime) {
    Int32 Index = 0;
    while (Index < Info->RestCount && Info->Rests[Index].Pet != Pet) Index++;
    if (Index == RUNTIME_DISPATCH_MAX_RESTS) return false;
    if (Index == Info->RestCount) Info->RestCount++;
    Info->Rests[Index].Pet = Pet;
    Info->Rests[Index].EndTime = EndTime;
    return true;
}

/* O slot precisa estar livre ou ter uma pilha do mesmo item com espaco. Item fica com o conteudo final do slot. */
static Bool DispatchPrepareItem(RTRuntimeRef Runtime, RTCharacterInventoryInfoRef Inventory, UInt16 InventorySlot, UInt32 ItemID,
    Int64 Count, struct _RTItemSlot* Item) {
    if (InventorySlot >= RUNTIME_INVENTORY_TOTAL_SIZE) return false;
    RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, (Int32)ItemID);
    if (!Data || Data->MaxStackSize <= 1) return false;
    memset(Item, 0, sizeof(*Item));
    Item->Item.Serial = ItemID;
    Item->SlotIndex = InventorySlot;

    RTItemSlotRef Current = RTInventoryGetSlot(Runtime, Inventory, InventorySlot);
    if (Current) {
        struct _RTItemSlot Empty = { 0 };
        if (Current->Item.Serial != ItemID || memcmp(&Current->ItemDuration, &Empty.ItemDuration, sizeof(Empty.ItemDuration))) return false;
        Count += (Int64)MAX(1, RTItemGetStackCount(Data->ItemType, Current->ItemOptions));
        Item->ItemOptions = Current->ItemOptions;
    }
    if ((UInt64)Count > RTItemStackCountLimit(Data)) return false;
    Item->ItemOptions = RTItemWithStackCount(Data->ItemType, Item->ItemOptions, (UInt64)Count);
    return true;
}

UInt32 RTDispatchCollect(RTRuntimeRef Runtime, struct _RTDispatchInfo* Info, RTCharacterInventoryInfoRef Inventory,
    Int32 Map, Int32 Slot, UInt16 InventorySlot, Int64 NowSeconds, const struct _RTDispatchSource* Source,
    struct _RTDispatchReward* Reward) {
    memset(Reward, 0, sizeof(*Reward));
    Int32 Found = DispatchFindMission(Info, Map, Slot);
    if (Found < 0) return RUNTIME_DISPATCH_NO_MISSION;
    const struct _RTDispatchMission Mission = Info->Missions[Found];
    if (!Mission.EndTime || Mission.EndTime > NowSeconds) return RUNTIME_DISPATCH_NOT_FINISHED;

    const Int32 Group = DispatchGroup(Map), GradeIndex = Mission.Grade - 1;
    const Int64 TimeValue = kDispatchTimes[Mission.TimeIndex - 1].Value;
    const Int32 Percent = kDispatchMissionGrades[GradeIndex].BaseExp + 20 * DispatchCountPets(Mission.Pets);
    const Int32 Bonus = kDispatchTypes[Mission.Type].Bonus;
    Int32 Met = 0;
    for (Int32 Condition = 1; Condition < RUNTIME_DISPATCH_CONDITION_COUNT; Condition++) {
        if (DispatchConditionIsMet(Runtime, Info, &Mission, Mission.Pets, Condition)) Met++;
    }

    /* EXP (0x14011970C) */
    Reward->Exp = TimeValue * DispatchPercent(kDispatchGroups[Group].Exp,
        Percent + DispatchExpBonus(Info) + (Mission.Type == DISPATCH_TYPE_BATTLE ? Bonus : 0));

    /* Cristais: quantidade em 0x14011954C e chance em 0x140119444. Laboratorio: FCode 239 e 240 somam chance (cristal extra e os de
     * condicao); 243 e 244 somam quantidade fixa (cristais 0 a 3 e 4 e 5). */
    const Int32 MapFlat = RTDispatchLabForceCode(Info, 243), ConditionFlat = RTDispatchLabForceCode(Info, 244);
    Int64 Amounts[RUNTIME_DISPATCH_CRYSTAL_COUNT] = { 0 };
    Int32 Rates[RUNTIME_DISPATCH_CRYSTAL_COUNT] = { 0 };
    const Int32 MapPercent = Percent + (Mission.Type == DISPATCH_TYPE_GATHER ? Bonus : 0);
    for (Int32 Crystal = 0; Crystal < 3; Crystal++) {
        if (Map != RUNTIME_DISPATCH_MAP_COUNT - 1 && Map % 3 != Crystal) continue;
        Amounts[Crystal] = TimeValue * DispatchPercent(kDispatchGroups[Group].Crystal + MapFlat, MapPercent);
        Rates[Crystal] = 100;
    }
    Amounts[3] = TimeValue * DispatchPercent(kDispatchGroups[Group].ExtraCrystal + MapFlat, MapPercent);
    Rates[3] = kDispatchGroups[Group].ExtraRate + RTDispatchLabForceCode(Info, 239) + (Mission.Type == DISPATCH_TYPE_RESEARCH ? Bonus : 0);
    Amounts[4] = TimeValue * DispatchPercent(kDispatchMissionGrades[GradeIndex].Reward1 + ConditionFlat, Percent);
    Rates[4] = kDispatchConditionRates[Met].Reward1;
    Amounts[5] = TimeValue * DispatchPercent(kDispatchMissionGrades[GradeIndex].Reward2 + ConditionFlat, Percent);
    Rates[5] = kDispatchConditionRates[Met].Reward2;
    for (Int32 Crystal = 4; Crystal < 6; Crystal++) {
        if (Rates[Crystal] > 0) Rates[Crystal] += RTDispatchLabForceCode(Info, 240) + (Mission.Type == DISPATCH_TYPE_PRODUCTION ? Bonus : 0);
    }
    for (Int32 Crystal = 0; Crystal < RUNTIME_DISPATCH_CRYSTAL_COUNT; Crystal++) {
        Int32 Roll = 0;
        if (Rates[Crystal] <= 0 || Amounts[Crystal] <= 0) continue;
        if (!DispatchRoll(Source, 100, &Roll)) return RUNTIME_DISPATCH_FAILED;
        if (Roll > Rates[Crystal]) continue;
        Reward->Crystals[Crystal] = (Int32)MIN(Amounts[Crystal], (Int64)(INT32_MAX - Info->Crystals[Crystal]));
        Info->Crystals[Crystal] += Reward->Crystals[Crystal];
    }

    /* Item especial (0x14011A8B8). O slot e conferido antes do sorteio, para a recusa nao revelar o resultado. */
    const Int64 ItemCount = TimeValue * DispatchPercent(kDispatchMissionGrades[GradeIndex].Special, Percent);
    if (ItemCount > 0 && kDispatchConditionRates[Met].Special > 0) {
        struct _RTItemSlot Item;
        Int32 Roll = 0;
        if (!DispatchPrepareItem(Runtime, Inventory, InventorySlot, kDispatchTypes[Mission.Type].Item, ItemCount, &Item)) return RUNTIME_DISPATCH_INVALID;
        if (!DispatchRoll(Source, 100, &Roll)) return RUNTIME_DISPATCH_FAILED;
        if (Roll <= kDispatchConditionRates[Met].Special + RTDispatchLabForceCode(Info, 241)) { /* 0x14011A86C */
            RTItemSlotRef Current = RTInventoryGetSlot(Runtime, Inventory, InventorySlot);
            if (Current) Current->ItemOptions = Item.ItemOptions;
            else if (!RTInventorySetSlot(Runtime, Inventory, &Item)) return RUNTIME_DISPATCH_FAILED;
            Reward->Item = Item;
        }
    }

    Info->Exp += Reward->Exp;
    while (Info->Grade < RUNTIME_DISPATCH_MAX_GRADE && Info->Exp >= kDispatchNeedExp[Info->Grade - 1]) {
        Info->Exp -= kDispatchNeedExp[Info->Grade - 1];
        Info->Grade++;
    }
    if (Info->Grade >= RUNTIME_DISPATCH_MAX_GRADE) Info->Exp = 0;

    if (Mission.RestEndTime > NowSeconds) {
        for (Int32 Index = 0; Index < RUNTIME_DISPATCH_MAX_PETS; Index++) {
            if (Mission.Pets[Index] && !DispatchRestPet(Info, Mission.Pets[Index], Mission.RestEndTime)) return RUNTIME_DISPATCH_FAILED;
        }
    }
    DispatchRemoveMission(Info, Found);
    if (!DispatchCreateMission(Info, Map, Source)) return RUNTIME_DISPATCH_FAILED;
    Reward->NewMission = Info->Missions[Info->MissionCount - 1];
    return RUNTIME_DISPATCH_SUCCESS;
}
