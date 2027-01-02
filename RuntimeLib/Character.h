#pragma once

#include "Base.h"

#include "Ability.h"
#include "BattleSystem.h"
#include "Buff.h"
#include "SkillCooldown.h"
#include "Equipment.h"
#include "HonorMedalSystem.h"
#include "Item.h"
#include "Movement.h"
#include "OverlordMastery.h"
#include "ForceWing.h"
#include "Myth.h"
#include "MeritMastery.h"
#include "Quickslot.h"
#include "Quest.h"
#include "Skill.h"
#include "StellarLink.h"
#include "Mercenary.h"
#include "AwakenedAura.h"
#include "AnimaMastery.h"
#include "Altar.h"
#include "Dispatch.h"

EXTERN_C_BEGIN

#pragma pack(push, 1)

#define RUNTIME_CHARACTER_MAX_BLESSING_BEADS 255
#define RUNTIME_CHARACTER_MAX_COLLECTION_FORCES 512
#define RUNTIME_CHARACTER_MAX_TITLE_FORCES 256
#define RUNTIME_CHARACTER_TITLE_SLOT_COUNT 4

enum {
    BLESSING_BEAD_EFFECT_NONE = 0,
    BLESSING_BEAD_EFFECT_EXP = 1,
    BLESSING_BEAD_EFFECT_SKILL_EXP = 2,
    BLESSING_BEAD_EFFECT_DROP_RATE = 3,
    BLESSING_BEAD_EFFECT_ALZ_BOMB = 4,
    BLESSING_BEAD_EFFECT_WAR_EXP = 5,
    BLESSING_BEAD_EFFECT_AXP = 6,
    BLESSING_BEAD_EFFECT_PET_EXP = 7,
    BLESSING_BEAD_EFFECT_BOX_DROP = 8,
    BLESSING_BEAD_EFFECT_WING_EXP = 9,
    BLESSING_BEAD_EFFECT_WAREHOUSE = 10,
    BLESSING_BEAD_EFFECT_FANTASY_WAREHOUSE = 11,
    BLESSING_BEAD_EFFECT_GPS = 12,
    BLESSING_BEAD_EFFECT_YEKATERINA = 13,
    BLESSING_BEAD_EFFECT_SPECIAL_INVENTORY = 14,
    BLESSING_BEAD_EFFECT_PET_SLOT = 15,
    BLESSING_BEAD_EFFECT_CRAFT = 16,
    BLESSING_BEAD_EFFECT_PLUS = 17,
};

struct _RTActiveBlessingBead {
    UInt32 ItemID;
    UInt16 BeadID;
    UInt16 EffectType;
    UInt32 Percent;
    Timestamp ExpiredAt;
};
typedef struct _RTActiveBlessingBead RTActiveBlessingBead;

enum {
    RUNTIME_CHARACTER_SYNC_INFO             = 1 << 0,
    RUNTIME_CHARACTER_SYNC_EQUIPMENT        = 1 << 1,
    RUNTIME_CHARACTER_SYNC_INVENTORY        = 1 << 2,
    RUNTIME_CHARACTER_SYNC_SKILLSLOT        = 1 << 3,
    RUNTIME_CHARACTER_SYNC_QUICKSLOT        = 1 << 4,
    RUNTIME_CHARACTER_SYNC_QUESTSLOT        = 1 << 5,
    RUNTIME_CHARACTER_SYNC_QUESTFLAG        = 1 << 6,
    // Inventario temporario (cubos/extracao nao recolhidos), coluna temporary_inventory_data
    RUNTIME_CHARACTER_SYNC_TEMPORARY_INVENTORY = 1 << 7,
    RUNTIME_CHARACTER_SYNC_OVERLORD            = 1 << 8,
    RUNTIME_CHARACTER_SYNC_FORCEWING           = 1 << 9,
    RUNTIME_CHARACTER_SYNC_MYTH                = 1 << 10,
};

enum {
    RUNTIME_CHARACTER_SYNC_PRIORITY_LOW     = 1 << 0,
    RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH    = 1 << 1,
    RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT = 1 << 2,
};

enum {
    RUNTIME_CHARACTER_LEVEL_BASIC,
    RUNTIME_CHARACTER_LEVEL_OVERLORD,
    RUNTIME_CHARACTER_LEVEL_FORCEWING,

    RUNTIME_CHARACTER_LEVEL_COUNT
};

enum {
    RUNTIME_CHARACTER_STAT_STR,
    RUNTIME_CHARACTER_STAT_DEX,
    RUNTIME_CHARACTER_STAT_INT,
    RUNTIME_CHARACTER_STAT_PNT,

    RUNTIME_CHARACTER_STAT_COUNT
};

enum {
    RUNTIME_CHARACTER_CURRENCY_ALZ,
    RUNTIME_CHARACTER_CURRENCY_GEM,

    RUNTIME_CHARACTER_CURRENCY_COUNT
};

union _RTCharacterStyle {
    struct {
        UInt32 AuraCode : 2;
        UInt32 Gender : 1;
        UInt32 Padding1 : 1;
        UInt32 Unknown1 : 1;
        UInt32 Padding2 : 4;
        UInt32 HairStyle : 3;
        UInt32 Padding3 : 2;
        UInt32 ShowHelmed : 1;
        UInt32 ExtendedBattleStyle : 1;
        UInt32 Face : 2;
        UInt32 Padding4 : 3;
        UInt32 HairColor : 3;
        UInt32 BattleStyle : 3;
        UInt32 BattleRank : 5;
    };
    UInt32 RawValue;
};

// ExtendedStyle bit the EP42 client keeps at character +0x3154 (S2C 221, group 31)
#define RUNTIME_CHARACTER_EXTENDED_STYLE_ASTRAL_WEAPON 0x02
// Moto/Prancha Astral montada (skills 420/452, S2C 221 da captura oficial 20261121-115808)
#define RUNTIME_CHARACTER_EXTENDED_STYLE_VEHICLE 0x04

struct _RTCharacterLevel {
    UInt8 Level;
    UInt64 Exp;
};

struct _RTCharacterHonor {
    Int8 Rank;
    Int64 Point;
    UInt64 Exp;
};

struct _RTCharacterAbility {
    UInt16 Point;
    UInt32 Exp;
};

struct _RTCharacterResource {
    Int32 DiffHP;
    Int32 DiffMP;
    Int32 DiffSP; // SP is saved as the CURRENT value (it starts empty), unlike HP/MP which save the deficit
    Int32 DiffBP;
    Int32 DP;
};

struct _RTCharacterSkill {
    UInt8 Rank;
    UInt16 Level;
    UInt64 Exp;
    UInt16 Point;
};

struct _RTCharacterPosition {
    // TODO: Add DungeonID
    UInt8 WorldID;
    UInt16 X;
    UInt16 Y;
};

struct _RTCharacterInfo {
    union _RTCharacterStyle Style;
    struct _RTCharacterLevel Level[RUNTIME_CHARACTER_LEVEL_COUNT];
    struct _RTCharacterHonor Honor;
    struct _RTCharacterAbility Ability;
    struct _RTCharacterSkill Skill;
    struct _RTCharacterResource Resource;
    UInt16 Stat[RUNTIME_CHARACTER_STAT_COUNT];
    UInt64 Currency[RUNTIME_CHARACTER_CURRENCY_COUNT];
    struct _RTCharacterPosition Position;
};

struct _RTCharacterEquipmentInfo {
    UInt32 Count;
    struct _RTItemSlot Slots[RUNTIME_CHARACTER_MAX_EQUIPMENT_COUNT];
};

struct _RTCharacterInventoryInfo {
    UInt32 Count;
    struct _RTItemSlot Slots[RUNTIME_INVENTORY_PAGE_SIZE * RUNTIME_INVENTORY_PAGE_COUNT];
};

struct _RTCharacterRecoveryInfo {
    UInt32 Count;
    UInt64 Prices[RUNTIME_CHARACTER_MAX_RECOVERY_SLOT_COUNT];
    struct _RTItemSlot Slots[RUNTIME_CHARACTER_MAX_RECOVERY_SLOT_COUNT];
};

// BM3: last A/B hits of the combo and the synergies waiting for the Fatal (WorldSvr/Bm3Synergy.h)
struct _RTBm3ComboState {
    Int32 Hits[4];
    Int32 HitCount;
    Timestamp LastHitTimestamp;
    Int32 Queued[3];
    Int32 QueuedCount;
};

/* Configuracao de Combo do Modo Batalha 3 (C2S 3155, EP42): 3 combinacoes de 4 golpes (1 = A, 2 = B) com ligado/desligado,
   Repeticao Automatica e especialidade. Persistida em character_bm3_combo (WorldSvr/Bm3ComboConfig.c). */
struct _RTBm3ComboConfig {
    UInt32 Technique;
    UInt8 AutoRepeat;
    UInt8 Rows[3][4];
    UInt8 RowOn[3];
    UInt8 Specialty;
    Bool Loaded;
};

struct _RTCharacterSkillSlotInfo {
    UInt32 Count;
    struct _RTSkillSlot Skills[RUNTIME_CHARACTER_MAX_SKILL_SLOT_COUNT];
};

struct _RTCharacterQuickSlotInfo {
    UInt32 Count;
    struct _RTQuickSlot QuickSlots[RUNTIME_CHARACTER_MAX_QUICK_SLOT_COUNT];
};

struct _RTCharacterQuestSlotInfo {
    UInt32 Count;
    struct _RTQuestSlot QuestSlot[RUNTIME_CHARACTER_MAX_QUEST_SLOT_COUNT];
};

struct _RTCharacterQuestFlagInfo {
    UInt8 Flags[RUNTIME_CHARACTER_MAX_QUEST_FLAG_COUNT];
};

struct _RTCharacterEssenceAbilityInfo {
    Int32 Count;
    Int32 MaxCount;
    struct _RTEssenceAbilitySlot Slots[RUNTIME_CHARACTER_MAX_ESSENCE_ABILITY_SLOT_COUNT];
};

#define RUNTIME_CHARACTER_BP_MAX                  10000
#define RUNTIME_CHARACTER_BP_RECOVERY_INTERVAL_MS 4000
#define RUNTIME_CHARACTER_BP_RECOVERY_AMOUNT      1
#define RUNTIME_LEGACY_TICKET_MAX_SLOTS           10
#define RUNTIME_LEGACY_TICKET_RUNS_PER_RELIC      10

struct _RTLegacyTicketSlot {
    Int32 SlotIndex;
    Int32 Grade;
    UInt8 Received;
};
_Static_assert(sizeof(struct _RTLegacyTicketSlot) == 9, "LegacyTicket reward slot wire size");

struct _RTCharacterLegacyTicketState {
    UInt64 NextResetAt;
    UInt32 CurrentPoints;
    UInt32 CurrentRunCount;
    UInt32 RewardSlotCount;
    struct _RTLegacyTicketSlot Slots[RUNTIME_LEGACY_TICKET_MAX_SLOTS];
    Int32 PendingDungeonID;
    UInt32 PendingPoints;
    Bool Loaded;
    Timestamp ClaimCooldownUntil;
    Timestamp ReceiveCooldownUntil;
};

enum {
    RUNTIME_CHARACTER_GM_FLAG_INVISIBLE = 1 << 0,
    RUNTIME_CHARACTER_GM_FLAG_GOD       = 1 << 1,
    RUNTIME_CHARACTER_GM_FLAG_WALL      = 1 << 2,
};

#define RUNTIME_CHARACTER_MAX_GEM_POINTS 10

struct _RTGemPoint {
    Int32 Key;       /* x | y << 8 | mapa << 16 */
    UInt32 ClientEnd; /* RTItemDuration */
    Timestamp ExpiredAt;
};
typedef struct _RTGemPoint RTGemPoint;

struct _RTCharacter {
    RTEntity ID;
    UInt32 CharacterIndex;
    UInt8 Nation;        /* Character nation from the account database. */
    UInt32 ClientVersion; /* Runtime only; never part of the persisted RTCharacterInfo. */
    UInt32 PartyID;       /* Runtime only; never part of the persisted RTCharacterInfo. */
    UInt32 GuildID;       /* Runtime only; loaded from guild_members. */
    Char GuildName[21];
    Bool IsGuildRepresentative;
    UInt32 GuildRepresentativeCharIndex;
    Timestamp NextBPRecoveryTimestamp;
    Int64 LastBPSavedEpoch;
    Int64 GuildTreasureBPRevision;
    Int32 LastBPSavedValue;
    UInt64 GuildTreasurePendingKey;
    Char GuildTreasurePendingCompletionID[37];
    Int32 GuildTreasurePendingDungeonID;
    UInt32 GuildTreasurePendingBPUse;
    UInt32 GuildTreasurePendingGoldBoxPoint;
    Timestamp GuildTreasureCreateCooldownUntil;
    struct _RTCharacterLegacyTicketState LegacyTicket;
    Int32 DungeonEntryItemSlotIndex; /* Runtime only; paid on the first successful dungeon start. */
    UInt64 DungeonEntryItemSerial;
    UInt64 DungeonEntryItemOptions;
    UInt32 DungeonEntryItemDurationSerial;
    Int32 DungeonBoostRequest; /* Runtime only; step chosen in the last ENTER_DUNGEON_GATE, used by the next instance. */
    Bool DungeonDiceAvailable; /* Runtime only; one SP dice roll per completed dungeon. */
    Bool TestBotGM; /* Runtime only; [TestBot] account: no damage taken, dungeon entry requirements skipped. */
    Bool IsWarBot; /* Runtime only; bot da Tierra Gloriosa (WorldSvr/NationWarBots.c): vida e defesa fixas, sem conexao nem banco. */
    Bool DungeonTelemetryEnabled; /* Runtime only; explicit account allowlist for private dungeon test telemetry. */
    Int32 DungeonHoldKey; /* id do personagem no banco: acha a instancia guardada para ele (RTRuntimeFindHeldDungeon) */
    UInt8 GMFlags; /* Runtime only; bit 0 = /invisible, bit 1 = /god (requires Nation == 3). */
    Bool GMDungeonVisitor; /* Runtime only; GM entered another player's dungeon instance via /tp. */
    Bool IntraDungeonWarp; /* Runtime only; true during despawn/spawn inside the same dungeon instance so mercenaries persist. */
    UInt32 WardrobeVisualIDs[7]; /* Account-owned appearances restored from wardrobe tables. */
    UInt32 PremiumServiceType;
    UInt32 PremiumExpPercent;
    UInt32 PremiumSkillExpPercent;
    Bool PremiumGPS;
    Timestamp PremiumExpiredAt;
    UInt32 PremiumDropRatePercent;
    UInt32 PremiumWarExpPercent;
    UInt32 NationRewardPercent; /* Recompensa da Nacao (WorldSvr/NationReward.c): EXP, EXP Tecnica e drop; o AXP sai do EXP. Nao gravado. */
    UInt32 PremiumAXPPercent;
    UInt32 PremiumForceWingExpPercent;
    UInt32 PremiumInventoryTabs;
    UInt32 PremiumWarehouseTabs;
    Bool PremiumRemoteWarehouse;
    Bool PremiumRemoteShop;
    UInt32 PremiumAgentShopSlots;
    UInt32 PremiumAgentShopQuantity;
    UInt32 PremiumRequestAmitySlots;
    UInt32 PremiumDungeonPlayTimeSeconds;
    /* Buff Platinum (WorldSvr/PlatinumBuff.c) */
    Int32 PlatinumBuffGrade; /* grau pago (2 a 6), 0 = nenhum */
    Timestamp PlatinumBuffExpiredAt; /* fim do grau pago */
    Int32 PlatinumBuffSkillID; /* tecnica que soma os bonus (581-586), 0 = sem buff */
    Timestamp GemGPSExpiredAt; /* fim do Teletransporte Ilimitado comprado com Gems (WorldSvr/GemServices.c), 0 = nao tem */
    Int32 GemPointCount; /* Pontos de Teletransporte registrados com Gems */
    RTGemPoint GemPoints[RUNTIME_CHARACTER_MAX_GEM_POINTS];
    /* Ressurreicao; not persisted */
    Bool DeathBuffsEnded; /* reviveu sem manter os buffs: o proximo ciclo apaga e avisa o cliente */
    Bool RevivedInPlace; /* reviveu no lugar e o cliente ainda nao levantou (WorldSvr/OnWarp.c) */
    Bool ReviveBroadcastPending; /* quem esta em volta ainda nao viu a ressurreicao no lugar */
    UInt32 BlessingBeadCount;
    RTActiveBlessingBead BlessingBeads[RUNTIME_CHARACTER_MAX_BLESSING_BEADS];
    UInt32 SyncMask;
    UInt32 SyncPriority;
    Timestamp SyncTimestamp;
    DBSyncState SyncState;
    Timestamp RegenerationTimestamp;
    Bool IsAstralWeaponActive;
    Int32 ActiveVehicleSkill; // 420 Moto Astral ou 452 Prancha Astral montada (WorldSvr/VehicleMode.h), 0 = a pe; not persisted
    UInt64 PotionItemOptions; // opcoes que sobram na pilha da pocao em uso (S2C 287 tipo 1/2, +16); not persisted
    Timestamp BattleModeTimestamp; // start of the active Battle Mode (WorldSvr/BattleMode.h), 0 = none; not persisted
    struct _RTBm3ComboState Bm3Combo; // BM3 combo and queued synergies (WorldSvr/Bm3Synergy.h); not persisted
    struct _RTBm3ComboConfig Bm3Config; // combinacoes salvas pelo jogador (C2S 3155); aplicadas no Fatal
    Timestamp ComboLastActionTimestamp; // Tecnica Combo active since/last hit (WorldSvr/ComboMode.h), 0 = off; not persisted
    Int32 CombatDashTolerance; // one combat request may land this far after a dash skill (RTCharacterApplyCombatDash); not persisted
    RTEntity LastMobAttackerForMercenary; /* last mob that attacked this character; defensive mercenary assist only */
    Timestamp LastMobAttackForMercenaryAt; /* monotonic; not persisted */
    Bool IsSocialActionActive; /* /dance, /sit: SP recovers every RUNTIME_CHARACTER_SOCIAL_SP_INTERVAL while true */
    Timestamp SocialActionSPTimestamp;
    /* So sobem, em qualquer mapa; a Missao de Guerra usa a diferenca desde a ultima leitura (WorldSvr/NationWarRoster.c). Nao gravado. */
    struct {
        Int64 DamageDealt;
        Int64 DamageTaken;
        Int64 Craft;
        Int64 AttackBonus; /* destruir e capturar, ja na escala dos pontos */
        Int32 Deaths;
        Int32 Kills; /* personagens inimigos, bots tambem (WorldSvr/NationWarCombat.c) */
        Int64 Healed; /* vida que as tecnicas de cura dele devolveram de verdade, a ele ou a aliados (WorldSvr/OnSkillToTarget.c) */
    } WarCounters;

//    Int32 Index;
//    Timestamp CreationDate;
//    Char Name[RUNTIME_CHARACTER_MAX_NAME_LENGTH + 1];
    struct _RTCharacterInfo Info;
    struct _RTCharacterEquipmentInfo EquipmentInfo;
    struct _RTCharacterInventoryInfo InventoryInfo;
    struct _RTCharacterSkillSlotInfo SkillSlotInfo;
    struct _RTCharacterQuickSlotInfo QuickSlotInfo;
    struct _RTCharacterQuestSlotInfo QuestSlotInfo;
    struct _RTCharacterQuestFlagInfo QuestFlagInfo;
    
    //GAME_DATA_CHARACTER_ACHIEVEMENT AchievementData;
    struct _RTCharacterEssenceAbilityInfo EssenceAbilityInfo;
    struct _RTCharacterOverlordInfo OverlordData;
    struct _RTCharacterForceWingInfo ForceWingInfo;
    struct _RTCharacterMythInfo MythInfo;
    struct _RTCharacterMeritInfo MeritInfo;
    struct _RTCharacterSoulAbilityInfo SoulAbilityInfo; /* Habilidade da Alma: Essencia, Combinado e Karma (WorldSvr/AbilityState.c) */
    struct _RTCharacterHonorMedalInfo HonorMedalInfo; /* Medalha de Honra (WorldSvr/HonorMedalState.c) */
    struct _RTStellarLinkInfo StellarLinkInfo; /* persisted by WorldSvr/StellarState.c, not the legacy character blob */
    struct _RTStellarForceInfo StellarForceInfo; /* persisted by WorldSvr/StellarState.c (character_stellar_force) */
    struct _RTMercenaryInfo MercenaryInfo;
    struct _RTMercenaryActiveInfo MercenaryActive; /* invocation lifetime only; never serialized as a native struct */
    struct _RTMercenaryReceivedInfo MercenaryReceived; /* buffs de grupo vindos do mercenario de outro membro; so em memoria */
    /* Colecao: forcas ja somadas pelo WorldSvr/Collection.c (completude 30/60/100% de cada colecao); aplicadas nos atributos */
    Int32 CollectionForceCount;
    struct { Int32 ForceID; Int32 Value; } CollectionForces[RUNTIME_CHARACTER_MAX_COLLECTION_FORCES];
    /* Titulos (WorldSvr/Achievement.c): equipados e a soma dos bonus que valem; not persisted */
    UInt16 TitleSlots[RUNTIME_CHARACTER_TITLE_SLOT_COUNT];
    Int32 TitleForceCount;
    struct { Int32 ForceID; Int32 Value; } TitleForces[RUNTIME_CHARACTER_MAX_TITLE_FORCES];
    Int32 EventPassEffectSkillID; /* tecnica passiva ativa do Passe (701-703, WorldSvr/EventPass.c), 0 = nenhuma; not persisted */
    struct _RTCharacterAwakenedAuraInfo AwakenedAuraInfo; /* Modo Aura Desperto (WorldSvr/OnAwakenedAura.c) */
    Timestamp AwakenedAuraModeTimestamp; /* not persisted */
    Timestamp AwakenedAuraLastNotifyTimestamp; /* not persisted */
    Timestamp AwakenedAuraLastSaveTimestamp; /* not persisted */
    struct _RTCharacterAnimaMasteryInfo AnimaMasteryInfo; /* Maestria de Anima (WorldSvr/OnAnimaMastery.c) */
    struct _RTAltarInfo AltarInfo; /* Altar Interior; gravado por WorldSvr/AltarState.c (character_altar) */
    struct _RTDispatchInfo DispatchInfo; /* Despacho de pets; gravado por WorldSvr/DispatchState.c (character_dispatch) */
    /*
    GAME_DATA_CHARACTER_BLENDEDABILITY BlendedAbilityData;
    GAME_DATA_CHARACTER_HONORMEDAL HonorMedalData;
    GAME_DATA_CHARACTER_TRANSFORM TransformData;
    GAME_DATA_CHARACTER_TRANSCENDENCE TranscendenceData;
    GAME_DATA_CHARACTER_MERCENARY MercenaryData;
    GAME_DATA_CHARACTER_CRAFT CraftData;
    */

    struct _RTCharacterInventoryInfo TemporaryInventoryInfo;
    struct _RTCharacterRecoveryInfo RecoveryInfo;

    struct _RTMovement Movement;
    struct _RTBattleAttributes Attributes;
    struct _RTBuffList BuffList; // restante guardado na saida (WorldSvr/CharacterTimers.c)
    Int32 SkillComboLevel;
    struct _RTSkillCooldownList SkillCooldowns; // restante guardado na saida (WorldSvr/CharacterTimers.c)
};

#pragma pack(pop)

Void RTCharacterInitialize(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    RTCharacterInfoRef Info,
    RTCharacterEquipmentInfoRef EquipmentInfo,
    RTCharacterInventoryInfoRef InventoryInfo,
    RTCharacterSkillSlotInfoRef SkillSlotInfo,
    RTCharacterQuickSlotInfoRef QuickSlotInfo,
    RTCharacterQuestSlotInfoRef QuestSlotInfo,
    RTCharacterQuestFlagInfoRef QuestFlagInfo
);

Void RTCharacterInitializeAttributes(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
);

Int32 RTCharacterResourceRankBonus(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Bool IsHP
);

Int32 RTCharacterInitializeResourceBase(RTRuntimeRef Runtime, RTCharacterRef Character, Bool IsHP);
/* Soma de um codigo de forca nos bonus do Altar Interior; 0 sem a quest 3666 */
Int32 RTCharacterAltarForce(RTCharacterRef Character, Int32 ForceCode);
Void RTCharacterRefreshEquipmentAttributes(RTRuntimeRef Runtime, RTCharacterRef Character);

// HP restored per regeneration tick (base percentage plus the AUTO_HEAL_HP of buffs)
Int32 RTCharacterRegenerationHP(RTCharacterRef Character);
/* Epic/unique options of an item (ItemEffects.c): fills up to Capacity (code, value) pairs, returns how many. */
Int32 RTItemOptionEffects(Int32 ItemID, Int32 Type, Int32 Grade, UInt64 ItemOptions, Int32* Codes, Int32* Values, Int32 Capacity);
Int32 RTItemOptionRollCount(Int32 ItemID, Int32 Type);
/* Opcoes que o item pode ter: 0 = nenhuma, 1 = equipamento comum (1 epica no byte 0 + opcoes de slot), 3 = item unico, 4 = acessorio */
Int32 RTItemOptionPositions(Int32 ItemID, Int32 Type, Int32 Grade);
/* Efeito do indice (1..15) na tabela do item, 0 = vazio. SlotValues: valor ocupando 1, 2 e 3 slots; LevelValues: valor nos niveis 1..7 */
Int32 RTItemOptionCatalog(Int32 ItemID, Int32 Type, Int32 Grade, Int32 OptionIndex, Int32 SlotValues[3], Int32 LevelValues[7]);

Bool RTCharacterIsAlive(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
);

Bool RTCharacterIsUnmovable(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
);

/* Revive onde morreu com Percent % do HP e do MP. KeepBuffs: mantem os buffs que tinha ao morrer. false = vivo ou no Mandarat. */
Bool RTCharacterReviveInPlace(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Percent, Bool KeepBuffs);

Bool RTCharacterMovementBegin(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 WorldID,
    Int32 PositionBeginX,
    Int32 PositionBeginY,
    Int32 PositionCurrentX,
    Int32 PositionCurrentY,
    Int32 PositionEndX,
    Int32 PositionEndY
);

Bool RTCharacterMovementChange(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 WorldID,
    Int32 PositionBeginX,
    Int32 PositionBeginY,
    Int32 PositionCurrentX,
    Int32 PositionCurrentY,
    Int32 PositionEndX,
    Int32 PositionEndY
);

/* Dash skill (movemethod > 0, e.g. Carga): moves the caster to X/Y within Reach (+1) and lets the next combat request land up to
 * Reach + 2 tiles away once (also when the target is out of reach: the client dashes along the way). False when the caster was
 * not moved (out of reach or blocked). */
Bool RTCharacterApplyCombatDash(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 TargetX, Int32 TargetY,
    Int32 LandingX, Int32 LandingY, Int32 Reach);

Bool RTCharacterPrepareCombatPosition(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 X, Int32 Y);
/* Ressincronia: aceita a posicao do cliente se o caminho desde a do servidor estiver livre (parede, portao fechado, saida da
 * Arena do Caos) e a ate RUNTIME_MOVEMENT_RESYNC_MAX_DISTANCE. Uma atualizacao recusada (moto mais rapida que a estimativa,
 * 22/11) deixava o servidor preso no fim do ultimo trecho e todo golpe virava "Miss" ao lado do mob (B4F, 50 casas de diferenca). */
#define RUNTIME_MOVEMENT_RESYNC_MAX_DISTANCE 64
Bool RTCharacterResyncPosition(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 X, Int32 Y);

Bool RTCharacterMovementEnd(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PositionX,
    Int32 PositionY
);

Bool RTCharacterMovementChangeWaypoints(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PositionCurrentX,
    Int32 PositionCurrentY,
    Int32 PositionNextX,
    Int32 PositionNextY
);

Bool RTCharacterMovementChangePosition(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PositionCurrentX,
    Int32 PositionCurrentY
);

/* Baus do Orbe do Dragao (dungeon 4352, uma missao por mascara). O cliente descarta a missao ao sair da dungeon e pede de novo:
   o servidor reinicia o slot que sobrou, nao grava a flag de concluida e descarta a sobra no mundo aberto. */
static inline Bool RTQuestIsDungeonTreasure(Int32 QuestIndex) {
    return QuestIndex == 3648 || QuestIndex == 3649;
}

Bool RTCharacterQuestBegin(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 QuestIndex,
    Int32 SlotIndex
);

Bool RTCharacterQuestClear(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 QuestIndex,
    Int32 SlotIndex,
    Int32 ItemIndex,
    Int32 InventorySlotIndex,
    Int32 SkillSlotIndex,
    UInt64* ResultExp,
    UInt32* ResultSkillExp
);

Bool RTCharacterQuestCancel(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 QuestIndex,
    Int32 SlotIndex
);

Bool RTCharacterQuestAction(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 QuestIndex,
    Int32 NpcSetIndex,
    Int32 SlotIndex,
    Int32 ActionIndex,
    Int32 ActionSlotIndex
);

Void RTCharacterQuestFlagClear(
    RTCharacterRef Character,
    Int32 QuestIndex
);

Void RTCharacterQuestFlagSet(
    RTCharacterRef Character,
    Int32 QuestIndex
);

Bool RTCharacterQuestFlagIsSet(
    RTCharacterRef Character,
    Int32 QuestIndex
);

Bool RTCharacterIncrementQuestMobCounter(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt32 MobSpeciesID
);

Bool RTCharacterIncrementQuestItemCounter(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    RTItem Item,
    UInt64 ItemOptions
);

Bool RTCharacterIncrementQuestItemCounterEx(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    RTItem Item,
    UInt64 ItemOptions,
    UInt16* OutQuestIndex,
    UInt8* OutCurrentCount,
    UInt8* OutGoalCount
);

Bool RTCharacterIncrementQuestDungeonCounter(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 DungeonID
);

Bool RTCharacterHasQuestItemCounter(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    RTItem Item,
    UInt64 ItemOptions
);

Bool RTCharacterHasQuestDungeon(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 DungeonID
);

RTSkillSlotRef RTCharacterAddSkillSlot(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 SkillID,
    Int32 Level,
    Int32 SlotIndex
);

RTSkillSlotRef RTCharacterGetSkillSlotByIndex(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 SlotIndex
);

RTSkillSlotRef RTCharacterGetSkillSlotBySkillID(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 SkillID
);

Int32 RTCharacterFindNextFreeSkillSlotIndex(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
);

Void RTCharacterRemoveSkillSlot(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 SkillID,
    Int32 SlotIndex
);

Bool RTCharacterAddQuickSlot(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 SkillIndex,
    Int32 SlotIndex
);

RTQuickSlotRef RTCharacterGetQuickSlotByIndex(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 SlotIndex
);

Bool RTCharacterSwapQuickSlot(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 SourceSlotIndex,
    Int32 TargetSlotIndex
);

Bool RTCharacterRemoveQuickSlot(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 SlotIndex
);

Int32 RTCharacterCalculateRequiredMP(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 CoefficientA,
    Int32 CoefficientB,
    Int32 SkillLevel
);

/* Tecnicas que o personagem ganha ao passar do grau da classe em RankData */
Void RTCharacterGrantRankSkills(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    RTBattleStyleRankDataRef RankData
);

Bool RTCharacterBattleRankUp(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
);

Void RTCharacterAddCurrency(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 CurrencyType,
    UInt64 Amount
);

Bool RTCharacterAddCombatWingExp(RTRuntimeRef Runtime, RTCharacterRef Character, UInt64 SkillExpHundredths, Timestamp Now);
UInt16 RTCharacterGetOverlordEarnedPoints(RTRuntimeRef Runtime, UInt8 Level);
Bool RTCharacterLearnOverlordMastery(RTRuntimeRef Runtime, RTCharacterRef Character, UInt8 MasteryIndex);
Bool RTCharacterResetOverlordMastery(RTRuntimeRef Runtime, RTCharacterRef Character);
Void RTCharacterApplyOverlordMasteryAttributes(RTRuntimeRef Runtime, RTCharacterRef Character);

/* Habilidade da Alma (RuntimeLib/Ability.c). Os pedidos devolvem o AP cobrado (o cliente desconta o mesmo valor sozinho) e o ID. */
Void RTCharacterApplySoulAbilityAttributes(RTRuntimeRef Runtime, RTCharacterRef Character);
Bool RTCharacterSoulAbilityLearn(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Type, UInt16 InventorySlotIndex,
    UInt16 MaterialCount, UInt16* MaterialSlots, Int32* OutAbilityID, Int32* OutAP, const char** OutReason);
Bool RTCharacterSoulAbilityUpgrade(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Type, UInt32 AbilityID,
    UInt16 MaterialCount, UInt16* MaterialSlots, Int32* OutAP, const char** OutReason);
Bool RTCharacterSoulAbilityRemove(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Type, UInt32 AbilityID);
Bool RTCharacterCanStartMyth(RTRuntimeRef Runtime, RTCharacterRef Character);
Void RTCharacterAddExp(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt64 Exp
);

Bool RTCharacterHasBlessingBeadGPS(RTCharacterRef Character, Timestamp Now);

UInt32 RTCharacterGetBlessingBeadBonus(
    RTCharacterRef Character,
    UInt16 EffectType,
    Timestamp Now
);

Int32 RTCharacterAddSkillExp(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt32 SkillExp
);

Void RTCharacterAddHonorPoint(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int64 HonorPoint
);

// OXP direto; false quando o Overlord ainda nao esta liberado
Bool RTCharacterAddOverlordExp(RTRuntimeRef Runtime, RTCharacterRef Character, UInt64 Exp);

Void RTCharacterAddAbilityExp(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt32 Exp
);

/* Taxa (%) do EXP de monstro que vira AXP pelo nivel (0 abaixo de 120) */
Int32 RTCharacterAbilityExpRate(Int32 Level);

/* AXP que o EXP de combate (monstros) vale para o personagem, com os bonus dele; so calcula */
UInt64 RTCharacterMobAbilityExp(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt64 Exp
);

Bool RTCharacterAddStats(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32* Stats
);

// Values of the NFY_CHARACTER_DATA (S2C 287) type; official EP42 captures use 3 (HP) and 4 (MP)
enum {
    RUNTIME_CHARACTER_DATA_TYPE_OVERLORD_LEVEL = 22,
    RUNTIME_CHARACTER_DATA_TYPE_HP_POTION = 1,
    RUNTIME_CHARACTER_DATA_TYPE_MP_POTION = 2,
    RUNTIME_CHARACTER_DATA_TYPE_HP = 3,
    RUNTIME_CHARACTER_DATA_TYPE_MP = 4,
    RUNTIME_CHARACTER_DATA_TYPE_SP = 5,
    RUNTIME_CHARACTER_DATA_TYPE_SP_INCREASE = 6, /* official EP42 capture: SP gained while dancing, value = new SP */
    RUNTIME_CHARACTER_DATA_TYPE_SP_COMBO = 7, /* official EP42 capture 20261107-160100: SP after the Tecnica Combo cost */
    RUNTIME_CHARACTER_DATA_TYPE_EXP = 8,
    RUNTIME_CHARACTER_DATA_TYPE_SP_CONSUMED = 11, /* official EP42 capture 20261107-023431: end of Aura mode, value = new SP */
    RUNTIME_CHARACTER_DATA_TYPE_BP = 24,          /* EP42 Guild Representative Battle Points set/spend (0x1406121cd) */
    RUNTIME_CHARACTER_DATA_TYPE_BP_RECOVERY = 25, /* EP42 Guild Representative Battle Points natural/potion gain (0x1406123da) */
    RUNTIME_CHARACTER_DATA_TYPE_AWAKENED_AURA_POINT = 26, /* EP42 Awakened Aura available points (0x140612713) */
    RUNTIME_CHARACTER_DATA_TYPE_AWAKENED_AURA_TIME = 27,  /* EP42 Awakened Aura accumulated seconds (0x1406126ff) */
};

/* Official EP42 capture (30/10/2026): dancing/sitting raises SP in steps every 3 s */
#define RUNTIME_CHARACTER_SOCIAL_SP_INTERVAL 3000

Void RTCharacterStartSocialAction(RTRuntimeRef Runtime, RTCharacterRef Character, Timestamp CurrentTimestamp);
Void RTCharacterStopSocialAction(RTCharacterRef Character);
Int32 RTCharacterSocialSPRegen(Int32 CurrentSP);

// HP and MP changes keep DiffHP/DiffMP (what gets saved) and notify the client
Void RTCharacterAddHP(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 HP,
    Bool IsPotion
);

Void RTCharacterAddMP(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 MP,
    Bool IsPotion
);

Void RTCharacterNotifyData(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 Type
);

// Natural HP/MP recovery, one step every RUNTIME_CHARACTER_REGENERATION_INTERVAL
Void RTCharacterUpdateRegeneration(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Timestamp CurrentTimestamp
);

Int32 RTCharacterSPLimitForRank(Int32 BattleRank);

Void RTCharacterAddSP(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 SP
);

Void RTCharacterAddSPPotion(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 SP
);

Void RTCharacterSetBP(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 NewBP,
    Bool IsRecovery,
    Bool Notify
);

Void RTCharacterAddBP(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 DeltaBP,
    Bool IsRecovery
);

Bool RTCharacterChangeSkillLevel(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 SkillID,
    Int32 SlotIndex,
    Int32 CurrentSkillLevel,
    Int32 TargetSkillLevel
);

Void RTCharacterApplyDamage(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    RTEntity Source,
    Int32 Damage
);

static inline Bool RTCharacterIsGM(RTCharacterRef Character) {
    return Character && Character->Nation == 3;
}

static inline Bool RTCharacterIsGMInvisible(RTCharacterRef Character) {
    return RTCharacterIsGM(Character) && (Character->GMFlags & RUNTIME_CHARACTER_GM_FLAG_INVISIBLE) != 0;
}

static inline Bool RTCharacterIsGMGod(RTCharacterRef Character) {
    return RTCharacterIsGM(Character) && (Character->GMFlags & RUNTIME_CHARACTER_GM_FLAG_GOD) != 0;
}

static inline Bool RTCharacterIsGMWall(RTCharacterRef Character) {
    return RTCharacterIsGM(Character) && (Character->GMFlags & RUNTIME_CHARACTER_GM_FLAG_WALL) != 0;
}

Int32 RTCharacterPurgeDebuffs(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32* OutRemovedSkillIDs,
    Int32 MaxRemoved
);

Void RTCharacterDropMobAggro(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
);

EXTERN_C_END
