#include "Base.h"

// Auction house (AgentShop) connection of the EP42 client. Layouts from the official capture 20261117-092040 (18.208.255.50:38141),
// see docs/LEILAO-EP42.md. Register, buy, cancel and collect are WorldSvr requests (C2S 969-973), not part of this connection.

#ifndef CLIENT_PROTOCOL_ENUM
#define CLIENT_PROTOCOL_ENUM(...)
#endif

#ifndef CLIENT_PROTOCOL_STRUCT
#define CLIENT_PROTOCOL_STRUCT(__NAME__, __BODY__)
#endif

#ifndef CLIENT_PROTOCOL
#define CLIENT_PROTOCOL(__NAMESPACE__, __NAME__, __COMMAND__, __VERSION__, __BODY__)
#endif

// Same handshake as the messenger (ChatSvr 401): 14 byte request, the reply seeds the keys of the next requests
CLIENT_PROTOCOL(C2S, CONNECT, 101, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 ServerID;
    UInt8 ChannelID;
    UInt16 Unknown1;
)

CLIENT_PROTOCOL(S2C, CONNECT, 101, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 XorKey;
    UInt32 AuthKey;
    UInt16 ConnectionID;
    UInt16 XorKeyIndex;
    UInt32 Unknown1;
    UInt32 Unknown2;
)

// 27 bytes: CharacterIndex of the WorldSvr (CharacterID * 16 + slot) and the world index; the other fields are not identified
CLIENT_PROTOCOL(C2S, AUTHENTICATE, 102, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt8 WorldServerIndex;
    UInt32 Unknown1;
    UInt64 Unknown2;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_AUTHENTICATE_CATEGORY,
    UInt16 Category1;
    UInt16 Category2;
)

// 477 bytes in the capture: 73 + 42 category pairs (meaning not identified, replayed from the capture), Unknown2 0xB0000000
CLIENT_PROTOCOL(S2C, AUTHENTICATE, 102, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Status;
    UInt8 CategoryCount1;
    UInt8 CategoryCount2;
    UInt32 Unknown1;
    UInt32 Unknown2;
    S2C_DATA_AUTHENTICATE_CATEGORY Categories[0];
)

// Sent by the server right after S2C 102 (91 bytes). Field names follow the order of the official values:
// 100, 1, 1, 0, 300, 20, 0, 500, 0, "", 25, 5, 10140, 115, 3, 3, 0x05A00100, {3, 3, 15, 1000, 100, 1000, 100, 0, 500, 100, 500, 5, 5, 0, 0, 0}
CLIENT_PROTOCOL(S2C, ENVIRONMENT, 103, 0000,
    S2C_DATA_SIGNATURE;
    Int16 MaxSearchResultCount;
    UInt16 BuyListCooldown;
    UInt16 SellListCooldown;
    UInt16 CancelSlotCooldown;
    Int16 NoCancelCommissionTimeout;
    Int16 NoServerResponseTimeout;
    UInt8 UseForceGem;
    Int16 CommissionRateForSell;
    Int16 CommissionRateForSellForceGem;
    Char Name[21];
    UInt8 AlertAveragePrice;
    Int16 EntrySlotCount;
    Int16 EntrySlotDurationInMinutes;
    Int16 EntrySlotMaxQuantity;
    Int16 DefaultSlotCount;
    Int16 PremiumSlotCount;
    UInt32 Unknown1;
    Int16 Unknown2[16];
)

// The client can also ask for S2C 103 (sender 0x14090D490, header only)
CLIENT_PROTOCOL(C2S, ENVIRONMENT, 103, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(C2S, DISCONNECT, 104, 0000,
    C2S_DATA_SIGNATURE;
)

// 17 bytes: Category2 is the g2id of market.enc, Category3 the g3id (0 = all), Category4 the g4id (0 = all). SortOrder 1 = cheapest first.
// Category5 is not identified (1 in most searches of the capture, ignored).
CLIENT_PROTOCOL(C2S, SEARCH, 111, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Category2;
    UInt16 Category3;
    UInt8 Category4;
    UInt16 Category5;
    UInt8 SortOrder;
)

// 38 bytes plus the seller name (no terminator) and a guild name length (0)
CLIENT_PROTOCOL_STRUCT(S2C_DATA_SEARCH_RESULT,
    UInt8 SlotIndex;
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt32 ItemDuration;
    UInt16 Quantity;
    UInt8 PriceType;
    UInt64 Price;
    UInt32 AccountID;
    UInt8 NameLength;
)

// SortOrder echoes the request (it was read as a page number before)
CLIENT_PROTOCOL(S2C, SEARCH, 111, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt32 SortOrder;
    UInt8 Unknown1;
    UInt16 ResultCount;
)

CLIENT_PROTOCOL(C2S, ITEM_LIST, 112, 0000,
    C2S_DATA_SIGNATURE;
)

// 50 bytes per listing of the account; dates are unix time (expiry = registration + EntrySlotDurationInMinutes)
CLIENT_PROTOCOL_STRUCT(S2C_DATA_ITEM_LIST_SLOT,
    UInt8 SlotIndex;
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt32 ItemDuration;
    UInt16 Quantity;
    UInt8 PriceType;
    UInt64 Price;
    UInt16 SoldCount;
    UInt64 ExpirationDate;
    UInt64 RegistrationDate;
)

CLIENT_PROTOCOL(S2C, ITEM_LIST, 112, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt8 Count;
)

// Price shown when registering: 2001 the average, 2005 the lowest. Both carry the item of one inventory slot.
CLIENT_PROTOCOL(C2S, AVERAGE_PRICE, 2001, 0000,
    C2S_DATA_SIGNATURE;
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt32 Unknown1;
    UInt8 Unknown2;
)

CLIENT_PROTOCOL(S2C, AVERAGE_PRICE, 2001, 0000,
    S2C_DATA_SIGNATURE;
    UInt64 Price;
)

// Saved searches: 62 byte records, Result 1 in the capture (10 bookmarks)
CLIENT_PROTOCOL_STRUCT(S2C_DATA_BOOKMARK,
    UInt8 SlotIndex;
    UInt16 Category[5];
    UInt8 SubCategory[2];
    Char Description[49];
)

CLIENT_PROTOCOL(C2S, BOOKMARK_LIST, 2002, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, BOOKMARK_LIST, 2002, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt8 Count;
)

// 2003 and 2004 were not in the capture: lengths from the client senders 0x14090D4D4 (72 bytes) and 0x14090D14C (11 bytes)
CLIENT_PROTOCOL(C2S, BOOKMARK_SET, 2003, 0000,
    C2S_DATA_SIGNATURE;
    S2C_DATA_BOOKMARK Bookmark;
)

CLIENT_PROTOCOL(S2C, BOOKMARK_SET, 2003, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

CLIENT_PROTOCOL(C2S, BOOKMARK_DELETE, 2004, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 SlotIndex;
)

CLIENT_PROTOCOL(S2C, BOOKMARK_DELETE, 2004, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

CLIENT_PROTOCOL(C2S, MINIMUM_PRICE, 2005, 0000,
    C2S_DATA_SIGNATURE;
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt32 Unknown1;
    UInt8 Unknown2;
)

CLIENT_PROTOCOL(S2C, MINIMUM_PRICE, 2005, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt64 Price;
)

#undef CLIENT_PROTOCOL_ENUM
#undef CLIENT_PROTOCOL_STRUCT
#undef CLIENT_PROTOCOL
