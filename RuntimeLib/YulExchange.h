#pragma once

#include "Inventory.h"
#include "Item.h"

enum { RT_YUL_MAX_OFFER_COSTS = 3 };

typedef struct {
    RTItem Item;
    UInt64 Options;
    UInt16 Count;
} RTYulOfferCost;

typedef struct {
    RTItem Item;
    UInt64 Options;
    UInt64 Alz;
    Int32 Days;
    UInt16 CostCount;
    RTYulOfferCost Costs[RT_YUL_MAX_OFFER_COSTS];
} RTYulOffer;

Bool RTYulExchange(RTRuntimeRef Runtime, RTCharacterRef Character, const RTYulOffer *Offer,
                   UInt16 Destination, const UInt16 *PaymentSlots, UInt16 PaymentCount, Int64 Now);
