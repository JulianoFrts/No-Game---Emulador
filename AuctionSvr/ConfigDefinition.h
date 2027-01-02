#ifndef CONFIG_BEGIN
#define CONFIG_BEGIN(__NAMESPACE__)
#endif

#ifndef CONFIG_PARAMETER
#define CONFIG_PARAMETER(__TYPE__, __NAME__, __PATH__, __DEFAULT__)
#endif

#ifndef CONFIG_PARAMETER_ARRAY
#define CONFIG_PARAMETER_ARRAY(__TYPE__, __LENGTH__, __NAME__, __PATH__, __DEFAULT__)
#endif

#ifndef CONFIG_END
#define CONFIG_END(__NAMESPACE__)
#endif

CONFIG_BEGIN(AuctionSvr)
CONFIG_PARAMETER(UInt16, Port, "AuctionSvr.Port", 38141)
CONFIG_PARAMETER(Int32, MaxConnectionCount, "AuctionSvr.MaxConnectionCount", -1)
CONFIG_END(AuctionSvr)

// Values of the official S2C 103 (capture 20261117-092040). The WorldSvr reads the same keys from its [Auction] section.
CONFIG_BEGIN(Auction)
CONFIG_PARAMETER(Int32, MaxSearchResultCount, "Auction.MaxSearchResultCount", 100)
CONFIG_PARAMETER(Int32, CommissionRate, "Auction.CommissionRate", 500)
CONFIG_PARAMETER(Int32, EntrySlotCount, "Auction.EntrySlotCount", 5)
CONFIG_PARAMETER(Int32, EntrySlotDurationMinutes, "Auction.EntrySlotDurationMinutes", 10140)
CONFIG_PARAMETER(Int32, EntrySlotMaxQuantity, "Auction.EntrySlotMaxQuantity", 115)
CONFIG_PARAMETER(Int32, DefaultSlotCount, "Auction.DefaultSlotCount", 3)
CONFIG_PARAMETER(Int32, PremiumSlotCount, "Auction.PremiumSlotCount", 3)
CONFIG_END(Auction)

#undef CONFIG_BEGIN
#undef CONFIG_PARAMETER
#undef CONFIG_PARAMETER_ARRAY
#undef CONFIG_END
