
#include "Constants.h"
#include "GameProtocol.h"

#ifndef CLIENT_PROTOCOL_ENUM
#define CLIENT_PROTOCOL_ENUM(...)
#endif

#ifndef CLIENT_PROTOCOL_STRUCT
#define CLIENT_PROTOCOL_STRUCT(__NAME__, __BODY__)
#endif

#ifndef CLIENT_PROTOCOL
#define CLIENT_PROTOCOL(__NAMESPACE__, __NAME__, __COMMAND__, __VERSION__, __BODY__)
#endif

CLIENT_PROTOCOL_STRUCT(S2C_POSITION,
    UInt16 X;
    UInt16 Y;
)

/* EP42 sender 0x140245668 / 0x14024554C; variable payload parsed with bounds
 * by StellarProtocol.h rather than casting count-controlled arrays. */
CLIENT_PROTOCOL(C2S, STELLAR_LINK_IMPRINT, 2936, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, STELLAR_LINK_TRANSFORM, 2937, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
/* Link Estelar automatico (StellarAuto.c). Pacote proprio deste servidor, enviado pela janela Auto da CabalBypass.dll
 * (dll/stellarauto.c no projeto CabalLauncher: os dois lados precisam ter o mesmo layout). O cliente oficial nao usa o 4000. */
CLIENT_PROTOCOL_ENUM(
    STELLAR_AUTO_ACTION_ARM = 1,
    STELLAR_AUTO_ACTION_STOP = 2
)
CLIENT_PROTOCOL_ENUM(
    STELLAR_AUTO_STATE_RUNNING = 1,
    STELLAR_AUTO_STATE_FOUND = 2,
    STELLAR_AUTO_STATE_STOPPED = 3,
    STELLAR_AUTO_STATE_REFUSED = 4
)
CLIENT_PROTOCOL(C2S, STELLAR_AUTO, 4000, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Action;
    UInt8 MinGrade;
    UInt8 ForceCount;
    UInt32 ForceIDs[3];
    UInt32 Budget;
)
CLIENT_PROTOCOL(S2C, STELLAR_AUTO, 4000, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 State;
    UInt8 Grade;
    UInt32 ForceID;
    Int32 Value;
    UInt32 Attempts;
    UInt32 Spent;
    Char Text[120];
)
CLIENT_PROTOCOL(C2S, STELLAR_FORCE_CRAFT, 3064, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, STELLAR_FORCE_BUFF_ROLL, 3065, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, STELLAR_FORCE_EQUIP, 3066, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, STELLAR_FORCE_UNEQUIP, 3067, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, STELLAR_FORCE_SWAP, 3068, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, STELLAR_FORCE_PRESET_SWITCH, 3103, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)

/* Despacho de pets: corpo lido com limites em DispatchProtocol.h (docs/despacho/README.md) */
CLIENT_PROTOCOL(C2S, DISPATCH_REFRESH, 3070, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, DISPATCH_SEND, 3071, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, DISPATCH_CANCEL, 3072, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, DISPATCH_COLLECT, 3073, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, DISPATCH_RESEARCH_START, 3075, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, DISPATCH_RESEARCH_CANCEL, 3076, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, DISPATCH_RESEARCH_COMPLETE, 3078, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, DISPATCH_SUPPORT_ADD, 3080, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, DISPATCH_SUPPORT_REMOVE, 3081, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, DISPATCH_BUFF_BUY, 3083, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, DISPATCH_BUFF_AUTO_RENEW, 3085, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, DISPATCH_BUFF_POTION, 3086, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, DISPATCH_SHOP_LIST, 3098, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, DISPATCH_SHOP_BUY, 3099, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)

/* Altar Interior: corpo lido com limites em AltarProtocol.h (docs/altar/README.md) */
CLIENT_PROTOCOL(C2S, ALTAR_LEVEL_UP, 3090, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, ALTAR_INSERT_ORB, 3091, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, ALTAR_SUMMON, 3092, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, ALTAR_SET_MAIN_PILGRIM, 3093, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, ALTAR_GIVE_GIFT, 3095, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(C2S, ALTAR_REGISTER_MATERIAL, 3097, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)

/* Missao de Temporada (SeasonMission.h): o cliente pede as definicoes e o progresso de cada temporada recebida no S2C 3126 */
CLIENT_PROTOCOL(C2S, SEASON_MISSION_DEFINITIONS, 3120, 0000,
    C2S_DATA_SIGNATURE;
    Int32 Key;
    Int32 SeasonID;
)
CLIENT_PROTOCOL(C2S, SEASON_MISSION_PROGRESS, 3121, 0000,
    C2S_DATA_SIGNATURE;
    Int32 Key;
    Int32 SeasonID;
)
CLIENT_PROTOCOL(C2S, SEASON_MISSION_CLAIM_MISSIONS, 3123, 0000,
    C2S_DATA_SIGNATURE;
    Int32 Count;
    UInt8 Entries[0];
)
CLIENT_PROTOCOL(C2S, SEASON_MISSION_CLAIM_SEASON, 3124, 0000,
    C2S_DATA_SIGNATURE;
    Int32 Count;
    UInt8 Entries[0];
)

CLIENT_PROTOCOL(C2S, MERCENARY_REGISTER, 2142, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 InventorySlotIndex;
)
CLIENT_PROTOCOL(C2S, MERCENARY_SUMMON, 2143, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 MercenaryID;
    UInt16 InventorySlotIndex;
)
CLIENT_PROTOCOL(C2S, MERCENARY_DISMISS, 2145, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 MercenaryID;
)
// Buff ativo de grupo (emissor 0x1408999C0: so o cabecalho, 10 bytes); resposta S2C 2148 {u32 result}
CLIENT_PROTOCOL(C2S, MERCENARY_ACTIVE_BUFF, 2148, 0000,
    C2S_DATA_SIGNATURE;
)
// Desligar mercenario de Transcendencia em carta (emissor 0x140899F1C): {u32 mercenario, u16 slot livre}; resposta S2C 2777 40 B
CLIENT_PROTOCOL(C2S, MERCENARY_UNBIND, 2777, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 MercenaryID;
    UInt16 InventorySlotIndex;
)
// Refil do Tempo de Calabouco pago em Alz (emissor 0x14089E2D0, 15 bytes). Resposta (0x14089D4E0): 1 = comprado, 0 = recusado
CLIENT_PROTOCOL(C2S, DUNGEON_TIME_CHARGE, 2779, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 DungeonID;
    UInt8 ChargeIndex;
)
CLIENT_PROTOCOL(S2C, DUNGEON_TIME_CHARGE, 2779, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)
// Selar (com o kit tipo 166) ou romper o selo (sem material) da carta: {u32 slot da carta, u32 slot do kit ou 0}; S2C 2778 18 B
CLIENT_PROTOCOL(C2S, MERCENARY_SEAL, 2778, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 CardSlotIndex;
    UInt32 KitSlotIndex;
)
CLIENT_PROTOCOL(C2S, MERCENARY_CRAFT, 2750, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Data[0];
)
CLIENT_PROTOCOL(C2S, MERCENARY_RANK_UP, 2751, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Data[0];
)
CLIENT_PROTOCOL(C2S, MERCENARY_LEVEL_UP, 2752, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Data[0];
)

CLIENT_PROTOCOL(C2S, COSTUME_WAREHOUSE_LIST, 3019, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(C2S, COSTUME_WAREHOUSE_SHOPPING, 3020, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Data[0];
)

CLIENT_PROTOCOL(S2C, NFY_FORCE_WING_EXP, 2791, X596,
    S2C_DATA_SIGNATURE;
    UInt64 ForceWingExp;
)
CLIENT_PROTOCOL(S2C, COSTUME_WAREHOUSE_SHOPPING, 3020, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
)

CLIENT_PROTOCOL(C2S, COSTUME_WAREHOUSE_NAME_LIST, 3046, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, COSTUME_WAREHOUSE_NAME_LIST, 3046, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Count;
)

CLIENT_PROTOCOL(C2S, COSTUME_WAREHOUSE_APPLY, 3018, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 PresetIndex;
    UInt32 ItemIDs[7];
    UInt8 Mode;
)

CLIENT_PROTOCOL(S2C, COSTUME_WAREHOUSE_APPLY, 3018, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
)

CLIENT_PROTOCOL(C2S, COSTUME_WAREHOUSE_PURCHASE, 3021, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Data[0];
)

CLIENT_PROTOCOL(S2C, COSTUME_WAREHOUSE_PURCHASE, 3021, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
)

// EP35: preflight permission only; the client requests the actual transition next.
CLIENT_PROTOCOL(C2S, REQUEST_CHARACTER_SELECTION, 985, X596,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, REQUEST_CHARACTER_SELECTION, 985, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
)

// EP35 Select Character, sent 5 seconds after 2559; receiver 0x14068a6a4 reads no payload.
CLIENT_PROTOCOL(C2S, RETURN_TO_CHARACTER_SELECTION, 141, X596,
    C2S_DATA_SIGNATURE;
    UInt8 Unknown1[12];
)

CLIENT_PROTOCOL(S2C, RETURN_TO_CHARACTER_SELECTION, 141, X596,
    S2C_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(C2S, LEAVE_WORLD, 143, X596,
    C2S_DATA_SIGNATURE;
    // breaklee (github.com/notestsoft/breaklee, MIT) reads these 4 bytes as the reason the server
    // echoes in the answer; EP42 values still to be confirmed in the log
    UInt8 Reason;
    UInt8 UnknownIndex;
    UInt8 WorldIndex;
    UInt8 Logout;
)

CLIENT_PROTOCOL(S2C, LEAVE_WORLD, 143, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt8 Reason;
)

CLIENT_PROTOCOL(C2S, GET_CHARACTERS, 133, X596,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, GET_CHARACTERS, 133, X596,
    S2C_DATA_SIGNATURE;
    UInt8 IsSubpasswordSet;
    UInt8 Unknown1[12];
    UInt8 Unknown2;
    UInt32 CharacterSlotID;
    UInt64 CharacterSlotOrder;
    UInt32 Unknown3;
    UInt32 Unknown4;
    UInt32 Unknown5;
    GAME_DATA_CHARACTER_INDEX Characters[MAX_CHARACTER_COUNT];
)

CLIENT_PROTOCOL(C2S, CREATE_CHARACTER, 134, X596,
    C2S_DATA_SIGNATURE;
    UInt32 Style;
    UInt8 EnterBeginnerGuild;
    UInt8 Unknown;
    UInt8 SlotIndex;
    UInt8 NameLength;
    Char Name[];
)

CLIENT_PROTOCOL(S2C, CREATE_CHARACTER, 134, X596,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt8 Status;
)

CLIENT_PROTOCOL(C2S, DELETE_CHARACTER, 135, X596,
    C2S_DATA_SIGNATURE;
    UInt32 CharacterIndex;
)

// Layout from the breaklee reference (status 0xA1 = success); not yet seen in an official EP42 capture
CLIENT_PROTOCOL(S2C, DELETE_CHARACTER, 135, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Status;
    UInt32 ForceGem;
)

CLIENT_PROTOCOL(C2S, CONNECT, 140, X596,
    C2S_DATA_SIGNATURE;
    UInt8 ServerID;
    UInt8 ChannelID;
    UInt16 Unknown1;
)

CLIENT_PROTOCOL(S2C, CONNECT, 140, X596,
    S2C_DATA_SIGNATURE;
    UInt32 XorKey;
    UInt32 AuthKey;
    UInt16 ConnectionID;
    UInt16 XorKeyIndex;
    UInt32 Unknown1;
    UInt32 Unknown2;
)

CLIENT_PROTOCOL(C2S, INITIALIZE, 142, X596,
    C2S_DATA_SIGNATURE;
    UInt32 CharacterIndex;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_SECRET_SHOP_INDEX,
    UInt16 SlotIndex;
    UInt32 ShopItemID;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_INITIALIZE_SERVER_ADDRESS,
    Char Host[MAX_HOSTNAME_LENGTH + 1];
    UInt16 Port;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_INITIALIZE_SERVER,
    UInt8 ServerID;
    UInt8 WorldID;
    UInt16 PlayerCount;
    UInt8 Unknown1[18];
    /* +22/+23: nivel minimo e quantos niveis a faixa cobre (o cliente mostra "Lv. min-(min+range)"); +24/+25: rank minimo e faixa.
       +100: warmap_id do War.enc (nome e grupo do canal de Missao de Guerra). Receptor EP42 sub_1405C1864. */
    UInt8 MinLevel;
    UInt8 LevelRange;
    UInt8 MinRank;
    UInt8 RankRange;
    UInt16 MaxPlayerCount;
    S2C_DATA_INITIALIZE_SERVER_ADDRESS Address;
    UInt32 WorldType;
    UInt8 Unknown2;
    UInt8 WarMapID;
    UInt16 Unknown3;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_INITIALIZE_QUEST_INDEX,
    UInt16 QuestIndex;
    UInt16 NpcActionFlags;
    UInt8 Unknown1;
    UInt8 Unknown2;
    UInt8 QuestSlotIndex;
)

CLIENT_PROTOCOL(S2C, INITIALIZE, 142, X596,
    S2C_DATA_SIGNATURE_EXTENDED;
    UInt8 Unknown1[59];
    S2C_DATA_INITIALIZE_SERVER Server;
    RTEntity Entity;
    UInt32 MapID;
    UInt32 UnknownUserID;
    S2C_POSITION Position;
    UInt64 Exp;
    UInt64 Alz;
    UInt64 Wexp;
    Int32 Level;
    UInt32 Unknown4;
    UInt32 STR;
    UInt32 DEX;
    UInt32 INT;
    UInt32 PNT;
    Int32 SkillRank;
    UInt32 Unknown5;
    UInt64 BaseHP;
    UInt64 CurrentHP;
    UInt32 MaxMP;
    UInt32 CurrentMP;
    UInt16 MaxSP;
    UInt16 CurrentSP;
    UInt32 MaxRage;
    UInt32 CurrentRage;
    UInt32 MaxBP;
    UInt32 CurrentBP;
    UInt32 CharacterIndex;
    UInt32 Unknown6;
    UInt8 Unknown7[3];
    UInt8 UnknownSkillRank;
    UInt32 SkillLevel;
    UInt32 SkillExp;
    UInt32 SkillPoint;
    UInt32 Unknown8;
    UInt32 Unknown9;
    UInt64 HonorPoint;
    UInt8 Unknown11[22];
    S2C_DATA_INITIALIZE_SERVER_ADDRESS ChatServerAddress;
    S2C_DATA_INITIALIZE_SERVER_ADDRESS AuctionServerAddress;
    S2C_DATA_INITIALIZE_SERVER_ADDRESS UnknownServerAddress;
    UInt16 Unknown12;
    UInt16 NationMask;
    UInt8 Unknown13[3];
    UInt32 WarpMask;
    UInt32 MapsMask;
    UInt32 CharacterStyle;
    UInt8 CharacterStyleFlags;
    UInt8 Unknown14[285];

    UInt16 EquipmentSlotCount;
    UInt8 Unknown99;
    UInt32 InventorySlotCount;
    UInt16 SkillSlotCount;
    UInt16 QuickSlotCount;
    UInt16 MercenaryCount;
    UInt16 UnknownCount1;
    UInt16 UnknownCount2;
    UInt16 AP;
    UInt32 Axp;
    UInt8 EssenceAbilityCount;
    UInt8 UnknownDailyMissionCount;
    UInt16 BlendedAbilityCount;
    UInt16 PremiumServiceCount;
    UInt16 BlessingBeadCount;
    UInt16 QuestSlotCount;
    struct _RTCharacterQuestFlagInfo QuestFlagInfo;
    struct _RTCharacterQuestFlagInfo DungeonFlagInfo;
    UInt8 Unknown15[4097];
    UInt32 UnknownDailyQuestCount;
    
    struct {
        UInt32 Unknown1;
        UInt32 PetSerial;
        UInt32 Unknown3;
        UInt32 Unknown4;
        UInt64 PetItemKind;
        UInt32 Unknown5;
        UInt16 Unknown6;
        Char PetName[MAX_CHARACTER_NAME_LENGTH + 1];
    } Pet;

    UInt8 Unknown16[206];

    UInt8 EquipmentAppearanceCount;
    UInt16 InventoryAppearanceCount;
    Int32 AllAchievementScore;
    Int32 NormalAchievementScore;
    Int32 QuestAchievementScore;
    Int32 DungeonAchievementScore;
    Int32 ItemsAchievementScore;
    Int32 PvpAchievementScore;
    Int32 WarAchievementScore;
    Int32 HuntingAchievementScore;
    Int32 CraftAchievementScore;
    Int32 CommunityAchievementScore;
    Int32 SharedAchievementScore;
    Int32 SpecialAchievementScore;
    UInt16 DisplayTitle;
    UInt16 EventTitle;
    UInt16 GuildTitle;
    UInt16 WarTitle;
    UInt32 AchievementCount;
    UInt32 TitleCount;
    UInt32 UnknownCount5;
    UInt32 CraftCount;
    UInt8 Unknown199;
    UInt32 CraftEnergy;
    UInt8 Unknown17[6];
    UInt8 SortingOrderMask;
    UInt16 UnknownBasicCraftCount;
    UInt16 BasicCraftExp;
    // UInt16 UnknownBasicCraftExp;
    // UInt8 BasicCraftFlags[256];
    // UInt8 Unknown19[1796];
    UInt8 Unknown19[2072];
    // UInt32 SkillCooldownCount;
    // UInt8 Unknown65[14];
    UInt32 GoldMeritCount;
    UInt32 GoldMeritExp;
    UInt32 GoldMeritPoint;
    UInt8 PlatinumMeritCount;
    UInt32 PlatinumMeritExp;
    UInt32 PlatinumMeritPoint[2];
    UInt8 Unknown21;
    Timestamp CharacterCreationDate;
    UInt8 Unknown22[9];
    UInt32 ExtendedTitleCount;
    UInt64 ForceGem;
    UInt8 Unknown33[10];
    UInt16 OverlordLevel;
    UInt64 OverlordExp;
    UInt16 OverlordPoint;
    UInt8 OverlordMasteryCount;
    UInt32 UnknownMeritMasteryCount;
    // UInt32 HonorMedalCount;
    // UInt32 HonorMedalExp;
    UInt8 Unknown84[4];
    UInt8 UnknownSpecialGiftBoxCount;

    struct _RTForceWingInfo ForceWingInfo;
    UInt8 Unknown26[7];
    UInt32 Unknown2733[13];
    UInt16 CollectionCount;
    UInt16 TransformCount;
    UInt8 Unknown32[7];
    // Timestamp SecretShopResetTime;
    // UInt8 SecretShopRefreshCost;
    UInt8 UnknownSecretShopRefreshCost;
    Timestamp UnknownSecretShopResetTime;
    S2C_DATA_SECRET_SHOP_INDEX SecretShops[MAX_SECRET_SHOP_COUNT];
    UInt8 Unknown44[9];
    UInt32 TranscendencePoint;
    UInt32 TranscendenceCount;
    UInt8 U_UPDATEINV[3134];
    //UInt32 EventPassMissionCount;
    //UInt32 Unknown45;
    UInt8 NameLength;
    Char Name[0];
)

CLIENT_PROTOCOL(C2S, GET_WAREHOUSE, 145, X596,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_GET_WAREHOUSE_SLOT_INDEX,
    RTItem Item;
    UInt64 Unknown1;
    UInt64 ItemOptions;
    UInt16 SlotIndex;
    RTItemDuration ItemDuration;
)

CLIENT_PROTOCOL(S2C, GET_WAREHOUSE, 145, X596,
    S2C_DATA_SIGNATURE;
    UInt16 Count;
    UInt64 Currency;
    S2C_DATA_GET_WAREHOUSE_SLOT_INDEX Slots[0];
)

CLIENT_PROTOCOL(C2S, SET_QUICKSLOT, 146, X596,
    C2S_DATA_SIGNATURE;
    UInt16 QuickSlotIndex;
    UInt16 SkillSlotIndex;
)

CLIENT_PROTOCOL(S2C, SET_QUICKSLOT, 146, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
)

CLIENT_PROTOCOL(C2S, SWAP_QUICKSLOT, 147, X596,
    C2S_DATA_SIGNATURE;
    UInt16 SourceSlotIndex;
    UInt16 TargetSlotIndex;
)

CLIENT_PROTOCOL(S2C, SWAP_QUICKSLOT, 147, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
)

CLIENT_PROTOCOL(C2S, GET_SERVER_TIME, 148, X596,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, GET_SERVER_TIME, 148, X596,
    S2C_DATA_SIGNATURE;
    Timestamp Timestamp;
    Int16 Timezone;
)

CLIENT_PROTOCOL_ENUM(
    S2C_DATA_LOOT_RESULT_SUCCESS = 0x60,
    S2C_DATA_LOOT_RESULT_OWNERSHIP_ERROR,
    S2C_DATA_LOOT_RESULT_UNKNOWN1,
    S2C_DATA_LOOT_RESULT_SLOTINUSE_ERROR,
    S2C_DATA_LOOT_RESULT_ANTIADDICTION_ERROR,
    S2C_DATA_LOOT_RESULT_OUTOFRANGE_ERROR
)

CLIENT_PROTOCOL(C2S, LOOT_INVENTORY_ITEM, 153, X596,
    C2S_DATA_SIGNATURE;
    RTEntity Entity;
    UInt16 UniqueKey;
    UInt64 ItemID;
    UInt16 InventorySlotIndex;
)

CLIENT_PROTOCOL(S2C, LOOT_INVENTORY_ITEM, 153, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt16 InventorySlotIndex;
    UInt32 Unknown1;
)

// EP42 coleta em lote (Fragmento do Caos na Arena 4389 e outros itens da lista do cliente qword_14156C6B8). Emissor 0x1408DA18C:
// u8 Count em +0x0A e Count u64 em +0x0B, cada um {u32 entidade do item no chao, u16 chave, u16 0}. O servidor escolhe o slot.
CLIENT_PROTOCOL_STRUCT(C2S_DATA_LOOT_ITEM_LIST_INDEX,
    RTEntity Entity;
    UInt16 UniqueKey;
    UInt16 Padding;
)

CLIENT_PROTOCOL(C2S, LOOT_ITEM_LIST, 2753, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Count;
    C2S_DATA_LOOT_ITEM_LIST_INDEX Data[0];
)

// Receptor 0x1408D84EC: u32 Result em +6 (so lido com Count 0: 0x61/0x64/0x65/0x6A/0x6B/0x6C viram mensagem), u8 Count em +0x0A e
// registros de 22 bytes em +0x0B; o registro i vai para o pedido i (mesma ordem, Count <= pedidos).
CLIENT_PROTOCOL_STRUCT(S2C_DATA_LOOT_ITEM_LIST_SLOT,
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt16 InventorySlotIndex;
    UInt32 Duration;
)

CLIENT_PROTOCOL(S2C, LOOT_ITEM_LIST, 2753, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt8 Count;
    S2C_DATA_LOOT_ITEM_LIST_SLOT Data[0];
)

CLIENT_PROTOCOL_STRUCT(C2S_DATA_LOOT_CURRENCY_ITEM_INDEX,
    RTEntity Entity;
    UInt16 UniqueKey;
)

CLIENT_PROTOCOL(C2S, LOOT_CURRENCY_ITEM, 154, X596,
    C2S_DATA_SIGNATURE;
    UInt16 Count;
    C2S_DATA_LOOT_CURRENCY_ITEM_INDEX Data[0];
)

CLIENT_PROTOCOL(S2C, LOOT_CURRENCY_ITEM, 154, X596,
    S2C_DATA_SIGNATURE;
    UInt16 Count;
    UInt8 Result;
    UInt64 Currency;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_ITEM_PRICE_INDEX,
    UInt32 SlotIndexItemPrice;
    UInt32 AmountItemPrice;
)

CLIENT_PROTOCOL(C2S, BUY_ITEM, 161, CHECK_OST,
    C2S_DATA_SIGNATURE;
    UInt32 RemoteShopItemIndex;
    UInt8 NpcID;
    UInt16 TabIndex;
    UInt16 SlotIndex;
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt16 SlotIndex2;
    UInt32 Unknown2;
    UInt32 InventoryIndexCount;
    UInt32 ItemPriceCount;
    S2C_DATA_ITEM_PRICE_INDEX ItemPriceTable[522];
    UInt8 Unknown3;
    Int32 InventoryIndex[0];
)

CLIENT_PROTOCOL(S2C, BUY_ITEM, 161, X596,
    S2C_DATA_SIGNATURE;
    UInt32 Unknown1;
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt16 Unknown2;
    UInt16 Unknown3;
    UInt16 Unknown4;
)

CLIENT_PROTOCOL(C2S, SELL_ITEM, 162, X596,
    C2S_DATA_SIGNATURE;
    UInt8 NpcID;
    UInt32 RemoteShopCardSlot;
    UInt32 InventoryIndexCount;
    Int32 InventoryIndex[0];
)

CLIENT_PROTOCOL(S2C, SELL_ITEM, 162, X596,
    S2C_DATA_SIGNATURE;
    UInt64 Currency;
    UInt32 Unknown1;
)

CLIENT_PROTOCOL(C2S, RECOVER_ITEM, 166, X596,
    C2S_DATA_SIGNATURE;
    UInt8 RecoverySlotIndex;
    UInt32 InventorySlotIndex;
)

CLIENT_PROTOCOL(S2C, RECOVER_ITEM, 166, X596,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
)

CLIENT_PROTOCOL(C2S, GET_ITEM_RECOVERY_LIST, 167, X596,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL_STRUCT(S2C_ITEM_RECOVERY_LIST_SLOT,
    UInt64 ItemID;
    UInt64 ItemSerial;
    UInt64 ItemOption;
    UInt64 RecoveryPrice;
    UInt8 RecoverySlotIndex;
    UInt32 Unknown1;
    UInt32 Unknown2;
    Timestamp ExpirationTimestamp;
)

CLIENT_PROTOCOL(S2C, GET_ITEM_RECOVERY_LIST, 167, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Count;
    S2C_ITEM_RECOVERY_LIST_SLOT Slots[0];
)

CLIENT_PROTOCOL(C2S, WAREHOUSE_CURRENCY_DEPOSIT, 173, X596,
    C2S_DATA_SIGNATURE;
    UInt8 WarehouseAccessType;
    UInt8 WarehouseAccessPadding[3];
    UInt32 WarehouseCardSlot;
    Int64 Amount;
)

CLIENT_PROTOCOL(S2C, WAREHOUSE_CURRENCY_DEPOSIT, 173, X596,
    S2C_DATA_SIGNATURE;
    Bool Result;
)

CLIENT_PROTOCOL_STRUCT(C2S_DATA_SKILL_TO_MOB_TARGET,
    RTEntity Entity;
    UInt8 EntityIDType;
    UInt16 Unknown2;
)

CLIENT_PROTOCOL(C2S, SKILL_TO_MOB, 174, X596,
    C2S_DATA_SIGNATURE;
    UInt16 SkillIndex;
    UInt8 SlotIndex;
    UInt32 Unknown1;
    S2C_POSITION PositionSet;
    UInt8 Unknown2;
    UInt32 Unknown3;
    UInt8 TargetCount;
    S2C_POSITION PositionCharacter;
    S2C_POSITION PositionTarget;
    C2S_DATA_SKILL_TO_MOB_TARGET Data[0];
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_SKILL_TO_MOB_TARGET,
    RTEntity Entity;
    UInt8 EntityIDType;
    UInt8 AttackType;
    UInt32 MobAppliedDamage;
    UInt32 MobTotalDamage;
    UInt32 MobAdditionalDamage;
    UInt64 MobHP;
    S2C_POSITION PositionSet;
    UInt32 BfxType;
    UInt32 BfxDuration;
    UInt8 Unknown3;
)

CLIENT_PROTOCOL(S2C, SKILL_TO_MOB, 174, X596,
    S2C_DATA_SIGNATURE;
    UInt16 SkillIndex;
    UInt64 CharacterHP;
    UInt32 CharacterMP;
    UInt16 CharacterSP;
    UInt64 AccumulatedExp;
    UInt64 AccumulatedOxp;
    UInt64 ReceivedMxp;
    UInt32 ReceivedSkillExp;
    UInt16 AP;
    UInt64 AXP;
    UInt8 Unknown2[8];
    /* BM3: sinergias soltas pelo Fatal. O EP42 (Combat.h) leva Bm3Synergy para +72/+76 e Bm3SynergyThird para +80 */
    Int32 Bm3SynergyThird;
    Int32 Bm3Synergy[2];
    Int32 Unknown4;
    UInt8 Unknown5;
    UInt64 CharacterMaxHP;
    UInt32 Unknown6;
    UInt8 TargetCount;
    S2C_DATA_SKILL_TO_MOB_TARGET Data[0];
)

/*
enum {
    RUNTIME_SKILL_GROUP_PASSIVE = 0,
    RUNTIME_SKILL_GROUP_ATTACK = 1,
    RUNTIME_SKILL_GROUP_ATTACK_UNKNOWN = 3,
    RUNTIME_SKILL_GROUP_MOVEMENT = 5,
    RUNTIME_SKILL_GROUP_UNKNOWN_13 = 13,
    RUNTIME_SKILL_GROUP_BUFF = 24,
    RUNTIME_SKILL_GROUP_DEBUFF = 25,
    RUNTIME_SKILL_GROUP_HEAL = 26,
    RUNTIME_SKILL_GROUP_ASTRAL = 31,
    RUNTIME_SKILL_GROUP_UNKNOWN_32 = 32,
    RUNTIME_SKILL_GROUP_WING = 33,
    RUNTIME_SKILL_GROUP_VEHICLE = 38,
    RUNTIME_SKILL_GROUP_COMBO = 40,
    RUNTIME_SKILL_GROUP_UNKNOWN_42 = 42,
    RUNTIME_SKILL_GROUP_TOTEM = 43,
    RUNTIME_SKILL_GROUP_AGGRO = 44,
    RUNTIME_SKILL_GROUP_COUNT = 50
};
*/

CLIENT_PROTOCOL_STRUCT(C2S_DATA_SKILL_GROUP_MOVEMENT,
    S2C_POSITION PositionBegin;
    S2C_POSITION PositionEnd;
)

// Layout from breaklee (github.com/notestsoft/breaklee, MIT); the EP42 client sends it with no slots
CLIENT_PROTOCOL_STRUCT(C2S_DATA_SKILL_GROUP_ASTRAL,
    UInt16 IsActivation;
    UInt32 Unknown2;
    Int32 InventorySlotCount;
    UInt16 InventorySlotIndex[0];
)

CLIENT_PROTOCOL(C2S, SKILL_TO_CHARACTER, 175, X596,
    C2S_DATA_SIGNATURE;
    UInt16 SkillIndex;
    UInt8 SlotIndex;
    UInt8 Data[0];
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_SKILL_GROUP_MOVEMENT,
    UInt32 Unknown1;
    UInt32 CharacterMP;
)

// The EP42 receiver for group 31 only reads CurrentMP at +8 (0x14097b6e4)
CLIENT_PROTOCOL_STRUCT(S2C_DATA_SKILL_GROUP_ASTRAL,
    UInt32 CurrentMP;
    UInt16 IsActivation;
    UInt32 Unknown2;
)

// Asa instantanea pelo 175 (698 Descida: Retribuicao, grupo 33, instant_execute=1): S2C 175 de 16 bytes na captura oficial
// 20261121-115808 (ba02 3c060000 ab080000 = MP e SP atuais), seguido do 704 com BuffType 13; o 2307 do fim leva o mesmo 13 em +16
#define WING_INSTANT_SKILL_DESCENT 698
#define WING_INSTANT_BUFF_TYPE 13
CLIENT_PROTOCOL_STRUCT(S2C_DATA_SKILL_GROUP_WING,
    UInt32 CurrentMP;
    UInt32 CurrentSP;
)

// Battle Mode (group 32). C2S of 15 bytes from 0x1408EC530; S2C of 14 bytes and the 23-byte 221 as in the official capture
// 20261107-103531 (BM1 342: e2b70e00af00 5601 14060000 0100 / e2b71700dd00 5601 f1691d02 aa034214 00000000 10 0100)
CLIENT_PROTOCOL_STRUCT(C2S_DATA_SKILL_GROUP_BATTLE_MODE,
    UInt16 IsActivation;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_SKILL_GROUP_BATTLE_MODE,
    UInt32 CurrentMP;
    UInt16 IsActivation;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_NFY_SKILL_GROUP_BATTLE_MODE,
    UInt32 CharacterIndex;
    UInt32 CharacterStyle;
    UInt32 CharacterLiveStyle;
    UInt8 CharacterExtendedStyle;
    UInt16 IsActivation;
)

CLIENT_PROTOCOL(S2C, SKILL_TO_CHARACTER, 175, X596,
    S2C_DATA_SIGNATURE;
    UInt16 SkillIndex;
    UInt8 Data[0];
)

// Buff, debuff and heal skills. Layouts from breaklee (MIT); the 704 notification size (175 bytes with one target) matches
// the official EP42 captures. The 703 response layout is not confirmed in an official EP42 capture.
CLIENT_PROTOCOL_STRUCT(C2S_DATA_SKILL_TO_TARGET_BUFF,
    Int32 SlotIndex;
    Int32 Unknown2;
    Int32 Unknown3;
    UInt8 TargetCount;
)

CLIENT_PROTOCOL_STRUCT(C2S_DATA_SKILL_TO_TARGET_BUFF_TARGET,
    RTEntity Entity;
    UInt8 EntityIDType;
)

CLIENT_PROTOCOL(C2S, SKILL_TO_TARGET, 701, X596,
    C2S_DATA_SIGNATURE;
    Int16 SkillIndex;
    UInt8 Data[0];
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_SKILL_TO_TARGET_BUFF_TARGET,
    UInt32 TargetIndex;
    UInt8 TargetType;
    UInt32 Result;
    Int32 Unknown2;
    Int32 Unknown3;
    UInt64 Duration;
)

CLIENT_PROTOCOL(S2C, SKILL_TO_TARGET_BUFF, 703, X596,
    S2C_DATA_SIGNATURE;
    Int32 SkillIndex;
    Int16 SkillLevel;
    Int8 BuffType;
    Int8 TargetCount;
    Int32 Unknown1;
    UInt32 ItemID;
    Int64 CurrentHP;
    Int32 CurrentMP;
    Int32 CurrentSP;
    UInt8 Data[0];
)

CLIENT_PROTOCOL(S2C, NFY_SKILL_TO_TARGET_BUFF, 704, X596,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    Int32 SkillIndex;
    Int16 SkillLevel;
    Int32 Unknown1;
    Int8 BuffType;
    Int32 Unknown2;
    Int8 TargetCount;
    UInt32 ItemID;
    UInt32 EffectorItemID;
    UInt64 EffectorItemOptions;
    Int32 SkillTranscendenceLevel;
    Int32 SkillTranscendenceIndex;
    UInt8 Data[0];
)

// The player clicks a buff icon to cancel it (layout from breaklee; the opcode is not confirmed for the EP42 client)
CLIENT_PROTOCOL(C2S, REMOVE_BUFF, 803, X596,
    C2S_DATA_SIGNATURE;
    Int16 SkillIndex;
)

CLIENT_PROTOCOL(S2C, REMOVE_BUFF_RESULT, 803, X596,
    S2C_DATA_SIGNATURE;
    Int16 SkillIndex;
    UInt8 Result;
)

// Buff ended (official 26-byte packet: 1, character index, 0, 0, skill id)
CLIENT_PROTOCOL(S2C, REMOVE_BUFF, 2307, X596,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt32 CharacterIndex;
    UInt32 Unknown1;
    UInt32 Unknown2;
    UInt32 SkillIndex;
)

CLIENT_PROTOCOL(C2S, ATTACK_TO_MOB, 176, X596,
    C2S_DATA_SIGNATURE;
    RTEntity Entity;
    UInt8 EntityIDType;
    UInt8 MissMob;
)

CLIENT_PROTOCOL(S2C, ATTACK_TO_MOB, 176, X596,
    S2C_DATA_SIGNATURE;
    RTEntity Entity;
    UInt8 EntityIDType;
    UInt64 CharacterHP;
    UInt32 CharacterMP;
    UInt16 CharacterSP;
    UInt8 AttackType;
    UInt64 AccumulatedExp;
    UInt64 AccumulatedOxp;
    UInt64 ReceivedSkillExp;
    UInt32 MobAppliedDamage;
    UInt32 MobTotalDamage;
    UInt32 MobAdditionalDamage;
    UInt64 MobHP;
    /* Receptor EP42 0x14097A620: sub_140610A28(AP u16 em +70, AXP u64 em +72), depois u64 +80, u32 +88, u8 +92 (93 bytes).
     * O layout antigo (Unknown1 u32 em +70, AP em +74, AXP u32 em +76) fazia o golpe normal zerar a janela de AP (08/11). */
    UInt16 AP;
    UInt64 AXP;
    UInt64 Unknown3;
    UInt32 Unknown4;
    UInt8 Unknown2;
)

CLIENT_PROTOCOL(C2S, MOVEMENT_BEGIN, 190, X596,
    C2S_DATA_SIGNATURE;
    S2C_POSITION PositionBegin;
    S2C_POSITION PositionEnd;
    S2C_POSITION PositionCurrent;
    UInt16 WorldID;
)

CLIENT_PROTOCOL(S2C, MOVEMENT_BEGIN, 210, X596,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt32 TickCount;
    S2C_POSITION PositionBegin;
    S2C_POSITION PositionEnd;
)

CLIENT_PROTOCOL(C2S, MOVEMENT_END, 191, X596,
    C2S_DATA_SIGNATURE;
    S2C_POSITION Position;
)

CLIENT_PROTOCOL(S2C, MOVEMENT_END, 211, X596,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    S2C_POSITION Position;
)

CLIENT_PROTOCOL(C2S, MOVEMENT_CHANGE, 192, X596,
    C2S_DATA_SIGNATURE;
    S2C_POSITION PositionBegin;
    S2C_POSITION PositionEnd;
    S2C_POSITION PositionCurrent;
    UInt16 WorldID;
)

CLIENT_PROTOCOL(C2S, MOVEMENT_WAYPOINTS, 193, X596,
    C2S_DATA_SIGNATURE;
    S2C_POSITION PositionCurrent;
    S2C_POSITION PositionNext;
)

CLIENT_PROTOCOL(C2S, MOVEMENT_TILE_POSITION, 194, X596,
    C2S_DATA_SIGNATURE;
    S2C_POSITION PositionCurrent;
    S2C_POSITION PositionNext;
)

CLIENT_PROTOCOL(S2C, MOVEMENT_CHANGE, 212, X596,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt32 TickCount;
    S2C_POSITION PositionBegin;
    S2C_POSITION PositionEnd;
)

CLIENT_PROTOCOL(S2C, MOB_MOVEMENT_BEGIN, 213, X596,
    S2C_DATA_SIGNATURE;
    RTEntity Entity;
    UInt32 TickCount;
    S2C_POSITION PositionBegin;
    S2C_POSITION PositionEnd;
)

CLIENT_PROTOCOL(S2C, MOB_MOVEMENT_END, 214, X596,
    S2C_DATA_SIGNATURE;
    RTEntity Entity;
    S2C_POSITION Position;
)

CLIENT_PROTOCOL(S2C, MOB_CHASE_BEGIN, 215, X596,
    S2C_DATA_SIGNATURE;
    RTEntity Entity;
    UInt32 TickCount;
    S2C_POSITION PositionBegin;
    S2C_POSITION PositionEnd;
)

CLIENT_PROTOCOL(S2C, MOB_CHASE_END, 216, X596,
    S2C_DATA_SIGNATURE;
    RTEntity Entity;
    S2C_POSITION Position;
)

CLIENT_PROTOCOL_ENUM(
    S2C_DATA_ENTITY_SPAWN_TYPE_INIT = 0x30,
    S2C_DATA_ENTITY_SPAWN_TYPE_WARP,
    S2C_DATA_ENTITY_SPAWN_TYPE_MOVE,
    S2C_DATA_ENTITY_SPAWN_TYPE_UNKNOWN
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_MOBS_SPAWN_INDEX,
    RTEntity Entity;
    S2C_POSITION PositionBegin;
    S2C_POSITION PositionEnd;
    UInt16 MobSpeciesID;
    UInt64 MaxHP;
    UInt64 CurrentHP;
    UInt8 IsChasing;
    UInt8 Level;
    UInt8 UnknownNation;
    UInt8 Unknown1;
    UInt16 UnknownAnimationID;
    UInt32 UnknownAnimationTickCount;
    UInt8 Unknown2;
    UInt8 UnknownEvent;
    UInt8 Unknown3;
    UInt32 UnknownCharacterIndex;
    UInt8 Unknown4[12];
)

CLIENT_PROTOCOL(S2C, MOBS_SPAWN, 202, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Count;
    S2C_DATA_MOBS_SPAWN_INDEX Data[0];
)

CLIENT_PROTOCOL_ENUM(
    S2C_DATA_ENTITY_DESPAWN_TYPE_DEAD = 0x10,
    S2C_DATA_ENTITY_DESPAWN_TYPE_WARP,
    S2C_DATA_ENTITY_DESPAWN_TYPE_UNKNOWN1,
    S2C_DATA_ENTITY_DESPAWN_TYPE_RETURN,
    S2C_DATA_ENTITY_DESPAWN_TYPE_DISAPPEAR,
    S2C_DATA_ENTITY_DESPAWN_TYPE_NOTIFY_DEAD
)

CLIENT_PROTOCOL(S2C, MOBS_DESPAWN, 203, X596,
    S2C_DATA_SIGNATURE;
    RTEntity Entity;
    UInt8 DespawnType;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_NFY_SPAWN_ITEM_INDEX,
    RTEntity Entity;
    UInt64 ItemOptions;
    UInt32 SourceIndex;
    UInt32 Padding;
    UInt64 ItemID;
    UInt16 X;
    UInt16 Y;
    UInt16 UniqueKey;
    UInt8 Type;
    UInt8 Context;
    UInt32 CharacterIndex;
    UInt32 PartyID;
)

CLIENT_PROTOCOL(S2C, NFY_SPAWN_ITEM, 204, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Count;
    S2C_DATA_NFY_SPAWN_ITEM_INDEX Data[0];
)

CLIENT_PROTOCOL(S2C, ITEM_DESPAWN, 205, X596,
    S2C_DATA_SIGNATURE;
    RTEntity Entity;
    UInt8 DespawnType;
)

/* EP42 re-entry notification with the completed mission mob entities. */
CLIENT_PROTOCOL(S2C, DUNGEON_MOB_DEATHS, 208, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Count;
    RTEntity Entities[0];
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_ITEM_DESPAWN_EP42,
    S2C_DATA_SIGNATURE;
    RTEntity Entity;
    UInt8 DespawnType;
    UInt32 CollectorCharacterIndex;
    UInt8 Reserved;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_NFY_SKILL_TO_MOB_TARGET,
    RTEntity Entity;
    UInt32 EntityIDType;
    UInt8 AttackType;
    UInt64 MobHP;
    UInt32 BfxType;
    UInt32 BfxDuration;
    UInt8 Unknown2;
    UInt32 Unknown3;
    S2C_POSITION PositionSet;
)

CLIENT_PROTOCOL(S2C, NFY_SKILL_TO_MOB, 220, X596,
    S2C_DATA_SIGNATURE;
    UInt16 SkillIndex;
    UInt8 TargetCount;
    UInt32 CharacterIndex;
    S2C_POSITION PositionSet;
    UInt8 Unknown1;
    UInt64 CharacterHP;
    UInt32 Unknown2;
    S2C_DATA_NFY_SKILL_TO_MOB_TARGET Data[0];
)

CLIENT_PROTOCOL(S2C, NFY_SKILL_TO_CHARACTER, 221, X596,
    S2C_DATA_SIGNATURE;
    UInt16 SkillIndex;
    UInt8 Data[0];
)

// Group 31 receiver of the EP42 client (0x140978504): ExtendedStyle bit 0x02 is the active astral
// weapon, the weapon is only summoned when it matches IsActivation. Layout as in breaklee (MIT).
// Group 5 (skills 208/209), 20-byte frames in the official captures 20261101-001900/-102317/-145124. Layout as in breaklee (MIT).
CLIENT_PROTOCOL_STRUCT(S2C_DATA_NFY_SKILL_GROUP_MOVEMENT,
    UInt32 CharacterIndex;
    RTEntity Entity;
    S2C_POSITION PositionEnd;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_NFY_SKILL_GROUP_ASTRAL_WEAPON,
    UInt32 CharacterIndex;
    UInt32 CharacterStyle;
    UInt32 CharacterLiveStyle;
    UInt8 CharacterExtendedStyle;
    UInt16 IsActivation;
    UInt32 Unknown2;
)

CLIENT_PROTOCOL(S2C, NFY_ATTACK_TO_MOB, 225, X596,
    S2C_DATA_SIGNATURE;
    UInt8 AttackType;
    UInt32 CharacterIndex;
    RTEntity Mob;
    UInt8 MobIDType;
    UInt64 MobHP;
    UInt8 Unknown1;
    UInt64 CharacterHP;
    UInt32 Unknown2;
)

// Combate entre personagens (WorldSvr/NationWarCombat.c), lido no cliente EP42. Habilidade: pedido C2S 175 (emissor 0x1408EB63C),
// resposta S2C 175 do grupo 1 (receptor 0x14097AAF0) e aviso S2C 221 (0x140978C74). Golpe normal: C2S 177 (0x1408EBD88), S2C 177
// (0x14097A91C) e aviso 226 (0x140979854); o 227 (0x140978B3C) leva so a vitima o dano que o 226 mostra em seguida.
// O alvo de uma habilidade vem como a entidade; nas respostas todos sao o CharacterIndex. Vida 0 = morreu.
CLIENT_PROTOCOL_STRUCT(C2S_DATA_SKILL_GROUP_ATTACK_TARGET,
    UInt32 Entity;
    UInt8 HitCount; /* o pedido tem 37 + 4 x alvos bytes: com mais de 5 alvos, este byte dos ultimos nao chega */
)
CLIENT_PROTOCOL_STRUCT(C2S_DATA_SKILL_GROUP_ATTACK,
    UInt32 IsMoving;
    S2C_POSITION PositionSet;
    UInt8 Unknown1;
    UInt8 TargetCount;
    S2C_POSITION PositionCharacter;
    S2C_POSITION PositionTarget;
    UInt8 Unknown2;
    C2S_DATA_SKILL_GROUP_ATTACK_TARGET Data[0];
)
CLIENT_PROTOCOL_STRUCT(S2C_DATA_CHARACTER_HP_BLOCK,
    UInt8 Unknown1;
    UInt64 HP;
    UInt32 Unknown2;
)
CLIENT_PROTOCOL_STRUCT(S2C_DATA_SKILL_GROUP_ATTACK_TARGET,
    UInt32 CharacterIndex;
    UInt8 AttackType;
    UInt32 AppliedDamage;
    UInt32 TotalDamage;
    UInt32 AdditionalDamage;
    UInt64 HP;
    UInt64 Unknown1;
    UInt32 BfxType;
    UInt32 BfxDuration;
    UInt8 Unknown2;
)
CLIENT_PROTOCOL_STRUCT(S2C_DATA_SKILL_GROUP_ATTACK,
    UInt64 CharacterHP;
    UInt32 CharacterMP;
    UInt16 CharacterSP;
    UInt32 Unknown1[3];
    Int32 Bm3Synergy[3];
    Int32 Unknown2; /* -1 */
    S2C_DATA_CHARACTER_HP_BLOCK Character;
    UInt8 Unknown3;
    UInt8 TargetCount;
)
CLIENT_PROTOCOL_STRUCT(S2C_DATA_NFY_SKILL_GROUP_ATTACK_TARGET,
    UInt32 CharacterIndex;
    UInt8 AttackType;
    UInt64 HP;
    UInt64 Unknown1;
    UInt32 BfxType;
    UInt32 BfxDuration;
    UInt8 Unknown2;
)
CLIENT_PROTOCOL_STRUCT(S2C_DATA_NFY_SKILL_GROUP_ATTACK,
    UInt8 TargetCount;
    UInt32 CharacterIndex;
    S2C_POSITION PositionSet;
    S2C_DATA_CHARACTER_HP_BLOCK Character;
)
CLIENT_PROTOCOL(C2S, ATTACK_TO_CHARACTER, 177, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 Target[2]; /* a entidade e o indice do alvo */
)
CLIENT_PROTOCOL(S2C, ATTACK_TO_CHARACTER, 177, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 TargetIndex;
    UInt64 CharacterHP;
    UInt32 CharacterMP;
    UInt16 CharacterSP;
    UInt8 AttackType;
    UInt32 AppliedDamage;
    UInt32 TotalDamage;
    UInt32 AdditionalDamage;
    UInt64 TargetHP;
    UInt64 Unknown1;
    S2C_DATA_CHARACTER_HP_BLOCK Character;
)
CLIENT_PROTOCOL(S2C, NFY_ATTACK_TO_CHARACTER, 226, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt32 TargetIndex;
    UInt8 AttackType;
    UInt64 TargetHP;
    UInt64 Unknown1;
    S2C_DATA_CHARACTER_HP_BLOCK Character;
)
CLIENT_PROTOCOL(S2C, NFY_ATTACK_RECEIVED, 227, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Damage;
)

CLIENT_PROTOCOL(C2S, WARP, 244, X596,
    C2S_DATA_SIGNATURE;
    UInt8 NpcID;
    UInt16 Unknown1;
    UInt16 SlotIndex;
    UInt8 Unknown2[20];
    Int32 WarpIndex;
    UInt8 Unknown3;
)

CLIENT_PROTOCOL(S2C, WARP, 244, X596,
    S2C_DATA_SIGNATURE;
    S2C_POSITION Position;
    UInt64 AccumulatedExp;
    UInt64 AccumulatedOxp;
    UInt64 AccumulatedMxp; // +26: o cliente grava como MXP total; com zero a barra ficava negativa (-4962%)
    UInt64 Currency;
    RTEntity Entity;
    UInt8 WorldType;
    UInt32 Unknown2;
    UInt32 WorldID;
    UInt32 DungeonID;
    UInt64 Result;
)

CLIENT_PROTOCOL(S2C, BATTLE_RANK_UP, 276, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Level;
)

CLIENT_PROTOCOL(C2S, ADD_FORCE_SLOT_OPTION, 280, 0000,
    C2S_DATA_SIGNATURE;
    Int32 ItemSlotIndex;
    Int32 CatalystSlotIndex;
    Int32 OptionScrollSlotIndex;
    Int32 ProtecterSlotIndex;
    UInt8 ForceCoreCount;
    Int32 ForceCoreSlotIndices[10];
)

CLIENT_PROTOCOL(S2C, ADD_FORCE_SLOT_OPTION, 280, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt64 ItemOptions;
    UInt8 OptionScrollProtected;
)

// BM3: o cliente avisa que o combo caiu (4 s sem golpe; 0x1404B4934 -> sender 116 = 0x1408DEE0C, 12 bytes). Sem resposta.
CLIENT_PROTOCOL(C2S, BM3_COMBO_RESET, 2203, X596,
    C2S_DATA_SIGNATURE;
    UInt16 Unknown1;
)

// Configuracao de Combo do Modo Batalha 3 (EP42, emissor 0x1404B420C, 31 bytes): u32 tecnica, u8 Repeticao Automatica,
// 3 x {u8 golpes[4] (1 = A, 2 = B), u8 ligado}, u8 especialidade. Resposta oficial S2C 3156 so com o cabecalho (captura 17/11).
CLIENT_PROTOCOL(C2S, BM3_COMBO_CONFIG, 3155, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Data[21];
)

CLIENT_PROTOCOL(S2C, BM3_COMBO_CONFIG, 3156, 0000,
    S2C_DATA_SIGNATURE;
)

// Tecnica Combo (skill 419, grupo 40) - WorldSvr/ComboMode.h. C2S de 11 bytes do cliente (0x1408EC888, slot da skill);
// respostas da captura oficial 20261107-160100: S2C 273 e 275 de 11 bytes (e2b70b001101 00 32060000 / e2b70b001301 f1691d02 80)
CLIENT_PROTOCOL(C2S, COMBO_START, 274, X596,
    C2S_DATA_SIGNATURE;
    UInt8 SlotIndex;
)

CLIENT_PROTOCOL(S2C, COMBO_RESULT, 273, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt32 CurrentMP;
)

CLIENT_PROTOCOL(S2C, NFY_COMBO_STATE, 275, X596,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt8 ExtendedStyle;
)

CLIENT_PROTOCOL(C2S, QUEST_BEGIN, 282, X596,
    C2S_DATA_SIGNATURE;
    UInt16 QuestID;
    UInt8 SlotID;
    UInt8 Data[0];
)

CLIENT_PROTOCOL(S2C, QUEST_BEGIN, 282, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

CLIENT_PROTOCOL(C2S, QUEST_CLEAR, 283, X596,
    C2S_DATA_SIGNATURE;
    UInt16 QuestID;
    UInt16 SlotID;
    UInt16 RewardItemIndex;
    UInt16 InventorySlotIndex;
)

CLIENT_PROTOCOL_ENUM(
    S2C_DATA_QUEST_CLEAR_RESULT_TYPE_UNKNOWN,
    S2C_DATA_QUEST_CLEAR_RESULT_TYPE_SUCCESS = 4
)

CLIENT_PROTOCOL(S2C, QUEST_CLEAR, 283, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt16 ResultType;
    UInt32 Unknown1;
    UInt64 RewardExp;
)

CLIENT_PROTOCOL(C2S, QUEST_CANCEL, 284, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 QuestID;
    UInt8 SlotID;
    UInt8 QuestDungeonCount;
    UInt8 AddItemCount;
    UInt8 DeleteItemCount;
    UInt8 Data[0];
)

CLIENT_PROTOCOL(S2C, QUEST_CANCEL, 284, 0000,
    S2C_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(C2S, USE_ITEM, 285, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 InventorySlotIndex;
    UInt8 Data[1];
)

// Client 681 type-79 sender 0x1408d527c: 14 bytes, full u32 logical slot.
CLIENT_PROTOCOL(C2S, USE_PREMIUM_ITEM, 2075, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 InventorySlotIndex;
)

// Receiver 0x1408fb248: 17=activated, 18=waiting, 20=rejected.
CLIENT_PROTOCOL(S2C, USE_PREMIUM_ITEM, 2075, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

CLIENT_PROTOCOL(S2C, USE_ITEM, 285, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

/* Itens criados (cubo tipo 34). Receptor EP42 0x1408FAAC0: contador UInt16 em +7 (no breaklee e UInt8), registros de 22 bytes a
 * partir de +9; poe cada item no slot real (InventorySlotIndex + 51). ItemType (+6) nao e lido pelo receptor. */
CLIENT_PROTOCOL_STRUCT(S2C_NFY_CREATE_ITEM_SLOT,
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt16 InventorySlotIndex;
    UInt32 ItemDuration;
)

CLIENT_PROTOCOL(S2C, NFY_CREATE_ITEM, 414, X596,
    S2C_DATA_SIGNATURE;
    UInt8 ItemType;
    UInt16 ItemCount;
    S2C_NFY_CREATE_ITEM_SLOT Items[0];
)

CLIENT_PROTOCOL(S2C, NFY_ADD_BLESSING_BEAD, 425, 0000,
    S2C_DATA_SIGNATURE;
    UInt64 ItemKind;
    UInt64 ItemOptions;
    UInt16 SlotIndex;
    UInt32 Duration;
)

CLIENT_PROTOCOL_ENUM(
    S2C_DATA_CHARACTER_UPDATE_TYPE_HPPOTION = 1,
    S2C_DATA_CHARACTER_UPDATE_TYPE_MPPOTION,
    S2C_DATA_CHARACTER_UPDATE_TYPE_HP,
    S2C_DATA_CHARACTER_UPDATE_TYPE_MP,
    S2C_DATA_CHARACTER_UPDATE_TYPE_SP,
    S2C_DATA_CHARACTER_UPDATE_TYPE_SP_INCREASE,
    S2C_DATA_CHARACTER_UPDATE_TYPE_SP_DECREASE,
    S2C_DATA_CHARACTER_UPDATE_TYPE_EXP,
    S2C_DATA_CHARACTER_UPDATE_TYPE_RANK,
    S2C_DATA_CHARACTER_UPDATE_TYPE_LEVEL,
    S2C_DATA_CHARACTER_UPDATE_TYPE_SP_DECREASE_EX,
    S2C_DATA_CHARACTER_UPDATE_TYPE_BUFF_POTION,
    S2C_DATA_CHARACTER_UPDATE_TYPE_REPUTATION,
    S2C_DATA_CHARACTER_UPDATE_TYPE_GUIDITEMFX,
    S2C_DATA_CHARACTER_UPDATE_TYPE_RESURRECTION,
    S2C_DATA_CHARACTER_UPDATE_TYPE_PENALTY_EXP,
    S2C_DATA_CHARACTER_UPDATE_TYPE_DAMAGE_CELL,
    S2C_DATA_CHARACTER_UPDATE_TYPE_DEFICIENCY,
    S2C_DATA_CHARACTER_UPDATE_TYPE_AUTH_HP_POTION,
    S2C_DATA_CHARACTER_UPDATE_TYPE_BP = 24,
    S2C_DATA_CHARACTER_UPDATE_TYPE_BP_RECOVERY = 25,
    S2C_DATA_CHARACTER_UPDATE_TYPE_MYTH_LEVEL = 28,
    S2C_DATA_CHARACTER_UPDATE_TYPE_MYTH_REBIRTH = 29
)

CLIENT_PROTOCOL(S2C, NFY_CHARACTER_DATA, 287, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Type;

    union {
        struct { UInt8 _0[34]; UInt64 HPAfterPotion; UInt8 _1[4]; };
        struct { UInt8 _p0[9]; UInt64 PotionItemOptions; UInt8 _p1[29]; }; // +16: opcoes que sobram na pilha (tipo 1/2, captura 16/11)
        struct { UInt8 _2[38]; UInt64 HP; };
        struct { UInt8 _3[34]; UInt32 MP; UInt8 _4[8]; };
        struct { UInt8 _5[34]; UInt32 SP; UInt8 _6[8]; };
        struct { UInt8 _7[34]; UInt32 Level; UInt8 _8[8]; };
        // Tipo 8 (cliente 0x1406111BC): totais; o cliente mostra a diferenca como "Bonus de grupo X(EXP)" ou "(OXP)" e grava AP/AXP
        struct { UInt16 AP; UInt32 AXP; UInt64 Oxp; UInt64 Mxp; UInt8 _exp0[12]; UInt64 Exp; UInt8 _exp1[4]; };
        struct { UInt8 _bp0[34]; UInt32 BP; UInt8 _bp1[8]; };
    };
)

CLIENT_PROTOCOL_ENUM(
    S2C_DATA_CHARACTER_EVENT_TYPE_LEVELUP = 1,
    S2C_DATA_CHARACTER_EVENT_TYPE_RANKUP = 2,
    S2C_DATA_CHARACTER_EVENT_TYPE_MYTH_LEVELUP = 4,
    S2C_DATA_CHARACTER_EVENT_TYPE_MYTH_REBIRTH = 5
)

CLIENT_PROTOCOL(S2C, NFY_CHARACTER_EVENT, 288, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Type;
    UInt32 CharacterIndex;
)

CLIENT_PROTOCOL(C2S, QUEST_DUNGEON_START, 290, X596,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, QUEST_DUNGEON_START, 290, X596,
    S2C_DATA_SIGNATURE;
    UInt32 Unknown1;
)

// Effects on world entry (official captures 20261121-194604 and 20261121-201804, receiver 0x140908BAC). Sent on every login,
// also without effects. +30 BM level 1..3, +33 Aura code (1 = 333, 2 = 336, 3 = 338, 4 = 334, 5 = 337, client 0x140981E90),
// +26 SP left in the active mode bars (5000 each), +32/+35 battle rank for the mode level. Counts of 96-byte records per list:
// [0] skill buffs (BuffType 0), [1] item timers {u32 item, u32 0, u32 ms}, [2] item buffs (BuffType 3), then types 10/12/13/14/15.
CLIENT_PROTOCOL(S2C, CHARACTER_EFFECT_LIST, 2110, 0000,
    S2C_DATA_SIGNATURE;
    UInt64 CurrentHP;
    UInt32 CurrentMP;
    UInt8 Unknown1[8];
    UInt32 ModeSP;
    UInt8 BattleModeLevel;
    UInt8 BattleModeStage;
    UInt8 BattleModeRank;
    UInt8 AuraCode;
    UInt8 AuraStage;
    UInt8 AuraRank;
    UInt32 AuraValue;
    Int32 Unknown2;
    UInt8 Counts[9];
    UInt8 Data[0];
)

// Pausar Calabouco (official capture 20261121-194604). The request body is UInt32 0. Reply: UInt32 result, receiver 0x14089D398:
// 0 = paused (the client opens the pause window), 1 = msg 1516 "pause failed", 2 = msg 1515 "1 minute after a resume".
CLIENT_PROTOCOL(C2S, DUNGEON_PAUSE, 2137, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 Unknown1;
)

CLIENT_PROTOCOL(S2C, DUNGEON_PAUSE, 2137, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
)

// Resume: same request body; the official reply has no body (6 bytes, receiver 0x14089DDB0).
CLIENT_PROTOCOL(C2S, DUNGEON_RESUME, 2138, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 Unknown1;
)

CLIENT_PROTOCOL(S2C, DUNGEON_RESUME, 2138, 0000,
    S2C_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(C2S, QUEST_DUNGEON_END, 291, X596,
    C2S_DATA_SIGNATURE;
    Int16 Unknown1;
    Int16 Unknown2;
    Int8 Unknown3;
)

CLIENT_PROTOCOL(S2C, QUEST_DUNGEON_END, 291, X596,
    S2C_DATA_SIGNATURE;
    UInt32 Unknown1;
    UInt8 Result;
)

CLIENT_PROTOCOL(S2C, NFY_QUEST_DUNGEON_END, 294, X596,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt8 Result;
    UInt8 Cause;
)

CLIENT_PROTOCOL(C2S, QUEST_DUNGEON_SPAWN, 292, X596,
    C2S_DATA_SIGNATURE;
    UInt8 IsActive;
)

CLIENT_PROTOCOL(S2C, QUEST_DUNGEON_SPAWN, 301, X596,
    S2C_DATA_SIGNATURE;
    UInt32 DungeonTimeout1;
    UInt32 DungeonTimeout2;
    UInt32 Unknown1;
    UInt32 Unknown2;
    UInt32 Unknown3;
    UInt32 Unknown4;
)

CLIENT_PROTOCOL(S2C, QUEST_DUNGEON_MISSION_STATUS, 302, X596,
    S2C_DATA_SIGNATURE;
    UInt8 CountType;
    UInt8 Count;
    UInt16 KindIdx;
)

CLIENT_PROTOCOL(S2C, QUEST_DUNGEON_PATTERN_PART_COMPLETED, 303, X596,
    S2C_DATA_SIGNATURE;
    UInt8 PatternPartIndex;
)

CLIENT_PROTOCOL_STRUCT(C2S_DATA_QUEST_ACTION_INDEX,
    UInt32 ActionIndex;
    UInt16 SlotIndex;
)

CLIENT_PROTOCOL(C2S, QUEST_ACTION, 320, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 QuestID;
    UInt32 NpcSetID;
    UInt8 SlotIndex;
    UInt8 ActionCount;
    C2S_DATA_QUEST_ACTION_INDEX Actions[0];
)

CLIENT_PROTOCOL(S2C, QUEST_ACTION, 320, 0000,
    S2C_DATA_SIGNATURE;
    UInt16 QuestID;
    UInt16 NpcFlags;
    UInt32 NpcSetID;
)

CLIENT_PROTOCOL(C2S, ATTACK_BOSS_MOB, 321, 0000,
    C2S_DATA_SIGNATURE;
    RTEntity Entity;
)

CLIENT_PROTOCOL(S2C, ATTACK_BOSS_MOB, 321, 0000,
    S2C_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(C2S, GET_PREMIUM_SERVICE, 322, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(C2S, GET_PREMIUM_SERVICE_EP42, 324, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(C2S, PREMIUM_BENEFITS, 999, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Category;
)

// Configuracao da Customizacao da Perola (receptor EP42 0x1408A5A3C: 7 listas a partir de +8 e abre a janela 869). Vai logo depois do
// S2C 999 que responde o C2S 999 com Category 1 (botao da aba Informacao). Montada em BlessingBeadService.c.
CLIENT_PROTOCOL(S2C, BEAD_CUSTOMIZING_INFO, 2644, 0000,
    S2C_DATA_SIGNATURE;
)

// Client 681 receiver 0x1408a0a38 reads result@8, counts@9/@11, records@13.
CLIENT_PROTOCOL(S2C, PREMIUM_BENEFITS, 999, 0000,
    S2C_DATA_SIGNATURE_EXTENDED;
    UInt8 Result;
    UInt16 ServiceCount;
    UInt16 BeadCount;
)

// Native parser 0x140633d64 advances 175 bytes per service record.
CLIENT_PROTOCOL_STRUCT(S2C_DATA_PREMIUM_BENEFIT,
    UInt16 Reserved1;
    UInt32 Reserved2;
    UInt32 ServiceID;
    UInt32 Type;
    UInt16 Reserved3[2];
    UInt32 ExpBonus;
    UInt32 SkillExpBonus;
    UInt32 DropRate;
    UInt32 AlzBombRate;
    UInt32 WarXP;
    UInt32 PetXP;
    UInt32 AXP;
    UInt32 TPointUp;
    UInt32 AlzDropRate;
    UInt32 BoxDropRate;
    UInt32 ForceWingXP;
    UInt32 Inventory1;
    UInt32 Inventory2;
    UInt32 Inventory3;
    UInt32 Inventory4;
    UInt32 Inventory5;
    UInt32 Inventory6;
    UInt32 ExtendPetSlot;
    UInt32 Warehouse;
    UInt32 SkillXPTDummy;
    UInt32 GPSWarpMask;
    UInt8 UnlimitedWarp;
    UInt16 AuctionHouseItemBonusSlots;
    UInt16 AuctionHouseItemBonusQuantity;
    UInt16 AuctionHouseItemBonusPeriod;
    UInt8 AuctionHouseFeeExemption;
    UInt8 AbleToBuyPremiumItemFromShop;
    UInt8 RemoteShop;
    UInt8 AbleToEnterPremiumDungeon;
    UInt8 PremiumDungeonReward;
    UInt8 RemoteWarehouse;
    UInt32 CraftMasteryUp;
    UInt32 RequestAmityUp;
    UInt8 RequestAmitySlots;
    UInt32 DungeonPlayTimeIncreased;
    UInt8 Reserved5[47];
)

CLIENT_PROTOCOL(S2C, GET_PREMIUM_SERVICE, 324, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Unknown1;
    UInt32 ServiceType;
    Timestamp ExpirationDate;
    UInt32 Unknown2;
    UInt32 Unknown3;
    UInt32 Unknown4;
    UInt32 Unknown5;
)

CLIENT_PROTOCOL(S2C, NFY_PREMIUM_SERVICE, 325, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Unknown1;
    UInt32 ServiceType;
    Timestamp ExpirationDate;
    UInt32 Unknown2;
)

CLIENT_PROTOCOL(C2S, CHANGE_DIRECTION, 391, 0000,
    C2S_DATA_SIGNATURE;
    Float32 Direction;
)

CLIENT_PROTOCOL(S2C, CHANGE_DIRECTION, 392, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    Float32 Direction;
)

CLIENT_PROTOCOL(C2S, KEY_MOVEMENT_BEGIN, 401, 0000,
    C2S_DATA_SIGNATURE;
    Float32 PositionStartX;
    Float32 PositionStartY;
    Float32 PositionEndX;
    Float32 PositionEndY;
    Float32 PositionCurrentX;
    Float32 PositionCurrentY;
    UInt8 Direction;
)

// EP35 receiver reads the end position at +0x16/+0x1a and the direction at +0x1e: 4 byte TickCount
CLIENT_PROTOCOL(S2C, KEY_MOVEMENT_BEGIN, 403, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt32 TickCount;
    Float32 PositionStartX;
    Float32 PositionStartY;
    Float32 PositionEndX;
    Float32 PositionEndY;
    UInt8 Direction;
)

CLIENT_PROTOCOL(C2S, KEY_MOVEMENT_END, 402, 0000,
    C2S_DATA_SIGNATURE;
    Float32 PositionCurrentX;
    Float32 PositionCurrentY;
)

CLIENT_PROTOCOL(S2C, KEY_MOVEMENT_END, 404, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    Float32 PositionCurrentX;
    Float32 PositionCurrentY;
)

CLIENT_PROTOCOL(C2S, KEY_MOVEMENT_CHANGE, 405, 0000,
    C2S_DATA_SIGNATURE;
    Float32 PositionStartX;
    Float32 PositionStartY;
    Float32 PositionEndX;
    Float32 PositionEndY;
    Float32 PositionCurrentX;
    Float32 PositionCurrentY;
    UInt8 Direction;
)

// EP35 receiver reads the end position at +0x16/+0x1a and the direction at +0x1e: 4 byte TickCount
CLIENT_PROTOCOL(S2C, KEY_MOVEMENT_CHANGE, 406, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt32 TickCount;
    Float32 PositionStartX;
    Float32 PositionStartY;
    Float32 PositionEndX;
    Float32 PositionEndY;
    UInt8 Direction;
)

CLIENT_PROTOCOL(C2S, EXTRACT_ITEM, 411, X596,
    C2S_DATA_SIGNATURE;
    UInt32 InventorySlotIndex;
)

CLIENT_PROTOCOL_STRUCT(S2C_EXTRACT_ITEM_SLOT_INDEX,
    UInt64 ItemID;
    UInt64 Unknown1;
    UInt64 ItemOption;
    UInt16 InventorySlotIndex;
    UInt32 Unnown3;
)

CLIENT_PROTOCOL(S2C, EXTRACT_ITEM, 411, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt8 ItemCount;
    S2C_EXTRACT_ITEM_SLOT_INDEX Items[0];
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_MOB_ATTACK_TARGET,
    UInt32 CharacterIndex;
    Bool IsDead;
    UInt8 Result;
    UInt32 AppliedDamage;
    UInt64 TargetHP;
    UInt8 Unknown1[33];
)

CLIENT_PROTOCOL(S2C, NFY_MOB_ATTACK_AOE, 413, X596,
    S2C_DATA_SIGNATURE;
    RTEntity Entity;
    Bool IsDefaultSkill;
    UInt8 Unknown1;
    UInt64 MobHP;
    UInt32 Unknown2;
    UInt16 TargetCount;
    S2C_DATA_MOB_ATTACK_TARGET Data[0];
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_MOB_PATTERN_ATTACK_TARGET,
    UInt32 EntityType;
    UInt32 CharacterIndex;
    Bool IsDead;
    UInt8 Result;
    UInt32 AppliedDamage;
    UInt64 TargetHP;
    UInt64 TargetShield;
    UInt32 Reserved1;
    UInt32 AdditionalDamage;
    UInt32 BfxID;
    UInt32 BfxDuration;
)

CLIENT_PROTOCOL(S2C, NFY_MOB_PATTERN_ATTACK, 938, X681,
    S2C_DATA_SIGNATURE;
    RTEntity Entity;
    UInt32 AttackID;
    Int32 X;
    Int32 Y;
    UInt8 ReflectResult;
    UInt64 MobHP;
    UInt64 ReflectDamage;
    UInt64 Reserved1;
    UInt16 TargetCount;
    S2C_DATA_MOB_PATTERN_ATTACK_TARGET Data[0];
)

/* Armazenamento de Amplificador (cliente EP42, modulo 0x14057670C registra os receptores 2191/2172/2192). Os tres leem so
   u8 Result em +6: 0 = falha (msg 2443 configurar / 2444 armazenar / 2447 obter) e limpa o estado da janela. O sistema nao
   existe no servidor: responder falha solta o cliente, que antes ficava esperando e travava mover itens (20/11). Corpo do
   pedido 2172 (emissor 0x140579424): u32 contagem + u16 slots[]; 2191/2192 nao mapeados. */
CLIENT_PROTOCOL(C2S, AMPLIFIER_STORAGE_SETUP, 2191, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, AMPLIFIER_STORAGE_SETUP, 2191, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

CLIENT_PROTOCOL(C2S, AMPLIFIER_STORAGE_STORE, 2172, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, AMPLIFIER_STORAGE_STORE, 2172, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

CLIENT_PROTOCOL(C2S, AMPLIFIER_STORAGE_TAKE, 2192, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, AMPLIFIER_STORAGE_TAKE, 2192, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

CLIENT_PROTOCOL(C2S, GET_SERVER_ENVIRONMENT, 464, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, GET_SERVER_ENVIRONMENT, 464, 0000,
    S2C_DATA_SIGNATURE;
    UInt16 MaxLevel;
    UInt8 DummyEnabled;
    UInt8 CashshopEnabled;
    UInt8 NetCafePointEnabled;
    UInt16 MinChatLevel;
    UInt16 MinShoutLevel;
    UInt16 MinShoutSkillRank;
    UInt64 MaxInventoryCurrency;
    UInt64 MaxWarehouseCurrency;
    UInt64 MaxAuctionCurrency;
    /* +41..+47: o receptor 0x1408B3178 le +41 (byte), +42 e +43 (flags) e +44 (dword != 0). Oficial: so +41 = 1. Ver WorldSvr/EnvironmentDefaults.c */
    UInt8 Unknown4[7];
    // +48: the client allows the auction house (AgentShop) on the channel only when it is not 0 (byte_141058F03, receiver
    // 0x1408B3178; check 0x140A9F900 shows message 1139 "Não pode abrir a Loja do Agente neste canal"). 1 on every official channel (captures 08/11-17/11).
    UInt32 AuctionEnabled;
    /* +52..+63: +54 e +56 (word) sao niveis minimos (nivel do jogador >= valor; getters 0x140912138 e 0x140912238); +58, +59, +60 flags;
       +62 e +63 niveis minimos aplicados a texto. Oficial: +54=10 +56=10 +58=1 +59=1 +60=1 +62=10 +63=10 */
    UInt8 Unknown4c[12];
    UInt32 MaxDP;
    /* +68..+79: +68 dword (oficial 1000000000), +72 word (oficial 7; o cliente usa 10 se nao receber), +74..+79 flags (oficial +76 = 1) */
    UInt8 Unknown4b[12];
    Int64 MaxHonorPoint;
    Int64 MinHonorPoint;
    /* +96..+152: Missao de Guerra (receptor 0x1408B3178). +96 vai para dword_141501D20 (chave deste servidor); +100 e a
       quantidade de pares e +104 os pares de 12 bytes {chave, mapa do lobby, mapa da batalha} (qword_141501D30, cabem 4).
       sub_14093EEDC compara o MAPA atual (qword_1410DCC08 +43592) com +4 do par (lobby), sub_1409351B8 com +8 (batalha). +152/+153: segunda lista de
       12 bytes (qword_141501D48), significado ainda desconhecido, fica zerada. Ver WorldSvr/NationWar.h. */
    UInt32 WarServerKey;
    UInt8 WarChannelPairCount;
    UInt8 WarPadding[3];
    UInt32 WarChannelPairs[4][3];
    /* +393/+394 (bytes), +395 (dword, oficial 5: multiplicador numerico mostrado na interface), +399 (dword) e +403 (qword) ficam ao lado da
       chave de guerra (dword_141501D20..D2C, D60) e so devem vir preenchidos em canal de guerra; o oficial em canal comum manda so +395 = 5 */
    UInt8 Unknown5[259];
    /* +411 e +412: o oficial manda 416 bytes (captura 20261121-115808: ... 01 70 17 00 00). Receptor 0x1408B3178: +411 vai para
       byte_141058F02 e +412 para o desconto do preco de equipamento (sub_1409E4984: preco * (10000 - 6000) / 10000). Sem os 4
       bytes finais o cliente lia lixo e o "Preco" do tooltip ficava enorme (Paladio GA: 562.721.802 em vez de ~45 mil). */
    UInt8 Unknown411;
    UInt32 ItemPriceDiscount;
)

CLIENT_PROTOCOL(C2S, CHECK_DUNGEON_PLAYTIME, 485, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 DungeonID;
)

CLIENT_PROTOCOL(S2C, CHECK_DUNGEON_PLAYTIME, 485, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 DungeonID;
    Int32 MaxInstanceCount;
    Int32 InstanceCount;
    UInt32 Unknown1[3];
    UInt16 Unknown2;
    UInt16 RemainingPlayTimeInSeconds;
    UInt32 Unknown3[7];
    UInt16 Unknown4;
    UInt16 MaxEntryCount;
    UInt16 Unknown5;
    UInt32 Unknown6;
)

CLIENT_PROTOCOL(S2C, UPDATE_SKILL_STATUS, 760, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 SkillRank;
    UInt32 SkillLevel;
    UInt32 SkillLevelMax;
    UInt32 SkillExp;
    UInt32 SkillPoint;
)

CLIENT_PROTOCOL_ENUM(
    C2S_DATA_VERIFY_CREDENTIALS_TYPE_UNKNOWN,
    C2S_DATA_VERIFY_CREDENTIALS_TYPE_PASSWORD
)

CLIENT_PROTOCOL(C2S, VERIFY_CREDENTIALS, 800, 0000,
    C2S_DATA_SIGNATURE;
    Int32 CredentialsType;
    Char Credentials[MAX_CREDENTIALS_LENGTH + 1];
)

CLIENT_PROTOCOL(S2C, VERIFY_CREDENTIALS, 800, 0000,
    S2C_DATA_SIGNATURE;
    Bool Success;
)

CLIENT_PROTOCOL(C2S, UPGRADE_ITEM_LEVEL, 951, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 IsPerfectCore;
    UInt16 InventorySlotIndex;
    UInt8 CoreSlotCount;
    UInt16 SafeguardSlotCount;
    UInt16 CoreSlotIndices[120];
    UInt16 SafeguardSlotIndices[0];
)

CLIENT_PROTOCOL(S2C, UPGRADE_ITEM_LEVEL, 951, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt64 ItemID;
    UInt64 ItemOption;
    UInt32 ItemDuration;
    UInt8 ConsumedSafeguardCount;
    UInt64 RemainingAlz;
    UInt32 RemainingLastCoreSlotCount;
)

CLIENT_PROTOCOL(C2S, CREATE_SUBPASSWORD, 1030, 0000,
    C2S_DATA_SIGNATURE;
    Char Password[MAX_SUBPASSWORD_LENGTH + 1];
    UInt32 Type;
    UInt32 Question;
    Char Answer[MAX_SUBPASSWORD_ANSWER_LENGTH + 1];
    UInt8 Unknown2[111];
    UInt32 Mode;
)

CLIENT_PROTOCOL(S2C, CREATE_SUBPASSWORD, 1030, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Success;
    UInt32 Mode;
    UInt32 Type;
    UInt32 Unknown1;
)

CLIENT_PROTOCOL(C2S, CHECK_SUBPASSWORD, 1032, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, CHECK_SUBPASSWORD, 1032, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 IsVerificationRequired;
)

CLIENT_PROTOCOL(C2S, VERIFY_SUBPASSWORD, 1034, 0000,
    C2S_DATA_SIGNATURE;
    Char Password[MAX_SUBPASSWORD_LENGTH + 1];
    UInt32 Type;
    UInt32 ExpirationInHours;
    UInt8 Unknown1;
)

CLIENT_PROTOCOL(S2C, VERIFY_SUBPASSWORD, 1034, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Success;
    UInt8 FailureCount;
    UInt32 Unknown1;
    UInt32 Type;
)

CLIENT_PROTOCOL(C2S, VERIFY_DELETE_SUBPASSWORD, 1040, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 Type;
    UInt8 Unknown1[65];
    Char Password[MAX_SUBPASSWORD_LENGTH + 1];
)

CLIENT_PROTOCOL(S2C, VERIFY_DELETE_SUBPASSWORD, 1040, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Success;
    UInt8 FailureCount;
    UInt32 Type;
)

CLIENT_PROTOCOL(C2S, DELETE_SUBPASSWORD, 1042, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 Type;
)

CLIENT_PROTOCOL(S2C, DELETE_SUBPASSWORD, 1042, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Success;
    UInt32 Type;
)

// Habilidade da Alma (emissores EP42 0x1408ed1c0 / 0x1408ed460 / 0x1408ed3ec): Type 1 Essencia, 2 Combinado, 3 Karma. Materiais = slots u16
// do inventario ate o fim do pacote (o aprender so manda no Combinado). Resposta (0x1408ecf38..): Result != 0 e sucesso; o cliente
// aplica a mudanca e desconta o AP sozinho.
CLIENT_PROTOCOL(C2S, ADD_PASSIVE_ABILITY, 1060, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 InventorySlotIndex;
    UInt32 Type;
    UInt16 MaterialSlots[0];
)

CLIENT_PROTOCOL(S2C, ADD_PASSIVE_ABILITY, 1060, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt32 Unknown1;
)

CLIENT_PROTOCOL(C2S, UPGRADE_PASSIVE_ABILITY, 1061, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 AbilityID;
    UInt32 Type;
    UInt16 MaterialSlots[0];
)

CLIENT_PROTOCOL(S2C, UPGRADE_PASSIVE_ABILITY, 1061, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
)

CLIENT_PROTOCOL(C2S, REMOVE_PASSIVE_ABILITY, 1062, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 AbilityID;
    UInt16 Unknown1;
    UInt32 Type;
)

CLIENT_PROTOCOL(S2C, REMOVE_PASSIVE_ABILITY, 1062, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
)

// Criar Runa Suprema no NPC Flasha (emissor 0x1408ED290: receita @10, slot do resultado @12, materiais @14; receptor 0x1408ED064)
CLIENT_PROTOCOL(C2S, CRAFT_BLENDED_ABILITY, 1063, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 RecipeID;
    UInt16 ResultSlotIndex;
    UInt16 MaterialSlots[0];
)

CLIENT_PROTOCOL(S2C, CRAFT_BLENDED_ABILITY, 1063, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 ResultItemID;
)

// Medalha de Honra EP42: abrir slot (emissor 0x1408b55f8; receptor 0x1408adfc8). Materiais = um slot de inventario por unidade,
// Count1 do 1o material de honor_medal_slot_open e Count2 do 2o. Resposta Result 0 = sucesso (o cliente apaga os materiais).
CLIENT_PROTOCOL(C2S, HONOR_MEDAL_UNLOCK_SLOT, 2770, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Category;
    UInt8 Group;
    UInt32 SlotIndex;
    UInt16 Count1;
    UInt16 Count2;
    UInt16 MaterialSlots[0];
)

CLIENT_PROTOCOL(S2C, HONOR_MEDAL_UNLOCK_SLOT, 2770, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Category;
    UInt8 Group;
    UInt32 SlotIndex;
    UInt32 Result;
    UInt32 Unknown1;
)

// Sorteio da forca do slot (emissor 0x1408b54c4; receptor 0x1408ae0c8: forca +0x10, WEXP u64 +0x14, AP u16 +0x1C)
CLIENT_PROTOCOL(C2S, HONOR_MEDAL_ROLL_SLOT, 2771, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Category;
    UInt8 Group;
    UInt32 SlotIndex;
)

CLIENT_PROTOCOL(S2C, HONOR_MEDAL_ROLL_SLOT, 2771, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Category;
    UInt8 Group;
    UInt32 SlotIndex;
    UInt32 Result;
    UInt32 ForceID;
    UInt64 WExp;
    UInt16 AP;
)

// Pedra de Selo da Medalha (emissor 0x1408d4368; receptor 0x1402b1b78): Group > 0 sela, 0 devolve. Result 1 selou, 2 devolveu.
CLIENT_PROTOCOL(C2S, HONOR_MEDAL_SEALING, 2772, 0000,
    C2S_DATA_SIGNATURE;
    Int8 Group;
    UInt32 InventorySlotIndex;
)

CLIENT_PROTOCOL(S2C, HONOR_MEDAL_SEALING, 2772, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
    UInt64 ItemOptions;
)

/* Pedido da Chloe (request.enc). Emissores EP42: 2249 0x1408D38DC, 2250 0x1408D3794, 2251 0x1408D3680, 2311 0x1408D35E8; receptores 2249
   0x1408C9E1C, 2250 0x1408C9C00, 2251 0x1408C9AE8, 2252 0x1408C9D78, 2311 0x1408C99A0. Os pedidos do cliente tem um rabo fixo depois da
   lista (5192 bytes em 2249/2250, 2596 em 2251): so o tamanho minimo e conferido. */
CLIENT_PROTOCOL_STRUCT(C2S_DATA_REQUEST_CRAFT_MATERIAL,
    UInt32 InventorySlotIndex;
    UInt32 Count;
)

// Registrar receita: Count 0 paga register_cost em Alz; senao a lista traz as Fichas da Chloe (register_item)
CLIENT_PROTOCOL(C2S, REQUEST_CRAFT_REGISTER, 2249, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 RequestCode;
    UInt32 Count;
    C2S_DATA_REQUEST_CRAFT_MATERIAL Materials[0];
)

CLIENT_PROTOCOL(S2C, REQUEST_CRAFT_REGISTER, 2249, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

// Iniciar no slot RequestSlotIndex consumindo os materiais da lista (o cliente ja tira do inventario dele)
CLIENT_PROTOCOL(C2S, REQUEST_CRAFT_START, 2250, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 RequestCode;
    UInt8 RequestSlotIndex;
    UInt32 InventorySlotIndex;
    UInt32 Count;
    C2S_DATA_REQUEST_CRAFT_MATERIAL Materials[0];
)

CLIENT_PROTOCOL(S2C, REQUEST_CRAFT_START, 2250, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

// Retirar o resultado do slot: o item vai para InventorySlotIndex (slot livre escolhido pelo cliente)
CLIENT_PROTOCOL(C2S, REQUEST_CRAFT_END, 2251, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 RequestCode;
    UInt8 RequestSlotIndex;
    UInt32 InventorySlotIndex;
    UInt32 Count;
    UInt32 Slots[0];
)

CLIENT_PROTOCOL(S2C, REQUEST_CRAFT_END, 2251, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

// Pedido concluido: Exp e a Amizade total depois do pedido (o cliente grava direto em dword_14157916C); Success 1 deu certo
CLIENT_PROTOCOL(S2C, NFY_REQUEST_CRAFT_UPDATE, 2252, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt8 RequestSlotIndex;
    UInt32 RequestCode;
    UInt32 Exp;
    UInt8 Success;
)
/* Colecao. Respostas conferidas nos receptores EP42 (2830 0x1400EA9F8, 2831 0x1400EAE08); o emissor do 2831 (0x1400EC270) manda
   {u8 tipo (= tipo da UI + 1), u8 colecao, u16 (so no tipo 4), u16 missao, u16 n, n x u16 slot}. O emissor do 2830 nao foi achado
   (Themida): layout do breaklee, conferido pelo tamanho. */
CLIENT_PROTOCOL_STRUCT(S2C_DATA_COLLECTION_SLOT,
    UInt8 TypeID;
    UInt8 CollectionID;
    UInt16 MissionID;
    UInt8 ReceivedReward;
    UInt16 Counts[6];
)

CLIENT_PROTOCOL(C2S, REGISTER_COLLECTION_ITEM, 2830, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 TypeID;
    UInt8 CollectionID;
    UInt16 Unknown1;
    UInt16 MissionID;
    UInt8 MissionSlotIndex;
    UInt32 InventorySlotCount;
    UInt16 InventorySlotIndex[0];
)

// Success 1; MissionID repete a missao (o cliente grava em Slot.MissionID); Slot = estado novo da missao
CLIENT_PROTOCOL(S2C, REGISTER_COLLECTION_ITEM, 2830, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
    UInt16 MissionID;
    S2C_DATA_COLLECTION_SLOT Slot;
)

CLIENT_PROTOCOL(C2S, RECEIVE_COLLECTION_REWARD, 2831, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 TypeID;
    UInt8 CollectionID;
    UInt16 Unknown1;
    UInt16 MissionID;
    UInt16 InventorySlotCount;
    UInt16 InventorySlotIndex[0];
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_RECEIVE_COLLECTION_REWARD_ITEM,
    UInt64 ItemID;
    UInt64 Unknown1;
    UInt64 ItemOptions;
    UInt16 InventorySlotIndex;
    UInt32 ItemDuration;
)

/* EventPass EP42: registro de recompensa entregue no S2C 2998 (0x26 bytes = Grade/Track + item nativo de 30 bytes) */
CLIENT_PROTOCOL_STRUCT(S2C_DATA_EVENT_PASS_SELECTION_REWARD,
    UInt32 Grade;
    UInt32 Track;
    S2C_DATA_RECEIVE_COLLECTION_REWARD_ITEM Item;
)

// RewardType 1: segue u32 Gems totais; 2: InventorySlotCount registros de 30 bytes
CLIENT_PROTOCOL(S2C, RECEIVE_COLLECTION_REWARD, 2831, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
    UInt16 Unknown1;
    UInt32 RewardType;
    UInt16 InventorySlotCount;
)

// Favorito do Pedido = GET_UNKNOWN_2311 (OnShop.c): Unknown1 = 1 marca, Unknown2 = receita (0x2000 = modo de ordenacao)

CLIENT_PROTOCOL(C2S, BUY_SKILLBOOK, 2003, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 NpcID;
    UInt16 SlotID;
    UInt16 SkillID;
    UInt16 InventorySlotIndex;
)

CLIENT_PROTOCOL(S2C, BUY_SKILLBOOK, 2003, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
    UInt64 ItemID;
    UInt64 ItemSerial;
    UInt64 ItemOptions;
    UInt32 ItemDuration;
)

CLIENT_PROTOCOL_STRUCT(S2C_QUEST_COUNT_INFO,
    UInt16 QuestIndex;
    UInt8 CurrentCount;
    UInt8 GoalCount;
)

CLIENT_PROTOCOL(S2C, NFY_LOOTING_QUEST_ITEM, 2005, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Count;
    UInt32 ItemKindIndex;
    S2C_QUEST_COUNT_INFO Info[1];
)

CLIENT_PROTOCOL(S2C, NFY_QUEST_MOB_KILL, 2006, 0000,
    S2C_DATA_SIGNATURE;
    UInt16 MobSpeciesID;
    Int32 SkillIndex;
)

CLIENT_PROTOCOL(C2S, ENTER_DUNGEON_GATE, 2029, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 DungeonID;
    UInt32 Unknown1;
    UInt32 NpcID;
    UInt32 Unknown3;
    Int32 Unknown4;
    UInt32 WorldID;
    UInt8 Unknown5;
    UInt16 DungeonBoostLevel;
)

CLIENT_PROTOCOL(S2C, ENTER_DUNGEON_GATE, 2029, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt32 DungeonID;
    UInt32 Unknown1;
    UInt32 NpcID;
    UInt32 Unknown3;
    Int32 Unknown4;
    UInt32 WorldID;
    UInt8 Unknown5;
    UInt16 DungeonBoostLevel;
)

CLIENT_PROTOCOL(C2S, GET_SPECIAL_EVENT_CHARACTER, 2156, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, GET_SPECIAL_EVENT_CHARACTER, 2156, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Unknown[521];
)

CLIENT_PROTOCOL(C2S, VERIFY_CREDENTIALS_SUBPASSWORD, 2160, 0000,
    C2S_DATA_SIGNATURE;
    Char Password[MAX_SUBPASSWORD_LENGTH + 1];
)

CLIENT_PROTOCOL(S2C, VERIFY_CREDENTIALS_SUBPASSWORD, 2160, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
    UInt32 Unknown1;
)

CLIENT_PROTOCOL_STRUCT(CSC_DATA_ITEM_SLOT_INDEX,
    UInt32 StorageType;
    UInt32 Index;
)

// EP42 right-click accessory emitter 0x1408d2c64 (22 bytes).
CLIENT_PROTOCOL(C2S, EQUIP_ACCESSORY, 486, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 SourceIndex;
    UInt32 DestinationIndex;
    UInt32 Context; // Native 0x140a42f48: accessory group 1/2/3/4.
)

// Receiver 0x1408c7c84 consumes Result at +6 and releases pending state.
CLIENT_PROTOCOL(S2C, EQUIP_ACCESSORY, 486, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

// EP42 expiry queue: sender 0x1408F99FC and receiver 0x1408F6CB0.
CLIENT_PROTOCOL(C2S, EXPIRE_ITEM, 422, 0000,
    C2S_DATA_SIGNATURE;
    UInt64 ItemSerial;
    UInt8 Storage;
    UInt16 SlotIndex;
)

// Official captures 20261030-122305 and 20261031-171842.
CLIENT_PROTOCOL(S2C, EXPIRE_ITEM, 422, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt8 Reserved[36];
)

// 423 o servidor tirou um item (receptor 0x1408F6EB8 -> 0x14054F528, a mesma remocao do 422 aceito). Storage como no C2S 422:
// 1 inventario, 2 equipamento, 3 armazem. O cliente apaga o slot e avisa que o item acabou.
CLIENT_PROTOCOL(S2C, NFY_ITEM_REMOVED, 423, 0000,
    S2C_DATA_SIGNATURE;
    UInt64 ItemSerial;
    UInt8 Storage;
    UInt16 SlotIndex;
)

CLIENT_PROTOCOL(C2S, MOVE_INVENTORY_ITEM, 2165, 0000,
    C2S_DATA_SIGNATURE;
    CSC_DATA_ITEM_SLOT_INDEX Source;
    CSC_DATA_ITEM_SLOT_INDEX Destination;
    UInt8 WarehouseAccessType;
    UInt8 WarehouseAccessPadding[3];
    UInt32 WarehouseCardSlot;
    UInt32 Unknown4;
)

CLIENT_PROTOCOL(S2C, MOVE_INVENTORY_ITEM, 2165, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt32 Unknown1;
)

// EP42 emitter 0x1408d657c: four locations, 54-byte request.
CLIENT_PROTOCOL(C2S, SWAP_INVENTORY_ITEM, 2166, 0000,
    C2S_DATA_SIGNATURE;
    CSC_DATA_ITEM_SLOT_INDEX Source;
    CSC_DATA_ITEM_SLOT_INDEX SourceAlternate;
    CSC_DATA_ITEM_SLOT_INDEX Destination;
    CSC_DATA_ITEM_SLOT_INDEX DestinationAlternate;
    UInt8 WarehouseAccessType;
    UInt8 Reserved[3];
    UInt32 WarehouseCardSlot;
    UInt32 Unknown3;
)

// EP42 receiver 0x1408d14e4 reads Result at +6 and clears pending state.
CLIENT_PROTOCOL(S2C, SWAP_INVENTORY_ITEM, 2166, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

CLIENT_PROTOCOL(C2S, MOVE_INVENTORY_ITEM_LIST, 2167, X596,
    C2S_DATA_SIGNATURE;
    UInt16 ItemCount;
    UInt32 Unknown1[3];
    UInt8 Data[0];
//    CSC_DATA_ITEM_SLOT_INDEX Source[];
//    CSC_DATA_ITEM_SLOT_INDEX Destination[];
)

CLIENT_PROTOCOL(S2C, MOVE_INVENTORY_ITEM_LIST, 2167, X596,
    S2C_DATA_SIGNATURE;
    UInt16 Result;
)

CLIENT_PROTOCOL(C2S, UPDATE_QUEST_LIST, 2175, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 QuestID;
    UInt8 UnknownIndex1;
    UInt8 UnknownIndex2;
)

CLIENT_PROTOCOL(C2S, GET_SHOP_LIST, 2179, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_GET_SHOP_LIST_INDEX,
    UInt32 WorldID;
    UInt8 ShopID;
    UInt16 ShopIndex;
    UInt8 Unknown1;
)

CLIENT_PROTOCOL(S2C, GET_SHOP_LIST, 2179, 0000,
    S2C_DATA_SIGNATURE;
    UInt16 Count;
    S2C_DATA_GET_SHOP_LIST_INDEX Shops[0];
)

CLIENT_PROTOCOL(C2S, GET_SHOP_DATA, 2180, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 ShopIndex;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_GET_SHOP_DATA_INDEX,
    UInt16 TabIndex;
    UInt16 ShopSlotIndex;
    UInt32 ItemID;
    UInt32 ItemType;
    UInt32 ItemOptions;
    UInt32 ItemOptionsHigh;
    UInt32 ItemDuration;
    UInt8 MinLevel;
    UInt8 MaxLevel;
    UInt8 MinGuildLevel;
    Int8 MinHonorRank;
    Int8 MaxHonorRank;
    UInt8 OnlyPremium;
    UInt8 OnlyWinning;
    Int16 DailyLimit;
    Int16 WeeklyLimit;
    UInt64 AlzPrice;
    UInt64 WexpPrice;
    UInt16 ApPrice;
    UInt32 DpPrice;
    UInt32 CashPrice;
    Int16 ShopPricePoolIndex;
    UInt32 PriceGem;
)

CLIENT_PROTOCOL(S2C, GET_SHOP_DATA, 2180, 0000,
    S2C_DATA_SIGNATURE;
    UInt16 ShopIndex;
    UInt16 Count;
    S2C_DATA_GET_SHOP_DATA_INDEX Data[0];
)

CLIENT_PROTOCOL(C2S, GET_SHOP_ITEM_PRICE_POOL, 2308, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_GET_SHOP_ITEM_PRICE_POOL_INDEX,
    Int16 PoolIndex;
    UInt64 ItemID;
    UInt64 ItemOptions;
    Int32 ItemCount;
)

CLIENT_PROTOCOL(S2C, GET_SHOP_ITEM_PRICE_POOL, 2308, 0000,
    S2C_DATA_SIGNATURE;
    Int16 Count;
    S2C_DATA_GET_SHOP_ITEM_PRICE_POOL_INDEX Data[0];
)

CLIENT_PROTOCOL(C2S, GET_SHOP_ROTATION, 2993, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, GET_SHOP_ROTATION, 2993, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    Int64 Rotations[4];
)

CLIENT_PROTOCOL(C2S, GET_UNKNOWN_2311, 2311, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 Unknown1;
    UInt32 Unknown2;
    Int32 Unknown3;
)

CLIENT_PROTOCOL(S2C, GET_UNKNOWN_2311, 2311, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Unknown1;
    UInt32 Unknown2;
    UInt8 Result;
)

CLIENT_PROTOCOL(C2S, GET_EVENT_LIST, 1003, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, GET_EVENT_LIST, 1003, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt8 EventCount;
    UInt32 Unknown1;
)

// Bingo do evento (client sender 0x1408A1FA8 and siblings, receiver 0x1408A0E90). Request: UInt32 event id (1967 = Bingo, 1966 = Yul), UInt32 action
// (1 = Yul exchange, 7 = read the period, 8 = redeem cells/lines/items, 9 = refresh, 10 = change card, 11 = complete one cell), then the action data.
// Reply: the same event id and action, then a result byte: 0 = ok (action data follows), 0x80/0x81 = generic message, 0x82 = "Evento invalido"
// (message 1251, ends the request without touching the board), 0x10..0x60 = RC_FAIL_INVALID_BINGO_* of the redeem. Without a reply the client keeps waiting.
CLIENT_PROTOCOL(C2S, EVENT_BINGO, 1006, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 EventID;
    UInt32 Action;
    UInt8 Data[0];
)

CLIENT_PROTOCOL(S2C, EVENT_BINGO, 1006, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 EventID;
    UInt32 Action;
    UInt8 Result;
)

CLIENT_PROTOCOL(C2S, GET_UNKNOWN_2844, 2844, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, GET_UNKNOWN_2844, 2844, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Data[39];
)

CLIENT_PROTOCOL(C2S, NOTICE_SYSTEM_UPDATE, 3153, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Type;
    UInt32 Param1;
    UInt32 Param2;
)

CLIENT_PROTOCOL(C2S, GET_UNKNOWN_3154, 3154, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Data[33];
)

CLIENT_PROTOCOL(S2C, GET_UNKNOWN_3154, 3154, 0000,
    S2C_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(C2S, GET_CASH_BALANCE, 2181, X596,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, GET_CASH_BALANCE, 2182, X596,
    S2C_DATA_SIGNATURE;
    UInt32 Amount;
)

/* Aprimoramento Extremo: emissor EP42 0x1408D5BF8, receptor 0x1408CEE50 (RuntimeLib/ExtremeItem.h) */
CLIENT_PROTOCOL(C2S, EXTREME_UPGRADE, 2309, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 InventorySlotIndex;
    UInt16 CoreSlotCount;
    UInt16 CoreSlotLength; /* 2 * CoreSlotCount */
    UInt16 CoreSlotIndices[0];
)

CLIENT_PROTOCOL(S2C, EXTREME_UPGRADE, 2309, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt64 Currency;
)

/* Kit de Reparos: emissor EP42 0x1408D60E0 (a peca e o kit), receptor 0x1408D037C */
CLIENT_PROTOCOL(C2S, EXTREME_REPAIR, 2310, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 SlotIndices[2];
)

CLIENT_PROTOCOL(S2C, EXTREME_REPAIR, 2310, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

/* Kit de Mudanca de Estilo de Luta (emissor 0x1408D2CE4, 16 bytes; receptor 0x1408C7CF0): slot sem o 0x33 e classe nova (1 a 9).
   Result 0 = trocou (o cliente volta sozinho para a selecao de personagem), 1 a 6 = "Voce falhou ao usar o item" */
CLIENT_PROTOCOL(C2S, CHANGE_BATTLE_STYLE, 2645, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 InventorySlotIndex;
    Int32 BattleStyleIndex;
)

CLIENT_PROTOCOL(S2C, CHANGE_BATTLE_STYLE, 2645, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
)

/* Pedras de Selamento (RuntimeLib/SealStone.h). Options = opcoes novas da pedra, lidas so quando o nivel vai para ela */
CLIENT_PROTOCOL(C2S, DIVINE_SEAL, 2768, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 TargetSlotIndex;
    UInt16 StoneSlotIndex;
)

CLIENT_PROTOCOL(S2C, DIVINE_SEAL, 2768, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt64 Options;
)

CLIENT_PROTOCOL(C2S, EXTREME_SEAL, 2769, 0000,
    C2S_DATA_SIGNATURE;
    Int32 TargetSlotIndex;
    Int32 StoneSlotIndex;
)

CLIENT_PROTOCOL(S2C, EXTREME_SEAL, 2769, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
    UInt64 Options;
)

CLIENT_PROTOCOL(C2S, CHAOS_SEAL, 2787, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 TargetSlotIndex;
    UInt16 StoneSlotIndex;
)

CLIENT_PROTOCOL(S2C, CHAOS_SEAL, 2787, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt64 Options;
)

CLIENT_PROTOCOL(S2C, UPDATE_UPGRAGE_POINTS, 2506, 0000,
    S2C_DATA_SIGNATURE;
    Int32 UpgradePoint;
    UInt64 Timestamp;
)

CLIENT_PROTOCOL(C2S, CHAOS_UPGRADE, 2534, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 IsEvent;
    UInt16 InventorySlotIndex;
    UInt16 CoreSlotCount;
    UInt16 SafeguardSlotCount;
    UInt16 SlotIndices[0];
)

CLIENT_PROTOCOL(S2C, CHAOS_UPGRADE, 2534, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt8 ConsumedSafeguardCount;
    UInt32 RemainingLastCoreSlotCount;
)

CLIENT_PROTOCOL(C2S, CHAOS_SEAL_UPGRADE, 2945, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 IsEvent;
    UInt16 InventorySlotIndex;
    UInt16 CoreSlotCount;
    UInt16 SafeguardSlotCount;
    UInt16 SlotIndices[0];
)

CLIENT_PROTOCOL(C2S, DIVINE_UPGRADE, 2765, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 InventorySlotIndex;
    UInt16 CoreSlotCount;
    UInt16 SafeguardSlotCount;
    UInt16 SlotIndices[0];
)

CLIENT_PROTOCOL(S2C, DIVINE_UPGRADE, 2765, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt8 Delta;
    UInt8 ConsumedSafeguardCount;
    UInt32 RemainingLastCoreSlotCount;
)

CLIENT_PROTOCOL(C2S, GET_DUNGEON_REWARD_LIST, 2520, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 DungeonID;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_DUNGEON_REWARD_ITEM,
    UInt8 Type;
    UInt64 ItemKind;
    UInt64 ItemOption;
    UInt32 DurationIdx;
    UInt16 Count;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_DUNGEON_REWARD_DP,
    UInt8 Type;
    UInt64 Value;
    UInt16 Unknown;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_GET_DUNGEON_REWARD_LIST_ENTRY,
    UInt8 Position;
    UInt32 RepeatCount;
    UInt32 RewardCount;
)

CLIENT_PROTOCOL(S2C, GET_DUNGEON_REWARD_LIST, 2520, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 PayloadLength;
    UInt32 DungeonID;
    UInt32 RewardFlags;
)

CLIENT_PROTOCOL(S2C, NFY_DUNGEON_COMPLETE_INFO, 2521, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Unknown1;
    UInt64 Unknown2;
    UInt8 Unknown3;
    UInt64 Unknown4;
    UInt8 Unknown5;
)

// Virada do dia: o receptor EP42 0x1408E55F0 zera as entregas das quests diarias (DailyQuest.c) e nao le nenhum campo
CLIENT_PROTOCOL(S2C, NFY_DAILY_QUEST_RESET, 2072, 0000,
    S2C_DATA_SIGNATURE;
)

// EP42 dungeon timer adjustment, mirrored from Breaklee's notification definition (2074).
CLIENT_PROTOCOL(S2C, NFY_DUNGEON_TIME_CONTROL, 2074, 0000,
    S2C_DATA_SIGNATURE;
    Int32 TimeAddition;
)

// EP42 receptor 0x14089D158 -> 0x14059A988: painel de ondas (cont2 dungeon_timer). Type 1 WAIT, 2 WAVE, 3 BOSS, 0 esconde;
// Interval em ms (o cliente divide por 1000 e conta sozinho). Mesmo layout do breaklee NFY_DUNGEON_TIMER.
CLIENT_PROTOCOL(S2C, NFY_DUNGEON_TIMER, 2542, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 TimerType;
    UInt32 Interval;
)

// EP42 receptor 0x14089C1C4: Type 0 = contador de itens do painel (le so ItemCount em +0x0F); Type 1 = barra de HP (Glacies:
// u32 indice +7, i64 atual +0x0B, i64 maximo +0x13). Layout do breaklee NFY_DUNGEON_TIMER_INFO.
CLIENT_PROTOCOL(S2C, NFY_DUNGEON_TIMER_INFO, 2552, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Type;
    UInt64 ItemID;
    UInt16 ItemCount;
    UInt8 Padding[10];
)

// EP35 player visibility. Receiver 0x1406866d0 reads Count at +6 and entries from +8; every entry
// is this fixed part followed by: UInt8 NameLength + Name, UInt8 GuildNameLength + GuildName,
// EquipmentCount S2C_DATA_CHARACTERS_SPAWN_EQUIPMENT, then sections controlled by the counters
// below (kept at zero). An entry of the receiving player itself is skipped as 0x7e bytes only.
CLIENT_PROTOCOL_STRUCT(S2C_DATA_CHARACTERS_SPAWN_INDEX,
    UInt32 CharacterIndex;
    RTEntity Entity;
    UInt32 Unknown1;
    UInt16 Unknown2;
    UInt32 Unknown3[3];
    UInt8 Unknown4[2];
    UInt64 MaxHP;
    UInt64 CurrentHP;
    UInt64 Unknown5;
    UInt32 MaxMP;
    UInt32 CurrentMP;
    // Integer, the receiver converts it with cvtdq2ps (450 = base speed)
    Int32 MovementSpeed;
    S2C_POSITION PositionBegin;
    S2C_POSITION PositionEnd;
    UInt16 Level;
    UInt8 Nation;
    UInt8 Unknown6[4];
    UInt32 Style;
    UInt32 LiveStyle;
    UInt32 Unknown7;
    UInt8 Unknown8;
    UInt8 Unknown9;
    UInt8 EquipmentCount;
    UInt8 Unknown10;
    UInt8 PersonalShopFlag;
    UInt32 Unknown11;
    UInt32 Unknown12;
    UInt8 SectionFlags;
    UInt8 EffectCount[4];
    Int32 BuffCount;
    UInt8 Unknown13;
    UInt32 Unknown14;
    UInt16 Unknown15[4];
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_CHARACTERS_SPAWN_EQUIPMENT,
    UInt8 SlotIndex;
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt32 ItemDuration;
)

CLIENT_PROTOCOL(S2C, CHARACTERS_SPAWN, 200, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Count;
    UInt8 Unknown1;
    /* S2C_DATA_CHARACTERS_SPAWN_INDEX Data[Count] with their variable parts */
)

// Receiver 0x140684904 removes the player with this index unless it is the receiver itself.
CLIENT_PROTOCOL(S2C, CHARACTERS_DESPAWN, 201, X596,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt8 DespawnType;
)

// EP35 nearby chat, sender 0x14063f2b4. Payload: UInt16 MessageLength, Message (FE FE xx + text)
// and trailing data; it is forwarded unchanged.
CLIENT_PROTOCOL(C2S, MESSAGE_NEARBY, 195, X596,
    C2S_DATA_SIGNATURE;
    UInt32 Unknown1;
    UInt16 Unknown2;
    UInt16 PayloadLength;
    UInt8 Payload[0];
)

// Receiver 0x14063387c requires PayloadLength + 13 == packet length and MessageLength < 1000.
CLIENT_PROTOCOL(S2C, MESSAGE_NEARBY, 217, X596,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt8 SenderNation;
    UInt16 PayloadLength;
    UInt8 Payload[0];
)

// EP35/EP42 party chat and party loot item announcement.
// Sender 0x1406bdec6 (or client pickup event). Payload contains UInt16 MessageLength + Message text (FE FE a3 ...) + links.
CLIENT_PROTOCOL(C2S, MESSAGE_PARTY, 197, X596,
    C2S_DATA_SIGNATURE;
    UInt16 PayloadLength;
    UInt8 Payload[0];
)

// Client receiver 0x140666b74 requires CharacterIndex at +6, PayloadLength at +10,
// MessageLength at +12 (0xc), and Message (FE FE a3 ...) at +14 (0xe).
CLIENT_PROTOCOL(S2C, MESSAGE_PARTY, 236, X596,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt16 PayloadLength;
    UInt8 Payload[0];
)

// EP35 shout (/l). InventorySlotIndex is -1 without a shout item; the payload is laid out like
// MESSAGE_NEARBY and forwarded unchanged.
/* Titulos e conquistas do EP42 (receptores 0x1408F27A4 a 0x1408F2E28, emissores 0x1408F2E28 a 0x1408F2F18). Espacos: 0 exibicao,
   1 evento, 2 guerra/PVP, 3 habilidade */
CLIENT_PROTOCOL(C2S, TITLE_EQUIP, 2218, 0000,
    C2S_DATA_SIGNATURE;
    Int32 SlotIndex;
    UInt16 TitleID;
)
CLIENT_PROTOCOL(S2C, TITLE_EQUIP, 2218, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result; /* 1 = equipado */
)
CLIENT_PROTOCOL(C2S, TITLE_UNEQUIP, 2219, 0000,
    C2S_DATA_SIGNATURE;
    Int32 SlotIndex;
)
CLIENT_PROTOCOL(S2C, TITLE_UNEQUIP, 2219, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)
/* Conferir uma conquista linkada no chat. Resposta: 3 = ja aberta, outros = msg 1575 */
CLIENT_PROTOCOL(C2S, ACHIEVEMENT_LINK, 2220, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 AchievementID;
)
CLIENT_PROTOCOL(S2C, ACHIEVEMENT_LINK, 2220, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
)
CLIENT_PROTOCOL(S2C, NFY_CHARACTER_TITLES, 2222, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt16 TitleSlots[RUNTIME_CHARACTER_TITLE_SLOT_COUNT];
)
CLIENT_PROTOCOL(S2C, NFY_ACHIEVEMENT_PROGRESS, 2224, 0000,
    S2C_DATA_SIGNATURE;
    UInt16 AchievementID;
    Int32 Progress;
    UInt16 Steps;
    Int32 Category;
    Int32 CategoryScore;
    UInt16 TitleID; /* titulo ganho agora, 0 = nenhum */
    UInt8 Finished;
    Int32 Unknown1;
    UInt8 Unknown2;
)
CLIENT_PROTOCOL(S2C, NFY_ACHIEVEMENT_OPEN, 2225, 0000,
    S2C_DATA_SIGNATURE;
    UInt16 AchievementID;
)
CLIENT_PROTOCOL(S2C, NFY_TITLE_GAIN, 2227, 0000,
    S2C_DATA_SIGNATURE;
    UInt16 TitleID;
)
CLIENT_PROTOCOL(C2S, MESSAGE_SHOUT, 2232, X596,
    C2S_DATA_SIGNATURE;
    UInt32 Unknown1;
    UInt16 Unknown2;
    Int32 InventorySlotIndex;
    UInt16 PayloadLength;
    UInt8 Payload[0];
)

// Receiver 0x14063b14c: Success 0 shows an error; with the shout item flag set it consumes one
// item at InventorySlotIndex, otherwise the index is not used.
CLIENT_PROTOCOL(S2C, MESSAGE_SHOUT, 2232, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
    Int32 InventorySlotIndex;
)

// Receiver 0x14063b224 requires NameLength + 14 + PayloadLength == packet length.
CLIENT_PROTOCOL(S2C, NFY_MESSAGE_SHOUT, 394, X596,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt8 SenderNation;
    UInt8 NameLength;
    UInt16 PayloadLength;
    /* Char Name[NameLength], UInt8 Payload[PayloadLength] */
)

// EP42 2089 sender 0x1408b80d8, result reader 0x1408b3664, and 2091 message reader 0x1408b37d4.
CLIENT_PROTOCOL(C2S, MESSAGE_MEGAPHONE, 2089, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 ClientMetadata[6];
    UInt16 SlotIndex;
    UInt16 PayloadLength;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(S2C, MESSAGE_MEGAPHONE, 2089, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt16 SlotIndex;
)
CLIENT_PROTOCOL(S2C, NFY_MESSAGE_MEGAPHONE, 2091, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt8 Nation;
    UInt8 Channel;
    UInt8 NameLength;
    UInt16 PayloadLength;
    UInt8 Data[0];
)
/* EP42, leitor 0x14089A77C: executa a acao do pedido entre jogadores (tabela em 0x1409D9488). Tipo 1 = ressurreicao: o cliente
   responde com o C2S 244, NpcID 203 (0x1409DA3D0), assim que nao houver outro warp em andamento. */
CLIENT_PROTOCOL(S2C, NFY_PLAYER_REQUEST_EXECUTE, 2095, 0000,
    S2C_DATA_SIGNATURE;
    Int32 RequestType;
    UInt32 SourceCharacterIndex;
    UInt32 Value;
)
/* Pedidos entre jogadores do grupo (PartyOath.h). Emissores EP42 0x14089A9FC a 0x14089AC3C, receptores 0x14089A5E8 a 0x14089A970 */
CLIENT_PROTOCOL(C2S, PLAYER_REQUEST, 2092, 0000,
    C2S_DATA_SIGNATURE;
    Int32 RequestType;
    UInt32 CharacterIndex;
    UInt8 Unknown1;
    UInt8 UsesGems; /* pago com Gems em vez do item */
    UInt8 Unknown2[3];
    UInt32 GemIndex;
    UInt16 InventorySlotIndex;
    UInt32 ExtraLength;
)
CLIENT_PROTOCOL(C2S, PLAYER_REQUEST_USE, 2094, 0000,
    C2S_DATA_SIGNATURE;
    Int32 RequestType;
    UInt32 CharacterIndex;
    UInt8 Unknown1;
    UInt8 UsesGems;
    UInt8 Unknown2[3];
    UInt32 GemIndex;
    UInt16 InventorySlotIndex;
    UInt32 Unknown3;
)
CLIENT_PROTOCOL(C2S, PLAYER_REQUEST_ACCEPT, 2096, 0000,
    C2S_DATA_SIGNATURE;
    Int32 RequestType;
    UInt32 CharacterIndex;
)
CLIENT_PROTOCOL(C2S, PLAYER_REQUEST_DECLINE, 2098, 0000,
    C2S_DATA_SIGNATURE;
    Int32 RequestType;
    UInt32 CharacterIndex;
)
CLIENT_PROTOCOL(C2S, PLAYER_REQUEST_CANCEL, 2100, 0000,
    C2S_DATA_SIGNATURE;
    Int32 RequestType;
    UInt32 CharacterIndex;
)
/* 2096, 2098 e 2100 respondem com este mesmo corpo */
CLIENT_PROTOCOL(S2C, PLAYER_REQUEST, 2092, 0000,
    S2C_DATA_SIGNATURE;
    Int32 RequestType;
    UInt32 CharacterIndex;
    Int32 Result; /* 1 = aceito */
)
CLIENT_PROTOCOL(S2C, PLAYER_REQUEST_ACCEPT, 2096, 0000,
    S2C_DATA_SIGNATURE;
)
CLIENT_PROTOCOL(S2C, PLAYER_REQUEST_DECLINE, 2098, 0000,
    S2C_DATA_SIGNATURE;
)
CLIENT_PROTOCOL(S2C, PLAYER_REQUEST_CANCEL, 2100, 0000,
    S2C_DATA_SIGNATURE;
)
CLIENT_PROTOCOL(S2C, NFY_PLAYER_REQUEST, 2093, 0000,
    S2C_DATA_SIGNATURE;
    Int32 RequestType;
    UInt32 CharacterIndex;
    UInt32 Value;
)
CLIENT_PROTOCOL(S2C, PLAYER_REQUEST_USE, 2094, 0000,
    S2C_DATA_SIGNATURE;
    Int32 RequestType;
    UInt32 CharacterIndex;
    Int32 Result;
    UInt32 Value; /* fim do efeito, no formato de validade dos itens */
)
/* 2099, 2101, 2102 e 2103 usam este mesmo corpo */
CLIENT_PROTOCOL(S2C, NFY_PLAYER_REQUEST_ACCEPT, 2097, 0000,
    S2C_DATA_SIGNATURE;
    Int32 RequestType;
    UInt32 CharacterIndex;
)
CLIENT_PROTOCOL(S2C, NFY_PLAYER_REQUEST_DECLINE, 2099, 0000,
    S2C_DATA_SIGNATURE;
)
CLIENT_PROTOCOL(S2C, NFY_PLAYER_REQUEST_CANCEL, 2101, 0000,
    S2C_DATA_SIGNATURE;
)
CLIENT_PROTOCOL(S2C, NFY_PLAYER_REQUEST_TIMEOUT, 2102, 0000,
    S2C_DATA_SIGNATURE;
)
CLIENT_PROTOCOL(S2C, NFY_PLAYER_REQUEST_CLOSE, 2103, 0000,
    S2C_DATA_SIGNATURE;
)
/* Receptor 0x140908768. Reason 1 = falhou, 2 = expirou, 3 = grupo desfeito */
CLIENT_PROTOCOL(S2C, NFY_PARTY_OATH_END, 2108, 0000,
    S2C_DATA_SIGNATURE;
    Int32 RequestType;
    Int32 Reason;
)
/* Receptor 0x140908928: totais novos de quem recebeu pelo Juramento do Sacrificio; o cliente mostra a diferenca (var_msg 684, 995, 1278) */
CLIENT_PROTOCOL(S2C, NFY_SACRIFICE_EXP, 2113, 0000,
    S2C_DATA_SIGNATURE;
    UInt64 Exp;
    UInt64 Oxp;
    UInt64 Mxp;
)
/* Receptor 0x140908910 */
CLIENT_PROTOCOL(S2C, NFY_ABILITY_EXP, 2524, 0000,
    S2C_DATA_SIGNATURE;
    UInt16 AP;
    UInt64 AXP;
)
// EP42 2262 nation megaphone sender 0x1408b7010, result reader 0x1408b2128, and 2263 notify reader 0x1408b2298.
CLIENT_PROTOCOL(C2S, MESSAGE_MEGAPHONE_NATION, 2262, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 ClientMetadata[6];
    UInt16 SlotIndex;
    UInt16 PayloadLength;
    UInt8 Payload[0];
)
CLIENT_PROTOCOL(S2C, MESSAGE_MEGAPHONE_NATION, 2262, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt16 SlotIndex;
)
CLIENT_PROTOCOL(S2C, NFY_MESSAGE_MEGAPHONE_NATION, 2263, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt8 Nation;
    UInt8 Channel;
    UInt8 NameLength;
    UInt16 PayloadLength;
    UInt8 Data[0];
)

// EP42 396 sender 0x1408b4c04 and 397 central message reader 0x1408a5fd0.
CLIENT_PROTOCOL(C2S, REQUEST_ANNOUNCEMENT, 396, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 Type;
    UInt16 PayloadLength;
    UInt8 Payload[0];
)

// EP35 Select Channel: receiver 0x14064be44 reads WorldCount at +7 and 103 byte entries from +8.
CLIENT_PROTOCOL(C2S, GET_CHANNEL_LIST, 2112, X596,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, GET_CHANNEL_LIST, 2112, X596,
    S2C_DATA_SIGNATURE;
    UInt8 ServerID;
    UInt8 WorldCount;
    /* S2C_DATA_INITIALIZE_SERVER[WorldCount] */
)

// Channel picked in Select Channel; receiver 0x14064be74 needs Result 1 to store the picked
// channel as reconnect target (0x141103de8) and start the switch.
CLIENT_PROTOCOL(C2S, CHANGE_CHANNEL, 2141, X596,
    C2S_DATA_SIGNATURE;
    UInt8 ServerID;
    UInt8 WorldID;
)

CLIENT_PROTOCOL(S2C, CHANGE_CHANNEL, 2141, X596,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
)

// Sent with 2112 when the menu opens; receiver 0x140652ef0 stores 8 bytes from +6.
CLIENT_PROTOCOL(C2S, GET_UNKNOWN_5383, 5383, X596,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, GET_UNKNOWN_5383, 5383, X596,
    S2C_DATA_SIGNATURE;
    UInt8 Unknown1[8];
)

CLIENT_PROTOCOL(C2S, GET_UNKNOWN_2522, 2522, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_DUNGEON_DAILY_CLEAR_COUNT,
    UInt32 DungeonID;
    UInt32 ClearCount;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_DUNGEON_DAILY_MILESTONE,
    UInt32 DungeonID;
    UInt32 RequiredCount;
    UInt8 DayOfWeek;
)

CLIENT_PROTOCOL(S2C, GET_UNKNOWN_2522, 2522, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Unknown0;
    UInt32 ClearCountEntries;
    UInt32 Unknown1;
    UInt32 MilestoneEntries;
)

// Calabouco de Hoje (cliente 0x14024705C / 0x140246A88): tres calaboucos, cada um com ate 4 caixas; caixa com RequiredCount 0 nao aparece.
// A caixa recebe o visto quando ClearCount >= RequiredCount. Item: Type 4, como no S2C_DATA_DUNGEON_REWARD_ITEM, mas sem a quantidade.
CLIENT_PROTOCOL_STRUCT(S2C_DATA_TODAY_DUNGEON_ITEM,
    UInt8 Type;
    UInt64 ItemKind;
    UInt64 ItemOption;
    UInt32 DurationIdx;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_TODAY_DUNGEON_BOX,
    UInt32 RequiredCount;
    S2C_DATA_TODAY_DUNGEON_ITEM Items[3];
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_TODAY_DUNGEON_REWARD,
    UInt32 DungeonID;
    S2C_DATA_TODAY_DUNGEON_BOX Boxes[4];
)

CLIENT_PROTOCOL(C2S, GET_TODAY_DUNGEON, 2523, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, GET_TODAY_DUNGEON, 2523, 0000,
    S2C_DATA_SIGNATURE;
    S2C_DATA_DUNGEON_DAILY_CLEAR_COUNT Progress[3];
    S2C_DATA_TODAY_DUNGEON_REWARD Rewards[3];
)

CLIENT_PROTOCOL(C2S, GET_UNKNOWN_2571, 2571, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_UNKNOWN_2571_INDEX,
    UInt32 Unknown[3];
)

CLIENT_PROTOCOL(S2C, GET_UNKNOWN_2571, 2571, 0000,
    S2C_DATA_SIGNATURE;
    UInt16 Count;
    S2C_DATA_UNKNOWN_2571_INDEX Data[0];
)

// Cash shop tab list. Official S2C 2627 (capture 20261028-142641) is 171 bytes: Result 1, Count 6, then 27-byte
// records (7 bytes: unused, tab id, 5 zero; 20-byte name). Product data uses other commands that are not captured yet.
// Per-tab request (2628, tab id as UInt16 at +10). The official server answers each request with ten lists
// (2629-2634, 2636-2639): UInt32 TabID, UInt16 Count, records. Only the package tab (0) has content in the capture
// 20261030-171301: 2629 = 7 packages (23 bytes: UInt32 0, UInt16 ID, UInt8 0, UInt64 sale start, UInt64 sale end),
// 2633 = their purchase limits (11 bytes: UInt32 0, UInt16 ID, UInt8 0, UInt32 limit). The rest is empty.
CLIENT_PROTOCOL(C2S, GET_CASHSHOP_TAB, 2628, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 TabID;
)

#define CASHSHOP_LIST_PROTOCOL(__COMMAND__)                    \
CLIENT_PROTOCOL(S2C, CASHSHOP_LIST_ ## __COMMAND__, __COMMAND__, 0000, \
    S2C_DATA_SIGNATURE;                                        \
    UInt32 TabID;                                              \
    UInt16 Count;                                              \
    UInt8 Data[0];                                             \
)
// S2C 2628 (no body): its client receiver (registered next to 2629 in table 0x1408f3350, routine 0x1408f70f8) reads
// nothing from the packet and only rebuilds the shop window from the data received so far.
CLIENT_PROTOCOL(S2C, CASHSHOP_REFRESH, 2628, 0000,
    S2C_DATA_SIGNATURE;
)

// Package details (name and item list), sent by the official server right after the package tab lists.
CLIENT_PROTOCOL(S2C, CASHSHOP_PACKAGE, 2622, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Data[0];
)

// Cash shop item list of a tab (client request after the tab lists, client receiver 0x14039fb48): C2S UInt16 TabID, UInt16 Page;
// S2C UInt16 TabID, UInt16 Page, UInt16 Count, Count records of 321 bytes (the first UInt16 of a record is its slot, below 128).
CLIENT_PROTOCOL(C2S, GET_CASHSHOP_ITEMS, 2565, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 TabID;
    UInt16 Page;
)

CLIENT_PROTOCOL(S2C, GET_CASHSHOP_ITEMS, 2565, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Data[0];
)

// Purchase request (client sender 0x1408f9598, always 5647 bytes). Slots are the inventory slots the client picked minus 51 (equipment size).
CLIENT_PROTOCOL(C2S, CASHSHOP_BUY, 2567, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 TabID;
    UInt16 Page;
    UInt16 Index;
    UInt8 Unknown1;
    UInt8 Unknown2[22];
    UInt32 SlotCount;
    UInt8 Unknown3[5204];
    Int32 Slots[100];
)

// Party state sent in the entry burst (captures: all zero without a party). 2056 is the party info (receiver 0x1408e2d30), 2046 an
// unknown 9 byte companion.
CLIENT_PROTOCOL(S2C, PARTY_STATE_2046, 2046, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Data[9];
)

CLIENT_PROTOCOL(S2C, PARTY_INFO, 2056, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Data[782];
)

// Package info (name and description shown in the package panel). The client asks with the package id when a package is selected; the
// reply body is 3512 bytes (captured 20261031-171309): result 1, UInt32 id, name at +5 (20 bytes), description at +506.
CLIENT_PROTOCOL(C2S, GET_CASHSHOP_PACKAGE_INFO, 2576, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 PackageID;
)

CLIENT_PROTOCOL(S2C, GET_CASHSHOP_PACKAGE_INFO, 2576, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Data[0];
)

// Purchase reply (client receiver 0x1408f5fcc): result 0 = bought, the client then puts the item in the slots it asked for and
// subtracts the price from its gem balance; 5 and 6 show error messages.
CLIENT_PROTOCOL(S2C, CASHSHOP_BUY, 2567, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt64 Item;
    UInt64 ItemOptions;
    UInt32 ItemDuration;
)

CASHSHOP_LIST_PROTOCOL(2629)
CASHSHOP_LIST_PROTOCOL(2630)
CASHSHOP_LIST_PROTOCOL(2631)
CASHSHOP_LIST_PROTOCOL(2632)
CASHSHOP_LIST_PROTOCOL(2633)
CASHSHOP_LIST_PROTOCOL(2634)
CASHSHOP_LIST_PROTOCOL(2636)
CASHSHOP_LIST_PROTOCOL(2637)
CASHSHOP_LIST_PROTOCOL(2638)
CASHSHOP_LIST_PROTOCOL(2639)

CLIENT_PROTOCOL(C2S, OPEN_CASHSHOP, 2241, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, OPEN_CASHSHOP, 2243, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

CLIENT_PROTOCOL(C2S, GET_CASHSHOP_LIST, 2627, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_GET_CASHSHOP_LIST_INDEX,
    UInt8 Unused;
    UInt8 TabID;
    UInt8 Reserved[5];
    Char Name[20];
)

CLIENT_PROTOCOL(S2C, GET_CASHSHOP_LIST, 2627, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt8 Count;
    S2C_DATA_GET_CASHSHOP_LIST_INDEX Data[0];
)

CLIENT_PROTOCOL(C2S, CHANGE_CHARACTER_SKILL_LEVEL, 2646, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 SkillIndex;
    UInt8 SlotIndex;
    UInt16 CurrentSkillLevel;
    UInt16 TargetSkillLevel;
)

CLIENT_PROTOCOL(S2C, CHANGE_CHARACTER_SKILL_LEVEL, 2646, 0000,
    S2C_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(C2S, ADD_CHARACTER_STATS, 2648, 0000,
    C2S_DATA_SIGNATURE;
    Int32 Stats[3];
    Int32 StatsAddition[3];
)

CLIENT_PROTOCOL(S2C, ADD_CHARACTER_STATS, 2648, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
    Int32 Stats[3];
)

// Caixa de Presente (Especial), WorldSvr/OnOpenGiftBox.c. Emissores EP42 0x1402e0eb0 (2797), 0x1402e0de8 (2819), 0x1402e0fc4 (2796),
// 0x1402e0f6c (2818); receptores 0x1402e06e4 (2797), 0x1402e06b4 (2819), 0x1402e0800 (2801), 0x1402e093c (2796), 0x1402e0900 (2818).
// Abrir a caixa quando o tempo acabou: o servidor sorteia o premio
CLIENT_PROTOCOL(C2S, OPEN_GIFTBOX, 2797, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Index;
)

// Count 0 = falha (o cliente mostra a mensagem 0x71F)
CLIENT_PROTOCOL(S2C, OPEN_GIFTBOX, 2797, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Count;
    UInt8 SlotIndex;
    UInt64 ItemID;
    UInt64 ItemOptions;
)

// Tabela de Gems para abrir antes do tempo: Count x (Int32 SlotIndex, Int32 PriceCount, PriceCount x Int32)
CLIENT_PROTOCOL(S2C, GIFTBOX_PRICE_LIST, 2801, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Count;
)

// Caixa Especial (meta de pontos): abrir (so o cabecalho) e receber num slot do inventario
CLIENT_PROTOCOL(C2S, OPEN_SPECIAL_GIFTBOX, 2796, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, OPEN_SPECIAL_GIFTBOX, 2796, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt64 ItemID;
    UInt64 ItemOptions;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_GIFTBOX_ITEM,
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt16 InventorySlotIndex;
    UInt32 ItemDuration;
)

CLIENT_PROTOCOL(C2S, RECEIVE_SPECIAL_GIFTBOX, 2818, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 InventorySlotIndex;
)

CLIENT_PROTOCOL(S2C, RECEIVE_SPECIAL_GIFTBOX, 2818, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Count;
    S2C_DATA_GIFTBOX_ITEM Item;
)

// Resposta do 2569 com ServiceType (formato do receptor 0x1408a7374: Result 0 = ok, Gems em +0xE). Tipo 23 = abrir caixa com Gems.
CLIENT_PROTOCOL_STRUCT(S2C_DATA_PURCHASE_PREMIUM_SERVICE,
    S2C_DATA_SIGNATURE;
    Int32 Result;
    Int32 ServiceType;
    Int32 ForceGemCount;
    Int32 Unknown1;
)

CLIENT_PROTOCOL_STRUCT(C2S_DATA_SORT_INVENTORY_EP42,
    C2S_DATA_SIGNATURE;
    UInt16 Count;
    UInt16 SourceIndices[640];
    UInt16 DestinationIndices[640];
)

// EP42 0x1408d4cd4: Shift + Left Click split item stack (21 bytes header + N * 2 destination indices).
CLIENT_PROTOCOL(C2S, SPLIT_INVENTORY_STACK, 2500, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 StorageType;
    UInt16 SourceIndex;
    UInt16 DestinationCount;
    UInt32 SplitCount;
    UInt16 DataLength;
    UInt8 Data[0];
)
CLIENT_PROTOCOL(S2C, SPLIT_INVENTORY_STACK, 2500, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result; // Zero is success in 0x1408cd4e5.
)

// EP42 0x1408d6b90: Event inventory item withdraw
CLIENT_PROTOCOL(C2S, EVENT_INVENTORY_WITHDRAW, 2495, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 SourceCount;
    UInt16 DestinationCount;
    UInt16 DataLength;
    UInt8 Data[0];
)
CLIENT_PROTOCOL(S2C, EVENT_INVENTORY_WITHDRAW, 2495, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result; // Zero is success in 0x1408d28dc.
)

// EP42 0x1408d6350 / 0x1408d0c58: Drop inventory item to ground
CLIENT_PROTOCOL(C2S, DROP_INVENTORY_ITEM, 2168, 0000,
    C2S_DATA_SIGNATURE;
    Int32 StorageType;
    Int32 InventorySlotIndex;
    UInt16 Unknown1;
    UInt16 Unknown2;
    Int64 Unknown3;
)
CLIENT_PROTOCOL(S2C, DROP_INVENTORY_ITEM, 2168, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
)

// EP42 dungeon result "Jogar o Dado" (SP bonus): official capture 08/11 sends C2S 2169 right after 294 and
// receives 7 / 35000 (bars won, SP gained at 5000 per bar).
CLIENT_PROTOCOL(C2S, DUNGEON_DICE_ROLL, 2169, 0000,
    C2S_DATA_SIGNATURE;
)
CLIENT_PROTOCOL(S2C, DUNGEON_DICE_ROLL, 2169, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Bars;
    UInt32 SkillPoints;
)

// EP42 0x1408d3f80: Special inventory action
CLIENT_PROTOCOL(C2S, SPECIAL_INVENTORY_ACTION, 2170, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 MaterialSlotIndex; // Cliente 0x1408D3F7C (janela Aprimoramento de Item > Concede Slot & Epic)
    UInt32 TargetSlotIndex;
)
CLIENT_PROTOCOL(S2C, SPECIAL_INVENTORY_ACTION, 2170, 0000,
    S2C_DATA_SIGNATURE;
    // Cliente 0x1408CC2A4: 0 sucesso (apaga o material e recria o item com os campos abaixo), 16 falhou e gastou o material,
    // 27 idem com o texto do Amplificador, 15 destruiu os dois itens, outro valor so avisa a falha
    UInt32 Result;
    UInt64 ItemID;
    UInt64 Unknown1;
    UInt64 ItemOptions;
    UInt16 InventorySlotIndex;
    UInt32 ItemDuration;
)

// EP42 0x1408d4480: Inventory tab switch / query action
CLIENT_PROTOCOL(C2S, INVENTORY_TAB_ACTION, 2820, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 TabIndex;
)
CLIENT_PROTOCOL(S2C, INVENTORY_TAB_ACTION, 2820, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result; // Zero is success in 0x1408cbc4b.
)

// EP42 0x1408d62fb: Inventory tab secondary action
CLIENT_PROTOCOL(C2S, INVENTORY_TAB_SECONDARY, 2840, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 Unknown1;
    UInt16 Unknown2;
)
CLIENT_PROTOCOL(S2C, INVENTORY_TAB_SECONDARY, 2840, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

// EP42 0x1408d46e0: source indices followed by (index, stack count).
CLIENT_PROTOCOL(C2S, COMBINE_INVENTORY_STACKS, 2501, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 SourceCount;
    UInt16 DestinationCount;
    UInt16 DataLength;
    UInt8 Data[0];
)
CLIENT_PROTOCOL(S2C, COMBINE_INVENTORY_STACKS, 2501, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result; // Zero is success in 0x1408cbffc.
)

CLIENT_PROTOCOL(C2S, SORT_INVENTORY, 2800, CHECK_OST,
    C2S_DATA_SIGNATURE;
    UInt16 Count;
    UInt8 UnknownSlotIndices[1];
)

CLIENT_PROTOCOL(S2C, SORT_INVENTORY, 2800, CHECK_OST,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
)

// "Classificar Itens" do Bau: o cliente calcula a ordem e manda a permutacao (emissor EP42 sub_1408D6D10, 4108 bytes:
// Count + 1024 origens + 1024 destinos); o oficial responde 2802 com 1 (captura 20261106-225020), como o 2800.
CLIENT_PROTOCOL(C2S, SORT_WAREHOUSE, 2802, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 Count;
    UInt16 SourceIndices[1024];
    UInt16 DestinationIndices[1024];
)

CLIENT_PROTOCOL(S2C, SORT_WAREHOUSE, 2802, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
    UInt64 Currency;
)

// Client settings blobs (hotkeys, options incl. the auto-sort checkboxes, macros). The server only stores them.
// Official S2C 2502 captured as 6 + 3 * UInt32 lengths + data (e.g. 0/535/0 -> 553 bytes); C2S 2504 is 10 + 4 + 535.
CLIENT_PROTOCOL(C2S, GET_SETTINGS, 2502, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, GET_SETTINGS, 2502, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 HotKeysDataLength;
    UInt32 OptionsDataLength;
    UInt32 MacrosDataLength;
    UInt8 Data[0];
)

CLIENT_PROTOCOL(C2S, SET_SETTINGS_HOTKEYS, 2503, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 DataLength;
    UInt8 Data[0];
)

CLIENT_PROTOCOL(C2S, SET_SETTINGS_OPTIONS, 2504, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 DataLength;
    UInt8 Data[0];
)

CLIENT_PROTOCOL(C2S, SET_SETTINGS_MACROS, 2505, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 DataLength;
    UInt8 Data[0];
)

// Chat window tabs (EP42). Client receiver 0x14090b92c (registered with opcode 3144, vtable 0x140dec5a0) reads from the
// start of the packet: UInt32 tab-enabled mask at +6, five 15-byte records from +10 (11-byte name, UInt16 default chat
// type, UInt16 filter mask) and the active tab at +0x55. The client saves its own edits with C2S 3145 (1 unknown byte,
// mask, records; 90 bytes) and C2S 3146 (active tab; 14 bytes). Without 3144 every tab stays disabled and no chat shows.
CLIENT_PROTOCOL(S2C, CHAT_TABS, 3144, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 TabMask;
    UInt8 Tabs[75];
    UInt32 ActiveTab;
)

CLIENT_PROTOCOL(C2S, SET_CHAT_TABS, 3145, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Unknown1;
    UInt32 TabMask;
    UInt8 Tabs[75];
)

CLIENT_PROTOCOL(C2S, SET_CHAT_TAB_ACTIVE, 3146, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 ActiveTab;
)

// Party (official capture 20261101-114327, world server): the inviter sends 2011, gets 2011 back with the target's data, the target gets
// the invite window as 2012 and answers with 2013 (accept = 1); the accepter gets 2013, the inviter 2014, and both get the party as 2016
// (19-byte header + 7 member records of 91 bytes). Leaving: C2S 2019 (header only) -> 2019 to the leaver and 2020 (leaver index) to the others.
CLIENT_PROTOCOL(C2S, PARTY_INVITE, 2011, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Action;
    UInt32 TargetIndex;
    UInt8 Unknown1;
    UInt8 NameLength;
    Char Name[21];
)

CLIENT_PROTOCOL(S2C, PARTY_INVITE, 2011, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt32 TargetIndex;
    UInt8 Unknown1;
    UInt8 Class;
    UInt32 Level;
    UInt8 NameLength;
    Char Name[16];
)

CLIENT_PROTOCOL(S2C, PARTY_INVITE_NOTIFY, 2012, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 InviterIndex;
    UInt8 Unknown1;
    UInt8 Class;
    UInt32 Level;
    UInt8 NameLength;
    Char Name[16];
)

CLIENT_PROTOCOL(C2S, PARTY_RESPOND, 2013, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 InviterIndex;
    UInt8 Unknown1;
    UInt8 Accept;
    UInt8 Unknown2[3];
)

CLIENT_PROTOCOL(S2C, PARTY_RESPOND, 2013, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

CLIENT_PROTOCOL(S2C, PARTY_ANSWER, 2014, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Accepted;
)

CLIENT_PROTOCOL(S2C, PARTY_MEMBERS, 2016, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Data[656];
)

// A new member, to the ones already in the party (official capture 20261101-170908: 97 bytes, the 91-byte member record)
CLIENT_PROTOCOL(S2C, PARTY_MEMBER_JOINED, 2015, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Record[91];
)

// Sent to every member every 2 seconds (official capture 20261101-170908): member count + 7 records of 163 bytes. The first 91 bytes are the 2016 record,
// then +91 u32 online, +95 HP, +103 max HP (u64), +111 MP, +115 max MP, +119 X, +123 Y (u32). A member out of the game has +16 = 0, +18 = 2 and zero from +91.
CLIENT_PROTOCOL(S2C, PARTY_STATUS, 2028, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Count;
    UInt8 Records[1141];
)

// Delegate leadership (official capture 20261101-170908): S2C 2024 with the new leader to every member, the requester included, and a UInt32 1 in S2C 2023.
CLIENT_PROTOCOL(C2S, PARTY_DELEGATE, 2023, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 NewLeaderIndex;
)

CLIENT_PROTOCOL(S2C, PARTY_DELEGATE, 2023, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
)

// Remove a member (official capture 20261101-170908): S2C 2022 with his index to every member, the removed one included, and a UInt32 1 in S2C 2021 to the leader.
CLIENT_PROTOCOL(S2C, PARTY_MEMBER_KICKED, 2022, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 MemberIndex;
)

CLIENT_PROTOCOL(C2S, PARTY_KICK, 2021, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 MemberIndex;
    UInt8 Unknown1;
)

CLIENT_PROTOCOL(S2C, PARTY_KICK, 2021, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
)

// Cancel an invite or a request to join (client capture on our server: 15 bytes, index + 06). The opcodes pair up in the captures: each odd request
// has its own reply and an even notice for the other side (2011/2012, 2013/2014, 2019/2020), so the notice of a cancel to the invited player is
// 2018. That one is a guess until captured.
CLIENT_PROTOCOL(C2S, PARTY_CANCEL, 2017, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 TargetIndex;
    UInt8 Unknown1;
)

CLIENT_PROTOCOL(S2C, PARTY_CANCEL, 2017, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
)

CLIENT_PROTOCOL(S2C, PARTY_CANCEL_NOTIFY, 2018, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 InviterIndex;
)

CLIENT_PROTOCOL(S2C, PARTY_LEADER_NOTIFY, 2024, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 LeaderIndex;
)

// Loot rule of the party (window "Opções de Grupo"; client sender 0x1408DA640, 18 bytes): normal items 1 = free, 2 = in order, 3 = leader only; bound items
// 1 = dice, 2 = immediate agreement. Official capture 20261101-170908: S2C 2034 to every member and a UInt32 1 in S2C 2025 to the leader. Only the refusal
// uses S2C 2033 (client receiver 0x1408D9F54: 8 = not the leader), not captured.
CLIENT_PROTOCOL(C2S, PARTY_LOOT_RULE, 2033, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 ItemRule;
    UInt32 BoundItemRule;
)

CLIENT_PROTOCOL(S2C, PARTY_LOOT_RULE, 2033, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
)

CLIENT_PROTOCOL(S2C, PARTY_LOOT_RULE_NOTIFY, 2034, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 ItemRule;
    UInt32 BoundItemRule;
)

// Alz distribution in party (official capture 20261101-195803; client receiver 0x1408D8DCC, 23 bytes)
CLIENT_PROTOCOL(S2C, PARTY_ALZ_NOTIFY, 2035, 0000,
    S2C_DATA_SIGNATURE;
    UInt64 Amount;
    UInt64 TotalCurrency;
    UInt8 Unknown1;
)

// Loot item distribution in party (official capture 20261101-195803; client receiver 0x1408D9D4C, 30 bytes)
CLIENT_PROTOCOL(S2C, PARTY_LOOT_ITEM_NOTIFY, 2036, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 TargetCharacterIndex;
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt32 Duration;
)

// Target installs the item in inventory (official capture 20261101-195803; 33 bytes)
CLIENT_PROTOCOL(C2S, PARTY_LOOT_ITEM_CONFIRM, 2037, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Area;
    UInt16 InventorySlotIndex;
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt32 Duration;
)

// Server confirms installation to target (official capture 20261101-195803; client receiver 0x1408D9A40, 11 bytes)
CLIENT_PROTOCOL(S2C, PARTY_LOOT_ITEM_CONFIRM, 2037, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Area;
    UInt32 Result;
)

// Invite rule of the party (menu "Regra de Convite", client capture on our server: 14 bytes, UInt32 1 = only the leader invites, 0 = every member).
// Official capture 20261101-170908: the value in S2C 2026 to every member, the leader included, and a UInt32 1 in S2C 2025 to the leader.
CLIENT_PROTOCOL(C2S, PARTY_INVITE_RULE, 2025, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 LeaderOnly;
)

CLIENT_PROTOCOL(S2C, PARTY_INVITE_RULE, 2025, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
)

CLIENT_PROTOCOL(S2C, PARTY_INVITE_RULE_NOTIFY, 2026, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 LeaderOnly;
)

CLIENT_PROTOCOL(C2S, PARTY_LEAVE, 2019, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, PARTY_LEAVE, 2019, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
)

CLIENT_PROTOCOL(S2C, PARTY_MEMBER_LEFT, 2020, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 MemberIndex;
)

// Inbox (mail): the client asks on entering the world (2558, 2566) and when the Inbox icon is clicked (2559 with one byte).
// Official EP42 captures answer the first two with an empty body (2558) and a UInt16 zero (2566) and 2559 with a UInt8 zero
// (empty mailbox); without the answer the client keeps printing "Carregando lista de mensagem".
CLIENT_PROTOCOL(C2S, MAIL_CHECK, 2558, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, MAIL_CHECK, 2558, 0000,
    S2C_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(C2S, MAIL_LIST, 2559, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Type;
)

CLIENT_PROTOCOL(S2C, MAIL_LIST, 2559, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

CLIENT_PROTOCOL(C2S, MAIL_STATUS, 2566, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, MAIL_STATUS, 2566, 0000,
    S2C_DATA_SIGNATURE;
    UInt16 Result;
)

// Mail (captured from the official EP42 server, 20261031-130638): C2S 2124 sends, 2117 / 2119 read a received / sent mail.
// Layout from the official capture 20261031-143952 (send with 4 items and Alz): UInt32 at +10 (zero), recipient at +14 (17 bytes),
// Alz UInt64 at +31, inventory slots at +39 (-1 = none), title at +55, text length at +96.
CLIENT_PROTOCOL(C2S, MAIL_SEND, 2124, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 Unknown1;
    Char Recipient[17];
    UInt64 Alz;
    Int32 InventorySlots[4];
    Char Title[41];
    UInt16 TextLength;
    Char Text[0];
)
CLIENT_PROTOCOL(S2C, MAIL_SEND, 2124, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt32 MailID;
    Char Recipient[10];
    UInt32 SenderAlz;
    UInt8 Padding[3];
)

// Recipient check sent before MAIL_SEND (official capture 20261031-130638): name, then bytes the client does not clear.
// Reply (16 bytes): Result 1 = exists, the recipient's CharacterIndex, then two fields copied from the capture (meaning unknown).
CLIENT_PROTOCOL(C2S, MAIL_RECIPIENT, 5106, 0000,
    C2S_DATA_SIGNATURE;
    Char Recipient[17];
)

CLIENT_PROTOCOL(S2C, MAIL_RECIPIENT, 5106, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt32 CharacterIndex;
    UInt32 Unknown1;
    UInt16 Unknown2;
    UInt16 Unknown3;
)

// Delete (X on one mail: its id; Deletar Tudo: 0xFFFFFFFF), official capture 20261031-143952. The reply repeats the id; after
// Deletar Tudo the client asks the ChatSvr for the list again (C2S 2005).
CLIENT_PROTOCOL(C2S, MAIL_DELETE, 2128, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 MailID;
    UInt8 Unknown1;
)

CLIENT_PROTOCOL(S2C, MAIL_DELETE, 2128, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt32 MailID;
    UInt8 Unknown1;
)
// X / Deletar Tudo on the Sent tab: UInt32 mail id (0xFFFFFFFF = all). Not in the official capture. The reply layout comes from the client's
// receiver (0x1408daf74): UInt8 result at +6 (0 = failure), UInt32 mail id at +7 (0xFFFFFFFF = all).
CLIENT_PROTOCOL(C2S, MAIL_DELETE_SENT, 2129, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 MailID;
)

CLIENT_PROTOCOL(S2C, MAIL_DELETE_SENT, 2129, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt32 MailID;
)

// Receive the attachments of a received mail (official capture 20261031-143952). 2122: items go to the four inventory slots the
// client picked (the k-th item to Slots[k]); the reply repeats every item as an RTItemSlot whose SlotIndex is that slot.
// 2120: Alz; the reply carries the amount.
CLIENT_PROTOCOL(C2S, MAIL_RECEIVE_ITEMS, 2122, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 MailID;
    Int32 Slots[4];
)

CLIENT_PROTOCOL(S2C, MAIL_RECEIVE_ITEMS, 2122, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt32 MailID;
    UInt32 Count;
)

CLIENT_PROTOCOL(C2S, MAIL_RECEIVE_ALZ, 2120, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 MailID;
)

CLIENT_PROTOCOL(S2C, MAIL_RECEIVE_ALZ, 2120, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt32 MailID;
    UInt64 Alz;
)

// Retornar (return to sender): the client sends the id of the mail open in the window. It only does so for a read mail (category 2)
// that still has unreceived attachments. Reply (client receiver 0x1408db810): UInt32 result (0 = returned, 3 = recipient not found,
// 4 = recipient mailbox full, anything else = failure), UInt32 mail id, name of the recipient as a C string.
CLIENT_PROTOCOL(C2S, MAIL_RETURN, 2126, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 MailID;
)

CLIENT_PROTOCOL(S2C, MAIL_RETURN, 2126, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt32 MailID;
    Char Name[17];
)

// Receive one item of the event inventory (client sender 0x1408177f8 / receiver 0x14029f3fc): the id of the event item (the unique id of
// its list record), the number of destination slots and the slots (inventory index, the client already subtracted 0x33). The reply is
// only a result byte (1 = received); the client then reads the slot from its own inventory.
CLIENT_PROTOCOL(C2S, EVENT_RECEIVE_ITEM, 2133, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 EventItemID;
    UInt8 SlotCount;
    UInt16 Slots[0];
)

CLIENT_PROTOCOL(S2C, EVENT_RECEIVE_ITEM, 2133, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

// Query the client sends at login (value 0x57 in the official capture 20261031-143952) and whenever it starts an action that needs the
// server to be ready, such as receiving an event item (value 0 on the emulator). The official reply is a single byte 1; without it the
// client waits ("Recebendo item de evento") and never sends the request. The reply is off unless CABAL_REPLY_2173=1 (it did not fix the event inventory).
CLIENT_PROTOCOL(C2S, CLIENT_READY_QUERY, 2173, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 Value;
)

CLIENT_PROTOCOL(S2C, CLIENT_READY_QUERY, 2173, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

// Cash inventory (official capture 20261031-171842). 428: the client asks with 0xFFFFFFFF at login and whenever the tab is opened or
// refreshed; reply = Result (5), count and 21 byte records (id, Item, ItemOptions, duration type). 419: receive one item into an
// inventory slot; reply = the id, the item as it lands (Item, ItemOptions, slot, duration word with the expiry date) and 4 zero bytes.
CLIENT_PROTOCOL(C2S, CASH_INVENTORY_LIST, 428, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 Filter;
)

CLIENT_PROTOCOL(S2C, CASH_INVENTORY_LIST, 428, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt16 Count;
)

CLIENT_PROTOCOL(C2S, CASH_INVENTORY_RECEIVE, 419, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 ID;
    UInt16 SlotIndex;
)

CLIENT_PROTOCOL(S2C, CASH_INVENTORY_RECEIVE, 419, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 ID;
    UInt64 Item;
    UInt64 ItemOptions;
    UInt16 SlotIndex;
    UInt32 ItemDuration;
    UInt32 Unknown1;
)

CLIENT_PROTOCOL(C2S, MAIL_READ, 2117, 0000,    C2S_DATA_SIGNATURE;
    UInt32 MailID;
)

CLIENT_PROTOCOL(S2C, MAIL_READ, 2117, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt32 MailID;
    UInt16 TextLength;
    Char Text[0];
)

// Mensagem recebida marcada como lida (cliente 0x1408DBCFC, enviado ao abrir uma nao lida). Sem resposta: o cliente nao registra S2C 2118.
CLIENT_PROTOCOL(C2S, MAIL_MARK_READ, 2118, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 MailID;
)

CLIENT_PROTOCOL(C2S, MAIL_READ_SENT, 2119, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 MailID;
)

CLIENT_PROTOCOL(S2C, MAIL_READ_SENT, 2119, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt32 MailID;
    UInt16 TextLength;
    Char Text[0];
)

CLIENT_PROTOCOL(C2S, SET_CHARACTER_SLOT_ORDER, 2001, 0000,
    C2S_DATA_SIGNATURE;
    UInt64 SlotOrder;
)

CLIENT_PROTOCOL_STRUCT(C2S_DATA_OPEN_GIFTBOX_ITEMSLOT,
    UInt16 InventorySlotIndex;
    UInt16 StackSize;
)

// Receber o premio sorteado: SlotIndex da caixa e Count slots livres do inventario que o cliente reservou
CLIENT_PROTOCOL(C2S, OPEN_GIFTBOX_RECEIVE, 2819, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 SlotIndex;
    UInt16 Count;
    C2S_DATA_OPEN_GIFTBOX_ITEMSLOT Data[1];
)

// Count 0 = falha. Elapsed/Total reiniciam o cronometro (o cliente mostra Total - Elapsed); ItemCount itens S2C_DATA_GIFTBOX_ITEM a seguir.
CLIENT_PROTOCOL(S2C, OPEN_GIFTBOX_RECEIVE, 2819, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Count;
    UInt8 SlotIndex;
    UInt64 ElapsedTime;
    UInt64 TotalTime;
    UInt8 ItemCount;
)

/* EventPass EP42 (docs/eventpass): C2S 2998 selecao/resgate (25 + 2*SelectionCount bytes, <= 0x400) */
CLIENT_PROTOCOL(C2S, EVENT_PASS_SELECTION, 2998, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 EventPassId;
    UInt32 SelectionLevel;
    UInt32 SelectionFlag;
    UInt8 SelectionType;
    UInt16 SelectionCount;
    UInt16 TargetSlots[0];
)

/* S2C 2998 resultado do resgate: 20 bytes + RewardCount registros de 38 bytes (S2C_DATA_EVENT_PASS_SELECTION_REWARD) */
CLIENT_PROTOCOL(S2C, EVENT_PASS_SELECTION, 2998, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 EventPassId;
    UInt32 Result;
    UInt32 Grade;
    UInt16 RewardCount;
    UInt8 Rewards[0];
)

/* C2S 2999: apenas o cabecalho de 10 bytes; resposta = 2999 S2C completo */
CLIENT_PROTOCOL(C2S, EVENT_PASS_REQUEST, 2999, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, EVENT_PASS_REQUEST, 2999, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Payload[0];
)

CLIENT_PROTOCOL(S2C, NFY_EVENT_PASS_PROGRESS, 3001, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 EventPassId;
    UInt32 MissionGroup;
    UInt32 MissionIndex;
    UInt32 Progress;
)

CLIENT_PROTOCOL(S2C, NFY_EVENT_PASS_RESUME, 3002, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 EventPassId;
    UInt32 Level;
    UInt32 Point;
    UInt32 PurchasedPoint;
)

CLIENT_PROTOCOL(S2C, NFY_EVENT_PASS_SPECIAL, 3003, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 EventPassId;
    UInt32 Kind;
    UInt32 Id;
    UInt32 Arg;
)

CLIENT_PROTOCOL(S2C, NFY_EVENT_PASS_UPDATE, 3004, 0000,
    S2C_DATA_SIGNATURE;
    UInt16 Unknown1;
    UInt32 Type;
    UInt32 EventPassId;
    UInt32 Value;
    UInt8 Unknown2[16];
    UInt64 Q0;
    UInt64 Q1;
    UInt64 Q2;
)

CLIENT_PROTOCOL(S2C, NFY_EVENT_PASS_PREMIUM, 3005, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt32 EventPassId;
)

CLIENT_PROTOCOL(C2S, NEWBIE_SUPPORT, 2319, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 CategoryType;
    UInt8 ConditionValue1;
    UInt8 ConditionValue2;
    UInt8 RewardIndex;
    UInt8 InventorySlotCount;
    UInt16 InventorySlotIndex[50];
)

CLIENT_PROTOCOL(S2C, NEWBIE_SUPPORT, 2319, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

// Social action (/dance, /sit...): EP42 sends 18 bytes: target u32, action u16, X, Y, then 4 bytes not identified.
CLIENT_PROTOCOL(C2S, SKILL_TO_ACTION, 310, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Data[12];
)

// Official EP42 capture (30/10/2026), 18 bytes: character u32, target u32, action u16, X, Y
CLIENT_PROTOCOL(S2C, SKILL_TO_ACTION, 311, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt32 TargetIndex;
    UInt16 ActionIndex;
    UInt8 X;
    UInt8 Y;
)

// Protetor de PC/PA/WEXP (ItemType 110, sender EP42 0x1408D5EA0): Count (u16) + Count x { SlotIndex (u16), Amount (u16) }
CLIENT_PROTOCOL_STRUCT(C2S_DATA_USE_ITEM_SAVER_INVENTORY_SLOT,
    UInt16 InventorySlotIndex;
    UInt16 Amount;
)

CLIENT_PROTOCOL(C2S, USE_ITEM_SAVER, 2773, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 InventorySlotCount;
    C2S_DATA_USE_ITEM_SAVER_INVENTORY_SLOT InventorySlots[0];
)

// Notificacao de mudanca de PC/DP (receptor EP42 0x14089CD64, 18 bytes): DP (i32 em +6) + DPDuration (u64 em +10)
CLIENT_PROTOCOL(S2C, NFY_CHANGE_DP, 2174, 0000,
    S2C_DATA_SIGNATURE;
    Int32 DP;
    UInt64 DPDuration;
)

CLIENT_PROTOCOL(C2S, OVERLORD_MASTERY_LEARN, 2763, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 MasteryIndex;
)

// Resposta do aprender (mesmo opcode do pedido): receptor EP42 0x1408b2810 -> 0x1402d8b7c(maestria, nivel), a mesma rotina das
// maestrias do INITIALIZE. Antes ia como 2764 e o cliente ficava esperando esta resposta (15/11: pontos nao distribuiam).
CLIENT_PROTOCOL(S2C, OVERLORD_MASTERY_SET, 2763, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 MasteryIndex;
    UInt8 Level;
)

// Reset das maestrias: receptor EP42 0x1408b27ec -> 0x1402d8350 grava o OP (u16 em +0x20) e 0x1402d6098 APAGA todas as maestrias.
// So vai no reset (2569 tipo 15); depois de aprender ele desfazia o nivel (15/11). Antes ia como 2766, que o cliente usa para outra coisa.
CLIENT_PROTOCOL(S2C, OVERLORD_POINT_SET, 2764, 0000,
    S2C_DATA_SIGNATURE;
    UInt16 OverlordPoint;
)

CLIENT_PROTOCOL(C2S, OVERLORD_MASTERY_RESET, 2569, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 Action;
    UInt8 Data[8];
)

CLIENT_PROTOCOL(S2C, OVERLORD_MASTERY_RESET, 2569, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
)

// Fim de um servico com Gems (receptor EP42 0x1408A7360 -> 0x140386864). 2 = Teletransporte Ilimitado (msg 1754); 5 = ponto registrado,
// com o ponto em Value (msg 1753).
CLIENT_PROTOCOL(S2C, GEM_SERVICE_ENDED, 2570, 0000,
    S2C_DATA_SIGNATURE;
    Int32 ServiceType;
    Int32 Value;
)

// Buff Platinum: tabela de graus (receptor EP42 0x1408B2B14). Depois das linhas vao DayCount x Int32 (opcoes de prazo) e o Int32 do
// desconto em %. Uma linha por tipo de Premium e grau.
CLIENT_PROTOCOL_STRUCT(S2C_DATA_PLATINUM_BUFF_CATALOG_ROW,
    Int32 ServiceType;
    Int32 Grade;
    Int32 SkillID;
    Int32 SkillLevel;
    Int32 PricePerDay;
    UInt8 Selectable;
)

CLIENT_PROTOCOL(S2C, PLATINUM_BUFF_CATALOG, 2766, 0000,
    S2C_DATA_SIGNATURE;
    Int32 RowCount;
    Int32 DayCount;
)

// Buff Platinum: grau atual e fim em epoch (receptor EP42 0x1408E97D0). O cliente procura a linha do 2766 e soma o buff sozinho.
CLIENT_PROTOCOL(S2C, PLATINUM_BUFF_STATE, 2767, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Grade;
    Int32 ExpiredAt;
)

// Nacao. Pedido do cliente EP42 (emissor 0x14090b03c, 19 bytes): slot do inventario ja sem o 0x33, nacao escolhida e se usa item.
// Janela do NPC (eventos 0x20b/0x2b8 em 0x1407f7350): nacao do roteiro do NPC e UseItem 0. Item de troca (tipo 170): exige ja ter
// nacao (msg 1063) e 10.000.000 de Alz (msg 1062), manda Nation 1 e UseItem 1. Resposta no receptor 0x1409093f4: Result 0 grava a
// nacao (+7) e desconta o Alz de +8; Result 1 mostra a msg 1062. S2C 357 (0x1409093a8) troca a nacao de outro personagem visivel.
CLIENT_PROTOCOL(C2S, NATION_CHANGE, 356, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 InventorySlotIndex;
    UInt8 Nation;
    UInt32 UseItem;
)

CLIENT_PROTOCOL(S2C, NATION_CHANGE, 356, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt8 Nation;
    UInt64 AlzSpent;
)

CLIENT_PROTOCOL(S2C, NFY_NATION_CHANGE, 357, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt8 Nation;
)

// Missao de Guerra: icone "Missao de Guerra ira comecar. Gostaria de participar?" (word 1044, janela 0x269FB20) no HUD de qualquer
// canal. Receptor EP42 0x1408C00A0: +6 canal de guerra (vai no C2S 681 ao confirmar), +11 1 mostra / 0 esconde, +15 taxa de entrada
// (sub_1405F4DA4; o dialogo de confirmacao e a msg 350 mostram o valor). Clicar abre "Deseja entrar no Mapa de Guerra?" (word 752).
CLIENT_PROTOCOL(S2C, NFY_WAR_ENTRY_NOTICE, 680, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 WorldID;
    UInt32 Unknown1;
    UInt32 Open;
    UInt64 Fee;
)

// Missao de Guerra: painel "Informacao" do mapa da guerra (WorldSvr/NationWarField.c). Receptor EP42 0x1408C2E60: +26/+30
// participantes de Capella/Procyon (sub_1405F11CC) e +18/+22 vagas (sub_1405F7A94); o painel (sub_14093F118, 0x2130190) mostra
// "participantes / (vagas + participantes)". +34..+100 estatisticas de um jogador e +101 a nacao
// dele: so quando +101 e a nacao de quem recebe o cliente le a linha do jogador (e o nome em +115 se +103). Com +101 = 0 so o placar.
// Linha do jogador (janela "Lista de Membros"): HasName 1 = entra ou atualiza, 0 = sai do grupo PartyNumber (0 = sem grupo).
// Pontuacao = Gold + (Attack + Defense + Heal + Craft) / 11000 + Capture + Bonus (sub_1405FE0C8); a posicao no ranking o proprio
// cliente calcula com quem ele conhece (sub_1405FCCFC). WorldID = mapa do jogador: no lobby vira a ordem de "Pode entrar".
CLIENT_PROTOCOL(S2C, NFY_WAR_SCORE, 604, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt32 Unknown1;
    Int32 EntryOrder;
    Int32 Vacancies[2];
    UInt32 Participants[2];
    Int64 Attack;
    Int64 Defense;
    Int64 Heal;
    Int32 Craft;
    Int32 Gold;
    Int32 Capture;
    Int32 Bonus;
    UInt8 Unknown2[8];
    Int32 Level;
    Int64 Exp;
    UInt32 Style; /* & 7 = classe, 0x800000 = classe 9 em diante */
    UInt16 PartyNumber;
    UInt8 IsLeader;
    UInt8 Nation;
    UInt8 WorldID;
    UInt8 HasName;
    UInt32 Unknown4;
    UInt8 Unknown5;
    UInt32 Unknown6;
    UInt8 Unknown7[2];
    UInt8 NameLength;
    Char Name[16];
)

// 603 fim da guerra (receptor 0x1408C0FA8, que le ate +416): para a barra de construcao e toca a animacao do resultado para a nacao de
// quem recebe (sub_14093D3A4). RegularEnd 0 = "Called Game" (war_called) antes da vitoria. Nations (0 = Capella, 1 = Procyon) e a metade
// esquerda da janela "Reportar" (leitores 0x1406014C4, 0x1406014A4 e 0x140601774).
CLIENT_PROTOCOL_STRUCT(S2C_DATA_WAR_RESULT_NATION,
    UInt32 Unknown1;
    Int32 Score;
    UInt32 Unknown2;
    Int64 Expense; /* Despesa Total */
    UInt8 Unknown3[112];
    Int32 Headquarters;
    Int32 Fortresses;
    Int32 TowersDestroyed;
    Int32 GuardiansDestroyed;
    Int32 EnemiesDefeated;
    Int32 TowersLeft;
    UInt8 Unknown4[32];
)

CLIENT_PROTOCOL(S2C, NFY_WAR_RESULT, 603, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Unknown1[6];
    UInt8 WinnerNation;
    UInt32 RegularEnd;
    UInt8 Unknown2[23];
    S2C_DATA_WAR_RESULT_NATION Nations[2];
)

// 616 metade direita da janela "Reportar": recorde pessoal e premios (receptor 0x1408C178C). O cliente soma WarExp ao WEXP dele, troca
// AP e AXP pelos valores daqui e mostra a diferenca; MedalScore tambem e o total atual.
CLIENT_PROTOCOL(S2C, NFY_WAR_REWARD, 616, 0000,
    S2C_DATA_SIGNATURE;
    Int64 VictoryAlz; /* conferido na janela em 01/01/2027: este e o "Bonus de Vitoria" */
    UInt32 Unknown1;
    Int64 RankingAlz;
    UInt8 Unknown2[5];
    Int64 WarExp;
    Int64 Attack;
    Int64 Defense;
    Int64 Heal;
    UInt32 Craft;
    UInt8 Unknown3[12];
    Int32 Kills;
    Int32 Deaths;
    Int64 ExtraAlz; /* so entra na Recompensa Total */
    UInt16 AP;
    UInt32 AXP;
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt32 Unknown4;
    Int32 MedalScore;
)

// 621 Recompensa da Nacao (receptor 0x1408C19F4; leitor 0x140602618). Vence quem tem a maioria de WarCount; vale com o relogio do cliente
// entre StartAt e EndAt (segundos UTC). Acende a bandeira da barra de icones e libera os teleportes de recompensa. Active 0 = ninguem.
CLIENT_PROTOCOL(S2C, NFY_NATION_REWARD, 621, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Active;
    Int32 WarCount;
    Int32 CapellaWins;
    Int32 ProcyonWins;
    Int64 StartAt;
    Int64 EndAt;
    UInt32 Unknown1;
    UInt8 WarMapID;
)

// 625 Despesa Pessoal (receptor 0x1408C353C): Alz gasto na guerra
CLIENT_PROTOCOL(S2C, NFY_WAR_EXPENSE, 625, 0000,
    S2C_DATA_SIGNATURE;
    Int64 Expense;
)

// 617 sair do campo (receptor 0x1408C2814): no mapa da batalha o cliente pede a volta ao lobby (C2S 244 com NpcID 64, emissor
// 0x1408FFAE8). Message 1..3 = msg 833..835 (premio); 0 = nenhuma.
CLIENT_PROTOCOL(S2C, NFY_WAR_LEAVE_FIELD, 617, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Message;
)

// 607 mudou de grupo ou de lider (receptor 0x1408C2B60); 623 pontos, abates e mortes de um jogador (0x1408C297C)
CLIENT_PROTOCOL(S2C, NFY_WAR_MEMBER_PARTY, 607, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt16 PartyNumber;
    UInt8 IsLeader;
)

CLIENT_PROTOCOL(S2C, NFY_WAR_MEMBER_SCORE, 623, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    Int64 Attack;
    Int64 Defense;
    Int64 Heal;
    Int32 Craft;
    Int32 Gold;
    Int32 Capture;
    Int32 Bonus;
    Int32 Kills;  /* +50, primeiro numero ao lado da caveira, azul (conferido na tela em 02/01/2027) */
    Int32 Deaths; /* +54, segundo numero, vermelho */
)

// Missao de Guerra: contador (WorldSvr/NationWar.c). Receptor EP42 0x1408C1A04 -> sub_1405F86A4(&unk_141502C00, +6, 1): o cliente
// grava prazo = agora + RemainingSeconds e conta para tras (sub_1405F7AC4); com 60 s ou menos ele avisa no canal de lobby.
// Tamanho oficial ainda nao capturado: o receptor so le +6.
CLIENT_PROTOCOL(S2C, NFY_WAR_TIMER, 600, 0000,
    S2C_DATA_SIGNATURE;
    Int32 RemainingSeconds;
)

// 599 prazo do lobby final (receptor 0x1408C2948: prazo = agora + Seconds - 60). Vencido, a janela 44300000 do cliente escolhe na lista do
// S2C 2112 o canal de onde o jogador veio e pede a troca a cada quadro (sub_1405F8E5C). Sem este pacote o prazo e zero: ja vencido.
CLIENT_PROTOCOL(S2C, NFY_WAR_RETURN_TIMER, 599, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Seconds;
)

// Missao de Guerra, Nucleo do Legado (WorldSvr/OnNationWarCore.c). O Nucleo e um NPC do mapa: o cliente acha a fortaleza pelo core_id
// do War.enc e decide a janela pelo dono (S2C 650) e pela Barreira/Guardiao vivos, procurados pelo indice do monstro (barrier_mmid e
// guard_mmid). FortID = fort_id. Enquanto a resposta nao chega o cliente nao manda outro pedido (byte_141054534).
// 651 capturar (sender 0x1408C4298, receptor 0x1408C2AB4 -> sub_14093BBD8): 0 msg 800, 17 msg 801 (ha Barreira), 18 msg 802, 19 msg 803.
CLIENT_PROTOCOL(C2S, REQ_WAR_CORE_CAPTURE, 651, 0000,
    C2S_DATA_SIGNATURE;
    Int32 FortID;
)

CLIENT_PROTOCOL(S2C, REQ_WAR_CORE_CAPTURE, 651, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

// 652 criar a Barreira (receptor 0x1408C2040 -> sub_14093B9E4): 0 msg 791, 17 msg 793 (ja existe), 18 msg 792 (nacao).
CLIENT_PROTOCOL(C2S, REQ_WAR_CREATE_BARRIER, 652, 0000,
    C2S_DATA_SIGNATURE;
    Int32 FortID;
)

CLIENT_PROTOCOL(S2C, REQ_WAR_CREATE_BARRIER, 652, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
)

// 653 criar o Guardiao (receptor 0x1408C2070 -> sub_14093BA2C). PayType 1 = Alz (guard_alz), 0 = pontos de guerra (guard_point).
// 0 msg 794, 17 msg 798 (ja existe), 18 msg 795 (nacao), 19 msg 799 (lider), 20 msg 797 (pontos), 21 msg 796 (sem Barreira), 23 msg 79 (Alz).
CLIENT_PROTOCOL(C2S, REQ_WAR_CREATE_GUARDIAN, 653, 0000,
    C2S_DATA_SIGNATURE;
    Int32 FortID;
    Int32 PayType;
)

CLIENT_PROTOCOL(S2C, REQ_WAR_CREATE_GUARDIAN, 653, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

// 654: o cliente so usa a resposta para liberar o proximo pedido (0x1408C1628).
CLIENT_PROTOCOL(C2S, REQ_WAR_CORE_RELEASE, 654, 0000,
    C2S_DATA_SIGNATURE;
    Int32 FortID;
)

CLIENT_PROTOCOL(S2C, REQ_WAR_CORE_RELEASE, 654, 0000,
    S2C_DATA_SIGNATURE;
    Int32 FortID;
)

// Dono de cada fortaleza (receptor 0x1408C153C): Count registros de 5 bytes.
CLIENT_PROTOCOL(S2C, NFY_WAR_FORT_OWNERS, 650, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Count;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_NFY_WAR_FORT_OWNER_INDEX,
    Int32 FortID;
    UInt8 Nation;
)

// Fortaleza sob ataque (receptor 0x1408C1658 -> sub_14093AAB8): +14 = nacao que ataca; o cliente escolhe a mensagem e marca o mapa.
CLIENT_PROTOCOL(S2C, NFY_WAR_FORT_ATTACKED, 655, 0000,
    S2C_DATA_SIGNATURE;
    Int32 FortID;
    UInt32 Unknown1;
    UInt8 AttackerNation;
)

// Placar da nacao (receptor 0x1408C2908 -> sub_1405F4E54). Reason/CharacterIndex/FortID so escolhem a mensagem do cliente; Reason 0 = sem
// mensagem.
CLIENT_PROTOCOL(S2C, NFY_WAR_NATION_SCORE, 612, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Nation;
    Int32 Score;
    Int32 Delta;
    Int32 Reason;
    UInt32 CharacterIndex;
    Int32 FortID;
)

// Pontos de guerra da nacao, gastos no Guardiao (receptor 0x1408C2600 -> sub_1405F4E40). Reason 7 = msg 343 "{0} pontos foram ganhos
// automaticamente".
CLIENT_PROTOCOL(S2C, NFY_WAR_NATION_POINTS, 613, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Nation;
    Int32 Points;
    Int32 Delta;
    Int32 Reason;
    UInt32 CharacterIndex;
)

// Alz gasto na guerra (receptor 0x1408C0EE8): +14 novo saldo. Reason 20 = msg 360 (conserto de torre).
CLIENT_PROTOCOL(S2C, NFY_WAR_ALZ, 614, 0000,
    S2C_DATA_SIGNATURE;
    Int64 Delta;
    UInt64 Alz;
    Int32 Reason;
)

// Missao de Guerra, Torres Arcanas (WorldSvr/NationWarTower.c). No cliente a torre e uma entidade propria (tipo 5 nos alvos das skills),
// achada pelo TowerIndex, um numero que o servidor escolhe. TowerID = id do force_tower e PanelID = ftpanel_id, os dois do War.enc.
CLIENT_PROTOCOL_ENUM(
    WAR_TOWER_ENTITY_TYPE = 5,
    WAR_TOWER_STATE_READY = 0,
    WAR_TOWER_STATE_BUILDING = 1,
    WAR_TOWER_STATE_REPAIRING = 2,
    WAR_TOWER_DESPAWN_DESTROYED = 1, /* explode */
    WAR_TOWER_DESPAWN_CANCELED = 2   /* some e solta quem construia */
)

// 198 lista de torres (receptor 0x140907E84): Count registros de 96 bytes. EntityType 6 e 7 no mesmo lugar sao outros objetos.
CLIENT_PROTOCOL_STRUCT(S2C_DATA_WAR_TOWER_INDEX,
    UInt32 TowerIndex;
    UInt8 EntityType;
    UInt16 TowerID;
    UInt8 X;
    UInt8 Y;
    UInt64 HP;
    UInt64 MaxHP;
    UInt8 Nation;
    UInt8 State;
    UInt32 BuilderIndex;
    UInt8 PanelID;
    UInt8 Unknown1[64];
)

CLIENT_PROTOCOL(S2C, WAR_TOWERS_SPAWN, 198, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Count;
    S2C_DATA_WAR_TOWER_INDEX Data[0];
)

// 199 (receptor 0x1409038D4)
CLIENT_PROTOCOL(S2C, WAR_TOWER_DESPAWN, 199, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 TowerIndex;
    UInt8 DespawnType;
    UInt8 EntityType;
)

// 660 construir no painel selecionado (sender 0x1408C43A8, receptor 0x1408C1D4C). PayType 1 = Alz, 2 = pontos de guerra.
// 17 msg 836, 18 msg 837, 19 msg 838, 20 msg 839, 21 msg 840, 22 msg 841 (Alz), 23 msg 842 (pontos), 24 msg 843 (painel de outra nacao),
// 32 msg 1053, 33 msg 1366 (moto/prancha), 34 msg 1371; outro = msg 844. Com 0 a torre ja aparece para quem constroi e BuildTime (em segundos) enche a barra.
CLIENT_PROTOCOL(C2S, REQ_WAR_TOWER_BUILD, 660, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 TowerID;
    UInt8 PanelID;
    UInt8 PayType;
)

CLIENT_PROTOCOL(S2C, REQ_WAR_TOWER_BUILD, 660, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    Int32 BuildTime;
    UInt32 TowerIndex;
    UInt8 EntityType;
    UInt16 TowerID;
    UInt8 X;
    UInt8 Y;
    UInt64 HP;
    UInt64 MaxHP;
    UInt8 Nation;
    UInt8 State;
    UInt32 BuilderIndex;
    UInt8 PanelID;
)

// 661 construir com o item Painel Movel (sender 0x1408C42E8, receptor 0x1408C1A74; mesmo formato do 660 na resposta)
CLIENT_PROTOCOL(C2S, REQ_WAR_TOWER_BUILD_MOBILE, 661, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 TowerID;
    UInt8 PayType;
    UInt16 SlotIndex;
    UInt8 X;
    UInt8 Y;
)

CLIENT_PROTOCOL(S2C, REQ_WAR_TOWER_BUILD_MOBILE, 661, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    Int32 BuildTime;
    UInt32 TowerIndex;
    UInt8 EntityType;
    UInt16 TowerID;
    UInt8 X;
    UInt8 Y;
    UInt64 HP;
    UInt64 MaxHP;
    UInt8 Nation;
    UInt8 State;
    UInt32 BuilderIndex;
    UInt8 PanelID; /* 0: a torre fica em X,Y */
)

// 662 torre pronta (receptor 0x1408C1430)
CLIENT_PROTOCOL(S2C, NFY_WAR_TOWER_BUILT, 662, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 TowerIndex;
)

// 663 consertar (sender 0x1408C4448, receptor 0x1408C2634): 18 msg 850, 21 msg 851 (inimiga), 22 msg 849 (Alz).
CLIENT_PROTOCOL(C2S, REQ_WAR_TOWER_REPAIR, 663, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 TowerIndex;
)

CLIENT_PROTOCOL(S2C, REQ_WAR_TOWER_REPAIR, 663, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

// 664 vida da torre no conserto, para os outros (receptor 0x1408C2714); 665 o mesmo para quem conserta, com o saldo de Alz (0x1408C2800).
// State 2 = consertando, 0 = acabou.
CLIENT_PROTOCOL(S2C, NFY_WAR_TOWER_REPAIR, 664, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 TowerIndex;
    UInt8 State;
    UInt64 HP;
)

CLIENT_PROTOCOL(S2C, NFY_WAR_TOWER_REPAIR_SELF, 665, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 TowerIndex;
    UInt8 State;
    UInt64 HP;
    UInt64 Alz;
)

// 666 cancelar a construcao ou o conserto (sender 0x1408C3D6C, receptor 0x1408C10CC): 17 msg 846 (nada em andamento)
CLIENT_PROTOCOL(C2S, REQ_WAR_TOWER_CANCEL, 666, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 TowerIndex;
)

CLIENT_PROTOCOL(S2C, REQ_WAR_TOWER_CANCEL, 666, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

// 667 conserto interrompido (receptor 0x1408C1180)
CLIENT_PROTOCOL(S2C, NFY_WAR_TOWER_REPAIR_END, 667, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 TowerIndex;
)

// 668 torres da propria nacao no mapa (receptor 0x1408C2450); 669 tira o painel do mapa (0x1408C125C)
CLIENT_PROTOCOL_STRUCT(S2C_DATA_NFY_WAR_TOWER_MAP_INDEX,
    Int32 TowerID;
    UInt32 TowerIndex;
    UInt8 PanelID;
)

CLIENT_PROTOCOL(S2C, NFY_WAR_TOWER_MAP, 668, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Count;
    S2C_DATA_NFY_WAR_TOWER_MAP_INDEX Data[0];
)

CLIENT_PROTOCOL(S2C, NFY_WAR_TOWER_MAP_REMOVE, 669, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 PanelID;
)

// 670 teleporte entre torres (sender 0x1408C4528, receptor 0x1408C2B18): 0 msg 804 + espera, 17 msg 805 (desativada), 18 msg 807 (aguarde),
// 19 msg 806 (morto), 20 msg 808, 21 msg 810 (ja esperando), 22 msg 809 (longe)
CLIENT_PROTOCOL(C2S, REQ_WAR_TOWER_TELEPORT, 670, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 SourceIndex;
    UInt32 TargetIndex;
)

CLIENT_PROTOCOL(S2C, REQ_WAR_TOWER_TELEPORT, 670, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    Int32 Seconds;
)

// 671 ressuscitar numa torre (sender 0x1408C44CC, receptor 0x1408C2AD0): 17 msg 812 (desativada), 18 msg 813, 19 msg 814 (vivo), 20 msg 815
CLIENT_PROTOCOL(C2S, REQ_WAR_TOWER_REVIVE, 671, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 TargetIndex;
)

CLIENT_PROTOCOL(S2C, REQ_WAR_TOWER_REVIVE, 671, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    Int32 Seconds;
)

// 750 janela "Troca de WEXP" (sender 0x1408C4638, receptor 0x1408C3830). As tres quantidades aceitas voltam na resposta: com elas o
// cliente soma a EXP e a honra e desconta o WEXP sozinho; a EXP de tecnica ele so anuncia. Tudo zero = msg 1570 "Falha ao trocar WEXP"
CLIENT_PROTOCOL(C2S, TRADE_WEXP, 750, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 NpcID;
    UInt16 ExpCount;
    UInt16 HonorCount;
    UInt16 SkillExpCount;
)

CLIENT_PROTOCOL(S2C, TRADE_WEXP, 750, 0000,
    S2C_DATA_SIGNATURE;
    UInt16 ExpCount;
    UInt16 HonorCount;
    UInt16 SkillExpCount;
)

// 711 ataque da torre (receptor 0x140909D80): SourceType 5 = torre; 712 efeito da torre de fortalecer/enfraquecer (0x1408C3A30)
CLIENT_PROTOCOL_STRUCT(S2C_DATA_NFY_WAR_TOWER_ATTACK_INDEX,
    UInt8 AttackType;
    UInt32 CharacterIndex;
    UInt8 TargetType;
    UInt8 IsDead;
    UInt64 HP;
    UInt64 Unknown1;
    Int32 Damage;
)

CLIENT_PROTOCOL(S2C, NFY_WAR_TOWER_ATTACK, 711, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 TowerIndex;
    UInt16 Unknown1;
    UInt8 SourceType;
    UInt8 Unknown2;
    UInt64 TowerHP;
    UInt32 Unknown3;
    UInt8 Unknown4;
    UInt8 Count;
    S2C_DATA_NFY_WAR_TOWER_ATTACK_INDEX Data[0];
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_NFY_WAR_TOWER_BUFF_INDEX,
    UInt64 Duration;
    UInt32 CharacterIndex;
    UInt8 TargetType;
)

CLIENT_PROTOCOL(S2C, NFY_WAR_TOWER_BUFF, 712, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 TowerIndex;
    UInt8 SourceType;
    UInt16 SkillID;
    UInt16 SkillLevel;
    UInt8 Unknown1;
    UInt8 Count;
    S2C_DATA_NFY_WAR_TOWER_BUFF_INDEX Data[0];
)

// Merito (Insignia). Layouts do breaklee conferidos nos receptores EP42 (sucesso em +6 em 0x1408cefbc/0x1408d18e4; item em +7/+0xf em
// 0x1408d16bc). Platina 2832-2839 e Diamante 3034-3040 tem receptores pareados (mesmas rotinas): cancelar do Diamante = 3037.
CLIENT_PROTOCOL(C2S, MERIT_MEDAL_EVALUATION, 2543, 0000,
    C2S_DATA_SIGNATURE;
    Int16 InventorySlotIndex;
)

CLIENT_PROTOCOL(S2C, MERIT_MEDAL_EVALUATION, 2543, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
    UInt64 ItemID;
    UInt64 ItemOptions;
)

CLIENT_PROTOCOL(C2S, MERIT_MEDAL_RESET, 2544, 0000,
    C2S_DATA_SIGNATURE;
    Int16 InventorySlotIndex;
)

CLIENT_PROTOCOL(S2C, MERIT_MEDAL_RESET, 2544, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
    UInt64 ItemID;
    UInt64 ItemOptions;
)

// Emissor EP42 0x1408d66c4: u32 quantidade em +10, u32 tamanho (4n) em +14 e n x u32 slot (ja sem o 0x33) a partir de +18 (o breaklee
// tinha u8 na quantidade)
CLIENT_PROTOCOL(C2S, MERIT_MEDAL_REGISTRATION, 2545, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 InventorySlotCount;
    UInt32 PayloadLength;
    UInt32 InventorySlotIndex[0];
)

CLIENT_PROTOCOL(S2C, MERIT_MEDAL_REGISTRATION, 2545, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
    UInt32 GoldMeritPoints;
    UInt32 PlatinumMeritPoints;
    UInt32 DiamondMeritPoints;
)

CLIENT_PROTOCOL(C2S, MERIT_MASTERY_TRAIN, 2547, 0000,
    C2S_DATA_SIGNATURE;
    Int32 MasteryIndex;
    Int32 TargetLevel;
)

CLIENT_PROTOCOL(S2C, MERIT_MASTERY_TRAIN, 2547, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
    UInt32 MeritPoints;
)

CLIENT_PROTOCOL(C2S, MERIT_GRADE_UP, 2832, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 InventorySlotCount;
    UInt16 InventorySlots[0];
)

CLIENT_PROTOCOL(S2C, MERIT_GRADE_UP, 2832, 0000,
    S2C_DATA_SIGNATURE;
    Int8 Result;
)

CLIENT_PROTOCOL(C2S, MERIT_OPEN_SLOT, 2833, 0000,
    C2S_DATA_SIGNATURE;
    Int32 MasteryIndex;
    UInt16 MaterialSlotCount1;
    UInt16 MaterialSlotCount2;
    UInt16 MaterialSlotIndex[0];
)

CLIENT_PROTOCOL(S2C, MERIT_OPEN_SLOT, 2833, 0000,
    S2C_DATA_SIGNATURE;
    Int8 Result;
    Int32 MasteryIndex;
    UInt64 UnlockTime; // 32 bits baixos: hora da liberacao; altos: hora atual (breaklee)
)

CLIENT_PROTOCOL(S2C, MERIT_OPEN_SLOT_DONE, 2834, 0000,
    S2C_DATA_SIGNATURE;
    Int32 MasteryIndex;
)

CLIENT_PROTOCOL(C2S, MERIT_OPEN_SLOT_CANCEL, 2835, 0000,
    C2S_DATA_SIGNATURE;
    Int32 MasteryIndex;
)

CLIENT_PROTOCOL(S2C, MERIT_OPEN_SLOT_CANCEL, 2835, 0000,
    S2C_DATA_SIGNATURE;
    Int8 Result;
)

CLIENT_PROTOCOL(C2S, MERIT_SET_PAGE, 2838, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 MemorizeIndex;
)

CLIENT_PROTOCOL(S2C, MERIT_SET_PAGE, 2838, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    Int32 MeritPoints;
)

CLIENT_PROTOCOL(C2S, MERIT_GRANT_SPECIAL, 2839, 0000,
    C2S_DATA_SIGNATURE;
    Int32 CategoryIndex;
    UInt16 InventorySlotCount;
    UInt16 InventorySlotIndex[0];
)

CLIENT_PROTOCOL(S2C, MERIT_GRANT_SPECIAL, 2839, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    struct _RTMeritSpecialSlot SpecialMasterySlots[2];
)

CLIENT_PROTOCOL(C2S, DIAMOND_MERIT_GRADE_UP, 3034, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 InventorySlotCount;
    UInt16 InventorySlots[0];
)

CLIENT_PROTOCOL(S2C, DIAMOND_MERIT_GRADE_UP, 3034, 0000,
    S2C_DATA_SIGNATURE;
    Int8 Result;
)

CLIENT_PROTOCOL(C2S, DIAMOND_MERIT_OPEN_SLOT, 3035, 0000,
    C2S_DATA_SIGNATURE;
    Int32 MasteryIndex;
    UInt16 MaterialSlotCount1;
    UInt16 MaterialSlotCount2;
    UInt16 MaterialSlotIndex[0];
)

CLIENT_PROTOCOL(S2C, DIAMOND_MERIT_OPEN_SLOT, 3035, 0000,
    S2C_DATA_SIGNATURE;
    Int8 Result;
    Int32 MasteryIndex;
    UInt64 UnlockTime;
)

CLIENT_PROTOCOL(S2C, DIAMOND_MERIT_OPEN_SLOT_DONE, 3036, 0000,
    S2C_DATA_SIGNATURE;
    Int32 MasteryIndex[3];
)

CLIENT_PROTOCOL(C2S, DIAMOND_MERIT_OPEN_SLOT_CANCEL, 3037, 0000,
    C2S_DATA_SIGNATURE;
    Int32 MasteryIndex;
)

CLIENT_PROTOCOL(S2C, DIAMOND_MERIT_OPEN_SLOT_CANCEL, 3037, 0000,
    S2C_DATA_SIGNATURE;
    Int8 Result;
)

CLIENT_PROTOCOL(C2S, DIAMOND_MERIT_SET_PAGE, 3039, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 MemorizeIndex;
)

CLIENT_PROTOCOL(S2C, DIAMOND_MERIT_SET_PAGE, 3039, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    Int32 MeritPoints;
)

CLIENT_PROTOCOL(C2S, DIAMOND_MERIT_GRANT_SPECIAL, 3040, 0000,
    C2S_DATA_SIGNATURE;
    Int32 CategoryIndex;
    UInt16 InventorySlotCount;
    UInt16 InventorySlotIndex[0];
)

CLIENT_PROTOCOL(S2C, DIAMOND_MERIT_GRANT_SPECIAL, 3040, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    Int32 Points;
    struct _RTMeritSpecialSlot SpecialMasterySlots[3];
)

CLIENT_PROTOCOL(S2C, NFY_FORCE_WING_GRADE, 2788, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt8 ForceWingGrade;
)

CLIENT_PROTOCOL(S2C, NFY_FORCE_WING_UPDATE, 2789, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Status;
    UInt8 ForceWingGrade;
    UInt8 ForceWingLevel;
    Int64 ForceWingExp;
    Int64 Unknown1;
    UInt32 TrainingPointCount;
)

CLIENT_PROTOCOL(C2S, FORCE_WING_LEVEL_UP, 2790, 0000,
    C2S_DATA_SIGNATURE;
    Int32 ItemStackCount1;
    UInt16 InventorySlotCount1;
    Int32 ItemStackCount2;
    UInt16 InventorySlotCount2;
    UInt16 InventorySlotIndex[0];
)

CLIENT_PROTOCOL(S2C, FORCE_WING_LEVEL_UP, 2790, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
    UInt8 ForceWingGrade;
    UInt8 ForceWingLevel;
    Int64 ForceWingExp;
    Int64 Unknown1;
    UInt32 AddedTrainingPointCount;
)

CLIENT_PROTOCOL(C2S, SET_FORCEWING_PRESET_SLOT, 2792, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 PresetPageIndex;
    UInt8 PresetSlotIndex;
    UInt8 TrainingSlotIndex;
)

CLIENT_PROTOCOL(S2C, SET_FORCEWING_PRESET_SLOT, 2792, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
)

CLIENT_PROTOCOL(C2S, ADD_FORCEWING_TRAINING_LEVEL, 2793, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 PresetPageIndex;
    UInt8 PresetSlotIndex;
    UInt8 TrainingSlotIndex;
    Int32 AddedTrainingLevel;
)

CLIENT_PROTOCOL(S2C, ADD_FORCEWING_TRAINING_LEVEL, 2793, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
    Int32 RemainingTrainingPointCount;
    UInt8 TrainingLevel;
)

CLIENT_PROTOCOL(C2S, SET_ACTIVE_FORCEWING_PRESET, 2794, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 PresetPageIndex;
)

CLIENT_PROTOCOL(S2C, SET_ACTIVE_FORCEWING_PRESET, 2794, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
)

CLIENT_PROTOCOL_STRUCT(C2S_FORCE_WING_INVENTORY_SLOT,
    UInt16 ItemStackSize;
    UInt16 InventorySlotIndex;
)

CLIENT_PROTOCOL(C2S, FORCE_WING_GRADE_UP, 2837, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 InventorySlotCount;
    C2S_FORCE_WING_INVENTORY_SLOT InventorySlots[0];
)

CLIENT_PROTOCOL(S2C, FORCE_WING_GRADE_UP, 2837, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
    UInt8 ForceWingGrade;
    UInt8 ForceWingLevel;
    Int64 ForceWingExp;
    Int64 Unknown1;
    UInt32 AddedTrainingPointCount;
)

CLIENT_PROTOCOL(C2S, ROLL_FORCEWING_ARRIVAL_SKILL, 2965, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 SkillSlotIndex;
    UInt32 Unknown1;
    UInt16 InventorySlotCount;
    UInt16 InventorySlotIndex[0];
)

CLIENT_PROTOCOL(S2C, ROLL_FORCEWING_ARRIVAL_SKILL, 2965, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
    struct _RTForceWingArrivalSkillSlot SkillSlot;
)

CLIENT_PROTOCOL(C2S, CHANGE_FORCEWING_ARRIVAL_SKILL, 2966, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, CHANGE_FORCEWING_ARRIVAL_SKILL, 2966, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Success;
)

// Respostas dos servicos 2569 da Asa (receptores EP42 registrados em 0x14023dfb4): 2795 (0x14023f7f8) zera o treino da pagina aberta
// (+0x22C) e grava os pontos; 2967 (0x14023f6c8) abre a pagina pedida (+0x230), passa a mostra-la e grava os pontos dela.
CLIENT_PROTOCOL(S2C, FORCEWING_TRAINING_RESET, 2795, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 TrainingPointCount;
)

CLIENT_PROTOCOL(S2C, FORCEWING_PRESET_OPEN, 2967, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 TrainingPointCount;
)

CLIENT_PROTOCOL(C2S, SET_FORCEWING_TRAINING_SLOT_FLAGS, 2968, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Flags[RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_SIZE];
)

CLIENT_PROTOCOL(S2C, NFY_MYTH_EXP, 2929, 0000,
    S2C_DATA_SIGNATURE;
    Int64 Exp;
    Int64 Oxp;
    Int64 Mxp;
    Int32 Axp;
    UInt16 AP;
    UInt64 TotalAxp;
)

// Dominio Mitico EP42 v681 (CabalMain 0x244ab0 / 0x244d64 / 0x2450dc e receptores 0x242c1c / 0x2438ec / 0x244438)
CLIENT_PROTOCOL(C2S, MYTH_SLOT_LEARN, 2959, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 PageIndex;
    UInt8 SlotIndex;
)

CLIENT_PROTOCOL(S2C, MYTH_SLOT_LEARN, 2959, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Points;
    Int32 HolyPower;
    UInt8 PageIndex;
    UInt8 SlotIndex;
    UInt8 Tier;
    UInt8 Grade;
    Int32 ForceID;
    Int32 Value;
    Int32 ValueType;
    Int32 StigmaGrade;
    Int32 StigmaExp;
    UInt32 Result;
)

CLIENT_PROTOCOL(C2S, MYTH_SLOT_RESTORE, 2960, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 RestoreFlag;
    UInt8 PageIndex;
    UInt8 SlotIndex;
    Int32 ItemSlotCount;
    UInt16 InventorySlots[0];
)

CLIENT_PROTOCOL(S2C, MYTH_SLOT_RESTORE, 2960, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 PageIndex;
    UInt8 SlotIndex;
    UInt8 Tier;
    UInt8 Grade;
    Int32 ForceID;
    Int32 Value;
    Int32 ValueType;
    Int32 HolyPower;
    UInt32 Result;
)

CLIENT_PROTOCOL(C2S, MYTH_LOCK_OPEN, 2961, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 PageIndex;
    UInt8 LockGroup;
)

CLIENT_PROTOCOL(S2C, MYTH_LOCK_OPEN, 2961, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 PageIndex;
    UInt8 LockGroup;
    UInt32 Result;
)

CLIENT_PROTOCOL(S2C, NFY_MYTH_POINTS, 2962, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Points;
)

CLIENT_PROTOCOL(S2C, NFY_MYTH_EXP_SYNC, 2963, 0000,
    S2C_DATA_SIGNATURE;
    UInt64 Exp;
)

/* Dominio Mitico automatico (MythAuto.c). Pacotes proprios deste servidor, usados pela janela Auto da CabalBypass.dll
 * (dll/mythauto.c no projeto CabalLauncher: os dois lados precisam ter o mesmo layout). O cliente oficial nao usa 4001/4002. */
#define MYTH_AUTO_MAX_FORCES 3
#define MYTH_AUTO_MAX_OPTIONS 10
#define MYTH_AUTO_MAX_GRADES 10

CLIENT_PROTOCOL_ENUM(
    MYTH_AUTO_ACTION_START = 1,
    MYTH_AUTO_ACTION_STOP = 2,
    MYTH_AUTO_ACTION_QUERY = 3
)
CLIENT_PROTOCOL_ENUM(
    MYTH_AUTO_STATE_RUNNING = 1,
    MYTH_AUTO_STATE_FOUND = 2,
    MYTH_AUTO_STATE_STOPPED = 3,
    MYTH_AUTO_STATE_REFUSED = 4
)
CLIENT_PROTOCOL_STRUCT(S2C_MYTH_AUTO_OPTION,
    UInt32 ForceID;
    UInt8 ValueType;
    UInt8 MaxGrade;
    Int32 Values[MYTH_AUTO_MAX_GRADES];
    UInt32 Weights[MYTH_AUTO_MAX_GRADES];
)
CLIENT_PROTOCOL(C2S, MYTH_AUTO, 4001, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Action;
    UInt8 PageIndex;
    UInt8 SlotIndex;
    UInt8 MinGrade;
    UInt8 ForceCount;
    UInt32 ForceIDs[MYTH_AUTO_MAX_FORCES];
    UInt32 Budget;
)
CLIENT_PROTOCOL(S2C, MYTH_AUTO, 4001, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 State;
    UInt8 PageIndex;
    UInt8 SlotIndex;
    UInt8 Grade;
    UInt8 ValueType;
    UInt32 ForceID;
    Int32 Value;
    UInt32 Attempts;
    UInt32 Spent;
    Int32 Points;
    Char Text[120];
)
CLIENT_PROTOCOL(S2C, MYTH_AUTO_OPTIONS, 4002, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 PageIndex;
    UInt8 SlotIndex;
    UInt8 OptionCount;
    UInt16 CostPoint;
    Int32 Points;
    UInt32 TotalWeight;
    S2C_MYTH_AUTO_OPTION Options[MYTH_AUTO_MAX_OPTIONS];
)

/* Painel de GM (GMItems.c). Pacote proprio deste servidor, usado pela CabalBypass.dll (dll/gmpanel.c no projeto CabalLauncher: os dois
 * lados precisam ter o mesmo layout). So responde a GM. */
CLIENT_PROTOCOL_ENUM(
    GM_PANEL_ACTION_ITEM = 1, /* opcoes possiveis de um item */
    GM_PANEL_ACTION_SLOT = 2, /* item que esta no slot do jogador, com as opcoes possiveis */
    GM_PANEL_ACTION_CHARACTER = 4, /* valores do personagem; a resposta e o S2C 4004 */
    GM_PANEL_ACTION_STATE = 3 /* so os comandos ligados: o cliente anda e colide por conta propria, a DLL aplica nele */
)
CLIENT_PROTOCOL_ENUM(
    GM_PANEL_KIND_NONE = 0,      /* sem opcoes */
    GM_PANEL_KIND_EQUIPMENT = 1, /* 1 opcao epica e ate 3 slots */
    GM_PANEL_KIND_OPTIONS = 2,   /* so opcoes com nivel (unico: 3, acessorio: 4) */
    GM_PANEL_KIND_CRAFT = 3      /* Artesao/Mestre: 1 opcao do S2C 4005 e ate 3 slots; Positions = campos (4 ou 1) */
)
CLIENT_PROTOCOL_STRUCT(S2C_GM_PANEL_OPTION,
    UInt16 Code;           /* 0 = indice vazio */
    Int16 SlotValues[3];   /* ocupando 1, 2 e 3 slots */
    Int16 LevelValues[7];  /* niveis 1..7 */
)
CLIENT_PROTOCOL(C2S, GM_PANEL, 4003, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Action;
    UInt32 ItemID;
    UInt16 SlotIndex;
    Char Player[17];
)
CLIENT_PROTOCOL(S2C, GM_PANEL, 4003, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Action;
    UInt8 Found;
    UInt8 Kind;
    UInt8 Positions;
    UInt8 HasLevels; /* aceita refino, extremo e divino */
    UInt16 SlotIndex;
    UInt32 ItemID;
    UInt32 StackLimit; /* 1 = nao empilha */
    UInt32 Quantity;
    UInt64 Serial;
    UInt64 ItemOptions;
    S2C_GM_PANEL_OPTION Options[15]; /* indice 1..15 */
    UInt8 GMFlags;           /* RUNTIME_CHARACTER_GM_FLAG_*: 1 invisivel, 2 god, 4 atravessar */
    Float32 SpeedMultiplier; /* 0 = desligado */
)
/* Aba Personagem do painel (GMCharacter.c). Ordem: nivel, Alz, Gems, atributos, tecnica, AP, Miticos, honra,
   grau da classe, grau e nivel de tecnica, WEXP, PC, FOR, DES, INT, nivel e pontos Overlord */
CLIENT_PROTOCOL(S2C, GM_PANEL_CHARACTER, 4004, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Found;
    Char Name[17];
    UInt8 OverlordLevel;
    UInt64 Values[18];
    UInt64 Maximums[18];
)
/* Opcoes prontas de um item Artesao/Mestre (meister.enc, pelo grau de criacao). Vai antes do S2C 4003 do mesmo item */
CLIENT_PROTOCOL_STRUCT(S2C_GM_PANEL_CRAFT_OPTION,
    UInt8 ID;    /* 1..127, gravado no item com 0x80 */
    UInt8 Color; /* 1 Artesao, 2 Artesao especial, 3 Mestre */
    UInt16 Codes[3]; /* 0 = sem efeito */
    Int16 Values[3];
)
CLIENT_PROTOCOL(S2C, GM_PANEL_CRAFT, 4005, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 ItemID;
    UInt8 Count;
    S2C_GM_PANEL_CRAFT_OPTION Options[96];
)

/* Entrega da recompensa do Renascimento Mitico (receptor EP42 0x14024485c em SocMgrMythLevelProc.cpp):
 * UInt32 ItemCount em +0x06, seguido de registros de 22 bytes (S2C_NFY_CREATE_ITEM_SLOT) a partir de +0x0A.
 * Ao final (0x140244a82..0x140244aab), o receptor chama ResetItemActionLock(0x1414ff950, 0) e destrava coleta/inventario
 * mesmo quando ItemCount == 0. */
CLIENT_PROTOCOL(S2C, NFY_MYTH_REBIRTH_REWARD, 2964, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 ItemCount;
    S2C_NFY_CREATE_ITEM_SLOT Items[0];
)

// Party Quest & Dungeon Trigger protocols (opcodes 371-379, 2115)
CLIENT_PROTOCOL(C2S, PARTY_QUEST_OPEN, 371, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 QuestIndex;
    UInt8 QuestSlotIndex;
    UInt16 SlotIndex;
)

CLIENT_PROTOCOL(S2C, PARTY_QUEST_OPEN, 371, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

CLIENT_PROTOCOL(C2S, PARTY_QUEST_CLOSE, 372, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 QuestIndex;
    UInt8 QuestSlotIndex;
    UInt8 SlotCount;
    UInt16 Slots[0];
)

CLIENT_PROTOCOL(S2C, PARTY_QUEST_CLOSE, 372, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

CLIENT_PROTOCOL(C2S, PARTY_QUEST_ACTION, 373, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 QuestSlotIndex;
    UInt16 QuestIndex;
    Int32 NpcSetIndex;
    UInt8 ActionCount;
    UInt8 Actions[0];
)

CLIENT_PROTOCOL(S2C, PARTY_QUEST_ACTION, 373, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt16 QuestIndex;
    UInt16 FlagNPC;
    Int32 NpcSetIndex;
)

CLIENT_PROTOCOL(C2S, PARTY_QUEST_LOOT, 374, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 ItemIndex;
    UInt16 UniqueKey;
    UInt64 ItemKind;
    UInt16 SlotIndex;
)

CLIENT_PROTOCOL(S2C, PARTY_QUEST_LOOT, 374, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt64 ItemKind;
    UInt64 ItemOptions;
    UInt16 SlotIndex;
    UInt32 Unknown1;
)

CLIENT_PROTOCOL(S2C, NFY_PARTY_QUEST_OPEN, 375, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 QuestSlotIndex;
    UInt16 QuestIndex;
)

CLIENT_PROTOCOL(S2C, NFY_PARTY_QUEST_CLOSE, 376, 0000,
    S2C_DATA_SIGNATURE;
    UInt16 QuestIndex;
    UInt8 QuestSlotIndex;
    UInt16 RewardSlotIndex;
)

CLIENT_PROTOCOL(S2C, NFY_PARTY_QUEST_ACTION, 377, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 QuestSlotIndex;
    UInt16 QuestIndex;
    UInt16 FlagNPC;
    Int32 NpcSetIndex;
)

CLIENT_PROTOCOL(S2C, NFY_PARTY_QUEST_LOOT, 378, 0000,
    S2C_DATA_SIGNATURE;
    UInt64 ItemKind;
    UInt64 ItemOptions;
    UInt16 SlotIndex;
    UInt32 Unknown1;
)

CLIENT_PROTOCOL(S2C, NFY_PARTY_QUEST_MOB_KILL, 379, 0000,
    S2C_DATA_SIGNATURE;
    UInt16 QuestIndex;
    UInt16 SpeciesIndex;
)

CLIENT_PROTOCOL_STRUCT(S2C_DUNGEON_RANKING_SINGLE,
    UInt8 CurrentRank;
    UInt8 BeforeRank;
    Int32 CharacterIndex;
    UInt32 ClearTime;
    UInt8 BattleStyle;
    UInt8 Level;
    Char CharacterName[17];
)

CLIENT_PROTOCOL_STRUCT(S2C_DUNGEON_RANKING_PARTY_MEMBER,
    Int32 CharacterIndex;
    UInt32 ClearTime;
    UInt8 BattleStyle;
    UInt8 Level;
    Char CharacterName[17];
)

CLIENT_PROTOCOL_STRUCT(S2C_DUNGEON_RANKING_PARTY,
    UInt8 CurrentRank;
    UInt8 BeforeRank;
    Int32 LeaderCharacterIndex;
    UInt32 ClearTime;
    Char LeaderName[17];
    S2C_DUNGEON_RANKING_PARTY_MEMBER Members[7];
)

CLIENT_PROTOCOL(C2S, DUNGEON_RANKING, 2115, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 DungeonID;
)

CLIENT_PROTOCOL(S2C, DUNGEON_RANKING, 2115, 0000,
    S2C_DATA_SIGNATURE;
    Int32 DungeonID;
    UInt32 CurrentRankingDate;
    S2C_DUNGEON_RANKING_SINGLE MySingleRank;
    S2C_DUNGEON_RANKING_SINGLE SingleData[30];
    S2C_DUNGEON_RANKING_PARTY PartyData[20];
)

// Auction house (OnAuction.c). Requests from the client senders 0x1408F9074 (969), 0x1408F9310 (970), 0x1408F91A0 (971),
// 0x1408F92A4 (972) and 0x1408F93EC (973); replies from the official capture 20261117-092040 (7 bytes for 969/971, 15 for 970/973).
// SlotIndex is the listing slot of the account; inventory slots are the inventory indices (the client subtracts 51 from its UI ids).
CLIENT_PROTOCOL(C2S, AUCTION_BUY_ITEM, 969, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 AccountID;
    UInt8 SlotIndex;
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt32 ItemDuration;
    UInt8 PriceType;
    UInt64 Price;
    Char ItemName[101];
    UInt16 InventorySlotCount;
    UInt16 InventorySlotIndex[0];
)

CLIENT_PROTOCOL(S2C, AUCTION_BUY_ITEM, 969, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

CLIENT_PROTOCOL(C2S, AUCTION_REGISTER_ITEM, 970, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 SlotIndex;
    UInt16 ItemCount;
    UInt8 PriceType;
    UInt64 Price;
    UInt16 InventorySlotIndex[0];
)

CLIENT_PROTOCOL(S2C, AUCTION_REGISTER_ITEM, 970, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt64 ExpirationDate;
)

CLIENT_PROTOCOL(C2S, AUCTION_UNREGISTER_ITEM, 971, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 SlotIndex;
    UInt16 InventorySlotCount;
    UInt16 InventorySlotIndex[0];
)

CLIENT_PROTOCOL(S2C, AUCTION_UNREGISTER_ITEM, 971, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

CLIENT_PROTOCOL(C2S, AUCTION_PROCEED_ITEM, 972, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 SlotIndex;
    UInt8 UseCoupon;
    UInt16 InventorySlotIndex;
)

CLIENT_PROTOCOL(S2C, AUCTION_PROCEED_ITEM, 972, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    Int32 SoldCount;
)

// Mode of the client: 0 price only (no slots), 1 take lots back (Decreased, slots to fill), 2 add lots (slots to take)
CLIENT_PROTOCOL(C2S, AUCTION_UPDATE_ITEM, 973, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 SlotIndex;
    UInt16 ItemCount;
    UInt8 PriceType;
    UInt64 Price;
    UInt8 Decreased;
    UInt16 InventorySlotCount;
    UInt16 InventorySlotIndex[0];
)

CLIENT_PROTOCOL(S2C, AUCTION_UPDATE_ITEM, 973, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt64 ExpirationDate;
)

// Closing the auction window (sender 0x1408F9260, header only). Reply receiver 0x1408F523C: Result != 0 closes the windows and the
// auction connection; without a reply the client shows "Impossível fechar janela". Official reply 01 (capture 20261117-092040).
CLIENT_PROTOCOL(C2S, AUCTION_CLOSE, 2177, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, AUCTION_CLOSE, 2177, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

// Modo Aura Desperto (Awakened Aura Mode, EP42):
// C2S 2922 (18 bytes): subir nivel do slot (0x1408b4xxx), resposta 2922 com Result = 1 (sucesso) ou 0 (falha, msg 0x8b8).
CLIENT_PROTOCOL(C2S, AWAKENED_AURA_LEVEL_UP, 2922, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Category;
    UInt8 SlotIndex;
    UInt8 Padding[6];
)

CLIENT_PROTOCOL(S2C, AWAKENED_AURA_LEVEL_UP, 2922, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

// C2S 2923 (0x1408b4680): abrir slot consumindo materiais de inventory slots (16 + 2 * (Mat1 + Mat2) bytes); resposta 2923 com Result = 1 ou 0.
CLIENT_PROTOCOL(C2S, AWAKENED_AURA_OPEN_SLOT, 2923, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Category;
    UInt8 SlotIndex;
    UInt16 Mat1SlotCount;
    UInt16 Mat2SlotCount;
    UInt16 InventorySlotIndex[0];
)

CLIENT_PROTOCOL(S2C, AWAKENED_AURA_OPEN_SLOT, 2923, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

// Maestria de Anima (Anima Mastery, EP42): opcodes 3050..3056 (0xbea..0xbf0).
CLIENT_PROTOCOL(C2S, ANIMA_MASTERY_UNSEALING, 3050, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 StorageIndex;
    Int32 InventorySlotIndex;
)

CLIENT_PROTOCOL(S2C, ANIMA_MASTERY_UNSEALING, 3050, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
)

CLIENT_PROTOCOL(C2S, ANIMA_MASTERY_SEALING, 3051, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 CategoryIndex;
    UInt8 StorageIndex;
    Int32 TargetInventorySlotIndex;
    Int32 SourceInventorySlotIndex;
)

CLIENT_PROTOCOL(S2C, ANIMA_MASTERY_SEALING, 3051, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
)

CLIENT_PROTOCOL(C2S, ANIMA_MASTERY_TRAIN_SLOT, 3052, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 CategoryIndex;
    UInt8 SlotIndex;
    Int32 ConversionKitSlotIndex;
    UInt16 MaterialSlotCount;
    UInt16 MaterialSlotIndex[0];
)

CLIENT_PROTOCOL(S2C, ANIMA_MASTERY_TRAIN_SLOT, 3052, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
    UInt8 Order;
)

CLIENT_PROTOCOL(C2S, ANIMA_MASTERY_RESET_SLOT, 3053, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 CategoryIndex;
    UInt8 StorageIndex;
    Int32 InventorySlotIndex;
)

CLIENT_PROTOCOL(S2C, ANIMA_MASTERY_RESET_SLOT, 3053, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
)

CLIENT_PROTOCOL(C2S, ANIMA_MASTERY_UNLOCK_CATEGORY, 3054, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 CategoryIndex;
)

CLIENT_PROTOCOL(S2C, ANIMA_MASTERY_UNLOCK_CATEGORY, 3054, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
)

CLIENT_PROTOCOL(C2S, ANIMA_MASTERY_SET_ACTIVE_STORAGE_INDEX, 3055, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 CategoryIndex;
    UInt8 StorageIndex;
)

CLIENT_PROTOCOL(S2C, ANIMA_MASTERY_SET_ACTIVE_STORAGE_INDEX, 3055, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
)

CLIENT_PROTOCOL(C2S, ANIMA_MASTERY_SET_ACTIVE_PRESET_INDEX, 3056, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 PresetIndex;
)

CLIENT_PROTOCOL(S2C, ANIMA_MASTERY_SET_ACTIVE_PRESET_INDEX, 3056, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
)

// GM same-map teleport (S2C 246 / 0x00f6, EP42 receiver 0x1408ff144: 14 bytes).
CLIENT_PROTOCOL(S2C, GM_WARP_XY, 246, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 X;
    UInt32 Y;
)

// GM /invisible translucency flag (S2C 491 / 0x01eb, EP42 receiver 0x1408a831c: 11 bytes).
CLIENT_PROTOCOL(S2C, NFY_GM_INVISIBLE, 491, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt8 Flags;
)

// Comandos de GM do proprio cliente ("/_kickout", "/_invisible"...; WorldSvr/OnGMCommand.c). Sender 0x1408B52A4 (evento 255): Type e
// os dados de cada tipo, com 11, 12, 15, 20 ou 96 bytes no total. O cliente so aceita outro comando depois da resposta (byte +24 de
// 0x1415015A8): S2C 490 para todos, menos o tipo 3 (bloqueio), que espera o S2C 492.
CLIENT_PROTOCOL(C2S, GM_COMMAND, 490, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Type;
    UInt8 Payload[0];
)

// Receptor 0x1408A836C: Result 0 = feito, 1 = falhou.
CLIENT_PROTOCOL(S2C, GM_COMMAND, 490, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt8 Value;
)

// Receptor 0x1408A8254: bloqueio do tipo 2 usa as mensagens 278/279 e o do tipo 1 (desbloquear) 280/281.
CLIENT_PROTOCOL(S2C, GM_BLOCK, 492, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt8 Result;
)

// Pedido de entrada num canal de Missao de Guerra (C2S 681, 19 bytes): o cliente manda logo que recebe a lista de personagens num
// canal de guerra (sender 0x1408C402C, evento 298), com o servidor e o canal escolhidos (unk_141501C78 +4). Resposta: S2C 681.
// Capturas no emulador: no jogo, canal 5 -> guerra no canal 6: 06 FF FF FF FF 00 00 00 00; na selecao de personagem do proprio canal
// de guerra: 00 10 00 00 00 00 00 00 00. +10 = canal de destino (0 = o canal atual); o resto ainda nao foi identificado.
CLIENT_PROTOCOL(C2S, REQ_WAR_CHANNEL_ENTRY, 681, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 WorldID;
    UInt32 Unknown1;
    UInt32 Unknown2;
)

// Forced channel reconnect used by GM cross-channel /tp (S2C 681 / 0x02a9, EP42 receiver 0x1408bfcf8) e resposta ao C2S 681.
// Result +7: 1 conecta em HostIP/Port; 12 msg 1155, 13/14 msg 1156, 15 msg 1157, 17 msg 1230 (nivel), 20 msg 350 (taxa de
// entrada, com Unknown2 = valor), 2..6 outras mensagens. +76 vai para o gerenciador da guerra (sub_1405F4DA4). +84: espera minima
// em ms antes de nova tentativa (o cliente usa no minimo 1000).
CLIENT_PROTOCOL(S2C, NFY_CHANGE_CHANNEL_FORCE, 681, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 WorldID;
    UInt8 Result;
    Char HostIP[MAX_HOSTNAME_LENGTH + 1];
    UInt16 Port;
    UInt8 Unknown1;
    UInt64 Unknown2;
    Int32 RetryDelay;
)

// System notification / GM notice (S2C 241 / 0x00f1, EP42 receiver 0x1408b3cd0).
CLIENT_PROTOCOL(S2C, SYSTEM_NOTIFICATION, 241, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Type;
    UInt16 TextLength;
)

// EP42 S2C 1075 at 0x1408b3624 draws NUL-terminated lines in the upper-center HUD.
CLIENT_PROTOCOL(S2C, NFY_HUD_MESSAGE, 1075, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Reserved;
    Char Text[0];
)

// EP42 S2C 397 at 0x1408a5fd0: 0 is system chat, 1 and 2 are war leadership, 3 is GM.
// Signature.Length == 17 + PayloadLength; payload = u16 SenderLen, Sender, u16 MsgLen, Msg.
CLIENT_PROTOCOL(S2C, NFY_SYSTEM_CHAT, 397, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Type;
    UInt32 CharacterIndex;
    UInt8 Nation;
    UInt16 PayloadLength;
)

CLIENT_PROTOCOL(S2C, NFY_FIELD_BOSS_RAID_SCORE, 2918, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 WorldID;
    UInt32 BossSpecies;
    Int64 CurrentScore;
    Int64 MinScore;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_FIELD_BOSS_RAID_RANK_ENTRY,
    Char CharacterName[18];
    Int64 Score;
)

CLIENT_PROTOCOL(S2C, NFY_FIELD_BOSS_RAID_RESULT, 2920, 0000,
    S2C_DATA_SIGNATURE;
    UInt64 RankRewardItemID;
    UInt64 RankRewardItemOptions;
    UInt32 RankRewardItemDuration;
    UInt64 BaseRewardItemID;
    UInt64 BaseRewardItemOptions;
    UInt32 BaseRewardItemDuration;
    Int32 MyRank;
    Int64 MyScore;
    UInt8 TopRankCount;
    S2C_DATA_FIELD_BOSS_RAID_RANK_ENTRY TopRanks[0];
)

CLIENT_PROTOCOL(S2C, NFY_FIELD_BOSS_RAID_STATE, 2921, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 State;
    UInt64 StartTime;
    UInt64 SpawnTime;
    UInt64 EndTime;
    UInt32 WorldID;
    UInt32 BossSpecies;
)

// Weekly boss schedule (official capture 20261128-212240, 1362 bytes): sent right before S2C 2921 on every world entry. ReferenceTime is
// Monday 00:00 of the current week (local time as a UTC epoch), Count the filled entries (14 = 7 days x 2 times) of the 84 fixed slots; the
// rest is zero. The client keeps the entries in the vector its boss map marker reads; without it that code dereferences NULL (crash seen
// when entering a channel while the boss was active).
CLIENT_PROTOCOL_STRUCT(S2C_DATA_FIELD_BOSS_RAID_SCHEDULE_ENTRY,
    UInt64 Time;
    UInt32 WorldID;
    UInt32 BossSpecies;
)

CLIENT_PROTOCOL(S2C, NFY_FIELD_BOSS_RAID_SCHEDULE, 2938, 0000,
    S2C_DATA_SIGNATURE;
    UInt64 ReferenceTime;
    UInt32 Count;
    S2C_DATA_FIELD_BOSS_RAID_SCHEDULE_ENTRY Entries[84];
)

CLIENT_PROTOCOL(C2S, GUILD_CREATE, 2233, 0000,
    C2S_DATA_SIGNATURE;
    Int32 Slot;
    Char Name[21];
)

CLIENT_PROTOCOL(S2C, GUILD_CREATE, 2233, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    Int32 Slot;
    Char Name[21];
    Int32 GuildID;
    UInt64 Alz;
)

CLIENT_PROTOCOL(C2S, GUILD_INITIALIZE, 445, 0000,
    C2S_DATA_SIGNATURE;
    UInt8 Payload[0];
)

CLIENT_PROTOCOL(S2C, GUILD_INITIALIZE, 445, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_GUILD_TREASURE_BONUS_ENTRY,
    UInt32 Key;
    UInt8 Param1;
    UInt8 Param2;
)

CLIENT_PROTOCOL(C2S, GET_UNKNOWN_2808, 2808, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, GET_UNKNOWN_2808, 2808, 0000,
    S2C_DATA_SIGNATURE;
    S2C_DATA_GUILD_TREASURE_BONUS_ENTRY Entries[5];
)

CLIENT_PROTOCOL_STRUCT(S2C_DATA_GUILD_TREASURE_BOX_ENTRY,
    UInt32 BoxID;
    UInt64 TreasureKey;
    UInt32 ItemKind;
    UInt32 ItemFlags;
    UInt64 ItemOption;
    UInt32 Reserved;
    UInt64 ExpireTime;
)

CLIENT_PROTOCOL(C2S, GUILD_TREASURE_LIST, 2821, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 LastBoxID;
)

CLIENT_PROTOCOL(S2C, GUILD_TREASURE_LIST, 2821, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt32 LastBoxID;
    UInt8 HasMore;
    UInt32 Count;
    S2C_DATA_GUILD_TREASURE_BOX_ENTRY Entries[0];
)

CLIENT_PROTOCOL(S2C, NFY_GUILD_TREASURE_OPEN, 2822, 0000,
    S2C_DATA_SIGNATURE;
    UInt64 TreasureKey;
    UInt32 GoldBoxPoint;
    UInt32 BPUse;
)

CLIENT_PROTOCOL(C2S, GUILD_TREASURE_CREATE, 2823, 0000,
    C2S_DATA_SIGNATURE;
    UInt64 TreasureKey;
)

CLIENT_PROTOCOL(S2C, GUILD_TREASURE_CREATE, 2823, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt64 TreasureKey;
    UInt32 AddedGoldBoxPoint;
)

CLIENT_PROTOCOL(C2S, GUILD_TREASURE_RECEIVE, 2825, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 BoxID;
    UInt16 InventorySlotIndex;
)

CLIENT_PROTOCOL(S2C, GUILD_TREASURE_RECEIVE, 2825, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt16 InventorySlotIndex;
    UInt32 ItemDuration;
)

CLIENT_PROTOCOL_STRUCT(C2S_DATA_GUILD_TREASURE_RECEIVE_ALL_ENTRY,
    UInt32 BoxID;
    UInt16 InventorySlotIndex;
    UInt8 Reserved[20];
)

CLIENT_PROTOCOL(C2S, GUILD_TREASURE_RECEIVE_ALL, 2826, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 BoxID;
    UInt32 EntryCount;
    C2S_DATA_GUILD_TREASURE_RECEIVE_ALL_ENTRY Entries[0];
)

CLIENT_PROTOCOL(S2C, GUILD_TREASURE_RECEIVE_ALL, 2826, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt32 ItemCount;
    S2C_NFY_CREATE_ITEM_SLOT Items[0];
)

CLIENT_PROTOCOL(C2S, GUILD_TREASURE_RECEIVE_GOLD, 2827, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 InventorySlotIndex;
)

CLIENT_PROTOCOL(S2C, GUILD_TREASURE_RECEIVE_GOLD, 2827, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt32 ItemDuration;
)

CLIENT_PROTOCOL(C2S, GUILD_TREASURE_STATUS, 2828, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, GUILD_TREASURE_STATUS, 2828, 0000,
    S2C_DATA_SIGNATURE;
    UInt8 Result;
    UInt32 BoxCounts[4];
    UInt32 GoldBoxPoint;
)

CLIENT_PROTOCOL(C2S, LEGACY_TICKET_RECEIVE_REWARD, 3025, 0000,
    C2S_DATA_SIGNATURE;
    UInt32 SlotIndex;
    UInt32 InventorySlotIndex;
)

CLIENT_PROTOCOL(S2C, LEGACY_TICKET_RECEIVE_REWARD, 3025, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
    UInt64 ItemKind;
    UInt64 ItemSerial;
    UInt64 ItemOption;
    UInt16 InventorySlotIndex;
    UInt32 ItemDuration;
)

CLIENT_PROTOCOL(C2S, LEGACY_TICKET_CLAIM_POINTS, 3026, 0000,
    C2S_DATA_SIGNATURE;
)

CLIENT_PROTOCOL(S2C, LEGACY_TICKET_CLAIM_POINTS, 3026, 0000,
    S2C_DATA_SIGNATURE;
    Int32 Result;
    UInt32 NewPoints;
    UInt32 NewRunCount;
    Int32 UnlockedSlotIndex;
    Int32 UnlockedGrade;
)

CLIENT_PROTOCOL(S2C, NFY_LEGACY_TICKET_RESET, 3027, 0000,
    S2C_DATA_SIGNATURE;
    UInt64 NextResetTimestamp;
)

CLIENT_PROTOCOL(C2S, ARTIFACT_ASSEMBLE, 3030, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 InventorySlotIndex;
    UInt8 AssembleSlotIndex;
)

CLIENT_PROTOCOL(S2C, ARTIFACT_ASSEMBLE, 3030, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt8 OptID;
)

CLIENT_PROTOCOL(C2S, ARTIFACT_TUNING, 3031, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 InventorySlotIndex;
    UInt8 AssembleSlotIndex;
    UInt32 MaterialCount;
    UInt16 MaterialSlots[0];
)

CLIENT_PROTOCOL(S2C, ARTIFACT_TUNING, 3031, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
    UInt8 OptID;
)

CLIENT_PROTOCOL(C2S, ARTIFACT_TUNING_CONFIRM, 3032, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 InventorySlotIndex;
    UInt8 AssembleSlotIndex;
    UInt8 Apply;
)

CLIENT_PROTOCOL(S2C, ARTIFACT_TUNING_CONFIRM, 3032, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
)

CLIENT_PROTOCOL(C2S, ARTIFACT_UPGRADE, 3033, 0000,
    C2S_DATA_SIGNATURE;
    UInt16 InventorySlotIndex;
    UInt8 IsUnique;
    UInt8 PartSlotIndex;
)

CLIENT_PROTOCOL(S2C, ARTIFACT_UPGRADE, 3033, 0000,
    S2C_DATA_SIGNATURE;
    UInt32 Result;
)

#undef CLIENT_PROTOCOL_ENUM
#undef CLIENT_PROTOCOL_STRUCT
#undef CLIENT_PROTOCOL
