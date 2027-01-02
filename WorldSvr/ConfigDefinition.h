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

/* Missao de Guerra (WorldSvr/NationWar.h): um canal proprio por faixa de nivel, cada um com o seu lobby, no Tierra Gloriosa.
 * Channels = "WorldID:warmap_id:nivel_min:nivel_max,..." (warmap_id do War.enc; 1..7 = Tierra Gloriosa, mundo 15). Esses canais
 * so se registram no Master (e aparecem na lista) do lobby ate o fim da guerra. ServerKey = chave no S2C 464 +96. */
CONFIG_BEGIN(NationWar)
CONFIG_PARAMETER(Bool, Enabled, "NationWar.Enabled", 0)
CONFIG_PARAMETER(Int32, UtcOffsetMinutes, "NationWar.UtcOffsetMinutes", -180)
CONFIG_PARAMETER_ARRAY(Char, 160, Times, "NationWar.Times", "00:00,04:00,08:00,12:00,16:00,20:00")
CONFIG_PARAMETER(Int32, LobbySeconds, "NationWar.LobbySeconds", 600)
CONFIG_PARAMETER(Int32, WarSeconds, "NationWar.WarSeconds", 1800)
CONFIG_PARAMETER_ARRAY(Char, 16, TestTime, "NationWar.TestTime", "")
CONFIG_PARAMETER_ARRAY(Char, 256, Channels, "NationWar.Channels", "6:1:52:79,7:2:80:109,8:3:110:139,9:4:140:169,10:5:170:199,11:6:200:200")
CONFIG_PARAMETER(UInt32, ServerKey, "NationWar.ServerKey", 1)
/* Mapa da guerra: quem entra num canal de guerra com o lobby/guerra aberto vai para este mundo (15 = Tierra Gloriosa), no ponto da
 * nacao do warp_index GPS desse mundo no Warp.enc (Capella 204,208; Procyon 44,51). 0 = mantem a posicao salva. */
CONFIG_PARAMETER(Int32, EntryWorldID, "NationWar.EntryWorldID", 15)
/* Mapa do lobby (16): com o lobby aberto a entrada vai para ca (warp_index GPS do mundo: Capella 128,69; Procyon 124,191) e, quando a
 * guerra comeca, quem esta aqui e recarregado no canal e vai para o EntryWorldID. 0 = sem lobby (entra direto no mapa da guerra). */
CONFIG_PARAMETER(Int32, LobbyWorldID, "NationWar.LobbyWorldID", 16)
/* Limite de jogadores por nacao mostrado no painel "Informacao" do mapa da guerra (participantes / limite) */
CONFIG_PARAMETER(Int32, MaxPlayersPerNation, "NationWar.MaxPlayersPerNation", 100)
/* HP dos Guardioes e da Barreira do Legado, em % do valor oficial do warmap (NationWarField.c, kNationWarMobStats) */
CONFIG_PARAMETER(Int32, MobHpPercent, "NationWar.MobHpPercent", 100)
/* Guerra extra de domingo que decide a Recompensa da Nacao por 7 dias (WorldSvr/NationReward.h). "" = nao ha */
CONFIG_PARAMETER_ARRAY(Char, 16, RewardTime, "NationWar.RewardTime", "22:00")
/* Bots (WorldSvr/NationWarBots.c): quantos por nacao, contando os jogadores (entrou um jogador, sai um bot da nacao dele). 0 = sem bots.
 * Nao aparecem na guerra do RewardTime. BotsNeedPlayer = 1: so com alguem no canal. Vida, dano por golpe e segundos ate voltar. */
CONFIG_PARAMETER(Int32, BotsPerNation, "NationWar.BotsPerNation", 0)
CONFIG_PARAMETER(Bool, BotsNeedPlayer, "NationWar.BotsNeedPlayer", 1)
CONFIG_PARAMETER(Int32, BotHP, "NationWar.BotHP", 600000)
CONFIG_PARAMETER(Int32, BotDamage, "NationWar.BotDamage", 20000)
CONFIG_PARAMETER(Int32, BotPlayerDamagePercent, "NationWar.BotPlayerDamagePercent", 3) /* golpe em jogador: % da vida maxima dele */
CONFIG_PARAMETER(Int32, BotRespawnSeconds, "NationWar.BotRespawnSeconds", 15)
CONFIG_PARAMETER(Int32, LegacyPotionCount, "NationWar.LegacyPotionCount", 10) /* Bau do Legado: quantas de cada pocao de guerra */
CONFIG_END(NationWar)

/* Bingo e troca da NPC Yul (WorldSvr/EventBingo.h): dados em ServerData/event_bingo.xml; desligado por padrao */
CONFIG_BEGIN(EventBingo)
CONFIG_PARAMETER(Bool, Enabled, "EventBingo.Enabled", 0)
CONFIG_END(EventBingo)

/* EventPass EP42 (WorldSvr/EventPass.h): dados em ServerData/event_pass.xml; desligado por padrao.
 * AutoShift desloca as datas de todas as temporadas para o anchor (AnchorEventPassId) cair em agora - ShiftBackSeconds.
 * EmptyTable = 1 envia o S2C 2999 somente com o cabecalho de 30 bytes e os 5 contadores zerados (cliente 684 nao lanca
 * out_of_range no mapa de temporadas); 0 envia a tabela completa. */
CONFIG_BEGIN(EventPass)
CONFIG_PARAMETER(Bool, Enabled, "EventPass.Enabled", 0)
CONFIG_PARAMETER_ARRAY(Char, MAX_PATH, DataPath, "EventPass.DataPath", "")
CONFIG_PARAMETER(Bool, AutoShift, "EventPass.AutoShift", 1)
/* 1 = cada temporada usa o proprio inicio como anchor (todas ativas juntas); 0 = so a do AnchorEventPassId. Exige AutoShift. */
CONFIG_PARAMETER(Bool, ActivateAllSeasons, "EventPass.ActivateAllSeasons", 0)
CONFIG_PARAMETER(UInt32, AnchorEventPassId, "EventPass.AnchorEventPassId", 0)
CONFIG_PARAMETER(UInt64, ShiftBackSeconds, "EventPass.ShiftBackSeconds", 86400)
CONFIG_PARAMETER(Bool, EmptyTable, "EventPass.EmptyTable", 1)
CONFIG_END(EventPass)

/* Missao de Temporada (WorldSvr/SeasonMission.h): dados em ServerData/season_mission.xml; desligado por padrao */
CONFIG_BEGIN(SeasonMission)
CONFIG_PARAMETER(Bool, Enabled, "SeasonMission.Enabled", 0)
CONFIG_END(SeasonMission)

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
