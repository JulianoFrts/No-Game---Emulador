#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "SpecialBoxRules.h"
#include "SpecialBoxState.h"
#include "WarehouseState.h"

/* Caixa de Presente (Especial). Fluxo do cliente EP42: o cronometro acaba -> C2S 2797 (sorteio) -> C2S 2819 (receber nos slots
 * reservados do inventario). Abrir antes do tempo e C2S 2569 tipo 23 (OnOverlord.c -> SpecialBoxCompleteWithGems). Cada abertura da
 * pontos; com 10000 a Caixa Especial abre (C2S 2796) e o premio vai para um slot (C2S 2818). Dados: SpecialBoxRules.h. */

static Bool SpecialBoxInventorySlotFree(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SlotIndex) {
    Int32 MaxSlots = (Int32)(ServerOptionsGet()->InventoryPages * RUNTIME_INVENTORY_PAGE_SIZE);
    if (MaxSlots <= 0 || MaxSlots > RUNTIME_INVENTORY_TOTAL_SIZE) MaxSlots = RUNTIME_INVENTORY_PAGE_SIZE * 2;
    return SlotIndex >= 0 && SlotIndex < MaxSlots && RTInventoryIsSlotEmpty(Runtime, &Character->InventoryInfo, SlotIndex);
}

// Sorteia um premio da tabela e devolve item, opcoes base (1x) e a palavra de duracao
static Void SpecialBoxRoll(RTRuntimeRef Runtime, const SpecialBoxReward *Table, Int32 Count,
                           UInt64 *Item, UInt64 *Options, UInt32 *Duration) {
    UInt32 Roll = ((UInt32)rand() << 15) ^ (UInt32)rand();
    UInt32 Boost = (UInt32)ServerOptionsGet()->SpecialBoxRareBoost;
    const SpecialBoxReward *Reward = &Table[SpecialBoxPickRewardBoosted(Table, Count, Roll, Boost)];
    RTItemDataRef ItemData = Runtime ? RTRuntimeGetItemDataByIndex(Runtime, Reward->ItemID & RUNTIME_ITEM_MASK_INDEX) : NULL;
    Int32 ClientMaxStack = RTItemClientMaxStackSize(ItemData);
    Bool Stackable = ClientMaxStack >= 2;
    *Item = Reward->ItemID;
    /* Cupom da Caixa de Presente: Transferencia de Conta Nao Permitida (pedido do usuario 16/11) */
    if ((Reward->ItemID & RUNTIME_ITEM_MASK_INDEX) == SPECIAL_BOX_COUPON_ITEM) *Item |= RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER;
    *Options = SpecialBoxRewardOptions(Reward, Stackable, 1);
    if (Stackable && *Options > (UInt64)ClientMaxStack) *Options = (UInt64)ClientMaxStack;
    *Duration = Reward->DurationIndex > 0 ? RTItemDurationWord(Reward->DurationIndex, 0) : 0;
}

// Coloca o premio no slot; false quando o slot nao serve
static Bool SpecialBoxDeliver(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SlotIndex, UInt64 Item, UInt64 Options, UInt32 Duration) {
    if (!SpecialBoxInventorySlotFree(Runtime, Character, SlotIndex)) return false;
    struct _RTItemSlot Slot = { 0 };
    Slot.Item.Serial = Item;
    Slot.ItemOptions = Options;
    Slot.SlotIndex = (UInt16)SlotIndex;
    Slot.ItemDuration.Serial = Duration;
    if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Slot)) return false;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    return true;
}

/* O cliente escolheu um slot que para ele esta vazio, mas o servidor tem um item la. Sem reenviar o item (S2C 414, que recria o slot no
 * cliente: 0x1408FAAC0) ele repete o mesmo pedido a cada segundo, para sempre. Chamar depois de enviar a recusa. */
static Void SpecialBoxResendSlot(SocketRef Socket, SocketConnectionRef Connection, RTItemSlotRef Occupant) {
    if (!Occupant) return;
    S2C_DATA_NFY_CREATE_ITEM* Notification = PacketInit(S2C_DATA_NFY_CREATE_ITEM);
    Notification->Command = S2C_NFY_CREATE_ITEM;
    Notification->ItemType = 0;
    Notification->ItemCount = 1;
    S2C_NFY_CREATE_ITEM_SLOT* Item = PacketAppendStruct(S2C_NFY_CREATE_ITEM_SLOT);
    Item->ItemID = Occupant->Item.Serial;
    Item->ItemOptions = Occupant->ItemOptions;
    Item->InventorySlotIndex = Occupant->SlotIndex;
    Item->ItemDuration = Occupant->ItemDuration.Serial;
    SocketSend(Socket, Connection, Notification);
}

CLIENT_PROCEDURE_BINDING(OPEN_GIFTBOX) {
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) goto error;

    S2C_DATA_OPEN_GIFTBOX* Response = PacketInit(S2C_DATA_OPEN_GIFTBOX);
    Response->Command = S2C_OPEN_GIFTBOX;
    Response->SlotIndex = Packet->Index;
    Int32 Box = Packet->Index;
    if (Box < 0 || Box >= SPECIAL_BOX_COUNT || !SpecialBoxEnabled(Box) || !Client->SpecialBoxLoaded) {
        LogMessageFormat(LOG_LEVEL_ERROR, "GIFTBOX open refused: character=%d box=%d", Client->CharacterDatabaseID, Box);
        return SocketSend(Socket, Connection, Response);
    }
    if (!Client->SpecialBoxes[Box].Rolled) {
        if (!SpecialBoxReady(Box, SpecialBoxElapsed(Client, Box), Client->SpecialBoxes[Box].Total)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "GIFTBOX open refused: character=%d box=%d timer=%lld/%lld", Client->CharacterDatabaseID, Box,
                (long long)SpecialBoxElapsed(Client, Box), (long long)Client->SpecialBoxes[Box].Total);
            return SocketSend(Socket, Connection, Response);
        }
        // Antecedencia desta abertura = Tempo Bonus da janela; entra nos proximos tempos sorteados
        Int64 Early = Client->SpecialBoxes[Box].Total - SpecialBoxElapsed(Client, Box);
        if (Early > SPECIAL_BOX_BONUS_MAX) Early = SPECIAL_BOX_BONUS_MAX;
        if (Early > Client->SpecialBoxBonusSeen) Client->SpecialBoxBonusSeen = Early;
        Int32 RewardCount = 0;
        const SpecialBoxReward *Rewards = SpecialBoxRewards(Box, &RewardCount);
        if (!Rewards) return SocketSend(Socket, Connection, Response);
        SpecialBoxRoll(Runtime, Rewards, RewardCount,
            &Client->SpecialBoxes[Box].RewardItem, &Client->SpecialBoxes[Box].RewardOptions, &Client->SpecialBoxes[Box].RewardDuration);
        Client->SpecialBoxes[Box].Rolled = true;
        SpecialBoxSetElapsed(Client, Box, Client->SpecialBoxes[Box].Total);
        SpecialBoxSave(Client, Box);
    }
    // Ja sorteado (pedido repetido): devolve o mesmo premio
    Response->Count = 1;
    Response->ItemID = Client->SpecialBoxes[Box].RewardItem;
    Response->ItemOptions = Client->SpecialBoxes[Box].RewardOptions;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "GIFTBOX open: character=%d box=%d item=%llu options=%llu", Client->CharacterDatabaseID, Box,
        (unsigned long long)Response->ItemID, (unsigned long long)Response->ItemOptions);
    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(OPEN_GIFTBOX_RECEIVE) {
    if (!Character || !Client || Packet->Signature.Length < sizeof(*Packet) || Packet->Count < 1 || Packet->Count > 64 ||
        Packet->Signature.Length != sizeof(*Packet) + (Packet->Count - 1) * sizeof(C2S_DATA_OPEN_GIFTBOX_ITEMSLOT)) goto error;

    S2C_DATA_OPEN_GIFTBOX_RECEIVE* Response = PacketInit(S2C_DATA_OPEN_GIFTBOX_RECEIVE);
    Response->Command = S2C_OPEN_GIFTBOX_RECEIVE;
    Response->SlotIndex = Packet->SlotIndex;
    Int32 Box = Packet->SlotIndex;
    if (Box < 0 || Box >= SPECIAL_BOX_COUNT || !SpecialBoxEnabled(Box) || !Client->SpecialBoxLoaded || !Client->SpecialBoxes[Box].Rolled) {
        LogMessageFormat(LOG_LEVEL_ERROR, "GIFTBOX receive refused: character=%d box=%d", Client->CharacterDatabaseID, Box);
        return SocketSend(Socket, Connection, Response);
    }
    UInt64 Item = Client->SpecialBoxes[Box].RewardItem, Options = Client->SpecialBoxes[Box].RewardOptions;
    UInt32 Duration = Client->SpecialBoxes[Box].RewardDuration;
    Int32 Bonus = SpecialBoxCountBonus(Box, Client->SpecialBoxes[Box].ReceivedCount);
    RTItemDataRef ItemData = Runtime ? RTRuntimeGetItemDataByIndex(Runtime, (Int32)(UInt32)(Item & RUNTIME_ITEM_MASK_INDEX)) : NULL;
    UInt64 SlotOptions[64];
    UInt16 ExpectedStackSizes[64];
    Int32 ExpectedCount = SpecialBoxPlanDelivery(
        RTItemClientMaxStackSize(ItemData),
        Options,
        Bonus,
        SlotOptions,
        ExpectedStackSizes,
        64
    );

    Bool SlotsValid = ExpectedCount >= 1 && (Int32)Packet->Count == ExpectedCount;
    UInt16 CheckedSlot = Packet->Data[0].InventorySlotIndex; // ultimo slot conferido: o recusado, quando ha recusa
    for (Int32 Index = 0; SlotsValid && Index < ExpectedCount; Index += 1) {
        UInt16 SlotIndex = Packet->Data[Index].InventorySlotIndex;
        CheckedSlot = SlotIndex;
        if (Packet->Data[Index].StackSize != ExpectedStackSizes[Index] ||
            !SpecialBoxInventorySlotFree(Runtime, Character, SlotIndex)) {
            SlotsValid = false;
            break;
        }
        for (Int32 Prev = 0; Prev < Index; Prev += 1) {
            if (Packet->Data[Prev].InventorySlotIndex == SlotIndex) {
                SlotsValid = false;
                break;
            }
        }
    }
    if (!SlotsValid) {
        // item=0: o servidor nao tem nada nesse slot (recusa por quantidade, limite de abas ou slot repetido)
        RTItemSlotRef Occupant = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, CheckedSlot);
        LogMessageFormat(LOG_LEVEL_ERROR, "GIFTBOX receive refused: character=%d box=%d slot=%d packet_count=%u expected_count=%d item=%llu options=%llu duration=%u",
            Client->CharacterDatabaseID, Box, (Int32)CheckedSlot,
            (UInt32)Packet->Count, ExpectedCount,
            Occupant ? (unsigned long long)Occupant->Item.Serial : 0ULL,
            Occupant ? (unsigned long long)Occupant->ItemOptions : 0ULL,
            Occupant ? (UInt32)Occupant->ItemDuration.Serial : 0U);
        SocketSend(Socket, Connection, Response);
        SpecialBoxResendSlot(Socket, Connection, Occupant);
        return;
    }

    struct _RTCharacterInventoryInfo InventoryBackup = Character->InventoryInfo;
    UInt32 SyncMaskBackup = Character->SyncMask;
    UInt32 SyncPriorityBackup = Character->SyncPriority;
    for (Int32 Index = 0; Index < ExpectedCount; Index += 1) {
        if (!SpecialBoxDeliver(Runtime, Character, Packet->Data[Index].InventorySlotIndex, Item, SlotOptions[Index], Duration)) {
            Character->InventoryInfo = InventoryBackup;
            Character->SyncMask = SyncMaskBackup;
            Character->SyncPriority = SyncPriorityBackup;
            LogMessageFormat(LOG_LEVEL_ERROR, "GIFTBOX receive refused: character=%d box=%d slot=%d",
                Client->CharacterDatabaseID, Box, (Int32)Packet->Data[Index].InventorySlotIndex);
            return SocketSend(Socket, Connection, Response);
        }
    }

    // Nova rodada: conta a abertura (ciclo de 20, como no cliente EP42), soma os pontos da Caixa Especial e sorteia o proximo tempo
    Client->SpecialBoxes[Box].ReceivedCount = (Client->SpecialBoxes[Box].ReceivedCount + 1) % 20;
    Client->SpecialBoxPoints += kSpecialBoxOpenPoints[Box];
    if (Client->SpecialBoxPoints > SPECIAL_BOX_POINT_GOAL) Client->SpecialBoxPoints = SPECIAL_BOX_POINT_GOAL;
    SpecialBoxRestart(Client, Box);
    SpecialBoxSave(Client, Box);
    SpecialBoxSavePoints(Client);

    Response->Count = 1;
    Response->ElapsedTime = 0;
    Response->TotalTime = (UInt64)Client->SpecialBoxes[Box].Total;
    Response->ItemCount = (UInt8)ExpectedCount;
    for (Int32 Index = 0; Index < ExpectedCount; Index += 1) {
        S2C_DATA_GIFTBOX_ITEM* ResponseItem = PacketAppendStruct(S2C_DATA_GIFTBOX_ITEM);
        ResponseItem->ItemID = Item;
        ResponseItem->ItemOptions = SlotOptions[Index];
        ResponseItem->InventorySlotIndex = Packet->Data[Index].InventorySlotIndex;
        ResponseItem->ItemDuration = Duration;
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "GIFTBOX receive: character=%d box=%d item=%llu count=%d slot=%d points=%d next=%llds",
        Client->CharacterDatabaseID, Box, (unsigned long long)Item, ExpectedCount,
        (Int32)Packet->Data[0].InventorySlotIndex, Client->SpecialBoxPoints, (long long)Client->SpecialBoxes[Box].Total);
    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}

/* C2S 2569 tipo 23: paga as Gems da abertura atual e libera a caixa agora. Result 0 = ok; Gems em ForceGemCount. */
Void SpecialBoxCompleteWithGems(SocketRef Socket, SocketConnectionRef Connection, ClientContextRef Client, RTCharacterRef Character, Int32 Box) {
    S2C_DATA_PURCHASE_PREMIUM_SERVICE* Response = PacketInit(S2C_DATA_PURCHASE_PREMIUM_SERVICE);
    Response->Command = S2C_OVERLORD_MASTERY_RESET;
    Response->Result = 1;
    Response->ServiceType = 23;
    Response->ForceGemCount = (Int32)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];
    /* O preco segue as aberturas pagas do dia (ResetCount): o cliente mostra Normal 5 / Premium 4 / Extra 4 / Superior 7 com 10/3/1/10
       pagas (print 15/11). Cobrar pela contagem total gerava recusa, e a recusa deixava a janela travada ("Funcao nao pode ser usada"). */
    Int32 Price = (Box >= 0 && Box < SPECIAL_BOX_COUNT) ? SpecialBoxPrice(Box, Client->SpecialBoxes[Box].ResetCount) : 0;
    if (!Price || !SpecialBoxEnabled(Box) || !Client->SpecialBoxLoaded || Client->SpecialBoxes[Box].Rolled ||
        SpecialBoxElapsed(Client, Box) >= Client->SpecialBoxes[Box].Total) {
        LogMessageFormat(LOG_LEVEL_ERROR, "GIFTBOX gems refused: character=%d box=%d price=%d", Client->CharacterDatabaseID, Box, Price);
        return SocketSend(Socket, Connection, Response);
    }
    UInt64 Balance = 0;
    if (!WalletSpendGems(Client->Account.AccountID, (UInt64)Price, &Balance)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "GIFTBOX gems refused: character=%d box=%d price=%d (not enough gems)", Client->CharacterDatabaseID, Box, Price);
        return SocketSend(Socket, Connection, Response);
    }
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = Balance;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Client->SpecialBoxes[Box].ResetCount += 1;
    SpecialBoxSetElapsed(Client, Box, Client->SpecialBoxes[Box].Total);
    SpecialBoxSave(Client, Box);
    Response->Result = 0;
    Response->ForceGemCount = Balance > 0x7fffffffULL ? 0x7fffffff : (Int32)Balance;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "GIFTBOX gems: character=%d box=%d price=%d gems=%llu", Client->CharacterDatabaseID, Box, Price,
        (unsigned long long)Balance);
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(OPEN_SPECIAL_GIFTBOX) {
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) goto error;

    S2C_DATA_OPEN_SPECIAL_GIFTBOX* Response = PacketInit(S2C_DATA_OPEN_SPECIAL_GIFTBOX);
    Response->Command = S2C_OPEN_SPECIAL_GIFTBOX;
    Int32 Slot = SPECIAL_BOX_SPECIAL_SLOT;
    if (!Client->SpecialBoxLoaded || (!Client->SpecialBoxes[Slot].Rolled && Client->SpecialBoxPoints < SPECIAL_BOX_POINT_GOAL)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "GIFTBOX special refused: character=%d points=%d", Client->CharacterDatabaseID, Client->SpecialBoxPoints);
        return SocketSend(Socket, Connection, Response);
    }
    if (!Client->SpecialBoxes[Slot].Rolled) {
        SpecialBoxRoll(Runtime, kSpecialBoxSpecialRewards, (Int32)(sizeof(kSpecialBoxSpecialRewards) / sizeof(kSpecialBoxSpecialRewards[0])),
            &Client->SpecialBoxes[Slot].RewardItem, &Client->SpecialBoxes[Slot].RewardOptions, &Client->SpecialBoxes[Slot].RewardDuration);
        Client->SpecialBoxes[Slot].Rolled = true;
        SpecialBoxSave(Client, Slot);
    }
    Response->Result = 1;
    Response->ItemID = Client->SpecialBoxes[Slot].RewardItem;
    Response->ItemOptions = Client->SpecialBoxes[Slot].RewardOptions;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "GIFTBOX special open: character=%d item=%llu", Client->CharacterDatabaseID, (unsigned long long)Response->ItemID);
    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(RECEIVE_SPECIAL_GIFTBOX) {
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) goto error;

    S2C_DATA_RECEIVE_SPECIAL_GIFTBOX* Response = PacketInit(S2C_DATA_RECEIVE_SPECIAL_GIFTBOX);
    Response->Command = S2C_RECEIVE_SPECIAL_GIFTBOX;
    Int32 Slot = SPECIAL_BOX_SPECIAL_SLOT;
    Int32 SlotIndex = Packet->InventorySlotIndex;
    if (!Client->SpecialBoxLoaded || !Client->SpecialBoxes[Slot].Rolled ||
        !SpecialBoxDeliver(Runtime, Character, SlotIndex, Client->SpecialBoxes[Slot].RewardItem,
            Client->SpecialBoxes[Slot].RewardOptions, Client->SpecialBoxes[Slot].RewardDuration)) {
        RTItemSlotRef Occupant = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex);
        LogMessageFormat(LOG_LEVEL_ERROR, "GIFTBOX special receive refused: character=%d slot=%d item=%llu", Client->CharacterDatabaseID, SlotIndex,
            Occupant ? (unsigned long long)Occupant->Item.Serial : 0ULL);
        SocketSend(Socket, Connection, Response);
        SpecialBoxResendSlot(Socket, Connection, Occupant);
        return;
    }
    Response->Count = 1;
    Response->Item.ItemID = Client->SpecialBoxes[Slot].RewardItem;
    Response->Item.ItemOptions = Client->SpecialBoxes[Slot].RewardOptions;
    Response->Item.InventorySlotIndex = (UInt16)SlotIndex;
    Response->Item.ItemDuration = Client->SpecialBoxes[Slot].RewardDuration;
    Client->SpecialBoxPoints -= SPECIAL_BOX_POINT_GOAL;
    if (Client->SpecialBoxPoints < 0) Client->SpecialBoxPoints = 0;
    Client->SpecialBoxes[Slot].Rolled = false;
    Client->SpecialBoxes[Slot].RewardItem = 0;
    Client->SpecialBoxes[Slot].RewardOptions = 0;
    Client->SpecialBoxes[Slot].RewardDuration = 0;
    SpecialBoxSave(Client, Slot);
    SpecialBoxSavePoints(Client);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "GIFTBOX special receive: character=%d item=%llu slot=%d", Client->CharacterDatabaseID,
        (unsigned long long)Response->Item.ItemID, SlotIndex);
    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}
