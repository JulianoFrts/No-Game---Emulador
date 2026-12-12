#include "Runtime.h"
#include "YulExchange.h"

Bool RTYulExchange(RTRuntimeRef Runtime, RTCharacterRef Character, const RTYulOffer *Offer,
                   UInt16 Destination, const UInt16 *PaymentSlots, UInt16 PaymentCount, Int64 Now) {
    if (!Runtime || !Character || !Offer || Destination >= RUNTIME_INVENTORY_TOTAL_SIZE ||
        Offer->CostCount > RT_YUL_MAX_OFFER_COSTS || PaymentCount >= RUNTIME_INVENTORY_TOTAL_SIZE ||
        (PaymentCount && !PaymentSlots) || Offer->Days < 0 ||
        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < Offer->Alz) return false;

    struct _RTCharacterInventoryInfo Inventory = Character->InventoryInfo;
    if (Inventory.Count >= RUNTIME_INVENTORY_TOTAL_SIZE ||
        !RTInventoryIsSlotEmpty(Runtime, &Inventory, Destination)) return false;

    UInt16 Remaining[RT_YUL_MAX_OFFER_COSTS] = {0};
    for (UInt16 Index = 0; Index < Offer->CostCount; Index++) {
        if (!Offer->Costs[Index].Count) return false;
        Remaining[Index] = Offer->Costs[Index].Count;
    }

    Bool Used[RUNTIME_INVENTORY_TOTAL_SIZE] = {false};
    for (UInt16 Index = 0; Index < PaymentCount; Index++) {
        UInt16 SlotIndex = PaymentSlots[Index];
        if (SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE || Used[SlotIndex]) return false;
        Used[SlotIndex] = true;
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Inventory, SlotIndex);
        if (!Slot || RTItemDurationIsExpired(Slot->ItemDuration, Now)) return false;

        RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
        if (!Data) return false;
        Bool Stackable = Data->MaxStackSize > 1;
        UInt64 Mask = Stackable ? RTItemStackCountMask(Data->ItemType) : 0;
        Int32 Match = -1;
        for (UInt16 CostIndex = 0; CostIndex < Offer->CostCount; CostIndex++) {
            const RTYulOfferCost *Cost = &Offer->Costs[CostIndex];
            if (Cost->Item.ID != Slot->Item.ID || Cost->Item.UpgradeLevel != Slot->Item.UpgradeLevel ||
                (Cost->Options & ~Mask) != (Slot->ItemOptions & ~Mask)) continue;
            if (Match >= 0) return false;
            Match = CostIndex;
        }
        if (Match < 0 || !Remaining[Match]) return false;

        UInt64 Quantity = Stackable ? MAX(1, Slot->ItemOptions & Mask) : 1;
        UInt64 Consume = MIN(Quantity, Remaining[Match]);
        Remaining[Match] -= (UInt16)Consume;
        if (Quantity == Consume) {
            if (!RTInventoryClearSlot(Runtime, &Inventory, SlotIndex)) return false;
        } else {
            Slot->ItemOptions = (Slot->ItemOptions & ~Mask) | (Quantity - Consume);
        }
    }
    for (UInt16 Index = 0; Index < Offer->CostCount; Index++) {
        if (Remaining[Index]) return false;
    }

    RTItemDataRef RewardData = RTRuntimeGetItemDataByIndex(Runtime, Offer->Item.ID);
    if (!RewardData) return false;
    struct _RTItemSlot Reward = {
        .SlotIndex = Destination,
        .Item = Offer->Item,
        .ItemOptions = RTItemNormalizeOptions(RewardData, Offer->Options),
        .ItemDuration.Serial = Offer->Days ? RTItemDurationWord(RTItemDurationIndexForDays(Offer->Days), Offer->Days) : 0
    };
    if (!RTInventorySetSlot(Runtime, &Inventory, &Reward)) return false;

    Character->InventoryInfo = Inventory;
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= Offer->Alz;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    if (Offer->Alz) Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    return true;
}
