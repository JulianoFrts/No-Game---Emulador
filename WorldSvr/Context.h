#pragma once

#include "Base.h"
#include "Config.h"
#include "Constants.h"
#include "GameProtocol.h"
#include "RuntimeProtocol.h"
#include "MasterDBProtocol.h"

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

enum {
    CLIENT_FLAGS_CONNECTED                      = 1 << 0,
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
};

struct _ServerWorldListItem {
    UInt8 WorldID;
    UInt16 PlayerCount;
    UInt16 MaxPlayerCount;
    Char WorldHost[MAX_HOSTNAME_LENGTH + 1];
    UInt16 WorldPort;
    UInt32 WorldType;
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
    struct _ServerWorldListItem WorldList[MAX_SERVER_COUNT];
    Int32 WorldListCount;
    UInt8 WorldListServerID;

    /* Optional subject filter set by BroadcastVisibleToWorld so invisible GMs stay hidden from non-GMs. */
    RTCharacterRef BroadcastSubject;
    /* Registered by WorldSvr/GMCommands.c at server startup so unit tests linking Notification/OnMessageNearby alone have no hard link dependency. */
    Void (*OnGMCharacterDespawn)(struct _ServerContext* Server, RTWorldRef World, RTCharacterRef DepartingCharacter);
    Void (*OnGMTriggerPendingTeleport)(struct _ServerContext* Server, struct _ClientContext* Client, RTCharacterRef Character);
    Bool (*OnGMHandleChatCommand)(struct _ServerContext* Server, SocketRef Socket, struct _ClientContext* Client,
        SocketConnectionRef Connection, RTRuntimeRef Runtime, RTCharacterRef Character, const Char* Message, UInt16 MessageLength);
    Void (*OnFieldBossRaidCharacterEnterWorld)(struct _ServerContext* Server, struct _ClientContext* Client, RTCharacterRef Character);
    Void (*OnFieldBossRaidMobDamage)(struct _ServerContext* Server, struct _ClientContext* Client, RTCharacterRef Character, RTWorldRef World, RTMobRef Mob, Int32 Damage, Bool WasAlive);
    Bool (*OnSendSystemMail)(const Char* SenderName, const Char* Recipient, const Char* Title, const Char* Body, UInt64 Alz, const struct _RTItemSlot* Items, Int32 ItemCount);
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
    /* Bingo CABALIDAYS: pacotes oficiais do login (27 KB) esperam o buffer de envio esvaziar; 0 = nada pendente (EventBingo.c) */
    Timestamp EventBingoSendTimestamp;
    Int32 EventBingoNextBlob;
    Bool ReturnToSelectionPending;
    UInt16 ReturnToSelectionCommand;
    Bool ReturnToSelectionFollowUp;
    Bool ReturningNotified; // the Auth already knows this client returns to the server selection
    Bool SessionHandoffPending;
    Bool ChannelTransferNotified;
    UInt8 LeaveWorldReason;
    Bool TransferPending;
    UInt8 ActiveGMFlags;
    Float32 GMSpeedMultiplier;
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
    Bool EditorCharacterLoading;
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
};
typedef struct _ClientContext* ClientContextRef;

struct _MasterContext {
    UInt8 ServerID;
};
typedef struct _MasterContext* MasterContextRef;

EXTERN_C_END
