#include "Dispatch.h"
#include "Character.h"
#include "Inventory.h"
#include "Runtime.h"

/* Loja de troca do Despacho (EP42). Abas e moedas do Dispatch.xml do cliente; as ofertas vem de ServerData/dispatch_shop.xml. */

#define SHOP_COST_ALZ 1
#define SHOP_COST_CRYSTAL_FIRST 3
#define SHOP_COST_ITEM_FIRST 9
#define SHOP_MAX_ALZ_PRICE 1000000000000000LL
#define SHOP_MAX_PRICE (INT32_MAX / RUNTIME_DISPATCH_SHOP_MAX_QUANTITY)

enum { SHOP_RESET_NONE, SHOP_RESET_MONTHLY, SHOP_RESET_WEEKLY, SHOP_RESET_WEEKEND };

static const struct { UInt8 Reset; UInt8 CostMin; UInt8 CostMax; } kShopTabs[RUNTIME_DISPATCH_SHOP_TAB_COUNT] = {
    { SHOP_RESET_WEEKLY, 3, 8 },
    { SHOP_RESET_MONTHLY, 7, 12 },
    { SHOP_RESET_NONE, 7, 12 },
    { SHOP_RESET_MONTHLY, 1, 1 },
    { SHOP_RESET_WEEKEND, 3, 8 },
    { SHOP_RESET_NONE, 13, 15 },
};

/* Moedas 9 a 15 */
static const UInt32 kShopCostItems[] = { 33558501, 33558502, 33558503, 33558504, 33558326, 33558327, 33558328 };

static Int64 ShopDay(Int64 NowSeconds) {
    return (NowSeconds - RUNTIME_DISPATCH_DAY_OFFSET) / 86400;
}

/* 0 = domingo; 01/01/1970 foi quinta */
static Int32 ShopWeekday(Int64 Day) {
    return (Int32)((Day + 4) % 7);
}

static Bool ShopIsLeapYear(Int64 Year) {
    return (Year % 4 == 0 && Year % 100 != 0) || Year % 400 == 0;
}

/* Primeiro dia (desde 1970) do mes seguinte ao de Day */
static Int64 ShopNextMonth(Int64 Day) {
    static const Int32 kMonthDays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    Int64 First = 0;
    for (Int64 Year = 1970;; Year++) {
        for (Int32 Month = 0; Month < 12; Month++) {
            First += kMonthDays[Month] + (Month == 1 && ShopIsLeapYear(Year) ? 1 : 0);
            if (First > Day) return First;
        }
    }
}

Int64 RTDispatchShopNextReset(Int32 Tab, Int64 NowSeconds) {
    if (Tab < 0 || Tab >= RUNTIME_DISPATCH_SHOP_TAB_COUNT || NowSeconds < RUNTIME_DISPATCH_DAY_OFFSET) return 0;
    const Int64 Day = ShopDay(NowSeconds);
    switch (kShopTabs[Tab].Reset) {
        case SHOP_RESET_MONTHLY: return ShopNextMonth(Day) * 86400 + RUNTIME_DISPATCH_DAY_OFFSET;
        case SHOP_RESET_WEEKLY:
        case SHOP_RESET_WEEKEND: /* a segunda-feira seguinte */
            return (Day + (7 - ShopWeekday(Day)) % 7 + 1) * 86400 + RUNTIME_DISPATCH_DAY_OFFSET;
        default: return 0;
    }
}

static Bool ShopTabIsOpen(Int32 Tab, Int64 NowSeconds) {
    const Int32 Weekday = ShopWeekday(ShopDay(NowSeconds));
    return kShopTabs[Tab].Reset != SHOP_RESET_WEEKEND || Weekday == 0 || Weekday == 6;
}

static Bool ShopCostIsValid(Int32 Tab, Int32 Type, Int64 Price) {
    return Type >= kShopTabs[Tab].CostMin && Type <= kShopTabs[Tab].CostMax && Price > 0 &&
        Price <= (Type == SHOP_COST_ALZ ? SHOP_MAX_ALZ_PRICE : (Int64)SHOP_MAX_PRICE);
}

Bool RTDispatchShopOfferIsValid(const struct _RTDispatchOffer* Offer) {
    if (Offer->ID < 1 || Offer->Tab >= RUNTIME_DISPATCH_SHOP_TAB_COUNT || !Offer->Item || Offer->Limit < 0) return false;
    if (Offer->LabSlot < 0 || Offer->LabSlot >= RUNTIME_DISPATCH_LAB_SLOT_COUNT || Offer->LabLevel < 0 || Offer->LabLevel > UINT8_MAX ||
        Offer->Grade < 0 || Offer->Grade > RUNTIME_DISPATCH_MAX_GRADE) return false;
    if (!ShopCostIsValid(Offer->Tab, Offer->CostTypes[0], Offer->Prices[0])) return false;
    /* O cliente aceita a segunda moeda vazia. Moedas iguais nao: ele confere cada uma sozinha */
    if (!Offer->CostTypes[1]) return Offer->Prices[1] == 0;
    return Offer->CostTypes[1] != Offer->CostTypes[0] && ShopCostIsValid(Offer->Tab, Offer->CostTypes[1], Offer->Prices[1]);
}

Bool RTDispatchShopValidate(const struct _RTDispatchInfo* Info) {
    if (Info->ShopPurchaseCount < 0 || Info->ShopPurchaseCount > RUNTIME_DISPATCH_SHOP_MAX_OFFERS) return false;
    for (Int32 Index = 0; Index < Info->ShopPurchaseCount; Index++) {
        const struct _RTDispatchPurchase* Purchase = &Info->ShopPurchases[Index];
        if (Purchase->OfferID < 1 || Purchase->Bought < 1 || Purchase->ResetTime < 0) return false;
    }
    return true;
}

Void RTDispatchShopUpdateTime(struct _RTDispatchInfo* Info, Int64 NowSeconds) {
    Int32 Kept = 0;
    for (Int32 Index = 0; Index < Info->ShopPurchaseCount; Index++) {
        const Int64 ResetTime = Info->ShopPurchases[Index].ResetTime;
        if (!ResetTime || ResetTime > NowSeconds) Info->ShopPurchases[Kept++] = Info->ShopPurchases[Index];
    }
    Info->ShopPurchaseCount = Kept;
}

static struct _RTDispatchPurchase* ShopFindPurchase(struct _RTDispatchInfo* Info, Int32 OfferID) {
    for (Int32 Index = 0; Index < Info->ShopPurchaseCount; Index++) {
        if (Info->ShopPurchases[Index].OfferID == OfferID) return &Info->ShopPurchases[Index];
    }
    return NULL;
}

Int32 RTDispatchShopBought(const struct _RTDispatchInfo* Info, Int32 OfferID, Int64 NowSeconds) {
    for (Int32 Index = 0; Index < Info->ShopPurchaseCount; Index++) {
        const struct _RTDispatchPurchase* Purchase = &Info->ShopPurchases[Index];
        if (Purchase->OfferID == OfferID) return !Purchase->ResetTime || Purchase->ResetTime > NowSeconds ? Purchase->Bought : 0;
    }
    return 0;
}

UInt32 RTDispatchShopBuy(RTRuntimeRef Runtime, struct _RTDispatchInfo* Info, RTCharacterInventoryInfoRef Inventory,
    const struct _RTDispatchOffer* Offer, Int32 Quantity, const UInt16* CostSlots, Int32 CostSlotCount, const UInt16* Destinations,
    UInt64 Alz, Int64 NowSeconds, UInt64* AlzCost) {
    *AlzCost = 0;
    if (Quantity < 1 || Quantity > RUNTIME_DISPATCH_SHOP_MAX_QUANTITY) return RUNTIME_DISPATCH_INVALID;
    if (!ShopTabIsOpen(Offer->Tab, NowSeconds) || Info->Grade < Offer->Grade ||
        Info->LabLevels[RUNTIME_DISPATCH_SHOP_LAB_CATEGORY][Offer->LabSlot] < Offer->LabLevel) return RUNTIME_DISPATCH_CONDITIONS;

    RTDispatchShopUpdateTime(Info, NowSeconds);
    if (Offer->Limit) {
        struct _RTDispatchPurchase* Purchase = ShopFindPurchase(Info, Offer->ID);
        if (Quantity > Offer->Limit - (Purchase ? Purchase->Bought : 0)) return RUNTIME_DISPATCH_CONDITIONS;
        if (!Purchase) {
            if (Info->ShopPurchaseCount >= RUNTIME_DISPATCH_SHOP_MAX_OFFERS) return RUNTIME_DISPATCH_FAILED;
            Purchase = &Info->ShopPurchases[Info->ShopPurchaseCount++];
            Purchase->OfferID = Offer->ID;
            Purchase->Bought = 0;
            Purchase->ResetTime = RTDispatchShopNextReset(Offer->Tab, NowSeconds);
        }
        Purchase->Bought += Quantity;
    }

    /* Antes de gastar: o cliente escolheu os slots vazios com as moedas ainda no inventario */
    for (Int32 Index = 0; Index < Quantity; Index++) {
        if (Destinations[Index] >= RUNTIME_INVENTORY_TOTAL_SIZE || !RTInventoryIsSlotEmpty(Runtime, Inventory, Destinations[Index])) {
            return RUNTIME_DISPATCH_INVALID;
        }
    }

    for (Int32 Index = 0; Index < RUNTIME_DISPATCH_SHOP_COST_COUNT; Index++) {
        const Int32 Type = Offer->CostTypes[Index];
        const Int64 Total = Offer->Prices[Index] * Quantity;
        if (!Type) continue;
        if (Type == SHOP_COST_ALZ) {
            if (Alz < (UInt64)Total) return RUNTIME_DISPATCH_NOT_ENOUGH_ALZ;
            *AlzCost = (UInt64)Total;
        } else if (Type >= SHOP_COST_ITEM_FIRST) {
            if (!RTDispatchTakeItems(Runtime, Inventory, kShopCostItems[Type - SHOP_COST_ITEM_FIRST], Total, CostSlots, CostSlotCount)) {
                return RUNTIME_DISPATCH_CONDITIONS;
            }
        } else {
            Int32* Crystals = &Info->Crystals[Type - SHOP_COST_CRYSTAL_FIRST];
            if (*Crystals < Total) return RUNTIME_DISPATCH_NOT_ENOUGH_CRYSTALS;
            *Crystals -= (Int32)Total;
        }
    }

    /* Slot de destino repetido falha aqui, no segundo item */
    for (Int32 Index = 0; Index < Quantity; Index++) {
        struct _RTItemSlot Slot = { 0 };
        Slot.Item.Serial = Offer->Item;
        Slot.ItemOptions = Offer->Options;
        Slot.SlotIndex = Destinations[Index];
        if (!RTInventorySetSlot(Runtime, Inventory, &Slot)) return RUNTIME_DISPATCH_INVALID;
    }
    return RUNTIME_DISPATCH_SUCCESS;
}
