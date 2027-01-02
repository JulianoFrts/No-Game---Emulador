#pragma once

#include "RuntimeLib/Runtime.h"

#define REMOTE_SHOP_NPC_ID 50
#define WAREHOUSE_ACCESS_REMOTE_CARD 2

static inline Bool RemoteServiceAtSlot(RTRuntimeRef Runtime, RTCharacterRef Character, UInt32 SlotIndex,
    RTRemoteService Service) {
    if (SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) return false;
    RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)SlotIndex);
    return Slot && RTItemRemoteService(RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID)) == Service;
}

static inline Bool RemoteServiceInInventory(RTRuntimeRef Runtime, RTCharacterRef Character, RTRemoteService Service) {
    for (UInt32 Index = 0; Index < Character->InventoryInfo.Count && Index < RUNTIME_INVENTORY_TOTAL_SIZE; Index++) {
        RTItemSlotRef Slot = &Character->InventoryInfo.Slots[Index];
        if (RTItemRemoteService(RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID)) == Service) return true;
    }
    return false;
}

static inline Bool RemoteShopAllowed(RTRuntimeRef Runtime, RTCharacterRef Character) {
    return (Character->PremiumRemoteShop && Character->PremiumExpiredAt > GetTimestamp()) ||
        RemoteServiceInInventory(Runtime, Character, RT_REMOTE_SERVICE_SHOP);
}

static inline Bool WarehouseAccessAllows(RTRuntimeRef Runtime, RTCharacterRef Character, UInt8 AccessType, UInt32 SlotIndex) {
    return Character->ClientVersion != 681 || AccessType != WAREHOUSE_ACCESS_REMOTE_CARD ||
        RemoteServiceAtSlot(Runtime, Character, SlotIndex, RT_REMOTE_SERVICE_WAREHOUSE);
}
