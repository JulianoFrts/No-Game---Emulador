#include <stddef.h>
#include <stdlib.h>
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "EventBingo.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "ShopPricePoolData.h"
#include "ShopPayment.h"
#include "ItemPrice.h"
#include "RequestCraft.h"
#include "RemoteServices.h"
#include "GuildState.h"
#include "EventPass.h"

/* Preco em Alz: o do shop.xml ou, sem preco nenhum, Economy.ShopDefaultPrice. Item pago so com Alz nunca sai por menos do que o NPC
   paga por ele na venda (o mesmo calculo do SELL_ITEM): comprar por 1 e vender pelo valor cheio dava Alz infinito. O cliente recebe
   este mesmo valor na lista da loja (GET_SHOP_DATA). */
static UInt64 ShopAlzPrice(RTRuntimeRef Runtime, RTShopItemDataRef Item) {
    UInt64 Price = Item->Price > 0 ? (UInt64)(UInt32)Item->Price : 0;
    if (Item->WexpPrice > 0 || Item->DpPrice > 0 || Item->ApPrice > 0 || Item->PriceID > 0) return Price;
    if (!Price) Price = ServerOptionsGet()->ShopDefaultPrice;

    RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Item->ItemID & RUNTIME_ITEM_MASK_INDEX);
    if (!Data) return Price;
    UInt64 Options = RTItemNormalizeOptions(Data, ((UInt64)(UInt32)Item->ItemOptionHigh << 32) | (UInt32)Item->ItemOption);
    UInt64 Quantity = Data->MaxStackSize > 1 ? Options & RTItemStackCountMask(Data->ItemType) : 1;
    UInt64 Resale = ItemPriceSell(Data, (UInt32)Item->ItemID, Options, Quantity);
    return MAX(Price, Resale);
}

static RTShopDataRef FindItemShop(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 NpcID) {
    RTShopDataRef Local = RTRuntimeGetShopByWorldNpcID(Runtime, Character->Info.Position.WorldID, NpcID);
    // Some dungeon worlds have an empty NPC 50 record for the global remote shop.
    if (Local && (NpcID != REMOTE_SHOP_NPC_ID || Local->ItemCount > 0)) return Local;
    RTShopDataRef Global = RTRuntimeGetShopByWorldNpcID(Runtime, 0, NpcID);
    return Global ? Global : Local;
}

static Void SendBuyItemRefusal(SocketRef Socket, SocketConnectionRef Connection) {
    S2C_DATA_BUY_ITEM* Refusal = PacketInit(S2C_DATA_BUY_ITEM);
    Refusal->Command = S2C_BUY_ITEM;
    Refusal->Unknown1 = 1;
    SocketSend(Socket, Connection, Refusal);
}

CLIENT_PROCEDURE_BINDING(BUY_ITEM) {
    if (!Character) goto error;

    // EP42 (0x1408d4a18): the price table is longer, so the destination slots start at +0x1482 instead of +4226.
    Bool Ep42 = Character->ClientVersion == 681;
    Int32 Destinations[SERVER_CHARACTER_MAX_BUY_ITEM_COUNT] = { 0 };
    if (Packet->InventoryIndexCount < 1 || Packet->InventoryIndexCount > SERVER_CHARACTER_MAX_BUY_ITEM_COUNT) {
        LogMessageFormat(LOG_LEVEL_ERROR, "BUY_ITEM refused: count=%u length=%u ep42=%d", Packet->InventoryIndexCount, (UInt32)Packet->Signature.Length, Ep42);
        goto error;
    }
    UInt32 DestinationOffset = Ep42 ? 0x1482 : offsetof(C2S_DATA_BUY_ITEM, InventoryIndex);
    if ((UInt64)DestinationOffset + (UInt64)Packet->InventoryIndexCount * sizeof(Int32) > Packet->Signature.Length) {
        LogMessageFormat(LOG_LEVEL_ERROR, "BUY_ITEM refused: packet too short length=%u count=%u offset=%u", (UInt32)Packet->Signature.Length, Packet->InventoryIndexCount, DestinationOffset);
        goto error;
    }
    memcpy(Destinations, (UInt8*)Packet + DestinationOffset, Packet->InventoryIndexCount * sizeof(Int32));

    RTShopDataRef Shop = FindItemShop(Runtime, Character, Packet->NpcID);
    if (!Shop) {
        LogMessageFormat(LOG_LEVEL_ERROR, "BUY_ITEM refused: shop not found world=%d npc=%u", (Int32)Character->Info.Position.WorldID, (UInt32)Packet->NpcID);
        if (Ep42) { SendBuyItemRefusal(Socket, Connection); return; }
        goto error;
    }
    if (Shop->WorldID == 0 && Shop->NpcID == REMOTE_SHOP_NPC_ID && !RemoteShopAllowed(Runtime, Character)) {
        return SendBuyItemRefusal(Socket, Connection);
    }

    Int32 ItemIndex = -1;
    for (Int32 Index = 0; Index < Shop->ItemCount; Index++) {
        RTShopItemDataRef Item = &Shop->Items[Index];
        UInt64 ShopItemOptions = ((UInt64)(UInt32)Item->ItemOptionHigh << 32) | (UInt32)Item->ItemOption;
        if (Item->TabID == Packet->TabIndex &&
            Item->SlotID == Packet->SlotIndex &&
            (UInt32)Item->ItemID == (UInt32)Packet->ItemID &&
            ShopItemOptions == Packet->ItemOptions) {
            ItemIndex = Index;
            break;
        }
    }
    if (ItemIndex < 0) {
        for (Int32 Index = 0; Index < Shop->ItemCount; Index++) {
            RTShopItemDataRef Item = &Shop->Items[Index];
            UInt64 ShopItemOptions = ((UInt64)(UInt32)Item->ItemOptionHigh << 32) | (UInt32)Item->ItemOption;
            if (Item->SlotID == Packet->SlotIndex &&
                (UInt32)Item->ItemID == (UInt32)Packet->ItemID &&
                ShopItemOptions == Packet->ItemOptions) {
                ItemIndex = Index;
                break;
            }
        }
    }
    if (ItemIndex < 0) {
        LogMessageFormat(LOG_LEVEL_ERROR, "BUY_ITEM refused: item not in shop npc=%u tab=%u slot=%u item=%llu options=%llu", (UInt32)Packet->NpcID, (UInt32)Packet->TabIndex, (UInt32)Packet->SlotIndex, (unsigned long long)Packet->ItemID, (unsigned long long)Packet->ItemOptions);
        if (Ep42) { SendBuyItemRefusal(Socket, Connection); return; }
        goto error;
    }

    RTShopItemDataRef Item = &Shop->Items[ItemIndex];

    // Guild Shop (NPC 182) or items requiring a minimum guild level
    if (Shop->NpcID == 182 || Item->MinGuildLevel > 0) {
        UInt32 GuildID = 0, GuildLevel = 0, GuildPerms = 0;
        Char GuildName[MAX_GUILD_NAME_LENGTH] = { 0 };
        ServerLoadCharacterGuildInfo(Client ? Client->CharacterDatabaseID : -1, &GuildID, GuildName, sizeof(GuildName), &GuildLevel, &GuildPerms);

        if (Shop->NpcID == 182) {
            if (GuildID == 0 || GuildLevel < 2 || !(GuildPerms & 0x0200)) {
                LogMessageFormat(LOG_LEVEL_ERROR, "BUY_ITEM refused: guild shop authority check failed char=%d guild=%u level=%u perms=0x%08X",
                    Client ? Client->CharacterDatabaseID : -1, GuildID, GuildLevel, GuildPerms);
                SendBuyItemRefusal(Socket, Connection);
                return;
            }
        }

        if (Item->MinGuildLevel > 0 && GuildLevel < (UInt32)Item->MinGuildLevel) {
            LogMessageFormat(LOG_LEVEL_ERROR, "BUY_ITEM refused: item requires guild level %d but player guild is level %u",
                Item->MinGuildLevel, GuildLevel);
            SendBuyItemRefusal(Socket, Connection);
            return;
        }
    }

    UInt64 TotalPrice = ShopAlzPrice(Runtime, Item) * (UInt64)Packet->InventoryIndexCount;
    UInt64 TotalWexp = (UInt64)(UInt32)Item->WexpPrice * (UInt64)Packet->InventoryIndexCount;
    Int64 TotalDp = (Int64)Item->DpPrice * (Int64)Packet->InventoryIndexCount;
    Int64 TotalAp = (Int64)Item->ApPrice * (Int64)Packet->InventoryIndexCount;

    if (Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < TotalPrice ||
        Character->Info.Honor.Exp < TotalWexp ||
        Character->Info.Resource.DP < TotalDp ||
        Character->Info.Ability.Point < TotalAp) {
        LogMessageFormat(LOG_LEVEL_ERROR, "BUY_ITEM refused: insufficient currency item=%d alz=%llu wexp=%llu dp=%lld ap=%lld", Item->ItemID, (unsigned long long)TotalPrice, (unsigned long long)TotalWexp, (long long)TotalDp, (long long)TotalAp);
        if (Ep42) { SendBuyItemRefusal(Socket, Connection); return; }
        goto error;
    }

    // The purchase is atomic: a failure on any destination used to leave the earlier destinations filled on the server
    // (free items the client never saw), so every later purchase aimed at those slots was refused until a relog. The
    // snapshot also covers the price tokens consumed below.
    static struct _RTCharacterInventoryInfo InventoryBackup;
    memcpy(&InventoryBackup, &Character->InventoryInfo, sizeof(InventoryBackup));

    if (Item->PriceID > 0) {
        struct _RTCharacterInventoryInfo Paid;
        if (!ShopPrepareTokenPayment(Runtime,&Character->InventoryInfo,Item->PriceID,Packet->InventoryIndexCount,
                Packet->ItemPriceTable,Packet->ItemPriceCount,(Int64)time(NULL),&Paid)) {
            LogMessageFormat(LOG_LEVEL_ERROR,"BUY_ITEM refused: token payment does not match pool=%d copies=%u",Item->PriceID,Packet->InventoryIndexCount);
            /* Diagnostico: o que o cliente mandou como pagamento (slot, item e quantidade no servidor) */
            for (UInt32 Row = 0; Row < Packet->ItemPriceCount && Row < 8; Row++) {
                RTItemSlotRef PaySlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)Packet->ItemPriceTable[Row].SlotIndexItemPrice);
                LogMessageFormat(LOG_LEVEL_ERROR, "BUY_ITEM pay row %u: slot=%u amount=%u item=%llu options=%llu",
                    Row, (UInt32)Packet->ItemPriceTable[Row].SlotIndexItemPrice, (UInt32)Packet->ItemPriceTable[Row].AmountItemPrice,
                    PaySlot ? (unsigned long long)PaySlot->Item.Serial : 0ULL, PaySlot ? (unsigned long long)PaySlot->ItemOptions : 0ULL);
            }
            if (Ep42) { SendBuyItemRefusal(Socket,Connection);return; }
            goto error;
        }
        Character->InventoryInfo=Paid;
    }

    Bool Success = true;
    struct _RTItemSlot ItemSlot = { 0 };
    UInt64 FullItemSerial = ((UInt64)(UInt32)Item->ItemProperty << 32) | (UInt32)Item->ItemID;
    UInt64 FullItemOptions = ((UInt64)(UInt32)Item->ItemOptionHigh << 32) | (UInt32)Item->ItemOption;
    RTItemDataRef StackData = RTRuntimeGetItemDataByIndex(Runtime, Item->ItemID & RUNTIME_ITEM_MASK_INDEX);
    Bool Stackable = StackData && StackData->MaxStackSize > 1;
    UInt64 CountMask = Stackable ? RTItemStackCountMask(StackData->ItemType) : UINT64_MAX;
    FullItemOptions = RTItemNormalizeOptions(StackData, FullItemOptions);
    UInt64 UnitCount = FullItemOptions & CountMask;
    if (Stackable && UnitCount < 1) UnitCount = 1;

    Int32 FailedIndex = -1;
    Bool Merged = false;
    for (Int32 Index = 0; Index < Packet->InventoryIndexCount; Index++) {
        if (Destinations[Index] < 0 || Destinations[Index] >= RUNTIME_INVENTORY_TOTAL_SIZE) { Success = false; FailedIndex = Index; break; }
        ItemSlot.SlotIndex = Destinations[Index];
        ItemSlot.Item.Serial = FullItemSerial;
        ItemSlot.ItemOptions = FullItemOptions;
        ItemSlot.ItemDuration.Serial = Item->DurationID > 0 ? RTItemDurationWord(Item->DurationID, 0) : 0;
        RTItemNormalizeRemoteCardDuration(StackData, &ItemSlot);
        // Stackable items need at least one unit, shop entries often carry option 0
        if (Stackable && CountMask == UINT64_MAX && ItemSlot.ItemOptions < 1) ItemSlot.ItemOptions = 1;

        // The client adds a stackable purchase to the stack it already shows in the destination slot
        RTItemSlotRef Existing = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Destinations[Index]);
        if (Existing) {
            UInt64 ExistingCount = Existing->ItemOptions & CountMask;
            Bool SameItem = Stackable && Existing->Item.Serial == FullItemSerial &&
                Existing->ItemDuration.Serial == ItemSlot.ItemDuration.Serial &&
                (Existing->ItemOptions & ~CountMask) == (FullItemOptions & ~CountMask);
            UInt64 MaxCount = Stackable ? MIN((UInt64)StackData->MaxStackSize, CountMask) : 0;
            if (!SameItem || ExistingCount > MaxCount || UnitCount > MaxCount - ExistingCount) {
                LogMessageFormat(LOG_LEVEL_ERROR, "BUY_ITEM destination %d occupied: slot=%d item=%u options=%llu same=%d count=%llu+%llu max=%llu",
                    Index, Destinations[Index], (UInt32)Existing->Item.ID, (unsigned long long)Existing->ItemOptions, SameItem ? 1 : 0,
                    (unsigned long long)ExistingCount, (unsigned long long)UnitCount, (unsigned long long)MaxCount);
                Success = false; FailedIndex = Index; break;
            }
            Existing->ItemOptions = (FullItemOptions & ~CountMask) | (ExistingCount + UnitCount);
            Merged = true;
            continue;
        }

        if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &ItemSlot)) { Success = false; FailedIndex = Index; break; }
    }

    if (!Success) {
        memcpy(&Character->InventoryInfo, &InventoryBackup, sizeof(InventoryBackup));
        LogMessageFormat(LOG_LEVEL_ERROR, "BUY_ITEM refused: inventory slot rejected item=%llu count=%u failed_index=%d slot=%d first_slot=%d",
            (unsigned long long)Item->ItemID, (UInt32)Packet->InventoryIndexCount, FailedIndex,
            FailedIndex >= 0 ? Destinations[FailedIndex] : -1, Destinations[0]);
        if (Ep42) { SendBuyItemRefusal(Socket, Connection); return; }
        goto error;
    }
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    LogMessageFormat(LOG_LEVEL_INFO, "BUY_ITEM ok: item=%llu options=%llu count=%u first_slot=%d merged=%d alz=%llu dp=%lld",
        (unsigned long long)Item->ItemID, (unsigned long long)FullItemOptions, (UInt32)Packet->InventoryIndexCount,
        Destinations[0], Merged ? 1 : 0, (unsigned long long)TotalPrice, (long long)TotalDp);

    /* EventPass "Usar Cupom": cupons (33556525) gastos nesta compra */
    for (UInt32 Index = 0; Item->PriceID > 0 && Index < SHOP_PRICE_POOL_ENTRY_COUNT; Index++) {
        const struct _ShopPricePoolEntry* Price = &kShopPricePoolEntries[Index];
        if (Price->PoolIndex != Item->PriceID || (Price->ItemID & RUNTIME_ITEM_MASK_INDEX) != 33556525U) continue;
        EventPassCount(Server, Client, EVENT_PASS_MISSION_COUPON, 0, (UInt64)Price->ItemCount * Packet->InventoryIndexCount);
    }

    if (TotalPrice) {
        AchievementCount(Server, Client, ACHIEVEMENT_ACTION_SPEND_ALZ, ACHIEVEMENT_TARGET_TRADE, 3, (Int64)MIN(TotalPrice, (UInt64)INT64_MAX), 1);
    }
    if (TotalPrice || TotalWexp || TotalDp || TotalAp) {
        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= TotalPrice;
        Character->Info.Honor.Exp -= TotalWexp;
        Character->Info.Resource.DP -= (Int32)TotalDp;
        Character->Info.Ability.Point -= (UInt16)TotalAp;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    }

    if (TotalDp > 0) {
        S2C_DATA_NFY_CHANGE_DP* Notification = PacketInit(S2C_DATA_NFY_CHANGE_DP);
        Notification->Command = S2C_NFY_CHANGE_DP;
        Notification->DP = Character->Info.Resource.DP;
        Notification->DPDuration = (Character->Info.Resource.DP > 0) ? ((UInt64)GetTimestamp() + 86400ULL) : 0ULL;
        SocketSend(Socket, Connection, Notification);
    }

    S2C_DATA_BUY_ITEM* Response = PacketInit(S2C_DATA_BUY_ITEM);
    Response->Command = S2C_BUY_ITEM;
    Response->ItemID = ItemSlot.Item.Serial;
    Response->ItemOptions = ItemSlot.ItemOptions;
    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(SELL_ITEM) {
    if (!Character) return SocketDisconnect(Socket, Connection);
    if (Packet->Signature.Length < sizeof(*Packet)) return SocketDisconnect(Socket, Connection);

    if (Packet->InventoryIndexCount < 1 || Packet->InventoryIndexCount > SERVER_CHARACTER_MAX_SELL_ITEM_COUNT ||
        Packet->Signature.Length < sizeof(*Packet) + Packet->InventoryIndexCount * sizeof(Int32)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "SELL_ITEM refused: character=%d invalid count=%u length=%u",
            Client ? Client->CharacterDatabaseID : -1, Packet->InventoryIndexCount, (UInt32)Packet->Signature.Length);
        goto refuse;
    }

    RTShopDataRef Shop = FindItemShop(Runtime, Character, Packet->NpcID);
    if (!Shop) {
        LogMessageFormat(LOG_LEVEL_ERROR, "SELL_ITEM refused: character=%d shop_not_found npc=%u",
            Client ? Client->CharacterDatabaseID : -1, Packet->NpcID);
        goto refuse;
    }

    if (Shop->WorldID == 0 && Shop->NpcID == REMOTE_SHOP_NPC_ID && !RemoteShopAllowed(Runtime, Character)) {
        goto refuse;
    }

    if (Shop->NpcID == 182) {
        LogMessageFormat(LOG_LEVEL_ERROR, "SELL_ITEM refused: character=%d cannot sell items to guild shop",
            Client ? Client->CharacterDatabaseID : -1);
        goto refuse;
    }

    // Pre-validate all item slots first
    for (Int32 Index = 0; Index < Packet->InventoryIndexCount; Index++) {
        Int32 ItemSlotIndex = Packet->InventoryIndex[Index];
        if (ItemSlotIndex < 0 || ItemSlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) {
            LogMessageFormat(LOG_LEVEL_ERROR, "SELL_ITEM refused: character=%d invalid slot=%d",
                Client ? Client->CharacterDatabaseID : -1, ItemSlotIndex);
            goto refuse;
        }
        RTItemSlotRef ItemSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, ItemSlotIndex);
        if (!ItemSlot) {
            LogMessageFormat(LOG_LEVEL_ERROR, "SELL_ITEM refused: character=%d slot empty=%d",
                Client ? Client->CharacterDatabaseID : -1, ItemSlotIndex);
            goto refuse;
        }
        RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, ItemSlot->Item.ID);
        if (!ItemData) {
            LogMessageFormat(LOG_LEVEL_ERROR, "SELL_ITEM refused: character=%d item data not found id=%u",
                Client ? Client->CharacterDatabaseID : -1, ItemSlot->Item.ID);
            goto refuse;
        }
    }

    // Execute sale
    for (Int32 Index = 0; Index < Packet->InventoryIndexCount; Index++) {
        Int32 ItemSlotIndex = Packet->InventoryIndex[Index];
        RTItemSlotRef ItemSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, ItemSlotIndex);
        if (!ItemSlot) continue;

        RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, ItemSlot->Item.ID);
        if (!ItemData) continue;

        Int32 RecoverySlotIndex = Character->RecoveryInfo.Count % RUNTIME_CHARACTER_MAX_RECOVERY_SLOT_COUNT;
        // The price the tooltip shows ("Preço") is the BuyPrice field of item.enc (SellPrice is 0 or 1 for almost every item); stacks
        // are paid per unit. The buy back list keeps this same total, which RECOVER_ITEM charges.
        UInt64 Quantity = 1;
        if (ItemData->MaxStackSize > 1) {
            Quantity = ItemSlot->ItemOptions & RTItemStackCountMask(ItemData->ItemType);
            if (!Quantity) Quantity = 1;
        }
        /* Mesmo calculo do tooltip do cliente (ItemPrice.h): equipamento usa aprimoramento, slots e o desconto do S2C 464 */
        UInt64 SellPrice = ItemPriceSell(ItemData, ItemSlot->Item.ID, ItemSlot->ItemOptions, Quantity);
        Character->RecoveryInfo.Prices[RecoverySlotIndex] = SellPrice;
        Character->RecoveryInfo.Slots[RecoverySlotIndex] = *ItemSlot;
        Character->RecoveryInfo.Count = MIN(Character->RecoveryInfo.Count + 1, RUNTIME_CHARACTER_MAX_RECOVERY_SLOT_COUNT);

        RTInventoryClearSlot(Runtime, &Character->InventoryInfo, ItemSlotIndex);

        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] += SellPrice;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    }

    S2C_DATA_SELL_ITEM *Response = PacketInit(S2C_DATA_SELL_ITEM);
    Response->Command = S2C_SELL_ITEM;
    Response->Currency = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    Response->Unknown1 = 0;
    return SocketSend(Socket, Connection, Response);

refuse: ;
    S2C_DATA_SELL_ITEM* Refusal = PacketInit(S2C_DATA_SELL_ITEM);
    Refusal->Command = S2C_SELL_ITEM;
    Refusal->Currency = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    Refusal->Unknown1 = 1;
    return SocketSend(Socket, Connection, Refusal);
}

CLIENT_PROCEDURE_BINDING(GET_SHOP_LIST) {
    if (!Character) goto error;

    S2C_DATA_GET_SHOP_LIST* Response = PacketInit(S2C_DATA_GET_SHOP_LIST);
    Response->Command = S2C_GET_SHOP_LIST;
    Int32 Count = 0;

    // Every shop goes out with the world it belongs to: NPC ids repeat across maps with different items (npc 4 has 20 items
    // in world 1 and 10 in world 2), and the client keeps this list for the whole session. Stamping all of them with the world
    // of the moment made the shops of the next map unreachable (empty shop window) until a relog. The first shop of a
    // (world, npc) pair wins, the same one BUY_ITEM resolves.
    for (Int32 Index = 0; Index < Runtime->ShopDataCount; Index++) {
        RTShopDataRef ShopData = &Runtime->ShopData[Index];

        Bool Duplicate = false;
        for (Int32 Previous = 0; Previous < Index; Previous++) {
            if (Runtime->ShopData[Previous].WorldID == ShopData->WorldID && Runtime->ShopData[Previous].NpcID == ShopData->NpcID) { Duplicate = true; break; }
        }
        if (Duplicate) continue;

        S2C_DATA_GET_SHOP_LIST_INDEX* ShopIndex = PacketAppendStruct(S2C_DATA_GET_SHOP_LIST_INDEX);
        ShopIndex->WorldID = (UInt32)ShopData->WorldID;
        ShopIndex->ShopID = (UInt8)ShopData->NpcID;
        ShopIndex->ShopIndex = (UInt16)ShopData->Index;
        ShopIndex->Unknown1 = (UInt8)ShopData->IsCouponShop;
        Count += 1;
    }
    Response->Count = (UInt16)Count;

    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(GET_SHOP_DATA) {
    if (!Character) goto error;

    RTShopDataRef ShopData = RTRuntimeGetShopByIndex(Runtime, Packet->ShopIndex);
    if (!ShopData) {
        // Unknown shop (for example a special NPC the server has no data for): answer an empty shop instead of kicking the player
        LogMessageFormat(LOG_LEVEL_ERROR, "GET_SHOP_DATA: shop index %u not found (world %d)", (UInt32)Packet->ShopIndex, (Int32)Character->Info.Position.WorldID);
        S2C_DATA_GET_SHOP_DATA* Empty = PacketInit(S2C_DATA_GET_SHOP_DATA);
        Empty->Command = S2C_GET_SHOP_DATA;
        Empty->ShopIndex = Packet->ShopIndex;
        Empty->Count = 0;
        return SocketSend(Socket, Connection, Empty);
    }
    LogMessageFormat(LOG_LEVEL_INFO, "GET_SHOP_DATA shop=%u world=%d npc=%d items=%d", (UInt32)Packet->ShopIndex, ShopData->WorldID, ShopData->NpcID, ShopData->ItemCount);

    S2C_DATA_GET_SHOP_DATA* Response = PacketInit(S2C_DATA_GET_SHOP_DATA);
    Response->Command = S2C_GET_SHOP_DATA;
    Response->ShopIndex = Packet->ShopIndex;
    Response->Count = ShopData->ItemCount;

    for (Int32 Index = 0; Index < ShopData->ItemCount; Index++) {
        RTShopItemDataRef ItemData = &ShopData->Items[Index];
         
        S2C_DATA_GET_SHOP_DATA_INDEX* ItemIndex = PacketAppendStruct(S2C_DATA_GET_SHOP_DATA_INDEX);
        ItemIndex->TabIndex = (UInt16)ItemData->TabID;
        ItemIndex->ShopSlotIndex = (UInt16)ItemData->SlotID;
        ItemIndex->ItemID = (UInt32)ItemData->ItemID;
        ItemIndex->ItemType = (UInt32)ItemData->ItemProperty;
        ItemIndex->ItemOptions = (UInt32)ItemData->ItemOption;
        ItemIndex->ItemOptionsHigh = (UInt32)ItemData->ItemOptionHigh;
        ItemIndex->ItemDuration = (UInt32)ItemData->DurationID;
        ItemIndex->MinLevel = (UInt8)ItemData->MinLevel;
        ItemIndex->MaxLevel = (UInt8)ItemData->MaxLevel;
        ItemIndex->MinGuildLevel = (UInt8)ItemData->MinGuildLevel;
        ItemIndex->MinHonorRank = (Int8)ItemData->MinHonorRank;
        ItemIndex->MaxHonorRank = ItemData->MaxHonorRank ? (Int8)ItemData->MaxHonorRank : 30;
        ItemIndex->OnlyPremium = (UInt8)ItemData->OnlyPremium;
        ItemIndex->DailyLimit = (Int16)ItemData->Limit;
        ItemIndex->AlzPrice = ShopAlzPrice(Runtime, ItemData);
        ItemIndex->WexpPrice = (UInt64)(UInt32)ItemData->WexpPrice;
        ItemIndex->ApPrice = (UInt16)ItemData->ApPrice;
        ItemIndex->DpPrice = (UInt32)ItemData->DpPrice;
        ItemIndex->ShopPricePoolIndex = (Int16)ItemData->PriceID;
    }

    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(GET_SHOP_ITEM_PRICE_POOL) {
    if (!Character) goto error;

    S2C_DATA_GET_SHOP_ITEM_PRICE_POOL* Response = PacketInit(S2C_DATA_GET_SHOP_ITEM_PRICE_POOL);
    Response->Command = S2C_GET_SHOP_ITEM_PRICE_POOL;
    Response->Count = SHOP_PRICE_POOL_ENTRY_COUNT;

    for (Int32 Index = 0; Index < SHOP_PRICE_POOL_ENTRY_COUNT; Index++) {
        S2C_DATA_GET_SHOP_ITEM_PRICE_POOL_INDEX* Entry = PacketAppendStruct(S2C_DATA_GET_SHOP_ITEM_PRICE_POOL_INDEX);
        Entry->PoolIndex = kShopPricePoolEntries[Index].PoolIndex;
        Entry->ItemID = kShopPricePoolEntries[Index].ItemID;
        Entry->ItemOptions = kShopPricePoolEntries[Index].ItemOptions;
        Entry->ItemCount = kShopPricePoolEntries[Index].ItemCount;
    }

    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(GET_SHOP_ROTATION) {
    if (!Character) goto error;

    S2C_DATA_GET_SHOP_ROTATION* Response = PacketInit(S2C_DATA_GET_SHOP_ROTATION);
    Response->Command = S2C_GET_SHOP_ROTATION;
    Response->Result = 0;
    Response->Rotations[0] = 2;
    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(GET_UNKNOWN_2311) {
    if (!Character) goto error;

    /* Favorito / ordenacao do Pedido da Chloe (emissor 0x1408D35E8): grava e responde igual antes */
    RequestCraftSetFavorite(Client, Packet->Unknown2, Packet->Unknown1 != 0);

    S2C_DATA_GET_UNKNOWN_2311* Response = PacketInit(S2C_DATA_GET_UNKNOWN_2311);
    Response->Command = S2C_GET_UNKNOWN_2311;
    Response->Unknown1 = Packet->Unknown1;
    Response->Unknown2 = Packet->Unknown2;
    Response->Result = 1;
    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(GET_EVENT_LIST) {
    if (!Character) goto error;

    /* Com [EventBingo] Enabled = 1 a lista traz o Bingo e a troca da Yul (event_bingo.xml); desligado, vai vazia */
    if (EventBingoSendEventList(Server, Client)) return;

    S2C_DATA_GET_EVENT_LIST* Response = PacketInit(S2C_DATA_GET_EVENT_LIST);
    Response->Command = S2C_GET_EVENT_LIST;
    Response->Result = 0;
    Response->EventCount = 0;
    Response->Unknown1 = 0;
    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(GET_UNKNOWN_2844) {
    if (!Character) goto error;

    static const UInt8 kOfficial2844Data[39] = {
        0xe0, 0xd1, 0xf1, 0x6a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x97, 0x00, 0x00, 0x00, 0x01, 0x00,
        0x97, 0x00, 0x00, 0x00, 0x02, 0x00,
        0x92, 0x00, 0x00, 0x00, 0x03, 0x00,
        0x96, 0x00, 0x00, 0x00, 0x04, 0x00,
        0xaa, 0x00, 0x00, 0x00
    };
    S2C_DATA_GET_UNKNOWN_2844* Response = PacketInit(S2C_DATA_GET_UNKNOWN_2844);
    Response->Command = S2C_GET_UNKNOWN_2844;
    memcpy(Response->Data, kOfficial2844Data, sizeof(kOfficial2844Data));
    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(NOTICE_SYSTEM_UPDATE) {
    if (!Character) goto error;
    (void)Packet;
    return;

error:
    return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(GET_UNKNOWN_3154) {
    if (!Character) goto error;

    S2C_DATA_GET_UNKNOWN_3154* Response = PacketInit(S2C_DATA_GET_UNKNOWN_3154);
    Response->Command = S2C_GET_UNKNOWN_3154;
    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(GET_ITEM_RECOVERY_LIST) {
    if (!Character) goto error;

    S2C_DATA_GET_ITEM_RECOVERY_LIST* Response = PacketInit(S2C_DATA_GET_ITEM_RECOVERY_LIST);
    Response->Command = S2C_GET_ITEM_RECOVERY_LIST;
    Response->Count = Character->RecoveryInfo.Count;

    for (Int32 Index = 0; Index < RUNTIME_CHARACTER_MAX_RECOVERY_SLOT_COUNT; Index += 1) {
        RTItemSlotRef ItemSlot = &Character->RecoveryInfo.Slots[Index];
        if (!ItemSlot->Item.Serial) continue;

        UInt64 RecoveryPrice = Character->RecoveryInfo.Prices[Index];

        S2C_ITEM_RECOVERY_LIST_SLOT* ResponseData = PacketAppendStruct(S2C_ITEM_RECOVERY_LIST_SLOT);
        ResponseData->ItemID = ItemSlot->Item.ID;
        ResponseData->ItemSerial = ItemSlot->Item.Serial;
        ResponseData->ItemOption = ItemSlot->ItemOptions;
        ResponseData->RecoveryPrice = RecoveryPrice;
        ResponseData->RecoverySlotIndex = Index;
        ResponseData->ExpirationTimestamp = 0;
    }

    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(RECOVER_ITEM) {
    if (!Character) goto error;

    if (Packet->RecoverySlotIndex >= RUNTIME_CHARACTER_MAX_RECOVERY_SLOT_COUNT) goto error;

    RTItemSlotRef RecoverySlot = &Character->RecoveryInfo.Slots[Packet->RecoverySlotIndex];
    if (!RecoverySlot->Item.Serial) goto error;

    UInt64 RecoveryPrice = Character->RecoveryInfo.Prices[Packet->RecoverySlotIndex];
    if (Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < RecoveryPrice) goto error;

    RecoverySlot->SlotIndex = Packet->InventorySlotIndex;

    if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, RecoverySlot)) goto error;

    memset(RecoverySlot, 0, sizeof(struct _RTItemSlot));
    Character->RecoveryInfo.Count -= 1;

    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= RecoveryPrice;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;

    S2C_DATA_RECOVER_ITEM* Response = PacketInit(S2C_DATA_RECOVER_ITEM);
    Response->Command = S2C_RECOVER_ITEM;
    Response->Result = 1; // TODO: Check Result types and remove disconnects
    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}
