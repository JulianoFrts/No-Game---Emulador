#include "Dispatch.h"
#include "Buff.h"
#include "Character.h"
#include "Runtime.h"

/* Buffs do Despacho (EP42). Tabelas do Dispatch.xml (BuffValue e StatBuff). O nivel de cada buff e o valor de um servico do laboratorio. */

#define DISPATCH_BUFF_SECONDS 3600 /* cada compra soma uma hora, sem limite no cliente */
#define DISPATCH_EASE_BUFF_LEVEL_MAX 6
#define DISPATCH_STAT_BUFF_LEVEL_MAX 30

/* Preco por nivel, igual nos dois cristais que o buff usa */
static const UInt8 kEaseBuffCosts[DISPATCH_EASE_BUFF_LEVEL_MAX] = { 1, 2, 3, 5, 7, 10 };
static const UInt8 kStatBuffCosts[DISPATCH_STAT_BUFF_LEVEL_MAX] = {
    2, 2, 2, 2, 2, 4, 4, 4, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22, 25, 30, 34, 38, 42, 46, 50, 54, 58, 62, 66, 70,
};

static const struct {
    UInt8 Service;
    UInt8 LevelMax;
    const UInt8* Costs;
    UInt8 Crystals[2];
} kDispatchBuffs[RUNTIME_DISPATCH_BUFF_COUNT] = {
    { 14, DISPATCH_EASE_BUFF_LEVEL_MAX, kEaseBuffCosts, { 0, 2 } },
    { 20, DISPATCH_STAT_BUFF_LEVEL_MAX, kStatBuffCosts, { 3, 1 } },
};

/* O nivel N da os N primeiros atributos. O servico e a pesquisa que aumenta o atributo: o valor dela soma ao daqui (0x1401240F8). */
static const struct { UInt8 ForceCode, Value, Service; } kStatBuffs[DISPATCH_STAT_BUFF_LEVEL_MAX] = {
    { 1, 50, 24 }, { 186, 30, 35 }, { 187, 30, 27 }, { 198, 1, 36 }, { 199, 1, 26 }, { 189, 15, 37 },
    { 155, 15, 25 }, { 235, 1, 32 }, { 233, 1, 33 }, { 194, 5, 38 }, { 156, 5, 28 }, { 188, 5, 39 },
    { 163, 5, 29 }, { 195, 6, 42 }, { 157, 6, 34 }, { 172, 1, 40 }, { 153, 1, 30 }, { 173, 1, 41 },
    { 158, 1, 31 }, { 113, 10, 43 }, { 6, 20, 52 }, { 7, 20, 53 }, { 5, 15, 54 }, { 79, 30, 55 },
    { 132, 1, 56 }, { 78, 5, 57 }, { 80, 5, 58 }, { 74, 6, 59 }, { 114, 1, 60 }, { 8, 2, 61 },
};

static Int32 DispatchBuffLevel(const struct _RTDispatchInfo* Info, Int32 Kind) {
    const Int32 Level = RTDispatchLabService(Info, kDispatchBuffs[Kind].Service);
    return MIN(Level, kDispatchBuffs[Kind].LevelMax);
}

Bool RTDispatchBuffValidate(const struct _RTDispatchInfo* Info) {
    for (Int32 Kind = 0; Kind < RUNTIME_DISPATCH_BUFF_COUNT; Kind++) if (Info->BuffEndTimes[Kind] < 0) return false;
    for (Int32 Slot = 0; Slot < RUNTIME_DISPATCH_POTION_SLOT_COUNT; Slot++) if (Info->PotionItems[Slot] < 0) return false;
    return true;
}

Void RTDispatchBuffUpdateTime(struct _RTDispatchInfo* Info, Int64 NowSeconds) {
    /* O cliente so considera vencido quando o fim ficou para tras (0x14011B2D0) */
    Info->StatBuffActive = Info->BuffEndTimes[RUNTIME_DISPATCH_BUFF_STAT] >= NowSeconds &&
        DispatchBuffLevel(Info, RUNTIME_DISPATCH_BUFF_STAT) > 0;
}

UInt32 RTDispatchBuffBuy(struct _RTDispatchInfo* Info, Int32 Kind, Int64 NowSeconds) {
    if (Kind < 0 || Kind >= RUNTIME_DISPATCH_BUFF_COUNT) return RUNTIME_DISPATCH_INVALID;
    const Int32 Level = DispatchBuffLevel(Info, Kind);
    if (Level < 1) return RUNTIME_DISPATCH_CONDITIONS;
    const Int32 Cost = kDispatchBuffs[Kind].Costs[Level - 1];
    Int32* First = &Info->Crystals[kDispatchBuffs[Kind].Crystals[0]];
    Int32* Second = &Info->Crystals[kDispatchBuffs[Kind].Crystals[1]];
    if (*First < Cost || *Second < Cost) return RUNTIME_DISPATCH_NOT_ENOUGH_CRYSTALS;
    *First -= Cost;
    *Second -= Cost;
    if (Info->BuffEndTimes[Kind] < NowSeconds) Info->BuffEndTimes[Kind] = NowSeconds;
    Info->BuffEndTimes[Kind] += DISPATCH_BUFF_SECONDS;
    RTDispatchBuffUpdateTime(Info, NowSeconds);
    return RUNTIME_DISPATCH_SUCCESS;
}

UInt32 RTDispatchBuffSetAutoRenew(struct _RTDispatchInfo* Info, Int32 Kind, Bool Enabled) {
    if (Kind < 0 || Kind >= RUNTIME_DISPATCH_BUFF_COUNT) return RUNTIME_DISPATCH_INVALID;
    Info->BuffAutoRenew[Kind] = Enabled;
    return RUNTIME_DISPATCH_SUCCESS;
}

UInt32 RTDispatchBuffSetPotion(RTRuntimeRef Runtime, struct _RTDispatchInfo* Info, Int32 Slot, Int32 ItemID) {
    if (Slot < 0 || Slot >= RUNTIME_DISPATCH_POTION_SLOT_COUNT || ItemID < 0) return RUNTIME_DISPATCH_INVALID;
    if (ItemID && !RTRuntimeGetItemDataByIndex(Runtime, ItemID)) return RUNTIME_DISPATCH_INVALID;
    Info->PotionItems[Slot] = ItemID;
    return RUNTIME_DISPATCH_SUCCESS;
}

Void RTDispatchStatBuffApply(const struct _RTDispatchInfo* Info, Int32* AttributeValues) {
    if (!Info->StatBuffActive) return;
    const Int32 Level = DispatchBuffLevel(Info, RUNTIME_DISPATCH_BUFF_STAT);
    for (Int32 Index = 0; Index < Level; Index++) {
        const Int32 Value = kStatBuffs[Index].Value + RTDispatchLabService(Info, kStatBuffs[Index].Service);
        /* RTApplyForceEffect deixa o HP maximo de fora */
        if (kStatBuffs[Index].ForceCode == 1) AttributeValues[RUNTIME_ATTRIBUTE_HP_MAX] += Value;
        else RTApplyForceEffect(AttributeValues, kStatBuffs[Index].ForceCode, Value);
    }
}
