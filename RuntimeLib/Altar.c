#include "Altar.h"
#include "Buff.h"
#include "Character.h"
#include "Inventory.h"
#include "Runtime.h"

#define ALTAR_MAX_ITEMS 3

struct _AltarMaterial {
    Int32 Count;
    UInt32 Items[ALTAR_MAX_ITEMS];
};

/* Altar.xml: Object + LvUP_item_Pool, por objeto e nivel atual (1 e 2). 34xxxxxx e 526517/527631 sao as versoes vinculadas. */
static const struct _AltarMaterial kAltarMaterials[RUNTIME_ALTAR_OBJECT_COUNT][RUNTIME_ALTAR_MAX_OBJECT_LEVEL - 1][RUNTIME_ALTAR_MATERIAL_COUNT] = {
    {
        { { 10, { 2229, 526517 } }, { 5, { 1454 } }, { 8, { 326, 329, 332 } } },
        { { 6, { 3186 } }, { 2, { 3560 } }, { 10, { 327, 330, 333 } } },
    },
    {
        { { 8, { 33557261, 34081549 } }, { 2, { 1209, 1210 } }, { 3, { 33555721 } } },
        { { 10, { 33557262, 34081550 } }, { 2, { 33554584, 33554585 } }, { 2, { 33555722 } } },
    },
    {
        { { 15, { 3343, 527631 } }, { 10, { 33554724, 34079012 } }, { 10, { 33558178 } } },
        { { 4, { 33557398 } }, { 10, { 33558179 } }, { 6, { 1457, 1460 } } },
    },
    {
        { { 3, { 2569 } }, { 6, { 33558028 } }, { 6, { 33558031 } } },
        { { 2, { 33554593 } }, { 3, { 33558029 } }, { 3, { 33558032 } } },
    },
    {
        { { 35, { 33555162, 34079450 } }, { 10, { 33555163, 34079451 } }, { 1, { 33555164, 34079452 } }, { 10, { 310, 313 } } },
        { { 10, { 33558059 } }, { 4, { 33558060 } }, { 4, { 311, 314 } }, { 4, { 407 } } },
    },
};

/* Altar.xml: Condition_Orb (Base_Point + BonusPoint do nivel do objeto) */
static const struct { UInt32 ItemID; Int32 BasePoint; Int32 Bonus[RUNTIME_ALTAR_MAX_OBJECT_LEVEL]; } kAltarOrbs[RUNTIME_ALTAR_ORB_COUNT] = {
    { 33556435, 55, { 0, 5, 20 } },
    { 33558496, 170, { 0, 10, 70 } },
    { 33558495, 16, { 0, 2, 9 } },
    { 33558494, 20, { 0, 7, 17 } },
};

/* Altar.xml: Total_Condition, por nivel do objeto 5 */
static const Int32 kAltarConditions[RUNTIME_ALTAR_MAX_OBJECT_LEVEL][RUNTIME_ALTAR_CONDITION_STEPS] = {
    { 0, 36000, 57600, 64800, 68400 },
    { 0, 19350, 40950, 48150, 51750 },
    { 0, 2160, 23760, 30960, 34560 },
};

#define ALTAR_GEM_ITEM 3581
#define ALTAR_POOL_TOTAL 100000

/* Altar.xml: Rank_exp, EXP para sair do rank (1 a 9); o rank 10 e o ultimo */
static const Int32 kAltarRankExp[RUNTIME_ALTAR_MAX_RANK] = { 20000, 30000, 50000, 80000, 110000, 120000, 150000, 190000, 250000, 0 };

/* Altar.xml: Pilgrim_list, grau dos peregrinos 1 a 10 */
static const Int32 kAltarGrades[RUNTIME_ALTAR_PILGRIM_COUNT] = { 1, 1, 1, 1, 2, 2, 2, 2, 3, 3 };

/* Altar.xml, por grau: MaxRank_Present (Count 1) e Paid_Present. O bit 46 do premio e a marca de transferencia de conta. */
static const struct { UInt64 Prize; UInt32 Gifts[2]; } kAltarGradeItems[3] = {
    { 70368777740258ULL, { 33558493, 33558515 } },
    { 70368777740273ULL, { 33558511, 33558516 } },
    { 70368777740274ULL, { 33558512, 33558517 } },
};
static const Int32 kAltarGiftExp[2] = { 10000, 1000 };

/* Altar.xml: Pilgrim_Summon + Summon_Pool. Gems = itens 3581 por invocacao, Levels = soma pedida dos niveis dos objetos,
 * Weights = peso de cada peregrino (cada linha soma 100000). */
static const struct { UInt32 SealID; Int32 Gems; Int32 Levels; Int32 Weights[RUNTIME_ALTAR_PILGRIM_COUNT]; } kAltarSeals[] = {
    { 33557346, 3, 0, { 50000, 16500, 16250, 16250, 0, 0, 1000 } },
    { 33557347, 3, 0, { 16250, 50000, 16250, 16500, 0, 0, 1000 } },
    { 33557348, 3, 0, { 16250, 16250, 50000, 16500, 1000 } },
    { 33557349, 5, 6, { 24000, 24000, 23000, 24000, 5000 } },
    { 33557350, 3, 0, { 24600, 24650, 24600, 24650, 0, 0, 1500 } },
    { 33557351, 5, 7, { 24000, 24000, 24000, 23000, 0, 0, 0, 5000 } },
    { 33557352, 8, 13, { 19250, 19250, 19250, 19250, 0, 10000, 10000, 0, 0, 3000 } },
    { 33557353, 3, 0, { 25000, 24500, 25000, 24500, 0, 0, 1000 } },
    { 33557354, 6, 8, { 21000, 21000, 21000, 21000, 0, 0, 15000, 0, 1000 } },
    { 33557355, 8, 13, { 19250, 19250, 19250, 19250, 10000, 0, 0, 10000, 3000 } },
    { 33557356, 3, 0, { 24625, 24625, 24625, 24625, 0, 0, 1500 } },
    { 33557357, 5, 7, { 23000, 24000, 24000, 24000, 0, 5000 } },
    { 33557358, 9, 14, { 16500, 16500, 16500, 16500, 0, 15000, 0, 15000, 0, 4000 } },
    { 33557359, 3, 0, { 24850, 24650, 24650, 24850, 0, 0, 1000 } },
    { 33557360, 5, 6, { 23000, 24000, 24000, 24000, 0, 0, 5000 } },
    { 33557361, 7, 10, { 21000, 21000, 21000, 21000, 0, 15000, 0, 0, 0, 1000 } },
    { 33557362, 6, 9, { 21000, 21000, 21000, 21000, 0, 0, 0, 15000, 0, 1000 } },
    { 33557363, 3, 0, { 16250, 16250, 16000, 50000, 0, 0, 1500 } },
    { 33557364, 6, 8, { 21000, 21000, 21000, 21000, 15000, 0, 0, 0, 1000 } },
    { 33557365, 9, 14, { 16500, 16500, 16500, 16500, 15000, 0, 15000, 0, 4000 } },
    { 33557366, 10, 15, { 16250, 16250, 16250, 16250, 7500, 7500, 7500, 7500, 2500, 2500 } },
};

Void RTAltarReset(struct _RTAltarInfo* Info) {
    memset(Info, 0, sizeof(*Info));
    for (Int32 Index = 0; Index < RUNTIME_ALTAR_OBJECT_COUNT; Index++) Info->ObjectLevels[Index] = 1;
}

Int32 RTAltarMaterialRequired(Int32 Object, Int32 Level, Int32 Material) {
    if (Object < 1 || Object > RUNTIME_ALTAR_OBJECT_COUNT || Level < 1 || Level >= RUNTIME_ALTAR_MAX_OBJECT_LEVEL ||
        Material < 0 || Material >= RUNTIME_ALTAR_MATERIAL_COUNT) return 0;
    return kAltarMaterials[Object - 1][Level - 1][Material].Count;
}

Bool RTAltarValidate(const struct _RTAltarInfo* Info) {
    if (Info->ConditionPoints < 0 || Info->ConditionTime < 0) return false;
    for (Int32 Index = 0; Index < RUNTIME_ALTAR_OBJECT_COUNT; Index++) {
        if (Info->ObjectLevels[Index] < 1 || Info->ObjectLevels[Index] > RUNTIME_ALTAR_MAX_OBJECT_LEVEL) return false;
        for (Int32 Material = 0; Material < RUNTIME_ALTAR_MATERIAL_COUNT; Material++) {
            Int32 Count = Info->Materials[Index][Material];
            if (Count < 0 || Count > RTAltarMaterialRequired(Index + 1, Info->ObjectLevels[Index], Material)) return false;
        }
    }
    for (Int32 Index = 0; Index < RUNTIME_ALTAR_ORB_COUNT; Index++) {
        if (Info->OrbPoints[Index] < 0 || Info->OrbTimes[Index] < 0) return false;
    }
    if (Info->MainPilgrim < 0 || Info->MainPilgrim > RUNTIME_ALTAR_PILGRIM_COUNT ||
        (Info->MainPilgrim && !Info->PilgrimRanks[Info->MainPilgrim - 1])) return false;
    for (Int32 Index = 0; Index < RUNTIME_ALTAR_PILGRIM_COUNT; Index++) {
        Int32 Rank = Info->PilgrimRanks[Index], Exp = Info->PilgrimExp[Index], Talks = Info->PilgrimTalks[Index];
        if (Rank < 0 || Rank > RUNTIME_ALTAR_MAX_RANK || Exp < 0 || Talks < 0 || Talks > RUNTIME_ALTAR_MAX_TALKS) return false;
        if (!Rank && (Exp || Talks)) return false;
        if (Exp && Exp >= kAltarRankExp[Rank - 1]) return false;
    }
    return true;
}

static Void AltarDecayPoints(Int32* Points, Int64* Time, Int64 Now, Int32 Seconds, Int32 Decrease) {
    if (*Points > 0 && Now > *Time) {
        Int64 Steps = (Now - *Time) / Seconds;
        if (Steps >= (*Points + (Int64)Decrease - 1) / Decrease) {
            *Points = 0;
        } else {
            *Points -= (Int32)Steps * Decrease;
            *Time += Steps * Seconds;
        }
    }
    if (*Points <= 0) *Time = 0;
}

Void RTAltarDecay(struct _RTAltarInfo* Info, Int64 NowSeconds) {
    AltarDecayPoints(&Info->ConditionPoints, &Info->ConditionTime, NowSeconds,
        RUNTIME_ALTAR_CONDITION_DECAY_SECONDS, RUNTIME_ALTAR_CONDITION_DECAY_POINTS);
    for (Int32 Index = 0; Index < RUNTIME_ALTAR_ORB_COUNT; Index++) {
        AltarDecayPoints(&Info->OrbPoints[Index], &Info->OrbTimes[Index], NowSeconds,
            RUNTIME_ALTAR_ORB_DECAY_SECONDS, RUNTIME_ALTAR_ORB_DECAY_POINTS);
    }
}

Int32 RTAltarCondition(const struct _RTAltarInfo* Info) {
    const Int32* Steps = kAltarConditions[Info->ObjectLevels[RUNTIME_ALTAR_OBJECT_COUNT - 1] - 1];
    Int32 Condition = 0;
    for (Int32 Index = 0; Index < RUNTIME_ALTAR_CONDITION_STEPS; Index++) {
        if (Steps[Index] <= Info->ConditionPoints) Condition++;
    }
    return Condition;
}

/* O vinculo nao muda o item; os outros bits (nivel de aprimoramento) precisam bater */
static UInt64 AltarItemKey(UInt64 ItemID) {
    return ItemID & ~(UInt64)(RUNTIME_ITEM_MASK_ACCOUNT_BINDING | RUNTIME_ITEM_MASK_CHARACTER_BINDING | RUNTIME_ITEM_MASK_TRADABLE_BINDING);
}

/* Confere os slots e devolve em Total a soma das pilhas */
static UInt32 AltarCheckSlots(RTRuntimeRef Runtime, RTCharacterInventoryInfoRef Inventory, const UInt32* Items, Int32 ItemCount,
    UInt32 SlotCount, const UInt16* Slots, Int64 NowSeconds, Int64 Counts[RUNTIME_INVENTORY_TOTAL_SIZE], Int64* Total) {
    *Total = 0;
    if (!SlotCount || SlotCount > RUNTIME_INVENTORY_TOTAL_SIZE) return RUNTIME_ALTAR_WRONG_ITEM_COUNT;
    for (UInt32 Index = 0; Index < SlotCount; Index++) {
        if (Slots[Index] >= RUNTIME_INVENTORY_TOTAL_SIZE) return RUNTIME_ALTAR_INVALID_SLOT;
        for (UInt32 Other = 0; Other < Index; Other++) if (Slots[Other] == Slots[Index]) return RUNTIME_ALTAR_INVALID_SLOT;

        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, Inventory, Slots[Index]);
        if (!Slot) return RUNTIME_ALTAR_WRONG_ITEM_SLOT;
        Bool Match = false;
        for (Int32 Item = 0; Item < ItemCount; Item++) {
            if (Items[Item] && AltarItemKey(Slot->Item.ID) == AltarItemKey(Items[Item])) Match = true;
        }
        RTItemDataRef Data = Match ? RTRuntimeGetItemDataByIndex(Runtime, (Int32)Slot->Item.ID) : NULL;
        if (!Data || RTItemDurationIsExpired(Slot->ItemDuration, NowSeconds)) return RUNTIME_ALTAR_WRONG_ITEM;

        Counts[Index] = 1;
        if (Data->MaxStackSize > 1 && RTItemOptionsAreStackCount(Data, Slot->ItemOptions)) {
            Counts[Index] = (Int64)MAX(1, RTItemGetStackCount(Data->ItemType, Slot->ItemOptions));
        }
        *Total += Counts[Index];
    }
    return RUNTIME_ALTAR_SUCCESS;
}

static Void AltarConsumeSlots(RTRuntimeRef Runtime, RTCharacterInventoryInfoRef Inventory, UInt32 SlotCount, const UInt16* Slots,
    const Int64* Counts, Int64 Amount) {
    for (UInt32 Index = 0; Index < SlotCount && Amount > 0; Index++) {
        if (Counts[Index] <= Amount) {
            RTInventoryClearSlot(Runtime, Inventory, Slots[Index]);
            memset(&Inventory->Slots[Inventory->Count], 0, sizeof(Inventory->Slots[0]));
            Amount -= Counts[Index];
        } else {
            RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, Inventory, Slots[Index]);
            RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, (Int32)Slot->Item.ID);
            Slot->ItemOptions = RTItemWithStackCount(Data->ItemType, Slot->ItemOptions, (UInt64)(Counts[Index] - Amount));
            Amount = 0;
        }
    }
}

UInt32 RTAltarRegisterMaterial(RTRuntimeRef Runtime, struct _RTAltarInfo* Info, RTCharacterInventoryInfoRef Inventory,
    Int32 Object, Int32 Material, UInt32 SlotCount, const UInt16* Slots, Int64 NowSeconds) {
    if (Object < 1 || Object > RUNTIME_ALTAR_OBJECT_COUNT) return RUNTIME_ALTAR_WRONG_OBJECT;
    Int32 Level = Info->ObjectLevels[Object - 1];
    if (Level >= RUNTIME_ALTAR_MAX_OBJECT_LEVEL) return RUNTIME_ALTAR_MAX_LEVEL;
    Int32 Required = RTAltarMaterialRequired(Object, Level, Material);
    if (!Required) return RUNTIME_ALTAR_INVALID_MATERIAL;
    Int32* Registered = &Info->Materials[Object - 1][Material];
    if (*Registered >= Required) return RUNTIME_ALTAR_MATERIAL_FULL;

    Int64 Counts[RUNTIME_INVENTORY_TOTAL_SIZE], Total;
    UInt32 Result = AltarCheckSlots(Runtime, Inventory, kAltarMaterials[Object - 1][Level - 1][Material].Items, ALTAR_MAX_ITEMS,
        SlotCount, Slots, NowSeconds, Counts, &Total);
    if (Result != RUNTIME_ALTAR_SUCCESS) return Result;
    /* O cliente apaga o slot inteiro (0x140054694): uma pilha maior que o que falta e recusada para nao perder o resto */
    if (Total > Required - *Registered) return RUNTIME_ALTAR_WRONG_MATERIAL_AMOUNT;

    AltarConsumeSlots(Runtime, Inventory, SlotCount, Slots, Counts, Total);
    *Registered += (Int32)Total;
    return RUNTIME_ALTAR_SUCCESS;
}

UInt32 RTAltarLevelUpObject(struct _RTAltarInfo* Info, Int32 Object) {
    if (Object < 1 || Object > RUNTIME_ALTAR_OBJECT_COUNT) return RUNTIME_ALTAR_WRONG_OBJECT;
    Int32 Level = Info->ObjectLevels[Object - 1];
    if (Level >= RUNTIME_ALTAR_MAX_OBJECT_LEVEL) return RUNTIME_ALTAR_MAX_LEVEL;
    for (Int32 Material = 0; Material < RUNTIME_ALTAR_MATERIAL_COUNT; Material++) {
        if (Info->Materials[Object - 1][Material] < RTAltarMaterialRequired(Object, Level, Material)) return RUNTIME_ALTAR_NOT_ENOUGH_ITEMS;
    }
    Info->ObjectLevels[Object - 1] = Level + 1;
    memset(Info->Materials[Object - 1], 0, sizeof(Info->Materials[Object - 1]));
    return RUNTIME_ALTAR_SUCCESS;
}

UInt32 RTAltarInsertOrb(RTRuntimeRef Runtime, struct _RTAltarInfo* Info, RTCharacterInventoryInfoRef Inventory,
    Int32 Object, Int32 Count, UInt32 SlotCount, const UInt16* Slots, Int64 NowSeconds) {
    if (Object < 1 || Object > RUNTIME_ALTAR_ORB_COUNT) return RUNTIME_ALTAR_WRONG_OBJECT;
    Int32* Points = &Info->OrbPoints[Object - 1];
    if (*Points >= RUNTIME_ALTAR_ORB_LIMIT) return RUNTIME_ALTAR_OVERLOAD;
    Int32 PerItem = kAltarOrbs[Object - 1].BasePoint + kAltarOrbs[Object - 1].Bonus[Info->ObjectLevels[Object - 1] - 1];
    /* O cliente limita em (limite - pontos) / pontos por item, para cima (0x14003C8D8). A folga de um desconto cobre o cliente
     * que ja aplicou a perda dos 10 minutos um instante antes do servidor. */
    Int32 MaxCount = (RUNTIME_ALTAR_ORB_LIMIT - *Points + RUNTIME_ALTAR_ORB_DECAY_POINTS + PerItem - 1) / PerItem;
    if (Count < 1 || Count > MaxCount) return RUNTIME_ALTAR_WRONG_ITEM_COUNT;

    Int64 Counts[RUNTIME_INVENTORY_TOTAL_SIZE], Total;
    UInt32 Result = AltarCheckSlots(Runtime, Inventory, &kAltarOrbs[Object - 1].ItemID, 1, SlotCount, Slots, NowSeconds, Counts, &Total);
    if (Result != RUNTIME_ALTAR_SUCCESS) return Result;
    if (Total < Count) return RUNTIME_ALTAR_NOT_ENOUGH_ITEMS;

    AltarConsumeSlots(Runtime, Inventory, SlotCount, Slots, Counts, Count);
    if (*Points <= 0) Info->OrbTimes[Object - 1] = NowSeconds;
    if (Info->ConditionPoints <= 0) Info->ConditionTime = NowSeconds;
    *Points += Count * PerItem;
    Info->ConditionPoints = MIN(RUNTIME_ALTAR_MAX_CONDITION_POINTS, Info->ConditionPoints + Count * PerItem);
    return RUNTIME_ALTAR_SUCCESS;
}

UInt32 RTAltarSummon(RTRuntimeRef Runtime, struct _RTAltarInfo* Info, RTCharacterInventoryInfoRef Inventory,
    Int32 Count, UInt32 SealSlotCount, const UInt16* SealSlots, UInt32 GemSlotCount, const UInt16* GemSlots,
    Int64 NowSeconds, RTAltarDraw Draw, Void* Context, Int32 Summoned[RUNTIME_ALTAR_MAX_SUMMON]) {
    if (Count != 1 && Count != RUNTIME_ALTAR_MAX_SUMMON) return RUNTIME_ALTAR_WRONG_ITEM_COUNT;
    if (!SealSlotCount || !GemSlotCount) return RUNTIME_ALTAR_WRONG_ITEM_COUNT;
    if (SealSlots[0] >= RUNTIME_INVENTORY_TOTAL_SIZE) return RUNTIME_ALTAR_INVALID_SLOT;

    /* O pacote nao diz qual e o selo: vale o do primeiro slot, e os outros slots precisam ter o mesmo */
    RTItemSlotRef First = RTInventoryGetSlot(Runtime, Inventory, SealSlots[0]);
    if (!First) return RUNTIME_ALTAR_WRONG_ITEM_SLOT;
    const Int32 SealCount = (Int32)(sizeof(kAltarSeals) / sizeof(kAltarSeals[0]));
    Int32 Seal = 0;
    while (Seal < SealCount && AltarItemKey(First->Item.ID) != kAltarSeals[Seal].SealID) Seal++;
    if (Seal == SealCount) return RUNTIME_ALTAR_WRONG_ITEM;

    Int32 Levels = 0;
    for (Int32 Index = 0; Index < RUNTIME_ALTAR_OBJECT_COUNT; Index++) Levels += Info->ObjectLevels[Index];
    if (Levels < kAltarSeals[Seal].Levels) return RUNTIME_ALTAR_OBJECT_LEVELS_TOO_LOW;

    const UInt32 GemID = ALTAR_GEM_ITEM;
    const Int32 Gems = Count * kAltarSeals[Seal].Gems;
    Int64 SealCounts[RUNTIME_INVENTORY_TOTAL_SIZE], GemCounts[RUNTIME_INVENTORY_TOTAL_SIZE], Total;
    UInt32 Result = AltarCheckSlots(Runtime, Inventory, &kAltarSeals[Seal].SealID, 1, SealSlotCount, SealSlots, NowSeconds, SealCounts, &Total);
    if (Result != RUNTIME_ALTAR_SUCCESS) return Result;
    if (Total < Count) return RUNTIME_ALTAR_NOT_ENOUGH_ITEMS;
    Result = AltarCheckSlots(Runtime, Inventory, &GemID, 1, GemSlotCount, GemSlots, NowSeconds, GemCounts, &Total);
    if (Result != RUNTIME_ALTAR_SUCCESS) return Result;
    if (Total < Gems) return RUNTIME_ALTAR_NOT_ENOUGH_ITEMS;

    /* Todos os sorteios antes de mudar qualquer coisa */
    Int32 Drawn[RUNTIME_ALTAR_MAX_SUMMON] = { 0 };
    for (Int32 Index = 0; Index < Count; Index++) {
        UInt32 Ticket = 0;
        if (!Draw(Context, ALTAR_POOL_TOTAL, &Ticket)) return RUNTIME_ALTAR_FAILED;
        for (Int32 Pilgrim = 0; Pilgrim < RUNTIME_ALTAR_PILGRIM_COUNT; Pilgrim++) {
            UInt32 Weight = (UInt32)kAltarSeals[Seal].Weights[Pilgrim];
            if (Ticket < Weight) { Drawn[Index] = Pilgrim + 1; break; }
            Ticket -= Weight;
        }
        if (!Drawn[Index]) return RUNTIME_ALTAR_FAILED;
    }

    AltarConsumeSlots(Runtime, Inventory, SealSlotCount, SealSlots, SealCounts, Count);
    AltarConsumeSlots(Runtime, Inventory, GemSlotCount, GemSlots, GemCounts, Gems);
    for (Int32 Index = 0; Index < Count; Index++) {
        Int32 Pilgrim = Drawn[Index] - 1;
        if (!Info->PilgrimRanks[Pilgrim]) Info->PilgrimRanks[Pilgrim] = 1;
        else if (Info->PilgrimTalks[Pilgrim] < RUNTIME_ALTAR_MAX_TALKS) Info->PilgrimTalks[Pilgrim]++;
    }
    memcpy(Summoned, Drawn, sizeof(Drawn));
    return RUNTIME_ALTAR_SUCCESS;
}

UInt32 RTAltarSetMainPilgrim(struct _RTAltarInfo* Info, Int32 Pilgrim) {
    if (Pilgrim < 1 || Pilgrim > RUNTIME_ALTAR_PILGRIM_COUNT) return RUNTIME_ALTAR_WRONG_PILGRIM;
    if (!Info->PilgrimRanks[Pilgrim - 1]) return RUNTIME_ALTAR_PILGRIM_NOT_OWNED;
    Info->MainPilgrim = Pilgrim;
    return RUNTIME_ALTAR_SUCCESS;
}

UInt32 RTAltarGiveGift(RTRuntimeRef Runtime, struct _RTAltarInfo* Info, RTCharacterInventoryInfoRef Inventory,
    Int32 Pilgrim, UInt16 GiftSlot, Int32 Count, UInt32 PrizeSlotCount, const UInt16* PrizeSlots,
    Int64 NowSeconds, Int32* ExpGained, struct _RTItemSlot* Prize) {
    memset(Prize, 0, sizeof(*Prize));
    *ExpGained = 0;
    if (Pilgrim < 1 || Pilgrim > RUNTIME_ALTAR_PILGRIM_COUNT) return RUNTIME_ALTAR_WRONG_PILGRIM;
    Int32 Rank = Info->PilgrimRanks[Pilgrim - 1];
    if (!Rank) return RUNTIME_ALTAR_PILGRIM_NOT_OWNED;
    if (Rank >= RUNTIME_ALTAR_MAX_RANK) return RUNTIME_ALTAR_MAX_RANK_REACHED;
    if (GiftSlot >= RUNTIME_INVENTORY_TOTAL_SIZE) return RUNTIME_ALTAR_INVALID_SLOT;
    RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, Inventory, GiftSlot);
    if (!Slot) return RUNTIME_ALTAR_WRONG_ITEM_SLOT;

    Int32 Grade = kAltarGrades[Pilgrim - 1] - 1, PerItem = 0;
    for (Int32 Index = 0; Index < 2; Index++) {
        if (AltarItemKey(Slot->Item.ID) == kAltarGradeItems[Grade].Gifts[Index]) PerItem = kAltarGiftExp[Index];
    }
    if (!PerItem) return RUNTIME_ALTAR_NOT_A_GIFT;

    /* EXP que falta ate o rank 10 (0x14003FFE0); alem do ultimo presente util, o resto seria perdido */
    Int32 Missing = -Info->PilgrimExp[Pilgrim - 1];
    for (Int32 Index = Rank; Index < RUNTIME_ALTAR_MAX_RANK; Index++) Missing += kAltarRankExp[Index - 1];
    if (Count < 1 || Count > (Missing + PerItem - 1) / PerItem) return RUNTIME_ALTAR_WRONG_ITEM_COUNT;

    Int64 Counts[RUNTIME_INVENTORY_TOTAL_SIZE], Total;
    UInt32 Result = AltarCheckSlots(Runtime, Inventory, kAltarGradeItems[Grade].Gifts, 2, 1, &GiftSlot, NowSeconds, Counts, &Total);
    if (Result != RUNTIME_ALTAR_SUCCESS) return Result;
    if (Total < Count) return RUNTIME_ALTAR_NOT_ENOUGH_ITEMS;

    if (Count * PerItem >= Missing) {
        /* O premio sai antes do consumo: o slot precisa estar livre no inventario de agora, como o cliente escolheu */
        if (PrizeSlotCount != 1 || PrizeSlots[0] >= RUNTIME_INVENTORY_TOTAL_SIZE ||
            !RTInventoryIsSlotEmpty(Runtime, Inventory, PrizeSlots[0])) return RUNTIME_ALTAR_WRONG_PRIZE_SLOTS;
        struct _RTItemSlot New = { 0 };
        New.Item.Serial = kAltarGradeItems[Grade].Prize;
        New.SlotIndex = PrizeSlots[0];
        RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, (Int32)New.Item.ID);
        if (!Data) return RUNTIME_ALTAR_FAILED;
        if (Data->MaxStackSize > 1) New.ItemOptions = RTItemWithStackCount(Data->ItemType, 0, 1);
        if (!RTInventorySetSlot(Runtime, Inventory, &New)) return RUNTIME_ALTAR_FAILED;
        *Prize = New;
    }

    AltarConsumeSlots(Runtime, Inventory, 1, &GiftSlot, Counts, Count);
    Int32 Exp = Info->PilgrimExp[Pilgrim - 1] + Count * PerItem;
    while (Rank < RUNTIME_ALTAR_MAX_RANK && Exp >= kAltarRankExp[Rank - 1]) Exp -= kAltarRankExp[Rank++ - 1];
    Info->PilgrimRanks[Pilgrim - 1] = Rank;
    Info->PilgrimExp[Pilgrim - 1] = Rank < RUNTIME_ALTAR_MAX_RANK ? Exp : 0;
    *ExpGained = Count * PerItem;
    return RUNTIME_ALTAR_SUCCESS;
}

/* Altar.xml: Pilgrim_Stat, valores por condicao (1 a 5). OpenRank vale para o peregrino principal; RankBonus marca o unico atributo
 * que os outros peregrinos dao, e so no rank 10. */
static const struct _AltarPilgrimStat {
    UInt8 Pilgrim;
    UInt8 ForceCode;
    UInt8 OpenRank;
    Bool RankBonus;
    UInt8 Values[RUNTIME_ALTAR_CONDITION_STEPS];
} kAltarPilgrimStats[] = {
    { 1, 1, 1, true, { 20, 40, 60, 80, 100 } },
    { 1, 155, 5, false, { 12, 25, 35, 40, 48 } },
    { 1, 181, 10, false, { 4, 17, 27, 32, 40 } },
    { 2, 43, 1, true, { 1, 2, 3, 5, 10 } },
    { 2, 110, 5, false, { 1, 2, 3, 4, 5 } },
    { 2, 49, 10, false, { 1, 2, 3, 4, 5 } },
    { 3, 193, 1, false, { 10, 15, 25, 40, 50 } },
    { 3, 211, 5, false, { 5, 10, 20, 23, 25 } },
    { 3, 191, 10, true, { 10, 40, 120, 160, 200 } },
    { 4, 230, 1, true, { 1, 2, 3, 5, 8 } },
    { 4, 205, 5, false, { 10, 15, 30, 40, 50 } },
    { 4, 228, 10, false, { 1, 1, 2, 2, 3 } },
    { 5, 156, 1, false, { 5, 10, 20, 25, 30 } },
    { 5, 211, 3, false, { 10, 20, 35, 45, 60 } },
    { 5, 155, 6, true, { 10, 30, 50, 60, 80 } },
    { 5, 197, 10, false, { 1, 2, 2, 2, 3 } },
    { 6, 203, 1, false, { 20, 40, 60, 80, 100 } },
    { 6, 199, 3, false, { 1, 2, 4, 6, 8 } },
    { 6, 163, 6, true, { 5, 10, 15, 18, 30 } },
    { 6, 158, 10, false, { 2, 4, 6, 8, 10 } },
    { 7, 43, 1, false, { 2, 4, 6, 10, 20 } },
    { 7, 110, 3, false, { 3, 4, 5, 6, 8 } },
    { 7, 49, 6, true, { 2, 3, 6, 8, 10 } },
    { 7, 199, 10, false, { 1, 2, 5, 7, 10 } },
    { 8, 193, 1, false, { 20, 40, 60, 80, 100 } },
    { 8, 215, 3, false, { 1, 2, 3, 3, 5 } },
    { 8, 153, 6, true, { 1, 2, 4, 4, 7 } },
    { 8, 187, 10, false, { 5, 20, 40, 40, 80 } },
    { 9, 215, 1, false, { 2, 4, 6, 8, 10 } },
    { 9, 157, 4, false, { 10, 20, 45, 60, 75 } },
    { 9, 153, 5, false, { 3, 5, 7, 10, 12 } },
    { 9, 209, 7, false, { 5, 10, 35, 50, 60 } },
    { 9, 234, 10, true, { 5, 15, 30, 40, 50 } },
    { 10, 230, 1, false, { 7, 10, 20, 25, 30 } },
    { 10, 158, 4, false, { 4, 8, 16, 20, 24 } },
    { 10, 155, 5, false, { 40, 70, 140, 160, 180 } },
    { 10, 219, 7, false, { 1, 2, 3, 4, 5 } },
    { 10, 235, 10, true, { 5, 15, 30, 40, 50 } },
};

/* Altar.xml: Grade_Stat, por grau: valor = Base + PerRank * rank, so do principal. No rank 10 o HP dos graus 1 e 2 e maior. */
static const struct { Int32 HP, HPMaxRank, AttackRate, DefenseRateBase, DefenseRate; } kAltarGradeStats[3] = {
    { 10, 120, 10, 5, 4 },
    { 21, 250, 15, 10, 8 },
    { 50, 500, 30, 20, 16 },
};

/* Sem escolha, o cliente usa o peregrino 1 (veja AltarWriteInitialize) */
static Int32 AltarMainPilgrim(const struct _RTAltarInfo* Info) {
    return Info->MainPilgrim ? Info->MainPilgrim : 1;
}

static Int32 AltarStatValue(const struct _RTAltarInfo* Info, const struct _AltarPilgrimStat* Stat, Int32 Condition) {
    const Int32 Rank = Info->PilgrimRanks[Stat->Pilgrim - 1];
    const Bool Active = Stat->Pilgrim == AltarMainPilgrim(Info) ? Rank >= Stat->OpenRank
        : Stat->RankBonus && Rank >= RUNTIME_ALTAR_MAX_RANK;
    return Active ? Stat->Values[Condition - 1] : 0;
}

static Int32 AltarGradeValue(const struct _RTAltarInfo* Info, Int32 ForceCode) {
    const Int32 Main = AltarMainPilgrim(Info), Rank = Info->PilgrimRanks[Main - 1], Grade = kAltarGrades[Main - 1] - 1;
    if (!Rank) return 0;
    switch (ForceCode) {
    case 1: return Rank >= RUNTIME_ALTAR_MAX_RANK ? kAltarGradeStats[Grade].HPMaxRank : kAltarGradeStats[Grade].HP * Rank;
    case 6: return kAltarGradeStats[Grade].AttackRate * Rank;
    case 7: return kAltarGradeStats[Grade].DefenseRateBase + kAltarGradeStats[Grade].DefenseRate * Rank;
    default: return 0;
    }
}

Int32 RTAltarBonusForce(const struct _RTAltarInfo* Info, Int32 ForceCode) {
    if (!Info->Loaded) return 0;
    const Int32 Condition = RTAltarCondition(Info);
    Int32 Total = AltarGradeValue(Info, ForceCode);
    for (size_t Index = 0; Index < sizeof(kAltarPilgrimStats) / sizeof(kAltarPilgrimStats[0]); Index++) {
        if (kAltarPilgrimStats[Index].ForceCode == ForceCode) Total += AltarStatValue(Info, &kAltarPilgrimStats[Index], Condition);
    }
    return Total;
}

Void RTAltarBonusApply(const struct _RTAltarInfo* Info, Int32* AttributeValues) {
    if (!Info->Loaded) return;
    const Int32 Condition = RTAltarCondition(Info);
    /* RTApplyForceEffect deixa o HP maximo de fora */
    AttributeValues[RUNTIME_ATTRIBUTE_HP_MAX] += RTAltarBonusForce(Info, 1);
    RTApplyForceEffect(AttributeValues, 6, AltarGradeValue(Info, 6));
    RTApplyForceEffect(AttributeValues, 7, AltarGradeValue(Info, 7));
    for (size_t Index = 0; Index < sizeof(kAltarPilgrimStats) / sizeof(kAltarPilgrimStats[0]); Index++) {
        const struct _AltarPilgrimStat* Stat = &kAltarPilgrimStats[Index];
        if (Stat->ForceCode != 1) RTApplyForceEffect(AttributeValues, Stat->ForceCode, AltarStatValue(Info, Stat, Condition));
    }
}
