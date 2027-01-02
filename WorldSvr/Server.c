#include "ClientSocket.h"
#include "CoreLib/ServerDataArchive.h"
#include "MasterSocket.h"
#include "Notification.h"
#include "Server.h"
#include "StellarState.h"
#include "StellarAuto.h"
#include "MythAuto.h"
#include "SharedDatabase.h"
#include "MythRates.h"
#include "MercenaryService.h"
#include "ServerDataLoader.h"
#include "IPCCommands.h"
#include "IPCProtocol.h"
#include "Mileage.h"
#include "CashShopReply.h"
#include "MeritState.h"
#include "RequestCraft.h"
#include "Collection.h"
#include "BotPresence.h"
#include "GMCommands.h"
#include "GMCharacter.h"
#include "GMItems.h"
#include "CharacterPresence.h"
#include "SessionEviction.h"
#include "RuntimeLib/EventLog.h"
#include "RuntimeLib/DungeonPlanDump.h"
#include "CoreLib/ServerOptions.h"
#include "BurnEvent.h"
#include "DungeonHold.h"
#include "FieldBossRaid.h"
#include "NationWar.h"
#include "WarExpTrade.h"
#include "NationReward.h"
#include "EventBingo.h"
#include "EventPass.h"
#include "SeasonMission.h"
#include "DailyQuest.h"
#include "PartyOath.h"
#include "DispatchShop.h"
#include "PlatinumBuff.h"
#include "CharacterTimers.h"
#include <time.h>

struct _RuntimeDataIndex {
    Archive* Archive;
    CString FileName;
};

// Only raw archives currently consumed by ServerDataLoader are loaded here.

Void ServerLoadRuntimeData(
    ServerContextRef Server
) {
    memset(Server->RuntimeData, 0, sizeof(struct _RuntimeData));

    const struct _RuntimeDataIndex RuntimeDataIndex[] = {
        { &Server->RuntimeData->Main, "cabal.enc" },
        { &Server->RuntimeData->Dungeon1, "cont.enc" },
        { &Server->RuntimeData->Dungeon2, "cont2.enc" },
        { &Server->RuntimeData->Dungeon3, "cont3.enc" },
        // { &Server->RuntimeData->FieldWar, "fieldwar.enc" },
        { &Server->RuntimeData->Quest, "quest.enc" },
        { &Server->RuntimeData->Rank, "rank.enc" },
        { &Server->RuntimeData->Skill, "skill.enc" },
    };
    
    Bool IgnoreErrors = true;
    for (Int32 Index = 0; Index < sizeof(RuntimeDataIndex) / sizeof(struct _RuntimeDataIndex); Index++) {
        Archive* Archive = RuntimeDataIndex[Index].Archive;
        CString FileName = RuntimeDataIndex[Index].FileName;

        LogMessageFormat(
            LOG_LEVEL_INFO,
            "Loading runtime data: %s",
            FileName
        );

        Bool Success = ArchiveLoadFromFileEncrypted(
            Archive,
            PathCombineNoAlloc(Server->Config->WorldSvr.RuntimeDataPath, FileName),
            IgnoreErrors
        );
        if (!Success) {
            FatalErrorFormat("Error loading runtime data: %s", FileName);
        }
    }

    // EP42 moved level_up from cabal.enc to level.enc; older clients have no level.enc
    CString LevelFilePath = PathCombineNoAlloc(Server->Config->WorldSvr.RuntimeDataPath, "level.enc");
    if (FileExists(LevelFilePath)) {
        LogMessage(LOG_LEVEL_INFO, "Loading runtime data: level.enc");

        if (!ArchiveLoadFromFileEncrypted(&Server->RuntimeData->Level, LevelFilePath, IgnoreErrors)) {
            FatalError("Error loading runtime data: level.enc");
        }
    }

    const struct _RuntimeDataIndex ServerRuntimeDataIndex[] = {
        { &Server->RuntimeData->ServerCharacterInit, "server_character_init.xml" },
    };

    for (Int32 Index = 0; Index < sizeof(ServerRuntimeDataIndex) / sizeof(struct _RuntimeDataIndex); Index++) {
        Archive* Archive = ServerRuntimeDataIndex[Index].Archive;
        CString FileName = ServerRuntimeDataIndex[Index].FileName;

        Bool Success = ServerDataLoadArchive(
            Archive,
            PathCombineNoAlloc(Server->Config->WorldSvr.ServerDataPath, FileName),
            IgnoreErrors
        );
        if (!Success) {
            FatalErrorFormat("Error loading runtime data: %s", FileName);
        }
    }
}

/* Evento Queima ([BurnEvent] do WorldSvr.ini, Shared/BurnEvent.h): liga os bonus so dentro do periodo. Confere uma vez por segundo
   e registra quando entra ou sai. WEXP: premio da Missao de Guerra (NationWarRoster.c). */
static Void ServerUpdateBurnEvent(ServerContextRef Server) {
    static UInt64 LastCheck = 0;
    static Int32 LastActive = -1;
    UInt64 Now = (UInt64)time(NULL);
    if (Now == LastCheck) return;
    LastCheck = Now;
    struct _ConfigBurnEvent* Event = &Server->Config->BurnEvent;
    UInt64 Start = 0, End = 0;
    Int32 Active = 0;
    BurnEventGetSchedule(Event->Enabled, Event->RecurringWeekend, Event->Start, Event->End,
        Event->UtcOffsetMinutes, Now, &Start, &End, &Active);
    struct _RTRuntimeConfig* Config = &Server->Runtime->Config;
    Config->EventExpPercent = Active ? Event->Exp : 0;
    Config->EventSkillExpPercent = Active ? Event->SkillExp : 0;
    Config->EventForceWingExpPercent = Active ? Event->ForceWingExp : 0;
    Config->EventAxpPercent = Active ? Event->Axp : 0;
    Config->EventWarExpPercent = Active ? Event->Wexp : 0;
    Config->EventDropPercent = Active ? Event->Drop : 0;
    Config->EventBoxDropPercent = Active ? Event->BoxDrop : 0;
    if (Active != LastActive) {
        LastActive = Active;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "BURN event %s: start=%llu end=%llu exp=%d skill=%d wing=%d axp=%d wexp=%d drop=%d box=%d",
            Active ? "active" : "inactive", (unsigned long long)Start, (unsigned long long)End, Event->Exp, Event->SkillExp,
            Event->ForceWingExp, Event->Axp, Event->Wexp, Event->Drop, Event->BoxDrop);
    }
}

/* Acao do jogador que conta em missoes: vai para o EventPass, a Missao de Temporada e a cartela do Bingo */
static Void ServerCountAchievement(ServerContextRef Server, ClientContextRef Client, UInt32 Type, UInt32 ID, Int32 Amount) {
    /* O achievement.enc separa itens em dois tipos de alvo com a mesma numeracao */
    static const Int32 ItemTargets[] = { ACHIEVEMENT_TARGET_ITEM, ACHIEVEMENT_TARGET_MATERIAL };
    if (Type == EVENT_PASS_MISSION_DUNGEON_ENTER) {
        AchievementCount(Server, Client, ACHIEVEMENT_ACTION_DUNGEON_ENTER, ACHIEVEMENT_TARGET_DUNGEON, 1, ID, 1);
        return;
    }
    if (Type == EVENT_PASS_MISSION_STELLAR_LINK) {
        AchievementCount(Server, Client, ACHIEVEMENT_ACTION_REACH, ACHIEVEMENT_TARGET_CHARACTER, 10, 0, Amount);
        return;
    }
    for (Int32 Index = 0; Index < 2; Index++) {
        if (Type == EVENT_PASS_MISSION_LOOT_ITEM) {
            AchievementCount(Server, Client, ACHIEVEMENT_ACTION_OBTAIN, ItemTargets[Index], 1, ID, Amount);
            AchievementCount(Server, Client, ACHIEVEMENT_ACTION_COLLECT, ItemTargets[Index], 1, ID, Amount);
        } else if (Type == EVENT_PASS_MISSION_USE_ITEM) {
            AchievementCount(Server, Client, ACHIEVEMENT_ACTION_USE_ITEM, ItemTargets[Index], 1, ID, Amount);
        } else if (Type == EVENT_PASS_MISSION_EXTRACT_ITEM) {
            AchievementCount(Server, Client, ACHIEVEMENT_ACTION_EXTRACT, ItemTargets[Index], 1, ID, Amount);
        }
    }
}

static Void ServerCountMission(ServerContextRef Server, ClientContextRef Client, UInt32 Type, UInt32 ID, UInt64 Amount) {
    ServerCountAchievement(Server, Client, Type, ID, (Int32)MIN(Amount, (UInt64)INT32_MAX));
    EventPassCountMission(Server, Client, Type, ID, Amount);
    SeasonMissionCount(Client, Type, Amount);
    EventBingoCountMission(Client, Type, Amount);
}

Void ServerRun(
	ServerContextRef Server,
	CString ConfigFilePath
) {
    LogMessage(LOG_LEVEL_INFO, "Loading configuration...");
    
    if (!LoadConfig(Server->Config, ConfigFilePath)) {
        FatalError("Loading configuration failed!");
    }

    Server->Runtime = RTRuntimeCreate(
        ServerRuntimeOnEvent,
        Server
    );
    Server->Runtime->OnDungeonHoldClear = DungeonHoldClear;
    Server->Runtime->OnDamageGuard = PartyOathDamageGuard;
    Server->OnFieldBossRaidCharacterEnterWorld = FieldBossRaidOnCharacterEnterWorld;
    Server->OnFieldBossRaidMobDamage = FieldBossRaidOnMobDamage;
    Server->OnNationWarCommand = NationWarHandleCommand;
    Server->OnNationWarForts = NationWarFieldStatus;
    Server->OnNationWarMapReady = NationWarOnMapReady;
    Server->OnNationWarViewChanged = NationWarTowerOnViewChanged;
    Server->OnNationWarNoChannelPicked = NationWarSendReturn;
    Server->OnSendSystemMail = ServerSendSystemMail;
    Server->OnEventPassMission = ServerCountMission;
    Server->OnAchievement = AchievementOnEvent;
    Server->Runtime->Config.ExpMultiplier = Server->Config->WorldSvr.ExpMultiplier;
    Server->Runtime->Config.SkillExpMultiplier = Server->Config->WorldSvr.SkillExpMultiplier;
    Server->Runtime->Config.ForceWingExpMultiplier = Server->Config->WorldSvr.ForceWingExpMultiplier;

    if (!RTRuntimeLoadData(Server->Runtime, Server->Config->WorldSvr.RuntimeDataPath)) {
        LogMessage(LOG_LEVEL_ERROR, "Runtime data loaded with errors, see the messages above");
    }
    ServerLoadRuntimeData(Server);
    RequestCraftLoadData(Server->Config->WorldSvr.RuntimeDataPath);
    CollectionLoadData(Server->Config->WorldSvr.RuntimeDataPath);
    StellarLoadRates(Server->Runtime, Server->Config->WorldSvr.ServerDataPath);
    MythLoadRollPool(Server->Runtime, Server->Config->WorldSvr.ServerDataPath);
    MythLoadMxpDungeons(Server->Runtime, Server->Config->WorldSvr.ServerDataPath);
    CharacterTimersLoadData(Server->Config->WorldSvr.ServerDataPath);
    extern Bool GuildTreasureBPLoadData(CString ServerDataPath);
    extern Bool LegacyTicketLoadData(CString RuntimeDataPath);
    extern Bool DungeonDailyRewardLoadData(CString ServerDataPath);
    GuildTreasureBPLoadData(Server->Config->WorldSvr.ServerDataPath);
    LegacyTicketLoadData(Server->Config->WorldSvr.RuntimeDataPath);
    DungeonDailyRewardLoadData(Server->Config->WorldSvr.ServerDataPath);

    Bool Loaded = true;
    // Names the loader that failed; the order and the calls are unchanged
#define SERVER_LOAD(__CALL__) \
    LogMessage(LOG_LEVEL_INFO, "Loading: " #__CALL__); \
    if (!(__CALL__)) { \
        LogMessage(LOG_LEVEL_ERROR, "Loading failed: " #__CALL__); \
        Loaded = false; \
    }

    SERVER_LOAD(ServerLoadQuestData(Server));
    SERVER_LOAD(ServerLoadBattleStyleFormulaData(Server));
    SERVER_LOAD(ServerLoadItemData(Server, Server->Config->WorldSvr.RuntimeDataPath, Server->Config->WorldSvr.ServerDataPath));
    SERVER_LOAD(ServerLoadMobData(Server, Server->Config->WorldSvr.RuntimeDataPath, Server->Config->WorldSvr.ServerDataPath));
    SERVER_LOAD(ServerLoadWarpData(Server));
    SERVER_LOAD(ServerLoadShopData(Server, Server->Config->WorldSvr.ServerDataPath, Server->Config->WorldSvr.ServerDataPath));
    SERVER_LOAD(ServerLoadUpgradeData(Server, Server->Config->WorldSvr.RuntimeDataPath, Server->Config->WorldSvr.ServerDataPath));
    SERVER_LOAD(ServerLoadLotteryData(Server, Server->Config->WorldSvr.ServerDataPath));
    SERVER_LOAD(ServerLoadEventLotteryData(Server, Server->Config->WorldSvr.ServerDataPath));
    SERVER_LOAD(ServerLoadWorldData(Server, Server->Config->WorldSvr.RuntimeDataPath, Server->Config->WorldSvr.ServerDataPath, true));
    SERVER_LOAD(ServerLoadCharacterTemplateData(Server));
    SERVER_LOAD(ServerLoadSkillData(Server, Server->Config->WorldSvr.RuntimeDataPath, Server->Config->WorldSvr.ServerDataPath));
    SERVER_LOAD(ServerLoadLevelData(Server));
    SERVER_LOAD(ServerLoadDungeonData(Server, Server->Config->WorldSvr.RuntimeDataPath, Server->Config->WorldSvr.ServerDataPath));
#undef SERVER_LOAD
    if (!Loaded) FatalError("Runtime data loading failed!");
    ServerDataLogScpLoads();
    FieldBossRaidLoad(Server);
    NationWarLoad(Server);
    WarExpTradeLoadData(Server->Config->WorldSvr.RuntimeDataPath);
    EventBingoLoad(Server);
    EventPassLoad(Server);
    AchievementLoadData(Server);
    SeasonMissionLoad(Server);
    DispatchShopLoad(Server);
    PlatinumBuffLoadData(Server);
    ServerUnloadRuntimeArchives(Server->RuntimeData);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon event telemetry configured=%d",
        ServerOptionsGet()->TestBotEventLog[0] ? 1 : 0);
    if (ServerOptionsGet()->TestBotEventLog[0] && RTEventLogOpen(ServerOptionsGet()->TestBotEventLog)) {
        RTDungeonDumpEntries(Server->Runtime);
        RTDungeonDumpSummaries(Server->Runtime);
        RTQuestDumpSummaries(Server->Runtime);
    }

    SocketInitEncryptedServer(
        Server->ClientSocket,
        Server->Config->WorldSvr.MaxConnectionCount,
        &ClientSocketOnConnect,
        &ClientSocketOnDisconnect,
        &ClientSocketOnSend,
        &ClientSocketOnReceived,
        Server
    );

    SocketInitPlainServer(
        Server->MasterSocket,
        1,
        &MasterSocketOnConnect,
        &MasterSocketOnDisconnect,
        NULL,
        &MasterSocketOnReceived,
        Server
    );

    DungeonHoldExpireChannel(Server);
    GMCommandsRegister(Server);
    GMItemsRegister(Server);
    GMCharacterRegister(Server);
    StellarAutoRegister(Server);
    CharacterPresenceReset(Server);
    SocketListen(
        Server->ClientSocket, 
        Server->Config->WorldSvr.Port
    );

    srand(GetTimestamp());
    ShutdownInstallHandler();

    while (!ShutdownRequested()) {
        Timestamp TickStarted = GetMonotonicMilliseconds();
        Timestamp CurrentTimestamp = GetTimestamp();
        Timestamp ElapsedTime = (CurrentTimestamp - Server->Timestamp);
        Server->Timestamp = CurrentTimestamp;

        if (!(Server->Flags & SERVER_FLAGS_MASTER_CONNECTED) &&
            !((Server->MasterSocket->Flags & SOCKET_FLAGS_CONNECTING) ||
              (Server->MasterSocket->Flags & SOCKET_FLAGS_CONNECTED))) {
            SocketConnect(
                Server->MasterSocket,
                Server->Config->MasterSvr.Host,
                Server->Config->MasterSvr.Port,
                0
            );
        }

        SocketUpdate(Server->ClientSocket);
        SocketUpdate(Server->MasterSocket);
        RTRuntimeUpdate(Server->Runtime);
        ServerUpdateBurnEvent(Server);
        FieldBossRaidUpdate(Server);
        NationWarUpdate(Server);
        NationRewardUpdate(Server);
        EventBingoUpdate(Server);
        EventPassUpdate(Server);
        AchievementUpdate(Server);
        SeasonMissionUpdate(Server);
        DailyQuestUpdate(Server);
        PartyOathUpdate(Server);
        MercenaryUpdateAll(Server);
        ServerRefreshCharacterViews(Server);
        ServerUpdateCharacterRegeneration(Server);
        ServerUpdateMileage(Server);
        CashShopFlushPendingReplies(Server);
        MeritUpdateAll(Server);
        RequestCraftUpdateAll(Server);
        BotPresenceUpdate(Server);
        GMUpdate(Server);
        StellarAutoUpdate(Server);
        MythAutoUpdate(Server);
        extern Void GuildTreasureBPUpdateAll(ServerContextRef Server);
        extern Void LegacyTicketUpdateAll(ServerContextRef Server);
        GuildTreasureBPUpdateAll(Server);
        LegacyTicketUpdateAll(Server);

        if (Server->UserListBroadcastTimestamp < Server->UserListUpdateTimestamp &&
            (Server->Flags & SERVER_FLAGS_MASTER_CONNECTED)) {
            Server->UserListBroadcastTimestamp = Server->Timestamp;
            Server->UserListUpdateTimestamp = Server->UserListBroadcastTimestamp;
            BroadcastUserList(Server);
        }

        ServerSyncDB(Server, false);
        ServerPollSessionEvictions(Server);
        ServerSharedDatabaseUpdate();
        WaitForNextTick(TickStarted, (UInt32)ServerOptionsGet()->ServerTickMs);
    }

    ServerShutdown(Server);
    ServerSharedDatabaseStop();
    RTEventLogClose();
    RTRuntimeDestroy(Server->Runtime);
}

Void ServerShutdown(
    ServerContextRef Server
) {
    Server->Flags |= SERVER_FLAGS_SHUTTING_DOWN;
    LogMessage(LOG_LEVEL_INFO, "Shutdown requested, saving characters...");

    // Disconnecting clients moves their characters into CharacterSaves, keep running until the MasterSvr confirmed them
    Timestamp ShutdownTimestamp = GetMonotonicMilliseconds() + SERVER_SHUTDOWN_TIMEOUT;
    while (GetMonotonicMilliseconds() < ShutdownTimestamp) {
        for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
            SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
                &Server->ClientSocket->Connections,
                Index
            );
            SocketDisconnect(Server->ClientSocket, Connection);
        }

        if (!(Server->Flags & SERVER_FLAGS_MASTER_CONNECTED) &&
            !((Server->MasterSocket->Flags & SOCKET_FLAGS_CONNECTING) ||
              (Server->MasterSocket->Flags & SOCKET_FLAGS_CONNECTED))) {
            SocketConnect(
                Server->MasterSocket,
                Server->Config->MasterSvr.Host,
                Server->Config->MasterSvr.Port,
                0
            );
        }

        SocketUpdate(Server->ClientSocket);
        SocketUpdate(Server->MasterSocket);
        ServerSyncDB(Server, true);

        if (Server->ClientSocket->Connections.Count < 1 && Server->CharacterSaveCount < 1) break;
    }

    if (Server->CharacterSaveCount > 0) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Shutdown timeout, %d characters were not saved", Server->CharacterSaveCount);
    }
    else {
        LogMessage(LOG_LEVEL_INFO, "All characters saved");
    }
    DungeonHoldExpireChannel(Server);
}

ClientContextRef ServerGetClientByAuthKey(
    ServerContextRef Server,
    UInt32 AuthKey,
    UInt16 EntityID
) {
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
            &Server->ClientSocket->Connections,
            Index
        );
        ClientContextRef Client = (ClientContextRef)Connection->Userdata;

        if ((Client->Flags & CLIENT_FLAGS_CONNECTED) &&
            Client->AuthKey == AuthKey &&
            Connection->ID == EntityID) {
            return Client;
        }
    }

    return NULL;
}

ClientContextRef ServerGetClientByEntity(
    ServerContextRef Server,
    RTEntity Entity
) {
    assert(Entity.EntityType == RUNTIME_ENTITY_TYPE_CHARACTER);

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = (ClientContextRef)Connection->Userdata;
        if (Client && Client->CharacterEntity.Serial == Entity.Serial) {
            return Client;
        }
    }

    return NULL;
}
