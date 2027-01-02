#include "DatabaseConnection.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Server.h"
#include "RemoteServices.h"

/* Auction house (AgentShop), WorldSvr side: register (970), buy (969), cancel (971), collect the Alz of the sales (972) and change a
 * listing (973). The AuctionSvr only shows the listings. Protocol: docs/LEILAO-EP42.md.
 *
 * All or nothing: every request works on a copy of the inventory (and of the character info when Alz changes), writes the listing and the
 * copy to the database in one transaction (characters.inventory_data / character_data, the raw structs the MasterSvr also stores), and only
 * after the COMMIT puts the copy in memory. When anything fails the transaction is rolled back and the character is untouched. The sync
 * flags are still raised so a save already on its way to the MasterSvr cannot leave the older inventory in the database. */

#define AUCTION_RESULT_SUCCESS 0
#define AUCTION_RESULT_FAILED 1

static Bool AuctionRemoteAccessAllows(ClientContextRef Client, RTRuntimeRef Runtime, RTCharacterRef Character) {
    return !Client->RemoteAgentShopOpen || RemoteServiceInInventory(Runtime, Character, RT_REMOTE_SERVICE_AGENT_SHOP);
}

/* Item index used by market.enc (<market_list item_id>): binding (bits 12, 19, 20), upgrade level (13-17) and bit 24 cleared; the flag
 * bits 25/26 stay (0x200084d is listed as 33556557 and was found under category 95 in the capture, as in the file). */
#define AUCTION_ITEM_INDEX_MASK (~(UInt32)(0x1000 | 0x3E000 | 0x80000 | 0x100000 | 0x1000000))

static Bool AuctionSameLot(const struct _RTItemSlot* Left, const struct _RTItemSlot* Right) {
    return Left->Item.Serial == Right->Item.Serial && Left->ItemOptions == Right->ItemOptions && Left->ItemDuration.Serial == Right->ItemDuration.Serial;
}

static Bool AuctionIsBound(const struct _RTItemSlot* Slot) {
    return RTItemIsWarOnly(Slot->Item) || Slot->Item.IsCharacterBinding || Slot->Item.IsAccountBinding || Slot->Item.IsTradableBinding;
}

static Int32 AuctionSlotLimit(ServerContextRef Server, RTCharacterRef Character) {
    return MIN(Server->Config->Auction.EntrySlotCount + (Int32)Character->PremiumAgentShopSlots, 255);
}

static Int32 AuctionQuantityLimit(ServerContextRef Server, RTCharacterRef Character) {
    return MIN(Server->Config->Auction.EntrySlotMaxQuantity + (Int32)Character->PremiumAgentShopQuantity, 0xFFFF);
}

/* Takes the listed lots out of the inventory copy: every slot must hold the same tradable item. Returns false when a slot is empty,
 * repeated, bound or different from the first (or from Lot when Lot already holds an item). */
static Bool AuctionTakeLots(RTRuntimeRef Runtime, RTCharacterInventoryInfoRef Inventory, const UInt16* Slots, Int32 Count, struct _RTItemSlot* Lot, Bool LotKnown) {
    for (Int32 Index = 0; Index < Count; Index += 1) {
        if (Slots[Index] >= RUNTIME_INVENTORY_TOTAL_SIZE) return false;
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, Inventory, Slots[Index]);
        if (!Slot || AuctionIsBound(Slot)) return false;
        if (!LotKnown) { *Lot = *Slot; LotKnown = true; }
        else if (!AuctionSameLot(Slot, Lot)) return false;
        if (!RTInventoryClearSlot(Runtime, Inventory, Slots[Index])) return false;
    }
    return LotKnown;
}

/* Puts lots into empty slots of the inventory copy */
static Bool AuctionGiveLots(RTRuntimeRef Runtime, RTCharacterInventoryInfoRef Inventory, const UInt16* Slots, Int32 Count, const struct _RTItemSlot* Lot) {
    for (Int32 Index = 0; Index < Count; Index += 1) {
        if (Slots[Index] >= RUNTIME_INVENTORY_TOTAL_SIZE || !RTInventoryIsSlotEmpty(Runtime, Inventory, Slots[Index])) return false;
        struct _RTItemSlot Slot = *Lot;
        Slot.SlotIndex = Slots[Index];
        if (!RTInventorySetSlot(Runtime, Inventory, &Slot)) return false;
    }
    return true;
}

/* Character info as the database sync writes it (position from the movement) */
static Void AuctionCopyInfo(RTRuntimeRef Runtime, RTCharacterRef Character, struct _RTCharacterInfo* Info) {
    RTMovementUpdateDeadReckoning(Runtime, &Character->Movement);
    Character->Info.Position.X = Character->Movement.PositionCurrent.X;
    Character->Info.Position.Y = Character->Movement.PositionCurrent.Y;
    *Info = Character->Info;
}

static Void AuctionCommitCharacter(RTCharacterRef Character, const struct _RTCharacterInventoryInfo* Inventory, const struct _RTCharacterInfo* Info) {
    if (Inventory) {
        Character->InventoryInfo = *Inventory;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    }
    if (Info) {
        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = Info->Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    }
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
}

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>

static PGconn* AuctionConnection;

static Bool AuctionConnectionReady(Void) {
    if (AuctionConnection && PQstatus(AuctionConnection) == CONNECTION_OK) return true;
    if (AuctionConnection) { PQfinish(AuctionConnection); AuctionConnection = NULL; }
    AuctionConnection = ServerOptionsConnectDatabase("cabal-world-auction");
    return AuctionConnection && PQstatus(AuctionConnection) == CONNECTION_OK;
}

static PGresult* AuctionQuery(CString Query, Int32 Count, const Char* const* Values, const Int32* Lengths, const Int32* Formats) {
    PGresult* Result = PQexecParams(AuctionConnection, Query, Count, NULL, Values, Lengths, Formats, 0);
    ExecStatusType Status = Result ? PQresultStatus(Result) : PGRES_FATAL_ERROR;
    if (Status != PGRES_TUPLES_OK && Status != PGRES_COMMAND_OK) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Auction query failed: %s", PQerrorMessage(AuctionConnection));
        PQclear(Result);
        return NULL;
    }
    return Result;
}

static Bool AuctionBegin(Void) {
    if (!AuctionConnectionReady()) return false;
    PGresult* Result = PQexec(AuctionConnection, "BEGIN");
    Bool Started = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    PQclear(Result);
    return Started;
}

static Bool AuctionEnd(Bool Commit) {
    PGresult* Result = PQexec(AuctionConnection, Commit ? "COMMIT" : "ROLLBACK");
    Bool Committed = Commit && Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    PQclear(Result);
    return Committed;
}

/* Writes the inventory and/or the info of the character inside the open transaction (NULL keeps the stored value) */
static Bool AuctionSaveCharacter(ClientContextRef Client, const struct _RTCharacterInventoryInfo* Inventory, const struct _RTCharacterInfo* Info) {
    Char Id[16], Account[16];
    snprintf(Id, sizeof(Id), "%d", Client->CharacterDatabaseID);
    snprintf(Account, sizeof(Account), "%d", Client->Account.AccountID);
    const Char* Values[4] = { Id, Account, (const Char*)Inventory, (const Char*)Info };
    Int32 Lengths[4] = { 0, 0, Inventory ? (Int32)sizeof(*Inventory) : 0, Info ? (Int32)sizeof(*Info) : 0 };
    Int32 Formats[4] = { 0, 0, 1, 1 };
    PGresult* Result = AuctionQuery(
        "UPDATE characters SET inventory_data = COALESCE($3::bytea, inventory_data), character_data = COALESCE($4::bytea, character_data) "
        "WHERE id = $1::int AND account_id = $2::int", 4, Values, Lengths, Formats);
    Bool Saved = Result && atoi(PQcmdTuples(Result)) == 1;
    PQclear(Result);
    return Saved;
}

/* Listing of an account locked for the transaction. Returns false when there is none. */
typedef struct {
    Int32 ID;
    struct _RTItemSlot Lot;
    Int32 Quantity;
    Int32 Sold;
    UInt64 Proceeds;
    UInt64 Price;
    Int32 PriceType;
    Bool Expired;
} AuctionListing;

static Bool AuctionLockListing(Int32 AccountID, Int32 SlotIndex, AuctionListing* Listing) {
    Char Account[16], Slot[8];
    snprintf(Account, sizeof(Account), "%d", AccountID);
    snprintf(Slot, sizeof(Slot), "%d", SlotIndex);
    const Char* Values[2] = { Account, Slot };
    PGresult* Result = AuctionQuery(
        "SELECT id, item, item_unknown, item_options, item_duration, quantity, sold, proceeds, price, price_type, expires_at <= now() "
        "FROM auction_item WHERE account_id = $1::int AND slot = $2::int FOR UPDATE", 2, Values, NULL, NULL);
    Bool Found = Result && PQntuples(Result) == 1;
    if (Found) {
        memset(Listing, 0, sizeof(*Listing));
        Listing->ID = atoi(PQgetvalue(Result, 0, 0));
        Listing->Lot.Item.Serial = (UInt64)strtoll(PQgetvalue(Result, 0, 1), NULL, 10);
        Listing->Lot.Unknown1 = (UInt64)strtoll(PQgetvalue(Result, 0, 2), NULL, 10);
        Listing->Lot.ItemOptions = (UInt64)strtoll(PQgetvalue(Result, 0, 3), NULL, 10);
        Listing->Lot.ItemDuration.Serial = (UInt32)strtoll(PQgetvalue(Result, 0, 4), NULL, 10);
        Listing->Quantity = atoi(PQgetvalue(Result, 0, 5));
        Listing->Sold = atoi(PQgetvalue(Result, 0, 6));
        Listing->Proceeds = (UInt64)strtoll(PQgetvalue(Result, 0, 7), NULL, 10);
        Listing->Price = (UInt64)strtoll(PQgetvalue(Result, 0, 8), NULL, 10);
        Listing->PriceType = atoi(PQgetvalue(Result, 0, 9));
        Listing->Expired = PQgetvalue(Result, 0, 10)[0] == 't';
    }
    PQclear(Result);
    return Found;
}

static Bool AuctionCommand(CString Query, Int32 Count, const Char* const* Values) {
    PGresult* Result = AuctionQuery(Query, Count, Values, NULL, NULL);
    Bool Done = Result && atoi(PQcmdTuples(Result)) == 1;
    PQclear(Result);
    return Done;
}

/* Inserts a new listing; returns its expiry (unix time), 0 when the slot is taken or the item cannot be listed (not in market.enc) */
static UInt64 AuctionInsertListing(ServerContextRef Server, ClientContextRef Client, Int32 SlotIndex, const struct _RTItemSlot* Lot, Int32 Quantity, UInt64 Price) {
    Char Account[16], Slot[8], Character[16], Item[24], Unknown[24], Options[24], Duration[16], Count[8], PriceText[24], Minutes[16], Index[16];
    snprintf(Account, sizeof(Account), "%d", Client->Account.AccountID);
    snprintf(Slot, sizeof(Slot), "%d", SlotIndex);
    snprintf(Character, sizeof(Character), "%d", Client->CharacterDatabaseID);
    snprintf(Item, sizeof(Item), "%lld", (long long)Lot->Item.Serial);
    snprintf(Unknown, sizeof(Unknown), "%lld", (long long)Lot->Unknown1);
    snprintf(Options, sizeof(Options), "%lld", (long long)Lot->ItemOptions);
    snprintf(Duration, sizeof(Duration), "%u", Lot->ItemDuration.Serial);
    snprintf(Count, sizeof(Count), "%d", Quantity);
    snprintf(PriceText, sizeof(PriceText), "%lld", (long long)Price);
    snprintf(Minutes, sizeof(Minutes), "%d", MAX(1, Server->Config->Auction.EntrySlotDurationMinutes));
    snprintf(Index, sizeof(Index), "%u", (UInt32)(Lot->Item.ID & AUCTION_ITEM_INDEX_MASK));
    const Char* Values[13] = { Account, Slot, Character, Client->CharacterName, Item, Unknown, Options, Duration, Count, PriceText, Minutes, Index, Options };
    PGresult* Result = AuctionQuery(
        "INSERT INTO auction_item (account_id, slot, character_id, seller_name, item, item_unknown, item_options, item_duration, quantity, "
        "price_type, price, g2, g3, g4, expires_at) "
        "SELECT $1::int, $2::int, $3::int, $4, $5::bigint, $6::bigint, $7::bigint, $8::bigint, $9::int, 0, $10::bigint, m.g2, m.g3, m.g4, "
        "now() + make_interval(mins => $11::int) FROM auction_market_item m "
        "WHERE m.item_id = $12::bigint AND m.item_opt IN ($13::bigint, 0) ORDER BY (m.item_opt = $13::bigint) DESC LIMIT 1 "
        "ON CONFLICT (account_id, slot) DO NOTHING RETURNING extract(epoch FROM expires_at)::bigint",
        13, Values, NULL, NULL);
    UInt64 Expiration = (Result && PQntuples(Result) == 1) ? (UInt64)strtoll(PQgetvalue(Result, 0, 0), NULL, 10) : 0;
    PQclear(Result);
    return Expiration;
}
#else
static Bool AuctionBegin(Void) { return false; }
static Bool AuctionEnd(Bool Commit) { (void)Commit; return false; }
#endif

CLIENT_PROCEDURE_BINDING(AUCTION_REGISTER_ITEM) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    S2C_DATA_AUCTION_REGISTER_ITEM* Response = PacketInit(S2C_DATA_AUCTION_REGISTER_ITEM);
    Response->Command = S2C_AUCTION_REGISTER_ITEM;
    Response->Result = AUCTION_RESULT_FAILED;
    if (!AuctionRemoteAccessAllows(Client, Runtime, Character)) return SocketSend(Socket, Connection, Response);

    Int32 Count = Packet->ItemCount;
    if (Packet->Signature.Length != sizeof(C2S_DATA_AUCTION_REGISTER_ITEM) + Count * sizeof(UInt16) || Count < 1 ||
        Count > AuctionQuantityLimit(Server, Character) || Packet->SlotIndex >= AuctionSlotLimit(Server, Character) ||
        Packet->PriceType != 0 || Packet->Price < 1 || Packet->Price > Server->Config->Environment.MaxAuctionCurrency) {
        LogMessageFormat(LOG_LEVEL_ERROR, "AUCTION_REGISTER refused: length=%u slot=%u count=%d type=%u price=%llu", (UInt32)Packet->Signature.Length,
            (UInt32)Packet->SlotIndex, Count, (UInt32)Packet->PriceType, (unsigned long long)Packet->Price);
        return SocketSend(Socket, Connection, Response);
    }

    struct _RTCharacterInventoryInfo Inventory = Character->InventoryInfo;
    struct _RTItemSlot Lot = { 0 };
    if (!AuctionTakeLots(Runtime, &Inventory, Packet->InventorySlotIndex, Count, &Lot, false)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "AUCTION_REGISTER refused: inventory slots of character %d", Client->CharacterDatabaseID);
        return SocketSend(Socket, Connection, Response);
    }

    UInt64 Expiration = 0;
    if (AuctionBegin()) {
#ifdef CABAL_DATABASE_POSTGRESQL
        Expiration = AuctionInsertListing(Server, Client, Packet->SlotIndex, &Lot, Count, Packet->Price);
        Bool Ok = Expiration && AuctionSaveCharacter(Client, &Inventory, NULL);
        if (!AuctionEnd(Ok)) Expiration = 0;
#endif
    }
    if (!Expiration) {
        LogMessageFormat(LOG_LEVEL_ERROR, "AUCTION_REGISTER failed: character=%d slot=%u item=%llu (slot taken, item not in market.enc or database error)",
            Client->CharacterDatabaseID, (UInt32)Packet->SlotIndex, (unsigned long long)Lot.Item.Serial);
        return SocketSend(Socket, Connection, Response);
    }

    AuctionCommitCharacter(Character, &Inventory, NULL);
    LogMessageFormat(LOG_LEVEL_INFO, "AUCTION_REGISTER character=%d slot=%u item=%llu options=%llu lots=%d price=%llu", Client->CharacterDatabaseID,
        (UInt32)Packet->SlotIndex, (unsigned long long)Lot.Item.Serial, (unsigned long long)Lot.ItemOptions, Count, (unsigned long long)Packet->Price);
    Response->Result = AUCTION_RESULT_SUCCESS;
    Response->ExpirationDate = Expiration;
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(AUCTION_BUY_ITEM) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    S2C_DATA_AUCTION_BUY_ITEM* Response = PacketInit(S2C_DATA_AUCTION_BUY_ITEM);
    Response->Command = S2C_AUCTION_BUY_ITEM;
    Response->Result = AUCTION_RESULT_FAILED;
    if (!AuctionRemoteAccessAllows(Client, Runtime, Character)) return SocketSend(Socket, Connection, Response);

    Int32 Count = Packet->InventorySlotCount;
    UInt64 Total = (UInt64)Count * Packet->Price;
    if (Packet->Signature.Length != sizeof(C2S_DATA_AUCTION_BUY_ITEM) + Count * sizeof(UInt16) || Count < 1 || Count > 0xFFFF ||
        Packet->PriceType != 0 || Packet->Price < 1 || Total / (UInt64)Count != Packet->Price ||
        Total > Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] || (Int32)Packet->AccountID == Client->Account.AccountID) {
        LogMessageFormat(LOG_LEVEL_ERROR, "AUCTION_BUY refused: length=%u seller=%u slot=%u count=%d price=%llu", (UInt32)Packet->Signature.Length,
            Packet->AccountID, (UInt32)Packet->SlotIndex, Count, (unsigned long long)Packet->Price);
        return SocketSend(Socket, Connection, Response);
    }

    Bool Bought = false;
    struct _RTCharacterInventoryInfo Inventory = Character->InventoryInfo;
    struct _RTCharacterInfo Info;
    AuctionCopyInfo(Runtime, Character, &Info);
    Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= Total;

    if (AuctionBegin()) {
#ifdef CABAL_DATABASE_POSTGRESQL
        AuctionListing Listing;
        Bool Ok = AuctionLockListing((Int32)Packet->AccountID, Packet->SlotIndex, &Listing) && !Listing.Expired &&
            Listing.PriceType == 0 && Listing.Quantity >= Count && Listing.Price == Packet->Price &&
            Listing.Lot.Item.Serial == Packet->ItemID && Listing.Lot.ItemOptions == Packet->ItemOptions &&
            AuctionGiveLots(Runtime, &Inventory, Packet->InventorySlotIndex, Count, &Listing.Lot);
        if (Ok) {
            Char Id[16], CountText[8], TotalText[24], Item[24], Options[24], PriceText[24], Seller[16], Buyer[16];
            snprintf(Id, sizeof(Id), "%d", Listing.ID);
            snprintf(CountText, sizeof(CountText), "%d", Count);
            snprintf(TotalText, sizeof(TotalText), "%lld", (long long)Total);
            snprintf(Item, sizeof(Item), "%lld", (long long)Listing.Lot.Item.Serial);
            snprintf(Options, sizeof(Options), "%lld", (long long)Listing.Lot.ItemOptions);
            snprintf(PriceText, sizeof(PriceText), "%lld", (long long)Listing.Price);
            snprintf(Seller, sizeof(Seller), "%u", Packet->AccountID);
            snprintf(Buyer, sizeof(Buyer), "%d", Client->CharacterDatabaseID);
            const Char* Update[3] = { Id, CountText, TotalText };
            const Char* Sale[6] = { Item, Options, PriceText, CountText, Seller, Buyer };
            Ok = AuctionCommand("UPDATE auction_item SET quantity = quantity - $2::int, sold = sold + $2::int, proceeds = proceeds + $3::bigint WHERE id = $1::int", 3, Update) &&
                AuctionCommand("INSERT INTO auction_sale (item, item_options, price, quantity, seller_account_id, buyer_character_id) "
                    "VALUES ($1::bigint, $2::bigint, $3::bigint, $4::int, $5::int, $6::int)", 6, Sale) &&
                AuctionSaveCharacter(Client, &Inventory, &Info);
        }
        Bought = AuctionEnd(Ok);
#endif
    }
    if (!Bought) {
        LogMessageFormat(LOG_LEVEL_ERROR, "AUCTION_BUY failed: character=%d seller=%u slot=%u item=%llu count=%d (listing changed, slots or database)",
            Client->CharacterDatabaseID, Packet->AccountID, (UInt32)Packet->SlotIndex, (unsigned long long)Packet->ItemID, Count);
        return SocketSend(Socket, Connection, Response);
    }

    AuctionCommitCharacter(Character, &Inventory, &Info);
    LogMessageFormat(LOG_LEVEL_INFO, "AUCTION_BUY character=%d seller=%u slot=%u item=%llu lots=%d total=%llu", Client->CharacterDatabaseID,
        Packet->AccountID, (UInt32)Packet->SlotIndex, (unsigned long long)Packet->ItemID, Count, (unsigned long long)Total);
    Response->Result = AUCTION_RESULT_SUCCESS;
    return SocketSend(Socket, Connection, Response);
}

/* Cancel: the lots still for sale come back to the given slots. A listing with Alz still to collect stays (quantity 0) until C2S 972. */
CLIENT_PROCEDURE_BINDING(AUCTION_UNREGISTER_ITEM) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    S2C_DATA_AUCTION_UNREGISTER_ITEM* Response = PacketInit(S2C_DATA_AUCTION_UNREGISTER_ITEM);
    Response->Command = S2C_AUCTION_UNREGISTER_ITEM;
    Response->Result = AUCTION_RESULT_FAILED;
    if (!AuctionRemoteAccessAllows(Client, Runtime, Character)) return SocketSend(Socket, Connection, Response);

    Int32 Count = Packet->InventorySlotCount;
    if (Packet->Signature.Length != sizeof(C2S_DATA_AUCTION_UNREGISTER_ITEM) + Count * sizeof(UInt16)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "AUCTION_UNREGISTER refused: length=%u count=%d", (UInt32)Packet->Signature.Length, Count);
        return SocketSend(Socket, Connection, Response);
    }

    Bool Cancelled = false;
    struct _RTCharacterInventoryInfo Inventory = Character->InventoryInfo;
    if (AuctionBegin()) {
#ifdef CABAL_DATABASE_POSTGRESQL
        AuctionListing Listing;
        Bool Ok = AuctionLockListing(Client->Account.AccountID, Packet->SlotIndex, &Listing) && Listing.Quantity == Count &&
            AuctionGiveLots(Runtime, &Inventory, Packet->InventorySlotIndex, Count, &Listing.Lot);
        if (Ok) {
            Char Id[16];
            snprintf(Id, sizeof(Id), "%d", Listing.ID);
            const Char* Values[1] = { Id };
            Ok = AuctionCommand(Listing.Proceeds > 0 ? "UPDATE auction_item SET quantity = 0 WHERE id = $1::int" : "DELETE FROM auction_item WHERE id = $1::int", 1, Values) &&
                (Count == 0 || AuctionSaveCharacter(Client, &Inventory, NULL));
        }
        Cancelled = AuctionEnd(Ok);
#endif
    }
    if (!Cancelled) {
        LogMessageFormat(LOG_LEVEL_ERROR, "AUCTION_UNREGISTER failed: character=%d slot=%u count=%d", Client->CharacterDatabaseID, (UInt32)Packet->SlotIndex, Count);
        return SocketSend(Socket, Connection, Response);
    }

    if (Count > 0) AuctionCommitCharacter(Character, &Inventory, NULL);
    LogMessageFormat(LOG_LEVEL_INFO, "AUCTION_UNREGISTER character=%d slot=%u lots=%d", Client->CharacterDatabaseID, (UInt32)Packet->SlotIndex, Count);
    Response->Result = AUCTION_RESULT_SUCCESS;
    return SocketSend(Socket, Connection, Response);
}

/* Collect the Alz of the sold lots, less the commission (CommissionRate / 10000). Discount coupons are not supported: the commission is
 * always taken and the coupon slot is not touched. */
CLIENT_PROCEDURE_BINDING(AUCTION_PROCEED_ITEM) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    S2C_DATA_AUCTION_PROCEED_ITEM* Response = PacketInit(S2C_DATA_AUCTION_PROCEED_ITEM);
    Response->Command = S2C_AUCTION_PROCEED_ITEM;
    Response->Result = AUCTION_RESULT_FAILED;
    if (!AuctionRemoteAccessAllows(Client, Runtime, Character)) return SocketSend(Socket, Connection, Response);
    if (Packet->UseCoupon) LogMessageFormat(LOG_LEVEL_WARNING, "AUCTION_PROCEED: coupon in slot %u ignored", (UInt32)Packet->InventorySlotIndex);

    Bool Collected = false;
    Int32 Sold = 0;
    UInt64 Received = 0;
    struct _RTCharacterInfo Info;
    AuctionCopyInfo(Runtime, Character, &Info);
    if (AuctionBegin()) {
#ifdef CABAL_DATABASE_POSTGRESQL
        AuctionListing Listing;
        Bool Ok = AuctionLockListing(Client->Account.AccountID, Packet->SlotIndex, &Listing) && Listing.Proceeds > 0;
        if (Ok) {
            UInt64 Commission = (UInt64)((long double)Listing.Proceeds * MAX(0, Server->Config->Auction.CommissionRate) / 10000.0L);
            Received = Listing.Proceeds - MIN(Commission, Listing.Proceeds);
            Sold = Listing.Sold;
            Ok = Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] + Received >= Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
            Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] += Received;
            Char Id[16];
            snprintf(Id, sizeof(Id), "%d", Listing.ID);
            const Char* Values[1] = { Id };
            Ok = Ok && AuctionCommand(Listing.Quantity > 0 ? "UPDATE auction_item SET sold = 0, proceeds = 0 WHERE id = $1::int" : "DELETE FROM auction_item WHERE id = $1::int", 1, Values) &&
                AuctionSaveCharacter(Client, NULL, &Info);
        }
        Collected = AuctionEnd(Ok);
#endif
    }
    if (!Collected) {
        LogMessageFormat(LOG_LEVEL_ERROR, "AUCTION_PROCEED failed: character=%d slot=%u", Client->CharacterDatabaseID, (UInt32)Packet->SlotIndex);
        return SocketSend(Socket, Connection, Response);
    }

    AuctionCommitCharacter(Character, NULL, &Info);
    LogMessageFormat(LOG_LEVEL_INFO, "AUCTION_PROCEED character=%d slot=%u sold=%d alz=%llu", Client->CharacterDatabaseID, (UInt32)Packet->SlotIndex,
        Sold, (unsigned long long)Received);
    Response->Result = AUCTION_RESULT_SUCCESS;
    Response->SoldCount = Sold;
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(AUCTION_CLOSE) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);
    Client->RemoteAgentShopOpen = false;

    S2C_DATA_AUCTION_CLOSE* Response = PacketInit(S2C_DATA_AUCTION_CLOSE);
    Response->Command = S2C_AUCTION_CLOSE;
    Response->Result = 1;
    return SocketSend(Socket, Connection, Response);
}

/* Change price and/or quantity: Decreased (or no slots) takes lots back into the given slots, otherwise the given slots are added.
 * The listing gets a new expiry, as the official reply carries one. */
CLIENT_PROCEDURE_BINDING(AUCTION_UPDATE_ITEM) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    S2C_DATA_AUCTION_UPDATE_ITEM* Response = PacketInit(S2C_DATA_AUCTION_UPDATE_ITEM);
    Response->Command = S2C_AUCTION_UPDATE_ITEM;
    Response->Result = AUCTION_RESULT_FAILED;
    if (!AuctionRemoteAccessAllows(Client, Runtime, Character)) return SocketSend(Socket, Connection, Response);

    Int32 Count = Packet->InventorySlotCount;
    Bool Decrease = Packet->Decreased || Count == 0;
    if (Packet->Signature.Length != sizeof(C2S_DATA_AUCTION_UPDATE_ITEM) + Count * sizeof(UInt16) || Packet->PriceType != 0 ||
        Packet->Price < 1 || Packet->Price > Server->Config->Environment.MaxAuctionCurrency) {
        LogMessageFormat(LOG_LEVEL_ERROR, "AUCTION_UPDATE refused: length=%u count=%d type=%u price=%llu", (UInt32)Packet->Signature.Length, Count,
            (UInt32)Packet->PriceType, (unsigned long long)Packet->Price);
        return SocketSend(Socket, Connection, Response);
    }

    UInt64 Expiration = 0;
    Int32 Quantity = 0;
    struct _RTCharacterInventoryInfo Inventory = Character->InventoryInfo;
    if (AuctionBegin()) {
#ifdef CABAL_DATABASE_POSTGRESQL
        AuctionListing Listing;
        Bool Ok = AuctionLockListing(Client->Account.AccountID, Packet->SlotIndex, &Listing);
        if (Ok && Decrease) {
            Quantity = Listing.Quantity - Count;
            Ok = Quantity >= 0 && AuctionGiveLots(Runtime, &Inventory, Packet->InventorySlotIndex, Count, &Listing.Lot);
        }
        else if (Ok) {
            Quantity = Listing.Quantity + Count;
            Ok = Quantity <= AuctionQuantityLimit(Server, Character) && AuctionTakeLots(Runtime, &Inventory, Packet->InventorySlotIndex, Count, &Listing.Lot, true);
        }
        if (Ok) {
            if (Quantity != Packet->ItemCount) LogMessageFormat(LOG_LEVEL_WARNING, "AUCTION_UPDATE: client count %u, listing now %d", (UInt32)Packet->ItemCount, Quantity);
            Char Id[16], QuantityText[8], PriceText[24], Minutes[16];
            snprintf(Id, sizeof(Id), "%d", Listing.ID);
            snprintf(QuantityText, sizeof(QuantityText), "%d", Quantity);
            snprintf(PriceText, sizeof(PriceText), "%lld", (long long)Packet->Price);
            snprintf(Minutes, sizeof(Minutes), "%d", MAX(1, Server->Config->Auction.EntrySlotDurationMinutes));
            const Char* Values[4] = { Id, QuantityText, PriceText, Minutes };
            PGresult* Result = AuctionQuery(
                "UPDATE auction_item SET quantity = $2::int, price = $3::bigint, registered_at = now(), expires_at = now() + make_interval(mins => $4::int) "
                "WHERE id = $1::int RETURNING extract(epoch FROM expires_at)::bigint", 4, Values, NULL, NULL);
            Expiration = (Result && PQntuples(Result) == 1) ? (UInt64)strtoll(PQgetvalue(Result, 0, 0), NULL, 10) : 0;
            PQclear(Result);
            Ok = Expiration && (Count == 0 || AuctionSaveCharacter(Client, &Inventory, NULL));
        }
        if (!AuctionEnd(Ok)) Expiration = 0;
#endif
    }
    if (!Expiration) {
        LogMessageFormat(LOG_LEVEL_ERROR, "AUCTION_UPDATE failed: character=%d slot=%u count=%d decrease=%d", Client->CharacterDatabaseID,
            (UInt32)Packet->SlotIndex, Count, Decrease);
        return SocketSend(Socket, Connection, Response);
    }

    if (Count > 0) AuctionCommitCharacter(Character, &Inventory, NULL);
    LogMessageFormat(LOG_LEVEL_INFO, "AUCTION_UPDATE character=%d slot=%u lots=%d price=%llu", Client->CharacterDatabaseID, (UInt32)Packet->SlotIndex,
        Quantity, (unsigned long long)Packet->Price);
    Response->Result = AUCTION_RESULT_SUCCESS;
    Response->ExpirationDate = Expiration;
    return SocketSend(Socket, Connection, Response);
}
