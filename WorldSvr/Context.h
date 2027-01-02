#pragma once

#include "Base.h"
#include "Config.h"
#include "Constants.h"
#include "GameProtocol.h"
#include "RuntimeProtocol.h"
#include "MasterDBProtocol.h"

/* Carta de sistema (character_mail.kind): fora da comum, o cliente troca titulo e remetente pelos textos dele (0x1406197C4) */
enum {
    MAIL_KIND_COMMON = 0,
    MAIL_KIND_NATION_WAR = 5,
    MAIL_KIND_DAILY_DUNGEON = 9,
    MAIL_KIND_BATTLE_STYLE = 12,
};

#define ACHIEVEMENT_MAX_COUNT 1024
struct _AchievementEvent;

EXTERN_C_BEGIN

enum {
    SERVER_FLAGS_MASTER_CONNECTED               = 1 << 0,
    SERVER_FLAGS_SHUTTING_DOWN                  = 1 << 1,
};

enum {
    LOCOMOTIVA_PILOT_DUNGEON_ID = 4104,
    LOCOMOTIVA_PILOT_WORLD_ID = 43,
    LOCOMOTIVA_PILOT_PORTAL_WORLD_ID = 5,
    LOCOMOTIVA_PILOT_PORTAL_NPC_ID = 41,
    LOCOMOTIVA_PILOT_PORTAL_ORDER = 1,
};

/* Casas da cartela do Bingo (EventBingo.h) */
#define EVENT_BINGO_CELLS 25
/* Missoes do EventPass ativas ao mesmo tempo (uma por bit nas mascaras do ClientContext) */
#define EVENT_PASS_MAX_ACTIVE_MISSIONS 64
/* Missoes da Missao de Temporada (uma por bit nas mascaras do ClientContext) */
#define SEASON_MISSION_MAX_MISSIONS 64
/* Quests diarias diferentes entregues no mesmo dia (DailyQuest.h) */
#define MAX_DAILY_QUEST_COUNT 256

enum {
    CLIENT_FLAGS_CONNECTED                   = 1 << 0,
    CLIENT_FLAGS_VERIFIED                       = 1 << 1,
    CLIENT_FLAGS_CHARACTER_INDEX_LOADED         = 1 << 2,
    CLIENT_FLAGS_VERIFIED_SUBPASSWORD_DELETION  = 1 << 5,
};

struct _RuntimeDataCharacterTemplate {
    Int32 BattleStyleIndex;
    struct _RTCharacterInventoryInfo Inventory;
    struct _RTCharacterSkillSlotInfo SkillSlots;
    struct _RTCharacterQuickSlotInfo QuickSlots;
};

struct _RuntimeData {
    Archive Ability;
    Archive Achievement;
    Archive Assistant;
    Archive AwakenAuramode;
    Archive BattleStyleChange;
    Archive BossResistList;
    Archive BossArena;
    Archive Main;
    Archive PremiumShop;
    Archive ChallengeMissionData;
    Archive ChangeShape;
    Archive ChaosUpgrade;
    Archive ChatBalloon;
    Archive CheckAbility;
    Archive Collection;
    Archive Dungeon1;
    Archive Dungeon2;
    Archive Dungeon3;
    Archive Craft;
    Archive Custom;
    Archive Destroy;
    Archive DivineUpgrade;
    Archive DropEffect;
    Archive DungeonTimeLimit;
    Archive Effector;
    Archive Enchant;
    Archive EnvironmentSettings;
    Archive EventEnchant;
    Archive ExtraObject;
    Archive FieldBossRaid;
    Archive FieldWar;
    Archive ForceCoreOption;
    Archive ForceWing;
    Archive Guide;
    Archive GuildDungeon;
    Archive GuildTreasure;
    Archive HonorMedal;
    Archive Keymap;
    Archive Level;
    Archive LimitUpgrade;
    Archive MapInfo;
    Archive Market;
    Archive Mastery;
    Archive MeritSystem;
    Archive MissionBattle;
    Archive NewAssistant;
    Archive NPCShop;
    Archive OverlordMastery;
    Archive Pet;
    Archive PvpBattle;
    Archive Quest;
    Archive RandomWarp;
    Archive Rank;
    Archive Request;
    Archive SecretShop;
    Archive SetEffect;
    Archive SkillEnhanced;
    Archive Skill;
    Archive SpecialMob;
    Archive SpecialBox;
    Archive Title;
    Archive Transform;
    Archive WarAdvantage;
    Archive ServerCharacterInit;
    Archive Temporary;

    struct _RuntimeDataCharacterTemplate CharacterTemplate[RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX];
};
typedef struct _RuntimeData* RuntimeDataRef;

struct _RuntimeContext {
    CString DataDirectory;
    RuntimeDataRef Data;
};
typedef struct _RuntimeContext* RuntimeContextRef;

struct _ServerCharacterSave {
    RTEntity CharacterEntity;
    Int32 AccountID;
    Int32 CharacterID;
    /* Diagnostico: contexto capturado na fila (a conexao pode ser liberada antes do save terminar) */
    Timestamp RequestedAtMs;
    Int32 ConnectionID;
    Int32 DisconnectReason;
    Int32 DisconnectError;
    Bool OnDisconnect;
    Char CharacterName[MAX_CHARACTER_NAME_LENGTH + 1];
    /* O cliente caiu ou saiu: a conta so e liberada para outro login quando este salvamento for confirmado */
    Bool LogoutPending;
    Char SessionKey[MAX_SESSIONKEY_LENGTH + 1];
};

enum {
    CLIENT_PACKET_HISTORY_COUNT = 24,
    CLIENT_PACKET_HISTORY_SAMPLE = 48,
    CLIENT_PACKET_DIRECTION_C2S = 0,
    CLIENT_PACKET_DIRECTION_S2C = 1,
};

/* Ultimo pacote (C2S ou S2C) guardado para o relatorio de desconexao do WorldSvr. */
struct _ClientPacketHistoryEntry {
    Timestamp TimeMs;
    UInt32 Command;
    UInt16 Length;
    UInt8 Direction;
    UInt8 Sampled;
    UInt8 Sample[CLIENT_PACKET_HISTORY_SAMPLE];
};

struct _ServerWorldListItem {
    UInt8 WorldID;
    UInt16 PlayerCount;
    UInt16 MaxPlayerCount;
    Char WorldHost[MAX_HOSTNAME_LENGTH + 1];
    UInt16 WorldPort;
    UInt32 WorldType;
    UInt8 MinLevel;
    UInt8 LevelRange;
    UInt8 WarMapID;
};

struct _ServerContext;
struct _ClientContext;

struct _ServerContext {
#pragma pack(push, 8)
    struct {
        struct _Config ConfigMemory;
        struct _Socket ClientSocketMemory;
        struct _Socket MasterSocketMemory;
        struct _RuntimeData RuntimeDataMemory;
        struct _RuntimeContext RuntimeContextMemory;
    } Memory;
#pragma pack(pop)

    ConfigRef Config;
    SocketRef ClientSocket;
    SocketRef MasterSocket;
    RTRuntimeRef Runtime;
    RuntimeDataRef RuntimeData;
    RuntimeContextRef RuntimeContext;
    UInt32 Flags;

    Timestamp Timestamp;
    Timestamp UserListBroadcastTimestamp;
    Timestamp UserListUpdateTimestamp;
    Timestamp PartyPublishTimestamp;
    struct _WorldSessionEviction* SessionEvictions;
    UInt32 PartyLootTurn[64];

    /* Characters of disconnected clients waiting for the final database sync */
    struct _ServerCharacterSave CharacterSaves[RUNTIME_MEMORY_MAX_CHARACTER_COUNT];
    Int32 CharacterSaveCount;

    /* Channels of this server as broadcasted by the MasterSvr, used by the Select Channel menu */
    /* Canal de Missao de Guerra (WorldSvr/NationWar.c): faixa de nivel e warmap_id anunciados ao Master; 0 = canal comum */
    UInt8 ChannelMinLevel;
    UInt8 ChannelLevelRange;
    UInt8 ChannelWarMapID;
    UInt8 ChannelHidden; /* 1 = conectado ao Master mas fora da lista de canais */
    struct _ServerWorldListItem WorldList[MAX_SERVER_COUNT];
    Int32 WorldListCount;
    UInt8 WorldListServerID;

    /* Optional subject filter set by BroadcastVisibleToWorld so invisible GMs stay hidden from non-GMs. */
    RTCharacterRef BroadcastSubject;
    /* Recebendo EXP pelo Juramento do Sacrificio agora: o aviso comum da lugar ao S2C 2113 (PartyOathGiveExp) */
    RTEntity SacrificeReceiver;
    /* Recebendo EXP de monstro agora (PartyExp.h): o aviso comum nao sai. Quem bateu ve o ganho na resposta do golpe e os
       outros membros recebem ServerSendPartyExp */
    RTEntity MonsterExpReceiver;
    /* Registered by WorldSvr/GMCommands.c at server startup so unit tests linking Notification/OnMessageNearby alone have no hard link dependency. */
    Void (*OnGMCharacterDespawn)(struct _ServerContext* Server, RTWorldRef World, RTCharacterRef DepartingCharacter);
    Void (*OnGMTriggerPendingTeleport)(struct _ServerContext* Server, struct _ClientContext* Client, RTCharacterRef Character);
    Bool (*OnGMHandleChatCommand)(struct _ServerContext* Server, SocketRef Socket, struct _ClientContext* Client,
        SocketConnectionRef Connection, RTRuntimeRef Runtime, RTCharacterRef Character, const Char* Message, UInt16 MessageLength);
    Void (*OnFieldBossRaidCharacterEnterWorld)(struct _ServerContext* Server, struct _ClientContext* Client, RTCharacterRef Character);
    Void (*OnFieldBossRaidMobDamage)(struct _ServerContext* Server, struct _ClientContext* Client, RTCharacterRef Character, RTWorldRef World, RTMobRef Mob, Int32 Damage, Bool WasAlive);
    /* !war (GMCommands.c chama por aqui para os testes que linkam so o GMCommands.c) */
    Void (*OnNationWarCommand)(struct _ServerContext* Server, const Char* Args, UInt16 ArgsLength, Char* Out, Int32 OutLength);
    Void (*OnNationWarForts)(struct _ServerContext* Server, struct _ClientContext* Client);
    Void (*OnNationWarMapReady)(struct _ServerContext* Server, struct _ClientContext* Client); /* mapa do jogador terminou de carregar */
    /* o jogador mudou de area (ViewChunkX/Y ja e a nova) */
    Void (*OnNationWarViewChanged)(struct _ServerContext* Server, struct _ClientContext* Client, Int32 OldChunkX, Int32 OldChunkY);
    Void (*OnNationWarNoChannelPicked)(struct _ServerContext* Server, struct _ClientContext* Client); /* troca de canal sem canal (255) */
    Bool (*OnSendSystemMail)(Int32 Kind /* MAIL_KIND_* */, const Char* SenderName, const Char* Recipient, const Char* Title, const Char* Body, UInt64 Alz, const struct _RTItemSlot* Items, Int32 ItemCount);
    /* Contagem das missoes do EventPass (EventPassCount em EventPass.h); NULL nos testes que nao linkam o EventPass.c */
    Void (*OnEventPassMission)(struct _ServerContext* Server, struct _ClientContext* Client, UInt32 Type, UInt32 ID, UInt64 Amount);
    /* Conquistas (Achievement.h); NULL nos testes que nao linkam o Achievement.c */
    Void (*OnAchievement)(struct _ServerContext* Server, struct _ClientContext* Client, const struct _AchievementEvent* Event);
    /* Link Estelar automatico (StellarAuto.c); NULL nos testes que nao linkam o arquivo. Start: true = assumiu o pedido e responde depois */
    Void (*OnStellarAutoCommand)(struct _ServerContext* Server, struct _ClientContext* Client, const Char* Args, UInt16 ArgsLength);
    Bool (*OnStellarAutoStart)(struct _ServerContext* Server, struct _ClientContext* Client, RTCharacterRef Character,
        const struct _RTStellarLinkRequest* Request, UInt32* Error);
    /* !item (GMItems.c); NULL nos testes que nao linkam o arquivo */
    Void (*OnGMItemCommand)(struct _ServerContext* Server, struct _ClientContext* GM, const Char* Args, UInt16 ArgsLength);
    /* !char (GMCharacter.c) */
    Void (*OnGMCharacterCommand)(struct _ServerContext* Server, struct _ClientContext* GM, const Char* Args, UInt16 ArgsLength);
    /* Comandos de GM ligados, para o painel do jogo aplicar no cliente (GMItems.c) */
    Void (*OnGMPanelState)(struct _ServerContext* Server, struct _ClientContext* GM, RTCharacterRef Character);
    UInt32 GMFindRequestSequence;
    UInt64 AnnouncementSequence;
};
typedef struct _ServerContext* ServerContextRef;

struct _ClientContext {
    SocketConnectionRef Connection;
    UInt32 ClientVersion;
    UInt32 Flags;
    Timestamp PasswordVerificationTimestamp;
    UInt32 AuthKey;
    Char SessionKey[MAX_SESSIONKEY_LENGTH + 1];
    UInt8 SubpasswordFailureCount;
    GAME_DATA_ACCOUNT Account;
    GAME_DATA_CHARACTER_INDEX Characters[MAX_CHARACTER_COUNT];

    Int32 UpgradePoint;
    Timestamp UpgradePointExpiresAt;
    Int32 UpgradeCumulativeFailPoints;

    /* Runtime Data */
    Int32 CharacterDatabaseID;
    UInt32 CharacterIndex;
    Timestamp LocomotivaGateDeadline;
    UInt64 PartySession;
    Timestamp NextMegaphoneTime;
    Timestamp NextAnnouncementTime;
    Timestamp NextAnnouncementLookup;
    UInt32 PartyCharacterIndex;
    Bool PartyPresenceAnnounced;
    UInt32 PartyID;
    UInt32 PartyLeaderIndex;
    UInt8 PartyMemberCount; /* jogadores no grupo (S2C 2016 +21, S2C 2028 Count); vagas dos mercenarios */
    UInt8 PartyItemRule;
    UInt8 PartyBoundItemRule;
    RTEntity CharacterEntity;
    RTEntity MercenaryTargetEntity;
    Timestamp MercenaryTargetTimestamp; /* player attack target lease for defensive mercenary mode */
    Char CharacterName[MAX_CHARACTER_NAME_LENGTH + 1];
    UInt32 GuildID;
    Char GuildName[21];
    /* Chunk of the last visibility update, players within SERVER_CHARACTER_CHUNK_VIEW_RADIUS are shown */
    Bool ViewChunkValid;
    Bool DeferDungeonRespawnMobs;
    Int32 ViewChunkX;
    Int32 ViewChunkY;
    /* Players around are sent again at this time, the client drops them while it loads the map */
    Timestamp ViewRefreshTimestamp;
    /* Mapa da Missao de Guerra: ultimas areas com a lista de monstros enviada (ServerSendMobListOnChunkChange, Notification.c) */
    struct { Int32 WorldIndex; Int32 ChunkX; Int32 ChunkY; Timestamp SentAt; } RecentMobLists[4];
    Int32 RecentMobListNext;
    Timestamp WarReturnNextSend; /* lobby final: prazo e lista de canais, no maximo uma vez por segundo (NationWar.c) */
    Timestamp WarTowerResendAt; /* reenvio das Torres Arcanas a vista depois de mudar de area; 0 = nada pendente (NationWarTower.c) */
    /* Bingo e troca da Yul: os pacotes do login esperam o buffer de envio esvaziar; 0 = nada pendente (EventBingo.c) */
    Timestamp EventBingoSendTimestamp;
    Int32 EventBingoNextBlob;
    /* Tarefas da cartela da semana em memoria. NextTick 0 = personagem fora do jogo; Dirty = falta gravar; Resources = AP, WEXP,
       honra e nivel vistos na ultima volta */
    struct {
        Bool Loaded;
        Bool Dirty;
        UInt32 Period;
        UInt32 Board;
        UInt32 Completed;
        Timestamp NextTick;
        Timestamp MinuteAt;
        Timestamp FlushAt;
        Int64 Resources[4];
        Int64 Progress[EVENT_BINGO_CELLS];
    } EventBingo;
    /* EventPass EP42: login escalonado (2999 -> 3002/3005/3003 -> 3001) e pedido C2S 2999 aguardando espaco no buffer (EventPass.c) */
    Timestamp EventPassSendTimestamp;
    UInt8 EventPassLoginStage;
    UInt8 EventPassSeasonIndex;
    UInt8 EventPassSeasonSubStep;
    Bool EventPassTablePending;
    /* Missoes do EventPass: uma posicao por missao ativa (grupos diario/semanal atuais das temporadas, EventPass.c). As mascaras
       marcam o que falta gravar no banco (Dirty), avisar ao cliente (Notify) e pagar em pontos (Complete). */
    Bool EventPassMissionsLoaded;
    Timestamp EventPassMissionsTimestamp;
    UInt32 EventPassProgress[EVENT_PASS_MAX_ACTIVE_MISSIONS];
    UInt64 EventPassDirtyMask;
    UInt64 EventPassNotifyMask;
    UInt64 EventPassCompleteMask;
    /* Recursos vistos na ultima volta: as missoes de ganhar/usar AP, DP, WEXP, honra e nivel contam pela diferenca */
    struct { Int64 AP, DP, WarExp, HonorPoint, Level; } EventPassResources;
    /* Inicio da instancia ja contada como "entrar no calabouco" (OnDungeon.c), para nao contar a mesma duas vezes */
    Timestamp EventPassDungeonStartedAt;
    /* Conquistas, na ordem compilada pelo Achievement.c. Sent = progresso que o cliente ja conhece */
    struct {
        Bool Loaded;
        Int32 CharacterID;
        Timestamp NextTick;
        Timestamp FlushAt;
        Int32 Progress[ACHIEVEMENT_MAX_COUNT];
        Int32 Sent[ACHIEVEMENT_MAX_COUNT];
        UInt64 Steps[ACHIEVEMENT_MAX_COUNT];
        UInt8 Flags[ACHIEVEMENT_MAX_COUNT];
        Bool TitleGranted[ACHIEVEMENT_MAX_COUNT]; /* titulos dados direto (character_titles), na ordem do Achievement.c */
    } Achievements;
    /* Missao de Temporada: pacotes que faltam enviar (SEASON_MISSION_SEND_*) e a partir de quando (SeasonMission.c) */
    Timestamp SeasonMissionSendTimestamp;
    UInt8 SeasonMissionPending;
    /* Progresso em memoria, na ordem das missoes do season_mission.xml. Dirty = falta gravar; Notify = falta avisar (S2C 3122);
       Ready = o cliente ja recebeu a lista de progresso (S2C 3121) */
    Bool SeasonMissionLoaded;
    Bool SeasonMissionReady;
    Bool SeasonMissionPremium;
    UInt8 SeasonMissionSeasonClaimed;
    Timestamp SeasonMissionFlushTimestamp;
    Timestamp SeasonMissionNotifyTimestamp;
    Int64 SeasonMissionLoginDay;
    Int64 SeasonMissionLastAP;
    UInt64 SeasonMissionDirtyMask;
    UInt64 SeasonMissionNotifyMask;
    Int32 SeasonMissionValue[SEASON_MISSION_MAX_MISSIONS];
    UInt8 SeasonMissionClaimed[SEASON_MISSION_MAX_MISSIONS];
    Bool ReturnToSelectionPending;
    UInt16 ReturnToSelectionCommand;
    Bool ReturnToSelectionFollowUp;
    Bool ReturningQueued;   // Select Server asked: the Auth is told once the save is confirmed
    Bool ReturningNotified; // the Auth already knows this client returns to the server selection
    Bool SessionHandoffPending;
    Bool ChannelTransferNotified;
    /* Troca de canal pedida: o MasterSvr so e avisado (e o canal novo so carrega o personagem) com o salvamento confirmado */
    Bool ChannelTransferQueued;
    UInt8 ChannelTransferWorldID;
    /* O Bau mudou nesta conexao: a copia da memoria e a mais nova, o banco ainda pode estar atrasado (OnWarehouse.c) */
    Bool WarehouseChanged;
    /* Itens do grupo que este jogador tem a receber: enviados no S2C 2036, criados so no C2S 2037 correspondente (OnLoot.c) */
    struct { UInt64 ItemID; UInt64 ItemOptions; UInt32 Duration; } PartyLootPending[32];
    Int32 PartyLootPendingCount;
    UInt8 LeaveWorldReason;
    Bool TransferPending;
    UInt8 ActiveGMFlags;
    Float32 GMSpeedMultiplier;
    Bool GMPanelReady; /* o cliente ja usou o C2S 4003 nesta conexao, entao tem quem receba o S2C 4003 */
    /* Limites por segundo (GMRateAllow): falas do chat, com os comandos juntos, e consultas do painel */
    Timestamp ChatRateStart;
    UInt32 ChatRateCount;
    Timestamp ChatMutedUntil; /* /_muteblock do GM (relogio monotonico); 0 = pode falar. Vale ate o jogador sair */
    Timestamp GMPanelRateStart;
    UInt32 GMPanelRateCount;
    Bool HasGMReturn;
    UInt8 GMReturnChannelID;
    UInt8 GMReturnWorldID;
    UInt16 GMReturnX;
    UInt16 GMReturnY;
    struct {
        Bool Active;
        Bool DeferredTrigger;
        Bool IsDungeonVisitor;
        Int32 TargetWorldID;
        Int32 TargetDungeonID;
        UInt32 TargetOwnerSerial;
        Int32 TargetX;
        Int32 TargetY;
        Timestamp Deadline;
    } PendingGMTeleport;
    /* Teletransporte ate um membro do grupo, ja pago: espera o C2S 244 do cliente (GemServices.c) */
    struct {
        Timestamp Deadline; /* 0 = nenhum */
        Int32 WorldID;
        Int32 X;
        Int32 Y;
    } PendingGemTeleport;
    UInt8 TransferGMFlags;
    Bool HasPendingTransferGMTP;
    UInt8 TransferGMTargetMapWorldID;
    UInt16 TransferGMTargetX;
    UInt16 TransferGMTargetY;
    Int32 TransferGMTargetCharacterDatabaseID;
    UInt8 ForcedChannelWorldID;
    Char ForcedChannelHost[MAX_HOSTNAME_LENGTH + 1];
    UInt16 ForcedChannelPort;
    Bool RemoteAgentShopOpen;
    Bool CharacterLoading; // ja pediu o personagem ao MasterSvr: ignora um segundo INITIALIZE
    /* Juramentos do grupo: Sacrificio, Protecao e Alma (PartyOath.h) */
    struct _PartyOath { UInt32 PartnerIndex; Timestamp EndsAt; UInt32 EndWord; Bool Giver; Timestamp RestoreAt; } PartyOaths[3];
    struct { Int32 Kind; UInt32 TargetIndex; Timestamp Deadline; Bool Accepted; } PartyOathRequest;
    /* Quests diarias entregues hoje (DailyQuest.h) */
    struct _DailyQuestEntry { Int32 QuestID; Int32 Clears; } DailyQuests[MAX_DAILY_QUEST_COUNT];
    Int32 DailyQuestCount;
    Int32 DailyQuestPeriod;
    Bool DailyQuestLoaded;
    Bool PremiumUsePending;
    Bool PremiumCatalogPending; // catalogo 999 (21 KB) esperando espaco no buffer de envio
    Bool PremiumCatalogSent;    // ja mandou o catalogo nesta conexao: pedidos seguintes recebem Result 1 sem registros
    UInt16 PremiumUseSlot;
    UInt16 PremiumUseCommand;
    UInt64 PremiumUseSerial;
    UInt64 PremiumUseOptions;
    Timestamp PremiumUseDeadline;
    Bool BlessingBeadUsePending;
    UInt16 BlessingBeadUseSlot;
    UInt64 BlessingBeadUseSerial;
    UInt64 BlessingBeadUseOptions;
    Timestamp BlessingBeadUseDeadline;
    UInt8 CashShopTabCount;
    UInt8 CashShopTabs[6];
    UInt64 CashShopPageOrder[6][10];
    /* Mileage tracking: 1 pt per 1 min (60000 ms) outside safezone */
    UInt64 MileageEligibleTotalMs;
    UInt64 MileageLastCheckpointMs;
    Char MileageSessionUUID[37];
    /* Caixa de Presente (Especial), WorldSvr/SpecialBoxState.c: carregada no INITIALIZE, salva a cada acao e na saida.
       Elapsed conta so o tempo online: vale Elapsed + (agora - SpecialBoxClock). Slot 5 = Caixa Especial (so o premio). */
    Bool SpecialBoxLoaded;
    Timestamp SpecialBoxClock;
    Int32 SpecialBoxPoints;
    /* "Tempo Bonus" que o cliente usou (maior antecedencia vista numa abertura, ate 10 min); somado aos proximos tempos para a
       espera real ser a do TimerPercent (decisao do usuario 15/11) */
    Int64 SpecialBoxBonusSeen;
    struct {
        Int32 ReceivedCount;
        Int32 ResetCount;
        Int64 Elapsed;
        Int64 Total;
        Bool Rolled;
        UInt64 RewardItem;
        UInt64 RewardOptions;
        UInt32 RewardDuration;
    } SpecialBoxes[6];
    /* Colecao (WorldSvr/Collection.c): por conta, carregada no INITIALIZE e gravada a cada registro/recompensa */
    Bool CollectionLoaded;
    Int32 CollectionCount;
    Void* CollectionSlots; /* S2C_DATA_COLLECTION_SLOT[CollectionCount] */
    /* Pedido da Chloe (WorldSvr/RequestCraft.c): carregado no INITIALIZE, gravado a cada acao */
    Bool RequestCraftLoaded;
    struct _RequestCraftState {
        UInt32 Exp;
        UInt32 SortingOrder;
        UInt8 Registered[1024];
        UInt8 Favorite[1024];
        struct {
            UInt8 Status;     /* 0 livre, 1 em andamento, 2 sucesso, 3 falha */
            UInt32 Code;
            Int64 EndTime;    /* segundos unix */
        } Slots[20];
    } RequestCraft;
    /* Link Estelar automatico (WorldSvr/StellarAuto.c). Armed = o proximo clique em Impressao roda no modo Auto; Running = sorteando */
    struct {
        Bool Armed;
        Bool Running;
        Bool StopRequested;
        Bool FromWindow; /* pedido pela janela da DLL: recebe o andamento no S2C 4000 */
        UInt8 MinGrade;
        UInt8 ForceCount;
        UInt32 ForceIDs[3];
        UInt32 Budget;
        UInt32 Spent;
        UInt32 Attempts;
        Int32 CharacterDatabaseID;
        UInt8 Group, Line, Slot;
        UInt32 MaterialCount;
        Timestamp NextAt;
        Timestamp BlockedSince; /* esperando o inventario ser gravado, 0 = nao */
        struct _RTStellarLinkSlot Last;
    } StellarAuto;
    /* Dominio Mitico automatico (WorldSvr/MythAuto.c) */
    struct {
        Bool Running;
        Bool StopRequested;
        Bool HadOriginal; /* Original = propriedade do slot antes do Auto, a que o cliente mostra na comparacao */
        UInt8 PageIndex, SlotIndex;
        UInt8 MinGrade;
        UInt8 ForceCount;
        UInt32 ForceIDs[3];
        UInt32 Budget;
        UInt32 Spent;
        UInt32 Attempts;
        Int32 CharacterDatabaseID;
        Timestamp NextAt;
        struct _RTMythSlot Original;
        struct _RTMythSlot Last;
    } MythAuto;
    /* Diagnostico de desconexao (WorldSvr/ClientSocket.c): horarios, contadores e ultimos pacotes da conexao */
    Timestamp ConnectedAtMs;
    Timestamp LastC2SAtMs;
    Timestamp LastS2CAtMs;
    UInt16 LastC2SCommand;
    UInt16 LastS2CCommand;
    UInt16 LastC2SLength;
    UInt16 LastS2CLength;
    UInt64 C2SPacketCount;
    UInt64 S2CPacketCount;
    UInt64 C2SBytes;
    UInt64 S2CBytes;
    UInt32 HeartbeatCount; /* C2S 2558 (MAIL_CHECK), o "heartbeat" a cada ~30 s */
    UInt32 PacketHistoryHead;
    UInt32 PacketHistoryCount;
    struct _ClientPacketHistoryEntry PacketHistory[CLIENT_PACKET_HISTORY_COUNT];
};
typedef struct _ClientContext* ClientContextRef;

struct _MasterContext {
    UInt8 ServerID;
};
typedef struct _MasterContext* MasterContextRef;

EXTERN_C_END
