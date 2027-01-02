#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "IPCCommands.h"
#include "IPCProtocol.h"
#include "NationWar.h"
#include "WarehouseState.h"
#include "PetPolicy.h"
#include "RemoteServices.h"
#include <RuntimeLib/SlotEpicUpgrade.h>
#include <time.h>

static Void ServerSyncWarehouse(ServerContextRef Server, ClientContextRef Client) {
    if (!Server || !Client) return;
    WarehouseTouch(Client->Account.AccountID);
    WarehouseMarkChanged(Server->Runtime, Client);
    IPC_DATA_WORLD_UPDATE_ACCOUNT_WAREHOUSE_DATA* Request = PacketInit(IPC_DATA_WORLD_UPDATE_ACCOUNT_WAREHOUSE_DATA);
    Request->Command = IPC_WORLD_UPDATE_ACCOUNT_WAREHOUSE_DATA;
    Request->AccountID = Client->Account.AccountID;
    memcpy(&Request->WarehouseData, &Client->Account.WarehouseData, sizeof(struct _RTCharacterWarehouseInfo));
    SocketSendAll(Server->MasterSocket, Request);
}

static Bool TryCombineSlots(RTRuntimeRef Runtime, RTItemSlotRef SourceSlot, RTItemSlotRef DestSlot) {
    if (!SourceSlot || !DestSlot) return false;
    if (SourceSlot->Item.Serial != DestSlot->Item.Serial) return false;
    if (SourceSlot->ItemDuration.Serial != DestSlot->ItemDuration.Serial) return false;

    RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, SourceSlot->Item.ID);
    if (!ItemData || ItemData->MaxStackSize <= 1) return false;

    return RTItemMergeStackOptions(ItemData, SourceSlot, DestSlot);
}

CLIENT_PROCEDURE_BINDING(MOVE_INVENTORY_ITEM) {
    if (!Character) {
        return SocketDisconnect(Socket, Connection);
    }

    struct _RTCharacterEquipmentInfo kEquipmentInfoBackup;
    struct _RTCharacterInventoryInfo kInventoryInfoBackup;
    struct _RTCharacterInventoryInfo kTempInventoryInfoBackup;
    struct _RTCharacterWarehouseInfo kWarehouseInfoBackup;
    RTCharacterWarehouseInfoRef Warehouse = Client ? (RTCharacterWarehouseInfoRef)&Client->Account.WarehouseData : NULL;

    memcpy(&kEquipmentInfoBackup, &Character->EquipmentInfo, sizeof(struct _RTCharacterEquipmentInfo));
    memcpy(&kInventoryInfoBackup, &Character->InventoryInfo, sizeof(struct _RTCharacterInventoryInfo));
    memcpy(&kTempInventoryInfoBackup, &Character->TemporaryInventoryInfo, sizeof(struct _RTCharacterInventoryInfo));
    if (Warehouse) memcpy(&kWarehouseInfoBackup, Warehouse, sizeof(struct _RTCharacterWarehouseInfo));

    S2C_DATA_MOVE_INVENTORY_ITEM* Response = PacketInit(S2C_DATA_MOVE_INVENTORY_ITEM);
    Response->Command = S2C_MOVE_INVENTORY_ITEM;
    Response->Result = 0;
    Response->Unknown1 = 0;

    if (Character->ClientVersion == 681 && Packet->Signature.Length >= sizeof(*Packet)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "EP42 ITEM MOVE: character=%d bytes=%u source=%u:%u destination=%u:%u",
            Character->CharacterIndex, (UInt32)Packet->Signature.Length,
            Packet->Source.StorageType, Packet->Source.Index,
            Packet->Destination.StorageType, Packet->Destination.Index);
    }

    if (Packet->Signature.Length != sizeof(*Packet)) goto error;
    if ((Packet->Source.StorageType == STORAGE_TYPE_WAREHOUSE || Packet->Destination.StorageType == STORAGE_TYPE_WAREHOUSE) &&
        !WarehouseAccessAllows(Runtime, Character, Packet->WarehouseAccessType, Packet->WarehouseCardSlot)) goto error;

    if (Packet->Source.StorageType == STORAGE_TYPE_INVENTORY &&
        Packet->Destination.StorageType == STORAGE_TYPE_EQUIPMENT) {
        if (Packet->Source.Index >= RUNTIME_INVENTORY_TOTAL_SIZE ||
            Packet->Destination.Index >= RUNTIME_CHARACTER_EQUIPMENT_SLOT_COUNT) goto error;
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Packet->Source.Index);
        if (!Slot) goto error;
        if (Character->ClientVersion == 681 && Packet->Destination.Index == RUNTIME_EQUIPMENT_SLOT_INDEX_PET_APPLIED &&
            !PetAppliedSlotAccepts(RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID),
                Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level)) goto error;

        struct _RTItemSlot SlotCopy = *Slot;
        // The 2165 client receiver merges occupied destinations as stacks.
        // Non-stack exchanges use 2166 and its different completion handler.
        if (RTEquipmentGetSlot(Runtime, &Character->EquipmentInfo, Packet->Destination.Index)) goto error;
        if (!RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Packet->Source.Index)) goto error;

        SlotCopy.SlotIndex = Packet->Destination.Index;
        if (!RTEquipmentSetSlot(Runtime, &Character->EquipmentInfo, &SlotCopy)) goto error;

        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_EQUIPMENT;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

        Response->Result = 1;
    }
    else if (Packet->Source.StorageType == STORAGE_TYPE_EQUIPMENT &&
        Packet->Destination.StorageType == STORAGE_TYPE_INVENTORY) {
        if (Packet->Source.Index >= RUNTIME_CHARACTER_EQUIPMENT_SLOT_COUNT ||
            Packet->Destination.Index >= RUNTIME_INVENTORY_TOTAL_SIZE) goto error;
        RTItemSlotRef Slot = RTEquipmentGetSlot(Runtime, &Character->EquipmentInfo, Packet->Source.Index);
        if (!Slot) goto error;

        struct _RTItemSlot SlotCopy = *Slot;
        if (RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Packet->Destination.Index)) goto error;
        if (!RTEquipmentClearSlot(Runtime, &Character->EquipmentInfo, Packet->Source.Index)) goto error;

        SlotCopy.SlotIndex = Packet->Destination.Index;
        if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &SlotCopy)) goto error;

        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_EQUIPMENT;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

        Response->Result = 1;
    }
    else if (Packet->Source.StorageType == STORAGE_TYPE_INVENTORY &&
        Packet->Destination.StorageType == STORAGE_TYPE_INVENTORY) {
        UInt32 RawSourceIndex = Packet->Source.Index;
        RTCharacterInventoryInfoRef SourceInventory = &Character->InventoryInfo;
        if (RawSourceIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) {
            RawSourceIndex -= RUNTIME_INVENTORY_TOTAL_SIZE;
            SourceInventory = &Character->TemporaryInventoryInfo;
            if (RawSourceIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) goto error;
        }
        if (Packet->Destination.Index >= RUNTIME_INVENTORY_TOTAL_SIZE) goto error;
        Int32 SourceIndex = (Int32)RawSourceIndex;
        if (SourceInventory == &Character->InventoryInfo && SourceIndex == (Int32)Packet->Destination.Index) goto error;

        Bool HadDest = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Packet->Destination.Index) != NULL;
        if (!RTInventoryMoveSlot(Runtime, SourceInventory, &Character->InventoryInfo, SourceIndex, Packet->Destination.Index)) goto error;

        if (HadDest) {
            RTItemSlotRef RemainingSlot = RTInventoryGetSlot(Runtime, SourceInventory, SourceIndex);
            if (RemainingSlot) {
                RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, RemainingSlot->Item.ID);
                UInt64 Rem = RTItemGetStackCount(ItemData ? ItemData->ItemType : 0, RemainingSlot->ItemOptions);
                Response->Unknown1 = (UInt32)MIN(Rem, (UInt64)UINT32_MAX);
            }
        }

        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        if (SourceInventory == &Character->TemporaryInventoryInfo) {
            Character->SyncMask |= RUNTIME_CHARACTER_SYNC_TEMPORARY_INVENTORY;
            Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
        } else {
            Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
        }

        Response->Result = 1;
    }
    else if (Packet->Source.StorageType == STORAGE_TYPE_INVENTORY &&
        Packet->Destination.StorageType == STORAGE_TYPE_WAREHOUSE) {
        if (!Warehouse || Packet->Source.Index >= RUNTIME_INVENTORY_TOTAL_SIZE ||
            Packet->Destination.Index >= RUNTIME_WAREHOUSE_TOTAL_SIZE) goto error;
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Packet->Source.Index);
        if (!Slot) goto error;

        UInt64 CharacterAlz = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
        if (CharacterAlz >= ServerOptionsGet()->WarehouseItemFee) {
            Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= ServerOptionsGet()->WarehouseItemFee;
            Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        } else if (Warehouse->Info.Currency >= ServerOptionsGet()->WarehouseItemFee) {
            Warehouse->Info.Currency -= ServerOptionsGet()->WarehouseItemFee;
        } else {
            goto error;
        }

        RTItemSlotRef DestSlot = RTWarehouseGetSlot(Runtime, Warehouse, Packet->Destination.Index);
        if (DestSlot) {
            if (!TryCombineSlots(Runtime, Slot, DestSlot)) goto error;
            RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
            UInt64 Rem = RTItemGetStackCount(ItemData ? ItemData->ItemType : 0, Slot->ItemOptions);
            if (Rem < 1) {
                if (!RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Packet->Source.Index)) goto error;
            } else {
                Response->Unknown1 = (UInt32)MIN(Rem, (UInt64)UINT32_MAX);
            }
        } else {
            struct _RTItemSlot SlotCopy = *Slot;
            if (!RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Packet->Source.Index)) goto error;
            SlotCopy.SlotIndex = Packet->Destination.Index;
            if (!RTWarehouseSetSlot(Runtime, Warehouse, &SlotCopy)) goto error;
        }

        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
        ServerSyncWarehouse(Server, Client);

        Response->Result = 1;
    }
    else if (Packet->Source.StorageType == STORAGE_TYPE_WAREHOUSE &&
        Packet->Destination.StorageType == STORAGE_TYPE_INVENTORY) {
        if (!Warehouse || Packet->Source.Index >= RUNTIME_WAREHOUSE_TOTAL_SIZE ||
            Packet->Destination.Index >= RUNTIME_INVENTORY_TOTAL_SIZE) goto error;
        RTItemSlotRef Slot = RTWarehouseGetSlot(Runtime, Warehouse, Packet->Source.Index);
        if (!Slot) goto error;

        RTItemSlotRef DestSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Packet->Destination.Index);
        if (DestSlot) {
            if (!TryCombineSlots(Runtime, Slot, DestSlot)) goto error;
            RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
            UInt64 Rem = RTItemGetStackCount(ItemData ? ItemData->ItemType : 0, Slot->ItemOptions);
            if (Rem < 1) {
                if (!RTWarehouseClearSlot(Runtime, Warehouse, Packet->Source.Index)) goto error;
            } else {
                Response->Unknown1 = (UInt32)MIN(Rem, (UInt64)UINT32_MAX);
            }
        } else {
            struct _RTItemSlot SlotCopy = *Slot;
            if (!RTWarehouseClearSlot(Runtime, Warehouse, Packet->Source.Index)) goto error;
            SlotCopy.SlotIndex = Packet->Destination.Index;
            if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &SlotCopy)) goto error;
        }

        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
        ServerSyncWarehouse(Server, Client);

        Response->Result = 1;
    }
    else if (Packet->Source.StorageType == STORAGE_TYPE_WAREHOUSE &&
        Packet->Destination.StorageType == STORAGE_TYPE_WAREHOUSE) {
        if (!Warehouse || Packet->Source.Index >= RUNTIME_WAREHOUSE_TOTAL_SIZE ||
            Packet->Destination.Index >= RUNTIME_WAREHOUSE_TOTAL_SIZE ||
            Packet->Source.Index == Packet->Destination.Index) goto error;
        RTItemSlotRef Slot = RTWarehouseGetSlot(Runtime, Warehouse, Packet->Source.Index);
        if (!Slot) goto error;

        RTItemSlotRef DestSlot = RTWarehouseGetSlot(Runtime, Warehouse, Packet->Destination.Index);
        if (DestSlot) {
            if (!TryCombineSlots(Runtime, Slot, DestSlot)) goto error;
            RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
            UInt64 Rem = RTItemGetStackCount(ItemData ? ItemData->ItemType : 0, Slot->ItemOptions);
            if (Rem < 1) {
                if (!RTWarehouseClearSlot(Runtime, Warehouse, Packet->Source.Index)) goto error;
            } else {
                Response->Unknown1 = (UInt32)MIN(Rem, (UInt64)UINT32_MAX);
            }
        } else {
            struct _RTItemSlot SlotCopy = *Slot;
            if (!RTWarehouseClearSlot(Runtime, Warehouse, Packet->Source.Index)) goto error;
            SlotCopy.SlotIndex = Packet->Destination.Index;
            if (!RTWarehouseSetSlot(Runtime, Warehouse, &SlotCopy)) goto error;
        }

        ServerSyncWarehouse(Server, Client);

        Response->Result = 1;
    }
    else {
        goto error;
    }

    if (Character->ClientVersion == 681 &&
        (Packet->Source.StorageType == STORAGE_TYPE_EQUIPMENT || Packet->Destination.StorageType == STORAGE_TYPE_EQUIPMENT) &&
        RTEquipmentNormalizeWeaponHands(Runtime, &Character->EquipmentInfo)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "ITEM MOVE: character=%d lone weapon changed hands", Character->CharacterIndex);
    }

    LogMessageFormat(LOG_LEVEL_CONNECTION, "ITEM MOVE RESULT: character=%d result=%u", Character->CharacterIndex, (UInt32)Response->Result);
    SocketSend(Socket, Connection, Response);
    if (Character->ClientVersion == 681 &&
        (Packet->Source.StorageType == STORAGE_TYPE_EQUIPMENT || Packet->Destination.StorageType == STORAGE_TYPE_EQUIPMENT)) {
        RTCharacterRefreshEquipmentAttributes(Runtime, Character);
        RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_HP);
        RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_MP);
    }
    return;

error:
    memcpy(&Character->EquipmentInfo, &kEquipmentInfoBackup, sizeof(struct _RTCharacterEquipmentInfo));
    memcpy(&Character->InventoryInfo, &kInventoryInfoBackup, sizeof(struct _RTCharacterInventoryInfo));
    memcpy(&Character->TemporaryInventoryInfo, &kTempInventoryInfoBackup, sizeof(struct _RTCharacterInventoryInfo));
    if (Warehouse) memcpy(Warehouse, &kWarehouseInfoBackup, sizeof(struct _RTCharacterWarehouseInfo));
    Response->Unknown1 = 0;

    if (Character->ClientVersion == 681) {
        /* The EP42 receiver releases its pending operation on Result=0 too.
         * Disconnecting leaves the inventory unavailable during session teardown. */
        Response->Result = 0;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "ITEM MOVE RESULT: character=%d result=0 (rolled back)", Character->CharacterIndex);
        return SocketSend(Socket, Connection, Response);
    }
    return SocketDisconnect(Socket, Connection);
}

static Bool InventoryLocationValid(CSC_DATA_ITEM_SLOT_INDEX Location) {
    return (Location.StorageType == STORAGE_TYPE_INVENTORY && Location.Index < RUNTIME_INVENTORY_TOTAL_SIZE) ||
        (Location.StorageType == STORAGE_TYPE_EQUIPMENT && Location.Index < RUNTIME_CHARACTER_EQUIPMENT_SLOT_COUNT) ||
        (Location.StorageType == STORAGE_TYPE_WAREHOUSE && Location.Index < RUNTIME_WAREHOUSE_TOTAL_SIZE);
}

static RTItemSlotRef InventoryLocationGet(RTRuntimeRef Runtime, RTCharacterRef Character, ClientContextRef Client, CSC_DATA_ITEM_SLOT_INDEX Location) {
    if (Location.StorageType == STORAGE_TYPE_INVENTORY)
        return RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Location.Index);
    if (Location.StorageType == STORAGE_TYPE_EQUIPMENT)
        return RTEquipmentGetSlot(Runtime, &Character->EquipmentInfo, Location.Index);
    if (Location.StorageType == STORAGE_TYPE_WAREHOUSE && Client)
        return RTWarehouseGetSlot(Runtime, (RTCharacterWarehouseInfoRef)&Client->Account.WarehouseData, Location.Index);
    return NULL;
}

static Bool InventoryLocationClear(RTRuntimeRef Runtime, RTCharacterRef Character, ClientContextRef Client, CSC_DATA_ITEM_SLOT_INDEX Location) {
    if (Location.StorageType == STORAGE_TYPE_INVENTORY)
        return RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Location.Index);
    if (Location.StorageType == STORAGE_TYPE_EQUIPMENT)
        return RTEquipmentClearSlot(Runtime, &Character->EquipmentInfo, Location.Index);
    if (Location.StorageType == STORAGE_TYPE_WAREHOUSE && Client)
        return RTWarehouseClearSlot(Runtime, (RTCharacterWarehouseInfoRef)&Client->Account.WarehouseData, Location.Index);
    return false;
}

CLIENT_PROCEDURE_BINDING(EXPIRE_ITEM) {
    if (!Character || Character->ClientVersion != 681) return;

    S2C_DATA_EXPIRE_ITEM* Response = PacketInit(S2C_DATA_EXPIRE_ITEM);
    Response->Command = S2C_EXPIRE_ITEM;
    Response->Result = 1; // The native receiver clears the pending queue on refusal.
    if (Packet->Signature.Length != sizeof(*Packet)) return SocketSend(Socket, Connection, Response);

    CSC_DATA_ITEM_SLOT_INDEX Location = { .Index = Packet->SlotIndex };
    // 422 uses its own storage numbering, unlike the move/swap requests.
    switch (Packet->Storage) {
        case 1: Location.StorageType = STORAGE_TYPE_INVENTORY; break;
        case 2: Location.StorageType = STORAGE_TYPE_EQUIPMENT; break;
        case 3: Location.StorageType = STORAGE_TYPE_WAREHOUSE; break;
        default: return SocketSend(Socket, Connection, Response);
    }
    if (!InventoryLocationValid(Location)) return SocketSend(Socket, Connection, Response);

    RTItemSlotRef Item = InventoryLocationGet(Runtime, Character, Client, Location);
    if (!Item || Item->Item.Serial != Packet->ItemSerial ||
        RTItemRemoteService(RTRuntimeGetItemDataByIndex(Runtime, Item->Item.ID)) != RT_REMOTE_SERVICE_NONE ||
        !RTItemDurationIsExpired(Item->ItemDuration, time(NULL)) ||
        !InventoryLocationClear(Runtime, Character, Client, Location))
        return SocketSend(Socket, Connection, Response);

    if (Location.StorageType == STORAGE_TYPE_WAREHOUSE) {
        ServerSyncWarehouse(Server, Client);
    } else {
        Character->SyncMask |= Location.StorageType == STORAGE_TYPE_EQUIPMENT
            ? RUNTIME_CHARACTER_SYNC_EQUIPMENT : RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    }

    Response->Result = 0;
    LogMessageFormat(LOG_LEVEL_INFO, "ITEM EXPIRE: character=%d storage=%u slot=%u",
        Character->CharacterIndex, (UInt32)Packet->Storage, (UInt32)Packet->SlotIndex);
    SocketSend(Socket, Connection, Response);
    if (Location.StorageType == STORAGE_TYPE_EQUIPMENT) {
        RTCharacterRefreshEquipmentAttributes(Runtime, Character);
        RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_HP);
        RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_MP);
    }
}

static Bool InventoryLocationSet(RTRuntimeRef Runtime, RTCharacterRef Character, ClientContextRef Client, CSC_DATA_ITEM_SLOT_INDEX Location, RTItemSlotRef Item) {
    Item->SlotIndex = Location.Index;
    if (Location.StorageType == STORAGE_TYPE_INVENTORY)
        return RTInventorySetSlot(Runtime, &Character->InventoryInfo, Item);
    if (Location.StorageType == STORAGE_TYPE_EQUIPMENT)
        return RTEquipmentSetSlot(Runtime, &Character->EquipmentInfo, Item);
    if (Location.StorageType == STORAGE_TYPE_WAREHOUSE && Client)
        return RTWarehouseSetSlot(Runtime, (RTCharacterWarehouseInfoRef)&Client->Account.WarehouseData, Item);
    return false;
}

static Bool InventoryExchangeLocations(RTRuntimeRef Runtime, RTCharacterRef Character, ClientContextRef Client, CSC_DATA_ITEM_SLOT_INDEX A, CSC_DATA_ITEM_SLOT_INDEX B) {
    if (A.StorageType == B.StorageType && A.Index == B.Index) return true;
    RTItemSlotRef AItem = InventoryLocationGet(Runtime, Character, Client, A);
    RTItemSlotRef BItem = InventoryLocationGet(Runtime, Character, Client, B);
    Bool HasA = AItem != NULL, HasB = BItem != NULL;
    struct _RTItemSlot ACopy, BCopy;
    if (HasA) ACopy = *AItem;
    if (HasB) BCopy = *BItem;
    if (HasA && !InventoryLocationClear(Runtime, Character, Client, A)) return false;
    if (HasB && !InventoryLocationClear(Runtime, Character, Client, B)) return false;
    if (HasB && !InventoryLocationSet(Runtime, Character, Client, A, &BCopy)) return false;
    if (HasA && !InventoryLocationSet(Runtime, Character, Client, B, &ACopy)) return false;
    return true;
}

CLIENT_PROCEDURE_BINDING(EQUIP_ACCESSORY) {
    if (!Character) return SocketDisconnect(Socket, Connection);
    S2C_DATA_EQUIP_ACCESSORY* Response = PacketInit(S2C_DATA_EQUIP_ACCESSORY);
    Response->Command = S2C_EQUIP_ACCESSORY;
    if (Character->ClientVersion != 681 || Packet->Signature.Length != sizeof(*Packet))
        return SocketSend(Socket, Connection, Response);

    LogMessageFormat(LOG_LEVEL_INFO,
        "EP42 ACCESSORY: character=%d source=%u destination=%u group=%u",
        Character->CharacterIndex, Packet->SourceIndex, Packet->DestinationIndex, Packet->Context);
    if (Packet->SourceIndex >= RUNTIME_INVENTORY_TOTAL_SIZE ||
        Packet->DestinationIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) return SocketSend(Socket, Connection, Response);
    RTItemSlotRef Source = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Packet->SourceIndex);
    if (!Source) return SocketSend(Socket, Connection, Response);
    RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Source->Item.ID);
    if (!ItemData || ItemData->MinLevel > Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level)
        return SocketSend(Socket, Connection, Response);

    // Native 0x140a42620 inserts source at vector[0], then these ordered slots.
    // It stops on the first empty slot; the last displaced item returns to the
    // request's inventory destination. This is not a single-slot exchange.
    static const UInt16 Groups[3][4] = {{13,14,0,0}, {15,16,0,0}, {8,9,17,18}};
    UInt32 Group = ItemData->ItemType == RUNTIME_ITEM_TYPE_EARRING ? 1 :
        ItemData->ItemType == RUNTIME_ITEM_TYPE_BRACELET ? 2 :
        ItemData->ItemType == RUNTIME_ITEM_TYPE_RING ? 3 : 0;
    if (!Group || Packet->Context != Group) return SocketSend(Socket, Connection, Response);
    if (Packet->DestinationIndex != Packet->SourceIndex &&
        RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Packet->DestinationIndex))
        return SocketSend(Socket, Connection, Response);

    struct _RTCharacterEquipmentInfo EquipmentBackup = Character->EquipmentInfo;
    struct _RTCharacterInventoryInfo InventoryBackup = Character->InventoryInfo;
    struct _RTItemSlot Carry = *Source;
    Bool HasCarry = true;
    Int32 Count = Group == 3 ? 4 : 2;
    if (!RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Packet->SourceIndex)) goto accessory_error;
    for (Int32 Index = 0; Index < Count && HasCarry; Index++) {
        UInt16 EquipmentIndex = Groups[Group - 1][Index];
        RTItemSlotRef Existing = RTEquipmentGetSlot(Runtime, &Character->EquipmentInfo, EquipmentIndex);
        struct _RTItemSlot Next;
        HasCarry = Existing != NULL;
        if (Existing) {
            Next = *Existing;
            RTItemDataRef ExistingData = RTRuntimeGetItemDataByIndex(Runtime, Next.Item.ID);
            if (!ExistingData || ExistingData->ItemType != ItemData->ItemType) goto accessory_error;
            if (!RTEquipmentClearSlot(Runtime, &Character->EquipmentInfo, EquipmentIndex)) goto accessory_error;
        }
        Carry.SlotIndex = EquipmentIndex;
        if (!RTEquipmentSetSlot(Runtime, &Character->EquipmentInfo, &Carry)) goto accessory_error;
        if (HasCarry) Carry = Next;
    }
    if (HasCarry) {
        Carry.SlotIndex = Packet->DestinationIndex;
        if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Carry)) goto accessory_error;
    }
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_EQUIPMENT | RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    Response->Result = 1;
    SocketSend(Socket, Connection, Response);
    RTCharacterRefreshEquipmentAttributes(Runtime, Character);
    RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_HP);
    RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_MP);
    LogMessageFormat(LOG_LEVEL_INFO, "ACCESSORY RESULT: character=%d result=1", Character->CharacterIndex);
    return;

accessory_error:
    Character->EquipmentInfo = EquipmentBackup;
    Character->InventoryInfo = InventoryBackup;
    LogMessageFormat(LOG_LEVEL_INFO, "ACCESSORY RESULT: character=%d result=0 (rolled back)", Character->CharacterIndex);
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(SWAP_INVENTORY_ITEM) {
    if (!Character) return SocketDisconnect(Socket, Connection);
    S2C_DATA_SWAP_INVENTORY_ITEM* Response = PacketInit(S2C_DATA_SWAP_INVENTORY_ITEM);
    Response->Command = S2C_SWAP_INVENTORY_ITEM;
    if (Character->ClientVersion != 681 || Packet->Signature.Length != sizeof(*Packet))
        return SocketSend(Socket, Connection, Response);

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "EP42 ITEM SWAP: character=%d A=%u:%u B=%u:%u C=%u:%u D=%u:%u tail=%u/%u",
        Character->CharacterIndex, Packet->Source.StorageType, Packet->Source.Index,
        Packet->Destination.StorageType, Packet->Destination.Index,
        Packet->DestinationAlternate.StorageType, Packet->DestinationAlternate.Index,
        Packet->SourceAlternate.StorageType, Packet->SourceAlternate.Index,
        (UInt32)Packet->WarehouseAccessType, Packet->WarehouseCardSlot);

    Bool UsesWarehouse = Packet->Source.StorageType == STORAGE_TYPE_WAREHOUSE ||
        Packet->Destination.StorageType == STORAGE_TYPE_WAREHOUSE ||
        Packet->SourceAlternate.StorageType == STORAGE_TYPE_WAREHOUSE ||
        Packet->DestinationAlternate.StorageType == STORAGE_TYPE_WAREHOUSE;

    // Internal empty locations convert to network storage 7 (0x1408c5748).
    if (!InventoryLocationValid(Packet->Source) || !InventoryLocationValid(Packet->Destination) ||
        (Packet->Source.StorageType == Packet->Destination.StorageType && Packet->Source.Index == Packet->Destination.Index) ||
        (Packet->SourceAlternate.StorageType != 7 && !InventoryLocationValid(Packet->SourceAlternate)) ||
        (Packet->DestinationAlternate.StorageType != 7 && !InventoryLocationValid(Packet->DestinationAlternate)) ||
        (UsesWarehouse ? !WarehouseAccessAllows(Runtime, Character, Packet->WarehouseAccessType, Packet->WarehouseCardSlot) :
            Packet->WarehouseAccessType != 0) ||
        !InventoryLocationGet(Runtime, Character, Client, Packet->Source) ||
        !InventoryLocationGet(Runtime, Character, Client, Packet->Destination)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "ITEM SWAP RESULT: character=%d result=0 (validation)", Character->CharacterIndex);
        return SocketSend(Socket, Connection, Response);
    }

    struct _RTCharacterEquipmentInfo EquipmentBefore = Character->EquipmentInfo;
    struct _RTCharacterInventoryInfo InventoryBefore = Character->InventoryInfo;
    struct _RTCharacterWarehouseInfo WarehouseBefore;
    RTCharacterWarehouseInfoRef Warehouse = Client ? (RTCharacterWarehouseInfoRef)&Client->Account.WarehouseData : NULL;
    if (Warehouse) WarehouseBefore = *Warehouse;

    // Match the EP42 receiver's three swaps at 0x1408d1571..0x1408d15a5:
    // swap(A,B), swap(A,C), swap(B,D); absent extra locations are skipped.
    Bool Success = InventoryExchangeLocations(Runtime, Character, Client, Packet->Source, Packet->Destination);
    if (Success && Packet->DestinationAlternate.StorageType != 7)
        Success = InventoryExchangeLocations(Runtime, Character, Client, Packet->Source, Packet->DestinationAlternate);
    if (Success && Packet->SourceAlternate.StorageType != 7)
        Success = InventoryExchangeLocations(Runtime, Character, Client, Packet->Destination, Packet->SourceAlternate);
    if (Success) {
        RTItemSlotRef Pet = RTEquipmentGetSlot(Runtime, &Character->EquipmentInfo, RUNTIME_EQUIPMENT_SLOT_INDEX_PET_APPLIED);
        RTItemSlotRef Before = RTEquipmentGetSlot(Runtime, &EquipmentBefore, RUNTIME_EQUIPMENT_SLOT_INDEX_PET_APPLIED);
        if (Pet && (!Before || memcmp(Pet, Before, sizeof(*Pet)) != 0) &&
            !PetAppliedSlotAccepts(RTRuntimeGetItemDataByIndex(Runtime, Pet->Item.ID),
                Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level)) Success = false;
    }
    if (!Success) {
        Character->EquipmentInfo = EquipmentBefore;
        Character->InventoryInfo = InventoryBefore;
        if (Warehouse) *Warehouse = WarehouseBefore;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "ITEM SWAP RESULT: character=%d result=0 (rolled back)", Character->CharacterIndex);
        return SocketSend(Socket, Connection, Response);
    }
    if ((Packet->Source.StorageType == STORAGE_TYPE_EQUIPMENT || Packet->Destination.StorageType == STORAGE_TYPE_EQUIPMENT) &&
        RTEquipmentNormalizeWeaponHands(Runtime, &Character->EquipmentInfo)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "ITEM SWAP: character=%d lone weapon changed hands", Character->CharacterIndex);
    }
    Bool EquipmentChanged = memcmp(&EquipmentBefore, &Character->EquipmentInfo, sizeof(EquipmentBefore)) != 0;
    Bool WarehouseChanged = Warehouse && memcmp(&WarehouseBefore, Warehouse, sizeof(WarehouseBefore)) != 0;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_EQUIPMENT | RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    if (WarehouseChanged) {
        ServerSyncWarehouse(Server, Client);
    }
    Response->Result = 1;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "ITEM SWAP RESULT: character=%d result=1", Character->CharacterIndex);
    SocketSend(Socket, Connection, Response);
    if (EquipmentChanged) {
        RTCharacterRefreshEquipmentAttributes(Runtime, Character);
        RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_HP);
        RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_MP);
    }
}

/* Pages the sort may use. The client opens pages I and II by default and unlocks the others only through the premium service
   and blessing bead records of INITIALIZE (inventory expansion), which the server does not send yet, so every character has
   2 pages. When those services exist this is where their expansion is added; Inventory.Pages overrides it. */
#define INVENTORY_DEFAULT_PAGES 2
static UInt32 InventoryEnabledPages(Void) {
    Int32 Pages = (Int32)ServerOptionsGet()->InventoryPages;
    if (Pages < 1 || Pages > RUNTIME_INVENTORY_PAGE_COUNT) Pages = INVENTORY_DEFAULT_PAGES;
    return (UInt32)Pages;
}

/* Applies a sort permutation (the client computes the order: pairs source -> destination) to a slot list, all or nothing:
 * every source must hold an item, no source/destination repeats, destinations stay below Limit, and the resulting anchors
 * (moved and untouched items) never collide. The whole permutation is applied at once (cycles are allowed). Returns false
 * and leaves Slots untouched when anything is invalid. */
static Bool ApplySortPermutation(struct _RTItemSlot* Slots, Int32 Count, Int32 Capacity, Int32 Limit,
    const UInt16* SourceIndices, const UInt16* DestinationIndices, Int32 Pairs,
    CString* OutReason, UInt16* OutSlot) {
    static struct _RTItemSlot Proposed[RUNTIME_WAREHOUSE_TOTAL_SIZE > RUNTIME_INVENTORY_TOTAL_SIZE ? RUNTIME_WAREHOUSE_TOTAL_SIZE : RUNTIME_INVENTORY_TOTAL_SIZE];
    static Bool Sources[1024], Destinations[1024];
    if (OutReason) *OutReason = "ok";
    if (OutSlot) *OutSlot = 0;
    if (Count < 0 || Count > Capacity || Pairs < 0 || Pairs > Capacity || Capacity > 1024) {
        if (OutReason) *OutReason = "bounds";
        return false;
    }
    memcpy(Proposed, Slots, sizeof(struct _RTItemSlot) * Count);
    memset(Sources, 0, sizeof(Sources));
    memset(Destinations, 0, sizeof(Destinations));
    for (Int32 Index = 0; Index < Pairs; Index++) {
        UInt16 Source = SourceIndices[Index], Destination = DestinationIndices[Index];
        if (Source >= Capacity) {
            if (OutReason) *OutReason = "source_range";
            if (OutSlot) *OutSlot = Source;
            return false;
        }
        if (Destination >= Limit) {
            if (OutReason) *OutReason = "dest_limit";
            if (OutSlot) *OutSlot = Destination;
            return false;
        }
        if (Sources[Source]) {
            if (OutReason) *OutReason = "dup_source";
            if (OutSlot) *OutSlot = Source;
            return false;
        }
        if (Destinations[Destination]) {
            if (OutReason) *OutReason = "dup_dest";
            if (OutSlot) *OutSlot = Destination;
            return false;
        }
        Int32 Record = -1;
        for (Int32 Search = 0; Search < Count; Search++) if (Slots[Search].SlotIndex == Source) { Record = Search; break; }
        if (Record < 0) {
            if (OutReason) *OutReason = "missing_source";
            if (OutSlot) *OutSlot = Source;
            return false;
        }
        Sources[Source] = true; Destinations[Destination] = true;
        Proposed[Record].SlotIndex = Destination;
    }
    memset(Destinations, 0, sizeof(Destinations));
    for (Int32 Index = 0; Index < Count; Index++) {
        UInt16 Slot = Proposed[Index].SlotIndex;
        if (Slot >= Capacity || Destinations[Slot]) {
            if (OutReason) *OutReason = (Slot >= Capacity) ? "slot_range" : "collision";
            if (OutSlot) *OutSlot = Slot;
            return false;
        }
        Destinations[Slot] = true;
    }
    for (Int32 Index = 1; Index < Count; Index++) {
        struct _RTItemSlot Value = Proposed[Index];
        Int32 Previous = Index - 1;
        while (Previous >= 0 && Proposed[Previous].SlotIndex > Value.SlotIndex) { Proposed[Previous + 1] = Proposed[Previous]; Previous--; }
        Proposed[Previous + 1] = Value;
    }
    memcpy(Slots, Proposed, sizeof(struct _RTItemSlot) * Count);
    return true;
}

CLIENT_PROCEDURE_BINDING(SORT_WAREHOUSE) {
    if (!Character) {
        return SocketDisconnect(Socket, Connection);
    }

    S2C_DATA_SORT_WAREHOUSE* Response = PacketInit(S2C_DATA_SORT_WAREHOUSE);
    Response->Command = S2C_SORT_WAREHOUSE;
    Response->Success = 0;
    RTCharacterWarehouseInfoRef Warehouse = Client ? (RTCharacterWarehouseInfoRef)&Client->Account.WarehouseData : NULL;
    Response->Currency = Warehouse ? Warehouse->Info.Currency : 0;
    if (Warehouse && Packet->Signature.Length == sizeof(C2S_DATA_SORT_WAREHOUSE) &&
        Packet->Count <= RUNTIME_WAREHOUSE_TOTAL_SIZE &&
        ApplySortPermutation(Warehouse->Slots, Warehouse->Info.Count, RUNTIME_WAREHOUSE_TOTAL_SIZE, RUNTIME_WAREHOUSE_TOTAL_SIZE,
            Packet->SourceIndices, Packet->DestinationIndices, Packet->Count, NULL, NULL)) {
        Response->Success = 1;
        if (Packet->Count) ServerSyncWarehouse(Server, Client);
        LogMessageFormat(LOG_LEVEL_ERROR, "WAREHOUSE SORT ok: count=%u items=%u", (UInt32)Packet->Count, (UInt32)Warehouse->Info.Count);
    } else {
        LogMessageFormat(LOG_LEVEL_ERROR, "WAREHOUSE SORT refused: length=%u count=%u items=%u",
            (UInt32)Packet->Signature.Length, (UInt32)Packet->Count, Warehouse ? (UInt32)Warehouse->Info.Count : 0);
    }
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(SORT_INVENTORY) {
    if (!Character) {
        return SocketDisconnect(Socket, Connection);
    }

    S2C_DATA_SORT_INVENTORY* Response = PacketInit(S2C_DATA_SORT_INVENTORY);
    Response->Command = S2C_SORT_INVENTORY;
    Response->Success = 0;
    /* Diagnostico (ERROR: os canais escondem INFO): todo pedido de Organizar, mesmo os recusados por tamanho/versao */
    LogMessageFormat(LOG_LEVEL_INFO, "INVENTORY SORT request: length=%u expected=%u version=%d count=%u",
        (UInt32)Packet->Signature.Length, (UInt32)sizeof(C2S_DATA_SORT_INVENTORY_EP42), Character->ClientVersion, (UInt32)Packet->Count);
    if (Character->ClientVersion == 681 && Packet->Signature.Length == sizeof(C2S_DATA_SORT_INVENTORY_EP42)) {
        C2S_DATA_SORT_INVENTORY_EP42* Request = (Void*)Packet;
        if (Request->Count > RUNTIME_INVENTORY_TOTAL_SIZE ||
            Character->InventoryInfo.Count > RUNTIME_INVENTORY_TOTAL_SIZE) goto sort_done;
        // Diagnostic (temporary): the order the client computed (it depends on its "sort by field" option)
        {
            Char Pairs[600] = "";
            for (UInt32 Index = 0; Index < Request->Count && Index < 60; Index++) {
                Int32 Used = (Int32)strlen(Pairs);
                snprintf(Pairs + Used, sizeof(Pairs) - Used, "%u>%u ", (UInt32)Request->SourceIndices[Index], (UInt32)Request->DestinationIndices[Index]);
            }
            LogMessageFormat(LOG_LEVEL_INFO, "SORT request: count=%u pairs=%s", (UInt32)Request->Count, Pairs);
        }
        CString Reason = "unknown";
        UInt16 ConflictSlot = 0;
        if (!ApplySortPermutation(Character->InventoryInfo.Slots, Character->InventoryInfo.Count, RUNTIME_INVENTORY_TOTAL_SIZE,
            (Int32)(InventoryEnabledPages() * RUNTIME_INVENTORY_PAGE_SIZE), Request->SourceIndices, Request->DestinationIndices, Request->Count,
            &Reason, &ConflictSlot)) {
            // item=0: o servidor nao tem nada nesse slot
            RTItemSlotRef ConflictItem = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, ConflictSlot);
            LogMessageFormat(LOG_LEVEL_ERROR, "INVENTORY SORT refused: character=%d count=%u items=%u pages=%u reason=%s slot=%u item=%llu options=%llu duration=%u",
                Character->CharacterIndex, (UInt32)Request->Count, (UInt32)Character->InventoryInfo.Count, InventoryEnabledPages(), Reason, (UInt32)ConflictSlot,
                ConflictItem ? (unsigned long long)ConflictItem->Item.Serial : 0ULL,
                ConflictItem ? (unsigned long long)ConflictItem->ItemOptions : 0ULL,
                ConflictItem ? (UInt32)ConflictItem->ItemDuration.Serial : 0U);
            goto sort_done;
        }
        if (Request->Count) {
            Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
            Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
        }
        Response->Success = 1;
        LogMessageFormat(LOG_LEVEL_INFO, "EP42 INVENTORY SORT: character=%d count=%u result=1",
            Character->CharacterIndex, (UInt32)Request->Count);
    }
sort_done:
    LogMessageFormat(LOG_LEVEL_ERROR, "INVENTORY SORT result=%u", (UInt32)Response->Success);
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(SPLIT_INVENTORY_STACK) {
    if (!Character) return SocketDisconnect(Socket, Connection);

    S2C_DATA_SPLIT_INVENTORY_STACK* Response = PacketInit(S2C_DATA_SPLIT_INVENTORY_STACK);
    Response->Command = S2C_SPLIT_INVENTORY_STACK;
    Response->Result = 1; // Native receiver uses zero for success (0x1408cd4e5).

    if (Character->ClientVersion != 681 || Packet->Signature.Length < sizeof(C2S_DATA_SPLIT_INVENTORY_STACK)) goto split_done;

    Bool IsWarehouse = (Packet->StorageType == 1 || Packet->StorageType == STORAGE_TYPE_WAREHOUSE);
    if (Packet->StorageType != 0 && !IsWarehouse) goto split_done;

    RTCharacterWarehouseInfoRef Warehouse = Client ? (RTCharacterWarehouseInfoRef)&Client->Account.WarehouseData : NULL;
    if (IsWarehouse && !Warehouse) goto split_done;

    UInt32 MaxStorageSlots = IsWarehouse ? RUNTIME_WAREHOUSE_TOTAL_SIZE : RUNTIME_INVENTORY_TOTAL_SIZE;
    UInt32 CurrentSlotCount = IsWarehouse ? Warehouse->Info.Count : Character->InventoryInfo.Count;

    UInt32 DestinationCount = Packet->DestinationCount;
    UInt32 TailLength = DestinationCount * sizeof(UInt16);
    if (!DestinationCount || DestinationCount > MaxStorageSlots ||
        Packet->DataLength != TailLength ||
        Packet->Signature.Length != sizeof(C2S_DATA_SPLIT_INVENTORY_STACK) + TailLength) {
        goto split_done;
    }

    UInt16 SourceIndex = Packet->SourceIndex;
    if (SourceIndex >= MaxStorageSlots) goto split_done;

    RTItemSlotRef SourceSlot = IsWarehouse
        ? RTWarehouseGetSlot(Runtime, Warehouse, SourceIndex)
        : RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SourceIndex);
    if (!SourceSlot) goto split_done;

    RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, SourceSlot->Item.ID);
    if (!ItemData || ItemData->MaxStackSize <= 1) goto split_done;

    if (!RTItemOptionsAreStackCount(ItemData, SourceSlot->ItemOptions)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "SPLIT refused: item=%llx options=%llx are not a stack count", (unsigned long long)SourceSlot->Item.Serial, (unsigned long long)SourceSlot->ItemOptions);
        goto split_done;
    }
    UInt64 SourceStackCount = RTItemGetStackCount(ItemData->ItemType, SourceSlot->ItemOptions);

    UInt32 SplitCount = Packet->SplitCount;
    if (!SplitCount || SplitCount > RTItemStackCountLimit(ItemData)) goto split_done;

    UInt64 TotalSplit = (UInt64)SplitCount * DestinationCount;
    if (TotalSplit > SourceStackCount) goto split_done;

    UInt32 NetNewSlots = (TotalSplit == SourceStackCount) ? (DestinationCount - 1) : DestinationCount;
    if (CurrentSlotCount + NetNewSlots > MaxStorageSlots) {
        goto split_done;
    }

    // Verify all destination slots are in range, distinct from source and each other, and currently empty
    Bool SeenSlots[RUNTIME_WAREHOUSE_TOTAL_SIZE] = { 0 };
    for (UInt32 Index = 0; Index < DestinationCount; Index++) {
        UInt16 DestinationIndex;
        memcpy(&DestinationIndex, Packet->Data + Index * sizeof(UInt16), sizeof(UInt16));

        RTItemSlotRef ExistingDest = (DestinationIndex < MaxStorageSlots)
            ? (IsWarehouse
                ? RTWarehouseGetSlot(Runtime, Warehouse, DestinationIndex)
                : RTInventoryGetSlot(Runtime, &Character->InventoryInfo, DestinationIndex))
            : NULL;

        if (DestinationIndex >= MaxStorageSlots ||
            DestinationIndex == SourceIndex ||
            SeenSlots[DestinationIndex] ||
            ExistingDest != NULL) {
            goto split_done;
        }
        SeenSlots[DestinationIndex] = true;
    }

    struct _RTCharacterInventoryInfo InventoryBackup = Character->InventoryInfo;
    struct _RTCharacterWarehouseInfo WarehouseBackup;
    if (IsWarehouse) memcpy(&WarehouseBackup, Warehouse, sizeof(struct _RTCharacterWarehouseInfo));
    struct _RTItemSlot SourceCopy = *SourceSlot;

    if (TotalSplit == SourceStackCount) {
        Bool Cleared = IsWarehouse
            ? RTWarehouseClearSlot(Runtime, Warehouse, SourceIndex)
            : RTInventoryClearSlot(Runtime, &Character->InventoryInfo, SourceIndex);
        if (!Cleared) {
            goto split_rollback;
        }
    } else {
        UInt64 RemainingCount = SourceStackCount - TotalSplit;
        SourceSlot->ItemOptions = RTItemWithStackCount(ItemData->ItemType, SourceCopy.ItemOptions, RemainingCount);
    }

    for (UInt32 Index = 0; Index < DestinationCount; Index++) {
        UInt16 DestinationIndex;
        memcpy(&DestinationIndex, Packet->Data + Index * sizeof(UInt16), sizeof(UInt16));

        struct _RTItemSlot NewSlot = SourceCopy;
        NewSlot.SlotIndex = DestinationIndex;
        NewSlot.ItemOptions = RTItemWithStackCount(ItemData->ItemType, SourceCopy.ItemOptions, SplitCount);

        Bool Inserted = IsWarehouse
            ? RTWarehouseSetSlot(Runtime, Warehouse, &NewSlot)
            : RTInventorySetSlot(Runtime, &Character->InventoryInfo, &NewSlot);
        if (!Inserted) {
            goto split_rollback;
        }
    }

    if (IsWarehouse) {
        ServerSyncWarehouse(Server, Client);
    } else {
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    }
    Response->Result = 0; // Success

    LogMessageFormat(LOG_LEVEL_INFO, "EP42 SPLIT STACK: character=%d storage=%u item=%u source=%u (remaining=%llu) dest_count=%u (split_each=%u, total=%llu) result=0",
        Character->CharacterIndex, (UInt32)Packet->StorageType, SourceCopy.Item.ID, SourceIndex,
        (unsigned long long)(SourceStackCount - TotalSplit),
        DestinationCount, SplitCount, (unsigned long long)TotalSplit);
    goto split_done;

split_rollback:
    if (IsWarehouse) {
        memcpy(Warehouse, &WarehouseBackup, sizeof(struct _RTCharacterWarehouseInfo));
    } else {
        Character->InventoryInfo = InventoryBackup;
    }

split_done:
    if (Response->Result) {
        LogMessageFormat(LOG_LEVEL_INFO, "EP42 SPLIT STACK: character=%d storage=%u result=1 (refused)",
            Character->CharacterIndex, (UInt32)Packet->StorageType);
    }
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(COMBINE_INVENTORY_STACKS) {
    if (!Character) return SocketDisconnect(Socket, Connection);
    S2C_DATA_COMBINE_INVENTORY_STACKS* Response = PacketInit(S2C_DATA_COMBINE_INVENTORY_STACKS);
    Response->Command = S2C_COMBINE_INVENTORY_STACKS;
    Response->Result = 1; // Native receiver uses zero for success.
    if (Character->ClientVersion != 681 || Packet->Signature.Length < sizeof(*Packet)) goto combine_done;
    UInt32 SourceCount = Packet->SourceCount, DestinationCount = Packet->DestinationCount;
    UInt32 TailLength = SourceCount * 2 + DestinationCount * 6;
    LogMessageFormat(LOG_LEVEL_INFO, "EP42 INVENTORY COMBINE REQUEST: character=%d bytes=%u sources=%u destinations=%u data=%u",
        Character->CharacterIndex, (UInt32)Packet->Signature.Length, SourceCount, DestinationCount, (UInt32)Packet->DataLength);
    if (!SourceCount || !DestinationCount || SourceCount > RUNTIME_INVENTORY_TOTAL_SIZE ||
        DestinationCount > SourceCount || Packet->DataLength != TailLength ||
        Packet->Signature.Length != sizeof(*Packet) + TailLength ||
        Character->InventoryInfo.Count > RUNTIME_INVENTORY_TOTAL_SIZE ||
        Character->InventoryInfo.Count - MIN(Character->InventoryInfo.Count, SourceCount) + DestinationCount > RUNTIME_INVENTORY_TOTAL_SIZE)
        goto combine_done;
    // Diagnostic (temporary): why a combine is refused
    for (UInt32 Index = 0; Index < SourceCount; Index++) {
        UInt16 SlotIndex; memcpy(&SlotIndex, Packet->Data + Index * 2, 2);
        RTItemSlotRef Slot = SlotIndex < RUNTIME_INVENTORY_TOTAL_SIZE ? RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex) : NULL;
        RTItemDataRef SlotData = Slot ? RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID) : NULL;
        LogMessageFormat(LOG_LEVEL_INFO, "COMBINE source %u: slot=%u found=%d item=%u serial=%llu duration_serial=%llu count=%llu max=%d",
            Index, (UInt32)SlotIndex, Slot ? 1 : 0, Slot ? (UInt32)Slot->Item.ID : 0,
            Slot ? (unsigned long long)Slot->Item.Serial : 0ULL, Slot ? (unsigned long long)Slot->ItemDuration.Serial : 0ULL,
            Slot ? (unsigned long long)Slot->ItemOptions : 0ULL, SlotData ? (Int32)SlotData->MaxStackSize : -1);
    }
    for (UInt32 Index = 0; Index < DestinationCount; Index++) {
        UInt16 SlotIndex; UInt32 Count;
        memcpy(&SlotIndex, Packet->Data + SourceCount * 2 + Index * 6, 2);
        memcpy(&Count, Packet->Data + SourceCount * 2 + Index * 6 + 2, 4);
        LogMessageFormat(LOG_LEVEL_INFO, "COMBINE destination %u: slot=%u count=%u", Index, (UInt32)SlotIndex, Count);
    }
    Bool Sources[RUNTIME_INVENTORY_TOTAL_SIZE] = {0}, Destinations[RUNTIME_INVENTORY_TOTAL_SIZE] = {0};
    Bool RecordUsed[RUNTIME_INVENTORY_TOTAL_SIZE] = {0};
    struct _RTItemSlot SourceRecords[RUNTIME_INVENTORY_TOTAL_SIZE];
    struct _RTItemSlot Template = {0};
    RTItemDataRef Data = NULL;
    UInt64 SourceTotal = 0, DestinationTotal = 0;
    for (UInt32 Index = 0; Index < SourceCount; Index++) {
        UInt16 SlotIndex; memcpy(&SlotIndex, Packet->Data + Index * 2, 2);
        if (SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE || Sources[SlotIndex]) goto combine_done;
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex);
        if (!Slot) goto combine_done;
        if (!Index) {
            Template = *Slot;
            Data = RTRuntimeGetItemDataByIndex(Runtime, Template.Item.ID);
            if (!Data || Data->MaxStackSize <= 1) goto combine_done;
        }
        UInt64 SlotCount = RTItemGetStackCount(Data->ItemType, Slot->ItemOptions);
        if (SlotCount == 0) SlotCount = 1;
        if (Slot->Item.Serial != Template.Item.Serial || Slot->ItemDuration.Serial != Template.ItemDuration.Serial ||
            RTItemWithStackCount(Data->ItemType, Slot->ItemOptions, 0) != RTItemWithStackCount(Data->ItemType, Template.ItemOptions, 0) ||
            SlotCount > (UInt64)Data->MaxStackSize) goto combine_done;
        Sources[SlotIndex] = true; SourceTotal += SlotCount;
        SourceRecords[Index] = *Slot;
    }
    for (UInt32 Index = 0; Index < DestinationCount; Index++) {
        UInt16 SlotIndex; UInt32 Count;
        memcpy(&SlotIndex, Packet->Data + SourceCount * 2 + Index * 6, 2);
        memcpy(&Count, Packet->Data + SourceCount * 2 + Index * 6 + 2, 4);
        if (SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE || Destinations[SlotIndex] || !Count ||
            Count > RTItemStackCountLimit(Data) ||
            (!Sources[SlotIndex] && RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex))) goto combine_done;
        Destinations[SlotIndex] = true; DestinationTotal += Count;
    }
    if (SourceTotal != DestinationTotal) goto combine_done;
    struct _RTCharacterInventoryInfo Backup = Character->InventoryInfo;
    for (UInt32 Index = 0; Index < RUNTIME_INVENTORY_TOTAL_SIZE; Index++) {
        if (Sources[Index] && !RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Index)) goto combine_rollback;
    }
    for (UInt32 Index = 0; Index < DestinationCount; Index++) {
        UInt16 SlotIndex; UInt32 Count;
        memcpy(&SlotIndex, Packet->Data + SourceCount * 2 + Index * 6, 2);
        memcpy(&Count, Packet->Data + SourceCount * 2 + Index * 6 + 2, 4);
        // Consolidation cannot increase record count. Reuse each surviving
        // record at most once, retaining its unique identity and metadata.
        UInt32 RecordIndex = SourceCount;
        for (UInt32 Candidate = 0; Candidate < SourceCount; Candidate++)
            if (!RecordUsed[Candidate] && SourceRecords[Candidate].SlotIndex == SlotIndex) { RecordIndex = Candidate; break; }
        if (RecordIndex == SourceCount)
            for (UInt32 Candidate = 0; Candidate < SourceCount; Candidate++)
                if (!RecordUsed[Candidate]) { RecordIndex = Candidate; break; }
        if (RecordIndex == SourceCount) goto combine_rollback;
        RecordUsed[RecordIndex] = true;
        struct _RTItemSlot Slot = SourceRecords[RecordIndex]; Slot.SlotIndex = SlotIndex;
        Slot.ItemOptions = RTItemWithStackCount(Data->ItemType, Template.ItemOptions, Count);
        if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Slot)) goto combine_rollback;
    }
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    Response->Result = 0;
    LogMessageFormat(LOG_LEVEL_INFO, "EP42 INVENTORY COMBINE: character=%d sources=%u destinations=%u total=%llu result=0",
        Character->CharacterIndex, SourceCount, DestinationCount, (unsigned long long)SourceTotal);
    goto combine_done;
combine_rollback:
    Character->InventoryInfo = Backup;
combine_done:
    LogMessageFormat(LOG_LEVEL_ERROR, "EP42 INVENTORY COMBINE: character=%d result=%u (0 = ok)", Character->CharacterIndex, (UInt32)Response->Result);
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(EVENT_INVENTORY_WITHDRAW) {
    if (!Character) return SocketDisconnect(Socket, Connection);

    /* Opcode 2495 (0x9BF): COMBINE_WAREHOUSE_STACKS (sender 0x1408d6b80, receiver 0x1408d28dc).
       Uses the exact same wire layout as COMBINE_INVENTORY_STACKS (2501), operating on Warehouse slots (0..1023). */
    S2C_DATA_EVENT_INVENTORY_WITHDRAW* Response = PacketInit(S2C_DATA_EVENT_INVENTORY_WITHDRAW);
    Response->Command = S2C_EVENT_INVENTORY_WITHDRAW;
    Response->Result = 1; // 0 is success in 0x1408d28dc

    RTCharacterWarehouseInfoRef Warehouse = Client ? (RTCharacterWarehouseInfoRef)&Client->Account.WarehouseData : NULL;
    if (!Warehouse || Character->ClientVersion != 681 || Packet->Signature.Length < sizeof(C2S_DATA_EVENT_INVENTORY_WITHDRAW)) goto withdraw_done;

    UInt32 SourceCount = Packet->SourceCount, DestinationCount = Packet->DestinationCount;
    UInt32 TailLength = SourceCount * sizeof(UInt16) + DestinationCount * 6;
    LogMessageFormat(LOG_LEVEL_INFO, "EP42 WAREHOUSE COMBINE REQUEST: character=%d bytes=%u sources=%u destinations=%u data=%u",
        Character->CharacterIndex, (UInt32)Packet->Signature.Length, SourceCount, DestinationCount, (UInt32)Packet->DataLength);
    if (!SourceCount || !DestinationCount || SourceCount > RUNTIME_WAREHOUSE_TOTAL_SIZE ||
        DestinationCount > SourceCount || Packet->DataLength != TailLength ||
        Packet->Signature.Length != sizeof(C2S_DATA_EVENT_INVENTORY_WITHDRAW) + TailLength ||
        Warehouse->Info.Count > RUNTIME_WAREHOUSE_TOTAL_SIZE ||
        Warehouse->Info.Count - MIN((UInt32)Warehouse->Info.Count, SourceCount) + DestinationCount > RUNTIME_WAREHOUSE_TOTAL_SIZE) {
        goto withdraw_done;
    }

    Bool Sources[RUNTIME_WAREHOUSE_TOTAL_SIZE] = {0}, Destinations[RUNTIME_WAREHOUSE_TOTAL_SIZE] = {0};
    Bool RecordUsed[RUNTIME_WAREHOUSE_TOTAL_SIZE] = {0};
    struct _RTItemSlot SourceRecords[RUNTIME_WAREHOUSE_TOTAL_SIZE];
    struct _RTItemSlot Template = {0};
    RTItemDataRef Data = NULL;
    UInt64 SourceTotal = 0, DestinationTotal = 0;

    for (UInt32 Index = 0; Index < SourceCount; Index++) {
        UInt16 SlotIndex;
        memcpy(&SlotIndex, Packet->Data + Index * 2, 2);
        if (SlotIndex >= RUNTIME_WAREHOUSE_TOTAL_SIZE || Sources[SlotIndex]) goto withdraw_done;
        RTItemSlotRef Slot = RTWarehouseGetSlot(Runtime, Warehouse, SlotIndex);
        if (!Slot) goto withdraw_done;
        if (!Index) {
            Template = *Slot;
            Data = RTRuntimeGetItemDataByIndex(Runtime, Template.Item.ID);
            if (!Data || Data->MaxStackSize <= 1) goto withdraw_done;
        }
        UInt64 SlotCount = RTItemGetStackCount(Data->ItemType, Slot->ItemOptions);
        if (SlotCount == 0) SlotCount = 1;
        if (Slot->Item.Serial != Template.Item.Serial || Slot->ItemDuration.Serial != Template.ItemDuration.Serial ||
            RTItemWithStackCount(Data->ItemType, Slot->ItemOptions, 0) != RTItemWithStackCount(Data->ItemType, Template.ItemOptions, 0) ||
            SlotCount > (UInt64)Data->MaxStackSize) {
            goto withdraw_done;
        }
        Sources[SlotIndex] = true;
        SourceTotal += SlotCount;
        SourceRecords[Index] = *Slot;
    }

    for (UInt32 Index = 0; Index < DestinationCount; Index++) {
        UInt16 SlotIndex;
        UInt32 Count;
        memcpy(&SlotIndex, Packet->Data + SourceCount * 2 + Index * 6, 2);
        memcpy(&Count, Packet->Data + SourceCount * 2 + Index * 6 + 2, 4);
        if (SlotIndex >= RUNTIME_WAREHOUSE_TOTAL_SIZE || Destinations[SlotIndex] || !Count ||
            Count > RTItemStackCountLimit(Data) ||
            (!Sources[SlotIndex] && RTWarehouseGetSlot(Runtime, Warehouse, SlotIndex))) {
            goto withdraw_done;
        }
        Destinations[SlotIndex] = true;
        DestinationTotal += Count;
    }

    if (SourceTotal != DestinationTotal) goto withdraw_done;

    struct _RTCharacterWarehouseInfo Backup = *Warehouse;
    for (UInt32 Index = 0; Index < RUNTIME_WAREHOUSE_TOTAL_SIZE; Index++) {
        if (Sources[Index] && !RTWarehouseClearSlot(Runtime, Warehouse, Index)) goto withdraw_rollback;
    }

    for (UInt32 Index = 0; Index < DestinationCount; Index++) {
        UInt16 SlotIndex;
        UInt32 Count;
        memcpy(&SlotIndex, Packet->Data + SourceCount * 2 + Index * 6, 2);
        memcpy(&Count, Packet->Data + SourceCount * 2 + Index * 6 + 2, 4);

        UInt32 RecordIndex = SourceCount;
        for (UInt32 Candidate = 0; Candidate < SourceCount; Candidate++) {
            if (!RecordUsed[Candidate] && SourceRecords[Candidate].SlotIndex == SlotIndex) {
                RecordIndex = Candidate;
                break;
            }
        }
        if (RecordIndex == SourceCount) {
            for (UInt32 Candidate = 0; Candidate < SourceCount; Candidate++) {
                if (!RecordUsed[Candidate]) {
                    RecordIndex = Candidate;
                    break;
                }
            }
        }
        if (RecordIndex == SourceCount) goto withdraw_rollback;
        RecordUsed[RecordIndex] = true;

        struct _RTItemSlot Slot = SourceRecords[RecordIndex];
        Slot.SlotIndex = SlotIndex;
        Slot.ItemOptions = RTItemWithStackCount(Data->ItemType, Template.ItemOptions, Count);
        if (!RTWarehouseSetSlot(Runtime, Warehouse, &Slot)) goto withdraw_rollback;
    }

    ServerSyncWarehouse(Server, Client);
    Response->Result = 0;
    LogMessageFormat(LOG_LEVEL_INFO, "EP42 WAREHOUSE COMBINE: character=%d sources=%u destinations=%u total=%llu result=0",
        Character->CharacterIndex, SourceCount, DestinationCount, (unsigned long long)SourceTotal);
    goto withdraw_done;

withdraw_rollback:
    *Warehouse = Backup;

withdraw_done:
    LogMessageFormat(LOG_LEVEL_INFO, "EP42 WAREHOUSE COMBINE: character=%d result=%u (0 = ok)", Character->CharacterIndex, (UInt32)Response->Result);
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(DROP_INVENTORY_ITEM) {
    if (!Character) return SocketDisconnect(Socket, Connection);

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!World) goto error;

    struct _RTItemSlot TempSlot = { 0 };
    /* O item no chao nao guarda a validade: jogar e pegar de volta deixava permanente um item com prazo */
    const UInt32 PermanentDuration = RTItemDurationWord(31, 0);

    if (Packet->StorageType == STORAGE_TYPE_INVENTORY) {
        if (Packet->InventorySlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) goto error;
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Packet->InventorySlotIndex);
        if (!Slot || (Slot->ItemDuration.Serial && Slot->ItemDuration.Serial != PermanentDuration)) goto error;
        TempSlot = *Slot;

        if (!RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Packet->InventorySlotIndex)) goto error;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    } else if (Packet->StorageType == STORAGE_TYPE_EQUIPMENT) {
        if (Packet->InventorySlotIndex >= RUNTIME_CHARACTER_EQUIPMENT_SLOT_COUNT) goto error;
        RTItemSlotRef Slot = RTEquipmentGetSlot(Runtime, &Character->EquipmentInfo, Packet->InventorySlotIndex);
        if (!Slot || (Slot->ItemDuration.Serial && Slot->ItemDuration.Serial != PermanentDuration)) goto error;
        TempSlot = *Slot;

        if (!RTEquipmentClearSlot(Runtime, &Character->EquipmentInfo, Packet->InventorySlotIndex)) goto error;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_EQUIPMENT;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
        RTCharacterRefreshEquipmentAttributes(Runtime, Character);
    } else {
        goto error;
    }

    /* Item do Bau do Legado fora da batalha: e destruido (o cliente joga a arma no chao sozinho ao sair do mapa da guerra) */
    if (!RTItemIsWarOnly(TempSlot.Item) ||
        (NationWarFieldIsActive() && World->WorldIndex == Runtime->Config.LegacyWeaponWorldID)) {
        RTWorldSpawnItem(
            Runtime,
            World,
            Client->CharacterEntity,
            TempSlot.Item,
            TempSlot.ItemOptions,
            Character->Movement.PositionCurrent.X,
            Character->Movement.PositionCurrent.Y
        );
    }

    S2C_DATA_DROP_INVENTORY_ITEM* Response = PacketInit(S2C_DATA_DROP_INVENTORY_ITEM);
    Response->Command = S2C_DROP_INVENTORY_ITEM;
    Response->Success = 1;
    LogMessageFormat(LOG_LEVEL_INFO, "DROP_INVENTORY_ITEM: character=%d item=%u options=%llu pos=(%d,%d)",
        Character->CharacterIndex, TempSlot.Item.ID, TempSlot.ItemOptions,
        Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y);
    return SocketSend(Socket, Connection, Response);

error: {
    S2C_DATA_DROP_INVENTORY_ITEM* Response = PacketInit(S2C_DATA_DROP_INVENTORY_ITEM);
    Response->Command = S2C_DROP_INVENTORY_ITEM;
    Response->Success = 0;
    return SocketSend(Socket, Connection, Response);
}
}

CLIENT_PROCEDURE_BINDING(SPECIAL_INVENTORY_ACTION) {
    if (!Character) return SocketDisconnect(Socket, Connection);

    /* Janela "Aprimoramento de Item" > Concede Slot & Epic: Extensor de Slot, Conversor Epico e Amplificador Epico */
    _Static_assert(sizeof(C2S_DATA_SPECIAL_INVENTORY_ACTION) == 18, "C2S 2170 size");
    _Static_assert(sizeof(S2C_DATA_SPECIAL_INVENTORY_ACTION) == 40, "S2C 2170 size");
    enum { RESULT_SUCCESS = 0, RESULT_REFUSED = 1, RESULT_FAILED = 16, RESULT_BOOSTER_FAILED = 27 };

    UInt32 Result = RESULT_REFUSED;
    Bool Consumed = false;
    UInt16 MaterialIndex = 0, TargetIndex = 0;
    RTItemSlotRef Target = NULL;

    if (Character->ClientVersion == 681 && Packet->Signature.Length == sizeof(C2S_DATA_SPECIAL_INVENTORY_ACTION) &&
        Packet->MaterialSlotIndex < RUNTIME_INVENTORY_TOTAL_SIZE && Packet->TargetSlotIndex < RUNTIME_INVENTORY_TOTAL_SIZE) {
        MaterialIndex = (UInt16)Packet->MaterialSlotIndex;
        TargetIndex = (UInt16)Packet->TargetSlotIndex;
        RTItemSlotRef Material = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, MaterialIndex);
        Target = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, TargetIndex);
        RTItemDataRef MaterialData = Material ? RTRuntimeGetItemDataByIndex(Runtime, Material->Item.ID) : NULL;
        RTItemDataRef TargetData = Target ? RTRuntimeGetItemDataByIndex(Runtime, Target->Item.ID) : NULL;
        const Int32 MaterialType = MaterialData ? MaterialData->ItemType : 0;
        const UInt64 OptionsBefore = Target ? Target->ItemOptions : 0;
        Int32 Seed = (Int32)(GetMonotonicMilliseconds() ^ (UInt64)(UInt32)Character->CharacterIndex ^ ((UInt64)TargetIndex << 8));
        Bool Applied = false;

        switch (MaterialType) {
        case RUNTIME_ITEM_TYPE_SLOT_EXTENDER:
        case RUNTIME_ITEM_TYPE_BIKE_SLOT_EXTENDER:
        case RUNTIME_ITEM_TYPE_SLOT_CONVERTER:
            Applied = RTSlotExtendApply(Runtime, Character, MaterialIndex, TargetIndex, &Seed, &Consumed);
            break;
        case RUNTIME_ITEM_TYPE_EPIC_CONVERTER:
            Applied = RTEpicConverterApply(Runtime, Character, MaterialIndex, TargetIndex, &Seed, &Consumed);
            break;
        case RUNTIME_ITEM_TYPE_EPIC_BOOSTER:
            Applied = RTEpicBoosterApply(Runtime, Character, MaterialIndex, TargetIndex, &Seed, &Consumed);
            break;
        default:
            break;
        }

        if (Applied) Result = RESULT_SUCCESS;
        else if (Consumed) Result = MaterialType == RUNTIME_ITEM_TYPE_EPIC_BOOSTER ? RESULT_BOOSTER_FAILED : RESULT_FAILED;

        Target = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, TargetIndex);
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "ITEM UPGRADE 2170: character=%d material=%d type=%d grade=%d-%d target=%d type=%d grade=%d refine=%d craft=%d result=%u options=%llx->%llx",
            Client->CharacterDatabaseID, MaterialData ? MaterialData->ItemID : 0, MaterialType, MaterialData ? MaterialData->Grade : 0,
            MaterialData ? (Int32)MaterialData->EnchantCodeLink : 0, TargetData ? TargetData->ItemID : 0,
            TargetData ? TargetData->ItemType : 0, TargetData ? TargetData->Grade : 0, Target ? (Int32)Target->Item.UpgradeLevel : 0,
            TargetData ? TargetData->CraftGrade : 0, Result, (unsigned long long)OptionsBefore,
            (unsigned long long)(Target ? Target->ItemOptions : 0));
    }

    if (Consumed) {
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    }

    S2C_DATA_SPECIAL_INVENTORY_ACTION* Response = PacketInit(S2C_DATA_SPECIAL_INVENTORY_ACTION);
    Response->Command = S2C_SPECIAL_INVENTORY_ACTION;
    Response->Result = Result;
    if (Result == RESULT_SUCCESS && Target) {
        Response->ItemID = Target->Item.Serial;
        Response->ItemOptions = Target->ItemOptions;
        Response->InventorySlotIndex = Target->SlotIndex;
        Response->ItemDuration = Target->ItemDuration.Serial;
    }
    SocketSend(Socket, Connection, Response);

    /* O cliente apaga o material inteiro do slot; se era uma pilha, o resto volta pelo 414 */
    RTItemSlotRef Remaining = Consumed ? RTInventoryGetSlot(Runtime, &Character->InventoryInfo, MaterialIndex) : NULL;
    if (Remaining) {
        S2C_DATA_NFY_CREATE_ITEM* Notification = PacketInit(S2C_DATA_NFY_CREATE_ITEM);
        Notification->Command = S2C_NFY_CREATE_ITEM;
        Notification->ItemCount = 1;
        S2C_NFY_CREATE_ITEM_SLOT* Item = PacketAppendStruct(S2C_NFY_CREATE_ITEM_SLOT);
        Item->ItemID = Remaining->Item.Serial;
        Item->ItemOptions = Remaining->ItemOptions;
        Item->InventorySlotIndex = Remaining->SlotIndex;
        Item->ItemDuration = Remaining->ItemDuration.Serial;
        SocketSend(Socket, Connection, Notification);
    }
}

CLIENT_PROCEDURE_BINDING(INVENTORY_TAB_ACTION) {
    if (!Character) return SocketDisconnect(Socket, Connection);

    S2C_DATA_INVENTORY_TAB_ACTION* Response = PacketInit(S2C_DATA_INVENTORY_TAB_ACTION);
    Response->Command = S2C_INVENTORY_TAB_ACTION;
    Response->Result = 0; // Success (tab acknowledged)

    if (Character->ClientVersion != 681 || Packet->Signature.Length != sizeof(C2S_DATA_INVENTORY_TAB_ACTION)) {
        Response->Result = 1;
        goto tab_done;
    }

    LogMessageFormat(LOG_LEVEL_INFO, "EP42 INVENTORY TAB ACTION: character=%d tab=%u",
        Character->CharacterIndex, Packet->TabIndex);

tab_done:
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(INVENTORY_TAB_SECONDARY) {
    if (!Character) return SocketDisconnect(Socket, Connection);

    S2C_DATA_INVENTORY_TAB_SECONDARY* Response = PacketInit(S2C_DATA_INVENTORY_TAB_SECONDARY);
    Response->Command = S2C_INVENTORY_TAB_SECONDARY;
    Response->Result = 0;

    if (Character->ClientVersion != 681 || Packet->Signature.Length != sizeof(C2S_DATA_INVENTORY_TAB_SECONDARY)) {
        Response->Result = 1;
        goto tab2_done;
    }

    LogMessageFormat(LOG_LEVEL_INFO, "EP42 INVENTORY TAB SECONDARY: character=%d u1=%u u2=%u",
        Character->CharacterIndex, (UInt32)Packet->Unknown1, (UInt32)Packet->Unknown2);

tab2_done:
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(MOVE_INVENTORY_ITEM_LIST) {
    if (!Character) {
        return SocketDisconnect(Socket, Connection);
    }

    /* Resposta oficial: S2C 2167 (8 bytes), Result = itens movidos; 0 = falha (captura 20261106-211213).
       Antes respondia S2C 2800 (SORT_INVENTORY) e o cliente nao confirmava o movimento. */
    S2C_DATA_MOVE_INVENTORY_ITEM_LIST* Response = PacketInit(S2C_DATA_MOVE_INVENTORY_ITEM_LIST);
    Response->Command = S2C_MOVE_INVENTORY_ITEM_LIST;
    Response->Result = 0;

    Int32 TailLength = Packet->ItemCount * sizeof(CSC_DATA_ITEM_SLOT_INDEX) * 2;
    Int32 PacketLength = sizeof(C2S_DATA_MOVE_INVENTORY_ITEM_LIST) + TailLength;
    if (Packet->Signature.Length != PacketLength) goto error_no_rollback;

    RTCharacterWarehouseInfoRef Warehouse = Client ? (RTCharacterWarehouseInfoRef)&Client->Account.WarehouseData : NULL;
    struct _RTCharacterInventoryInfo kInventoryBackup = Character->InventoryInfo;
    struct _RTCharacterInventoryInfo kTempInventoryBackup = Character->TemporaryInventoryInfo;
    struct _RTCharacterWarehouseInfo kWarehouseBackup;
    if (Warehouse) memcpy(&kWarehouseBackup, Warehouse, sizeof(struct _RTCharacterWarehouseInfo));
    UInt64 kAlzBackup = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];

    Bool InventoryDirty = false;
    Bool TempInventoryDirty = false;
    Bool WarehouseDirty = false;
    Bool InfoDirty = false;

    CSC_DATA_ITEM_SLOT_INDEX* Source = (CSC_DATA_ITEM_SLOT_INDEX*)(&Packet->Data[0]);
    CSC_DATA_ITEM_SLOT_INDEX* Destination = (CSC_DATA_ITEM_SLOT_INDEX*)(&Packet->Data[0] + Packet->ItemCount * sizeof(CSC_DATA_ITEM_SLOT_INDEX));

    for (Int32 Index = 0; Index < Packet->ItemCount; Index += 1) {
        UInt8 SrcType = Source[Index].StorageType;
        UInt8 DstType = Destination[Index].StorageType;

        if (SrcType == STORAGE_TYPE_INVENTORY && DstType == STORAGE_TYPE_INVENTORY) {
            UInt32 RawSourceIndex = Source[Index].Index;
            RTCharacterInventoryInfoRef SourceInventory = &Character->InventoryInfo;
            if (RawSourceIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) {
                RawSourceIndex -= RUNTIME_INVENTORY_TOTAL_SIZE;
                SourceInventory = &Character->TemporaryInventoryInfo;
                if (RawSourceIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) {
                    goto error;
                }
            }
            if (Destination[Index].Index >= RUNTIME_INVENTORY_TOTAL_SIZE) goto error;
            Int32 SourceIndex = (Int32)RawSourceIndex;
            if (SourceInventory == &Character->InventoryInfo && SourceIndex == (Int32)Destination[Index].Index) goto error;

            Bool Success = RTInventoryMoveSlot(
                Runtime,
                SourceInventory,
                &Character->InventoryInfo,
                SourceIndex,
                Destination[Index].Index
            );
            if (Success && RTInventoryGetSlot(Runtime, SourceInventory, SourceIndex)) {
                Success = false;
            }
            if (SourceInventory == &Character->TemporaryInventoryInfo) {
                LogMessageFormat(LOG_LEVEL_ERROR, "MOVE_INVENTORY_ITEM_LIST temporario %u -> %u: %s",
                    (UInt32)Source[Index].Index, (UInt32)Destination[Index].Index, Success ? "ok" : "falhou");
            }

            if (!Success) goto error;
            InventoryDirty = true;
            if (SourceInventory == &Character->TemporaryInventoryInfo) TempInventoryDirty = true;
        }
        else if (SrcType == STORAGE_TYPE_INVENTORY && DstType == STORAGE_TYPE_WAREHOUSE) {
            if (!Warehouse || Source[Index].Index >= RUNTIME_INVENTORY_TOTAL_SIZE ||
                Destination[Index].Index >= RUNTIME_WAREHOUSE_TOTAL_SIZE) goto error;
            RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Source[Index].Index);
            if (!Slot) goto error;

            UInt64 CharacterAlz = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
            if (CharacterAlz >= ServerOptionsGet()->WarehouseItemFee) {
                Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= ServerOptionsGet()->WarehouseItemFee;
                InfoDirty = true;
            } else if (Warehouse->Info.Currency >= ServerOptionsGet()->WarehouseItemFee) {
                Warehouse->Info.Currency -= ServerOptionsGet()->WarehouseItemFee;
            } else {
                goto error;
            }

            RTItemSlotRef DestSlot = RTWarehouseGetSlot(Runtime, Warehouse, Destination[Index].Index);
            if (DestSlot) {
                if (!TryCombineSlots(Runtime, Slot, DestSlot)) goto error;
                RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
                UInt64 Rem = RTItemGetStackCount(ItemData ? ItemData->ItemType : 0, Slot->ItemOptions);
                if (Rem >= 1) goto error;
                if (!RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Source[Index].Index)) goto error;
            } else {
                struct _RTItemSlot SlotCopy = *Slot;
                if (!RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Source[Index].Index)) goto error;
                SlotCopy.SlotIndex = Destination[Index].Index;
                if (!RTWarehouseSetSlot(Runtime, Warehouse, &SlotCopy)) goto error;
            }

            InventoryDirty = true;
            WarehouseDirty = true;
        }
        else if (SrcType == STORAGE_TYPE_WAREHOUSE && DstType == STORAGE_TYPE_INVENTORY) {
            if (!Warehouse || Source[Index].Index >= RUNTIME_WAREHOUSE_TOTAL_SIZE ||
                Destination[Index].Index >= RUNTIME_INVENTORY_TOTAL_SIZE) goto error;
            RTItemSlotRef Slot = RTWarehouseGetSlot(Runtime, Warehouse, Source[Index].Index);
            if (!Slot) goto error;

            RTItemSlotRef DestSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Destination[Index].Index);
            if (DestSlot) {
                if (!TryCombineSlots(Runtime, Slot, DestSlot)) goto error;
                RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
                UInt64 Rem = RTItemGetStackCount(ItemData ? ItemData->ItemType : 0, Slot->ItemOptions);
                if (Rem >= 1) goto error;
                if (!RTWarehouseClearSlot(Runtime, Warehouse, Source[Index].Index)) goto error;
            } else {
                struct _RTItemSlot SlotCopy = *Slot;
                if (!RTWarehouseClearSlot(Runtime, Warehouse, Source[Index].Index)) goto error;
                SlotCopy.SlotIndex = Destination[Index].Index;
                if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &SlotCopy)) goto error;
            }

            InventoryDirty = true;
            WarehouseDirty = true;
        }
        else if (SrcType == STORAGE_TYPE_WAREHOUSE && DstType == STORAGE_TYPE_WAREHOUSE) {
            if (!Warehouse || Source[Index].Index >= RUNTIME_WAREHOUSE_TOTAL_SIZE ||
                Destination[Index].Index >= RUNTIME_WAREHOUSE_TOTAL_SIZE ||
                Source[Index].Index == Destination[Index].Index) goto error;
            RTItemSlotRef Slot = RTWarehouseGetSlot(Runtime, Warehouse, Source[Index].Index);
            if (!Slot) goto error;

            RTItemSlotRef DestSlot = RTWarehouseGetSlot(Runtime, Warehouse, Destination[Index].Index);
            if (DestSlot) {
                if (!TryCombineSlots(Runtime, Slot, DestSlot)) goto error;
                RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
                UInt64 Rem = RTItemGetStackCount(ItemData ? ItemData->ItemType : 0, Slot->ItemOptions);
                if (Rem >= 1) goto error;
                if (!RTWarehouseClearSlot(Runtime, Warehouse, Source[Index].Index)) goto error;
            } else {
                struct _RTItemSlot SlotCopy = *Slot;
                if (!RTWarehouseClearSlot(Runtime, Warehouse, Source[Index].Index)) goto error;
                SlotCopy.SlotIndex = Destination[Index].Index;
                if (!RTWarehouseSetSlot(Runtime, Warehouse, &SlotCopy)) goto error;
            }

            WarehouseDirty = true;
        }
        else {
            goto error;
        }
    }

    if (InventoryDirty) Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    if (TempInventoryDirty) Character->SyncMask |= RUNTIME_CHARACTER_SYNC_TEMPORARY_INVENTORY;
    if (InfoDirty) Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    if (TempInventoryDirty) {
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    } else if (InventoryDirty || InfoDirty) {
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    }
    if (WarehouseDirty) {
        ServerSyncWarehouse(Server, Client);
    }

    Response->Result = Packet->ItemCount;
    return SocketSend(Socket, Connection, Response);

error:
    Character->InventoryInfo = kInventoryBackup;
    Character->TemporaryInventoryInfo = kTempInventoryBackup;
    if (Warehouse) memcpy(Warehouse, &kWarehouseBackup, sizeof(struct _RTCharacterWarehouseInfo));
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = kAlzBackup;

error_no_rollback:
    Response->Result = 0;
    return SocketSend(Socket, Connection, Response);
}
