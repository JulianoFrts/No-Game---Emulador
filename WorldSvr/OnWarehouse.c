#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCCommands.h"
#include "IPCProtocol.h"
#include "Notification.h"
#include "Server.h"
#include "WarehouseState.h"
#include "StackSplit.h"
#include "RemoteServices.h"

static Void ServerSyncWarehouse(ServerContextRef Server, ClientContextRef Client) {
    WarehouseTouch(Client->Account.AccountID);
    WarehouseMarkChanged(Server->Runtime, Client);
    IPC_DATA_WORLD_UPDATE_ACCOUNT_WAREHOUSE_DATA* Request = PacketInit(IPC_DATA_WORLD_UPDATE_ACCOUNT_WAREHOUSE_DATA);
    Request->Command = IPC_WORLD_UPDATE_ACCOUNT_WAREHOUSE_DATA;
    Request->AccountID = Client->Account.AccountID;
    memcpy(&Request->WarehouseData, &Client->Account.WarehouseData, sizeof(struct _RTCharacterWarehouseInfo));
    SocketSendAll(Server->MasterSocket, Request);
}

CLIENT_PROCEDURE_BINDING(GET_WAREHOUSE) {
    if (!Character || !Client) {
        return SocketDisconnect(Socket, Connection);
    }

    RTCharacterWarehouseInfoRef Warehouse = (RTCharacterWarehouseInfoRef)&Client->Account.WarehouseData;

    /* Le do banco so enquanto o Bau nao mudou nesta conexao. A gravacao passa pelo MasterSvr: retirar um item e reabrir logo em
       seguida trazia de volta a copia antiga, com o item (ou o Alz) ainda no Bau. */
    if (!Client->WarehouseChanged) WarehouseReload(Client->Account.AccountID, (struct _RTCharacterWarehouseInfo*)Warehouse);
    WarehouseTouch(Client->Account.AccountID);

    Bool WarehouseModified = false;
    for (Int32 Index = 0; Index < Warehouse->Info.Count; Index++) {
        RTItemSlotRef Slot = &Warehouse->Slots[Index];
        RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
        if (RTItemNormalizeRemoteCardDuration(ItemData, Slot)) WarehouseModified = true;
        if (!ItemData || ItemData->MaxStackSize <= 1) continue;

        Bool IsQuest = ItemData->ItemType == RUNTIME_ITEM_TYPE_QUEST_S || ItemData->ItemType == RUNTIME_ITEM_TYPE_QUEST_N;
        Bool IsOptionScroll = RTItemTypeHasLowCount(ItemData->ItemType);

        if (IsQuest) {
            if (RTQuestItemGetCount(Slot->ItemOptions) == 0) {
                Slot->ItemOptions = (Slot->ItemOptions & ~0x7FULL) | 1;
                WarehouseModified = true;
            }
        } else if (IsOptionScroll) {
            if ((Slot->ItemOptions & 0x7FULL) == 0) {
                Slot->ItemOptions = (Slot->ItemOptions & ~0x7FULL) | 1;
                WarehouseModified = true;
            }
        } else {
            if (Slot->ItemOptions == 0) {
                Slot->ItemOptions = 1;
                WarehouseModified = true;
            }
        }
    }
    if (WarehouseModified) {
        ServerSyncWarehouse(Server, Client);
    }

    /* Pilhas acima do limite do cliente viram varias pilhas dentro do limite antes de o cliente receber o Bau */
    UInt32 WarehouseCount = Warehouse->Info.Count;
    Int32 SplitStacks = StackSplitOversized(Runtime, Warehouse->Slots, &WarehouseCount, RUNTIME_WAREHOUSE_TOTAL_SIZE, RUNTIME_WAREHOUSE_TOTAL_SIZE);
    if (SplitStacks > 0) {
        Warehouse->Info.Count = (UInt16)WarehouseCount;
        ServerSyncWarehouse(Server, Client);
        LogMessageFormat(LOG_LEVEL_ERROR, "WAREHOUSE stacks split: account=%d new_stacks=%d", Client->Account.AccountID, SplitStacks);
    }

    S2C_DATA_GET_WAREHOUSE* Response = PacketInit(S2C_DATA_GET_WAREHOUSE);
    Response->Command = S2C_GET_WAREHOUSE;
    Response->Count = Warehouse->Info.Count;
    Response->Currency = Warehouse->Info.Currency;

    for (Int32 Index = 0; Index < Warehouse->Info.Count; Index += 1) {
        RTItemSlotRef ItemSlot = &Warehouse->Slots[Index];
        S2C_DATA_GET_WAREHOUSE_SLOT_INDEX* ResponseSlot = PacketAppendStruct(S2C_DATA_GET_WAREHOUSE_SLOT_INDEX);
        ResponseSlot->Item.Serial = ItemSlot->Item.Serial;
        ResponseSlot->Unknown1 = ItemSlot->Unknown1;
        ResponseSlot->ItemOptions = ItemSlot->ItemOptions;
        ResponseSlot->SlotIndex = ItemSlot->SlotIndex;
        ResponseSlot->ItemDuration = ItemSlot->ItemDuration;
    }

    LogMessageFormat(LOG_LEVEL_INFO, "GET_WAREHOUSE: account=%d character=%d items=%u currency=%llu",
        Client->Account.AccountID, Character->CharacterIndex, (UInt32)Response->Count, Response->Currency);

    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(WAREHOUSE_CURRENCY_DEPOSIT) {
    if (!Character || !Client) {
        return SocketDisconnect(Socket, Connection);
    }

    RTCharacterWarehouseInfoRef Warehouse = (RTCharacterWarehouseInfoRef)&Client->Account.WarehouseData;

    S2C_DATA_WAREHOUSE_CURRENCY_DEPOSIT* Response = PacketInit(S2C_DATA_WAREHOUSE_CURRENCY_DEPOSIT);
    Response->Command = S2C_WAREHOUSE_CURRENCY_DEPOSIT;
    Response->Result = 0;
    if (Packet->Signature.Length != sizeof(*Packet) ||
        !WarehouseAccessAllows(Runtime, Character, Packet->WarehouseAccessType, Packet->WarehouseCardSlot)) {
        return SocketSend(Socket, Connection, Response);
    }

    // Deposit
    if (Packet->Amount > 0) {
        Int64 MinimumTax = ServerOptionsGet()->WarehouseTaxMin;
        Int64 MaximumTax = ServerOptionsGet()->WarehouseTaxMax;
        Float64 TaxPercent = (Float64)ServerOptionsGet()->WarehouseTaxBasisPoints / 100.0;

        Int64 TaxAmount = (Int64)((TaxPercent / 100.0) * (Float64)Packet->Amount);
        TaxAmount = MAX(MinimumTax, TaxAmount);
        TaxAmount = MIN(MaximumTax, TaxAmount);

        Int64 RealDepositAmount = Packet->Amount;

        UInt64 CharacterAlz = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];

        if (CharacterAlz < (UInt64)Packet->Amount || (UInt64)MinimumTax >= (UInt64)Packet->Amount) {
            goto error;
        }

        if (CharacterAlz >= (UInt64)(Packet->Amount + TaxAmount)) {
            Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= TaxAmount;
        } else {
            RealDepositAmount -= TaxAmount;
        }

        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= Packet->Amount;
        Warehouse->Info.Currency += RealDepositAmount;
    }
    // Withdraw
    else if (Packet->Amount < 0) {
        Int64 AbsAmount = -Packet->Amount;

        if (Warehouse->Info.Currency < (UInt64)AbsAmount) {
            goto error;
        }

        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] += AbsAmount;
        Warehouse->Info.Currency -= AbsAmount;
    } else {
        goto error;
    }

    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

    ServerSyncWarehouse(Server, Client);

    Response->Result = 1;
    LogMessageFormat(LOG_LEVEL_INFO, "WAREHOUSE_CURRENCY: account=%d character=%d amount=%lld new_wh_currency=%llu",
        Client->Account.AccountID, Character->CharacterIndex, Packet->Amount, Warehouse->Info.Currency);

    SocketSend(Socket, Connection, Response);
    return;

error:
    LogMessageFormat(LOG_LEVEL_WARNING, "WAREHOUSE_CURRENCY_DEPOSIT failed: account=%d character=%d amount=%lld",
        Client->Account.AccountID, Character->CharacterIndex, Packet->Amount);
    Response->Result = 0;
    SocketSend(Socket, Connection, Response);
}
