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

CONFIG_BEGIN(WorldSvr)
CONFIG_PARAMETER_ARRAY(Char, MAX_PATH, Host, "WorldSvr.Host", "127.0.0.1")
CONFIG_PARAMETER(UInt16, Port, "WorldSvr.Port", 38121)
CONFIG_PARAMETER(Int32, MaxConnectionCount, "WorldSvr.MaxConnectionCount", 300)
CONFIG_PARAMETER(UInt8, WorldID, "WorldSvr.WorldID", 1)
CONFIG_PARAMETER(UInt32, WorldType, "WorldSvr.WorldType", 0x0400)
CONFIG_PARAMETER(UInt8, MaxSubpasswordFailureCount, "WorldSvr.MaxSubpasswordFailureCount", 5)
CONFIG_PARAMETER(UInt64, SubpasswordBanDuration, "WorldSvr.SubpasswordBanDuration", 0)
CONFIG_PARAMETER_ARRAY(Char, MAX_PATH, RuntimeDataPath, "WorldSvr.RuntimeDataPath", "Data")
CONFIG_PARAMETER_ARRAY(Char, MAX_PATH, ServerDataPath, "WorldSvr.ServerDataPath", "ServerData")
CONFIG_PARAMETER(UInt64, ExpMultiplier, "WorldSvr.ExpMultiplier", 5000)
CONFIG_PARAMETER(UInt64, SkillExpMultiplier, "WorldSvr.SkillExpMultiplier", 50)
CONFIG_PARAMETER(UInt64, ForceWingExpMultiplier, "WorldSvr.ForceWingExpMultiplier", 500)
CONFIG_END(WorldSvr)

/* Evento Queima (Shared/BurnEvent.h): o mesmo bloco fica no AuthSvr.ini, que mostra o evento na tela de servidores */
CONFIG_BEGIN(BurnEvent)
CONFIG_PARAMETER(Bool, Enabled, "BurnEvent.Enabled", 0)
CONFIG_PARAMETER(Bool, RecurringWeekend, "BurnEvent.RecurringWeekend", 0)
CONFIG_PARAMETER_ARRAY(Char, 32, Start, "BurnEvent.Start", "")
CONFIG_PARAMETER_ARRAY(Char, 32, End, "BurnEvent.End", "")
CONFIG_PARAMETER(Int32, UtcOffsetMinutes, "BurnEvent.UtcOffsetMinutes", -180)
CONFIG_PARAMETER(Int32, Exp, "BurnEvent.Exp", 0)
CONFIG_PARAMETER(Int32, ForceWingExp, "BurnEvent.ForceWingExp", 0)
CONFIG_PARAMETER(Int32, SkillExp, "BurnEvent.SkillExp", 0)
CONFIG_PARAMETER(Int32, Axp, "BurnEvent.Axp", 0)
CONFIG_PARAMETER(Int32, Wexp, "BurnEvent.Wexp", 0)
CONFIG_PARAMETER(Int32, Drop, "BurnEvent.Drop", 0)
CONFIG_PARAMETER(Int32, BoxDrop, "BurnEvent.BoxDrop", 0)
CONFIG_END(BurnEvent)

/* Raid dos Chefes Governantes (WorldSvr/FieldBossRaid.h): so no canal com 0x80000 no WorldType */
CONFIG_BEGIN(FieldBossRaid)
CONFIG_PARAMETER(Bool, Enabled, "FieldBossRaid.Enabled", 1)
CONFIG_PARAMETER(Int32, UtcOffsetMinutes, "FieldBossRaid.UtcOffsetMinutes", -180)
CONFIG_PARAMETER_ARRAY(Char, 16, TestTime, "FieldBossRaid.TestTime", "")
CONFIG_END(FieldBossRaid)

/* Bingo CABALIDAYS (WorldSvr/EventBingo.h): repete os pacotes oficiais de ServerData/event_bingo; desligado por padrao */
CONFIG_BEGIN(EventBingo)
CONFIG_PARAMETER(Bool, Enabled, "EventBingo.Enabled", 0)
CONFIG_END(EventBingo)

CONFIG_BEGIN(Environment)
CONFIG_PARAMETER(UInt16, MaxLevel, "Environment.MaxLevel", 200)
CONFIG_PARAMETER(UInt8, DummyEnabled, "Environment.DummyEnabled", 1)
CONFIG_PARAMETER(UInt8, CashshopEnabled, "Environment.CashshopEnabled", 1)
CONFIG_PARAMETER(UInt8, NetCafePointEnabled, "Environment.NetCafePointEnabled", 1)
CONFIG_PARAMETER(UInt16, MinChatLevel, "Environment.MinChatLevel", 10)
CONFIG_PARAMETER(UInt16, MinShoutLevel, "Environment.MinShoutLevel", 40)
CONFIG_PARAMETER(UInt16, MinShoutSkillRank, "Environment.MinShoutSkillRank", 5)
CONFIG_PARAMETER(UInt64, MaxInventoryCurrency, "Environment.MaxInventoryCurrency", 999999999999)
CONFIG_PARAMETER(UInt64, MaxWarehouseCurrency, "Environment.MaxWarehouseCurrency", 999999999999)
CONFIG_PARAMETER(UInt64, MaxAuctionCurrency, "Environment.MaxAuctionCurrency", 999999999999)
// S2C 464 +48: 1 lets the client open the auction house on this channel (official value), 0 shows message 1139
CONFIG_PARAMETER(UInt8, AuctionEnabled, "Environment.AuctionEnabled", 1)
CONFIG_PARAMETER(Int64, MaxHonorPoint, "Environment.MaxHonorPoint", 4000000000)
CONFIG_PARAMETER(Int64, MinHonorPoint, "Environment.MinHonorPoint", -2000000000)
CONFIG_END(Environment)

CONFIG_BEGIN(ChatSvr)
// Messenger address announced in INITIALIZE (whisper, party, guild, friends); port 0 announces none
CONFIG_PARAMETER_ARRAY(Char, MAX_PATH, Host, "ChatSvr.Host", "127.0.0.1")
CONFIG_PARAMETER(UInt16, Port, "ChatSvr.Port", 0)
CONFIG_END(ChatSvr)

// Auction house rules (OnAuction.c), the same keys as the [Auction] section of AuctionSvr.ini (official S2C 103 values)
CONFIG_BEGIN(Auction)
CONFIG_PARAMETER(Int32, CommissionRate, "Auction.CommissionRate", 500)
CONFIG_PARAMETER(Int32, EntrySlotDurationMinutes, "Auction.EntrySlotDurationMinutes", 10140)
CONFIG_PARAMETER(Int32, EntrySlotMaxQuantity, "Auction.EntrySlotMaxQuantity", 115)
CONFIG_PARAMETER(Int32, EntrySlotCount, "Auction.EntrySlotCount", 5)
CONFIG_END(Auction)

// Registration/login are available with migration 0050. Summoning remains a
// local preview until mercenary combat/buffs and party slots are integrated.
CONFIG_BEGIN(Mercenary)
CONFIG_PARAMETER(UInt8, SummoningPreview, "Mercenary.SummoningPreview", 0)
// Recarga entre invocacoes (S2C 2143 codigo 2). EP7: 180 s (AssistantSummonCoolTimeSec); o EP42 nao traz o valor, 0 = sem recarga
CONFIG_PARAMETER(UInt32, SummonCooldownSec, "Mercenary.SummonCooldownSec", 0)
CONFIG_END(Mercenary)

CONFIG_BEGIN(MasterSvr)
CONFIG_PARAMETER_ARRAY(Char, MAX_PATH, Host, "MasterSvr.Host", "127.0.0.1")
CONFIG_PARAMETER(UInt16, Port, "MasterSvr.Port", 38181)
CONFIG_END(MasterSvr)

#undef CONFIG_BEGIN
#undef CONFIG_PARAMETER
#undef CONFIG_PARAMETER_ARRAY
#undef CONFIG_END
