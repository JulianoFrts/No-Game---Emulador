#pragma once

#include "Base.h"

#define RUNTIME_ITEM_PROCEDURE_BINDING(__NAME__) \
Bool __NAME__(                                   \
    RTRuntimeRef Runtime,                        \
    RTCharacterRef Character,                    \
    RTItemSlotRef ItemSlot,                      \
    RTItemDataRef ItemData,                      \
    Void* Payload                                \
)

EXTERN_C_BEGIN

#pragma pack(push, 1)

enum {
    RUNTIME_ITEM_CONFIGURATION_FLAGS_NODROP    = 1 << 0,
    RUNTIME_ITEM_CONFIGURATION_FLAGS_NOTRADE   = 1 << 1,
    RUNTIME_ITEM_CONFIGURATION_FLAGS_NOSELL    = 1 << 2,
    RUNTIME_ITEM_CONFIGURATION_FLAGS_NOSTORAGE = 1 << 3,
};

enum {
	RUNTIME_ITEM_TYPE_UPGRADE_CORE = 0,
	RUNTIME_ITEM_TYPE_FORCE_CORE = 1,
	RUNTIME_ITEM_TYPE_DT_CARD = 2,
	RUNTIME_ITEM_TYPE_DUNGEON_COUNT = 3,
	RUNTIME_ITEM_TYPE_RETURN_STONE = 4,
	RUNTIME_ITEM_TYPE_FORCE_CONTROLLER = 5,
	RUNTIME_ITEM_TYPE_WEAPON_ONE_HAND = 6,
	RUNTIME_ITEM_TYPE_WEAPON_TWO_HAND = 7,
	RUNTIME_ITEM_TYPE_SUIT = 8,
	RUNTIME_ITEM_TYPE_GLOVES = 9,
	RUNTIME_ITEM_TYPE_BOOTS = 10,
	RUNTIME_ITEM_TYPE_HELMED1 = 11,
	RUNTIME_ITEM_TYPE_HELMED2 = 12,
	RUNTIME_ITEM_TYPE_CURRENCY = 13,
	RUNTIME_ITEM_TYPE_POTION = 14,
	RUNTIME_ITEM_TYPE_RING = 15,
	RUNTIME_ITEM_TYPE_AMULET = 16,
	RUNTIME_ITEM_TYPE_EPAULET = 17,
	RUNTIME_ITEM_TYPE_QUEST_S = 18,
	RUNTIME_ITEM_TYPE_QUEST_N = 19,
	RUNTIME_ITEM_TYPE_DUNGEON_MISSION = 20,
	RUNTIME_ITEM_TYPE_AUTO_TRAP = 21,
	RUNTIME_ITEM_TYPE_VEHICLE_BIKE = 22,
	RUNTIME_ITEM_TYPE_SKILL_CIRCUIT = 23,
	RUNTIME_ITEM_TYPE_COATING_KIT = 24,
	RUNTIME_ITEM_TYPE_EVENT = 25,
	RUNTIME_ITEM_TYPE_SERIAL_S = 26,
	RUNTIME_ITEM_TYPE_POTION_SPECIAL = 27,
	RUNTIME_ITEM_TYPE_FORMULA_CARD = 28,
	RUNTIME_ITEM_TYPE_SLOT_EXTENDER = 29,
	RUNTIME_ITEM_TYPE_TRANSMUTER = 30,
	RUNTIME_ITEM_TYPE_CRAFT_LICENSE = 31,
	RUNTIME_ITEM_TYPE_EARRING = 32,
	RUNTIME_ITEM_TYPE_BRACELET = 33,
	RUNTIME_ITEM_TYPE_LOTTO = 34,
	RUNTIME_ITEM_TYPE_CORE_ENHANCER = 35,
	RUNTIME_ITEM_TYPE_FX_ITEM_S = 36,
	RUNTIME_ITEM_TYPE_FX_ITEM_N = 37,
	RUNTIME_ITEM_TYPE_BLESSING_BEAD = 38,
	RUNTIME_ITEM_TYPE_RETURN_CORE = 39,
	RUNTIME_ITEM_TYPE_SUMMON_CARD = 40,
	RUNTIME_ITEM_TYPE_SPECIAL_WARP_CARD = 41,
	RUNTIME_ITEM_TYPE_RESURRECTION_POTION = 42,
	RUNTIME_ITEM_TYPE_CURE_POTION = 43,
	RUNTIME_ITEM_TYPE_CHANGE_KIT = 44,
	RUNTIME_ITEM_TYPE_RENAME_CARD = 45,
	RUNTIME_ITEM_TYPE_REMOTE_SHOP = 46,
	RUNTIME_ITEM_TYPE_TREASURE_KIT = 47,
	RUNTIME_ITEM_TYPE_SUMMONING_KIT = 48,
	RUNTIME_ITEM_TYPE_EPAULET2 = 49,
	RUNTIME_ITEM_TYPE_GUILD_EMBLEM = 50,
	RUNTIME_ITEM_TYPE_SUMMONING_PET = 51,
	RUNTIME_ITEM_TYPE_TR_FX_ITEM_S = 52,
	RUNTIME_ITEM_TYPE_TR_FX_ITEM_N = 53,
	RUNTIME_ITEM_TYPE_AVATAR = 54,
	RUNTIME_ITEM_TYPE_DIALOGUE_BUBBLE = 55,
	RUNTIME_ITEM_TYPE_GENDER_CHANGE = 56,
	RUNTIME_ITEM_TYPE_REMOTE_SHOP2 = 57,
	RUNTIME_ITEM_TYPE_RECALL_FORCE_TOWER = 58,
	RUNTIME_ITEM_TYPE_LINK_WEAPON = 59, /* IDT_LKWP: Arma do Legado e outras que mudam conforme a classe (Linkweapon.enc) */
	RUNTIME_ITEM_TYPE_RECOVERY_KIT = 60,
	RUNTIME_ITEM_TYPE_PET_RENAME_CARD = 61,
	RUNTIME_ITEM_TYPE_PET_SEAL = 62,
	RUNTIME_ITEM_TYPE_PET_BUFF_REMOVER = 63,
	RUNTIME_ITEM_TYPE_GAMBLE_TICKET = 64,
	RUNTIME_ITEM_TYPE_PET_CHANGE_KIT = 65,
	RUNTIME_ITEM_TYPE_REMOTE_AGENT_SHOP = 66,
	RUNTIME_ITEM_TYPE_EVENT_S = 67,
	RUNTIME_ITEM_TYPE_EVENT_N = 68,
	RUNTIME_ITEM_TYPE_EVENT_LOTTERY = 69,
	RUNTIME_ITEM_TYPE_FONT_S = 70,
	RUNTIME_ITEM_TYPE_ABILITY_RUNE = 71,
	RUNTIME_ITEM_TYPE_EVENT_FORMULA_CARD = 72,
	RUNTIME_ITEM_TYPE_PET_SAFETY_KIT = 73,
	RUNTIME_ITEM_TYPE_ANIMA_GEM = 74,
	RUNTIME_ITEM_TYPE_ABILITY_RUNE2 = 75,
	RUNTIME_ITEM_TYPE_WARP_STONE = 76,
	RUNTIME_ITEM_TYPE_SKILLBOOK = 77,
	RUNTIME_ITEM_TYPE_BELT = 78,
	RUNTIME_ITEM_TYPE_PREMIUM_ITEM = 79,
	RUNTIME_ITEM_TYPE_AGENT_SHOP_COUPON = 80,
	RUNTIME_ITEM_TYPE_MEGAPHONE = 81,
	RUNTIME_ITEM_TYPE_FRONTIER_STONE = 82,
	RUNTIME_ITEM_TYPE_MULTIBUFF_POTION = 83,
	RUNTIME_ITEM_TYPE_REMOTE_WAREHOUSE = 84,
	RUNTIME_ITEM_TYPE_EXPAND_PET_SLOT = 85,
	RUNTIME_ITEM_TYPE_GIFTBOX_SEAL = 86,
	RUNTIME_ITEM_TYPE_SUMMON_PARTY_MEMBER = 87,
	RUNTIME_ITEM_TYPE_RESURRECT_PARTY_MEMBER = 88,
	RUNTIME_ITEM_TYPE_GIFT_VOUCHER = 89,
	RUNTIME_ITEM_TYPE_YIELD_EXP_TO_PARTY = 90,
	RUNTIME_ITEM_TYPE_ABSORB_DMG_FOR_PARTY = 91,
	RUNTIME_ITEM_TYPE_DECORATE_SHOP = 92,
	RUNTIME_ITEM_TYPE_SAFEGUARD = 93,
	RUNTIME_ITEM_TYPE_MERCENARY_CARD = 94,
	RUNTIME_ITEM_TYPE_PROTECTION_OF_VERADRIX = 95,
	RUNTIME_ITEM_TYPE_DAMAGE_AMPLIFIER = 96,
	RUNTIME_ITEM_TYPE_BIKE_UPGRADE_CORE = 97,
	RUNTIME_ITEM_TYPE_BIKE_FORCE_CORE = 98,
	RUNTIME_ITEM_TYPE_BIKE_SLOT_EXTENDER = 99,
	RUNTIME_ITEM_TYPE_BIKE_ENHANCER = 100,
	RUNTIME_ITEM_TYPE_IMMEDIATE_REWARD = 101,
	RUNTIME_ITEM_TYPE_FORCE_CORE_ORDER_SHEET = 102,
	RUNTIME_ITEM_TYPE_ARMOR_SWITCH = 103,
	RUNTIME_ITEM_TYPE_BOARD_CARD = 104,
	RUNTIME_ITEM_TYPE_CHANGE_APPEARANCE = 105,
	RUNTIME_ITEM_TYPE_PARTY_MEMBER_WARP = 106,
	RUNTIME_ITEM_TYPE_POTION_N = 107,
	RUNTIME_ITEM_TYPE_MULTIBUFF_POTION_N = 108,
	RUNTIME_ITEM_TYPE_QUEST_CAPSULE = 109,
	RUNTIME_ITEM_TYPE_POINT_SAVE = 110,
	RUNTIME_ITEM_TYPE_PET_UNTRAIN_KIT_OPTION_SELECTIVE = 111,
	RUNTIME_ITEM_TYPE_GUILD_RENAME_CARD = 112,
	RUNTIME_ITEM_TYPE_GUILD_CREATION = 113,
	RUNTIME_ITEM_TYPE_GUILD_LEVEL_UP = 114,
	RUNTIME_ITEM_TYPE_OPTION_SCROLL_PROTECTER = 115,
	RUNTIME_ITEM_TYPE_ITEM_OPTION_REMOVER = 116,
	RUNTIME_ITEM_TYPE_CHARM = 117,
	RUNTIME_ITEM_TYPE_SLOT_CONVERTER = 118,
	RUNTIME_ITEM_TYPE_EPIC_CONVERTER = 119,
	RUNTIME_ITEM_TYPE_BINDING_CONVERTER = 120,
	RUNTIME_ITEM_TYPE_PRISON_BREAK_ITEM = 121,
	RUNTIME_ITEM_TYPE_LOTTO_S = 122,
	RUNTIME_ITEM_TYPE_EXTREME_CORE = 123,
	RUNTIME_ITEM_TYPE_REPAIR_CORE = 124,
	RUNTIME_ITEM_TYPE_ACCOUNT_BIND_SEAL = 125,
	RUNTIME_ITEM_TYPE_EFFECTOR = 126,
	RUNTIME_ITEM_TYPE_MIRROR_OF_OBSERVATION = 127,
	RUNTIME_ITEM_TYPE_DAY_OF_WEEK_DUNGEON = 128,
	RUNTIME_ITEM_TYPE_OATH_OF_SOUL = 129,
	RUNTIME_ITEM_TYPE_CHARACTER_OPEN = 130,
	RUNTIME_ITEM_TYPE_CHAKRAM = 131,
	RUNTIME_ITEM_TYPE_CHAOS_CORE = 132,
	RUNTIME_ITEM_TYPE_MONSTER_SUMMON_STONE = 133,
	RUNTIME_ITEM_TYPE_MERITORIOUS_MEDAL = 134,
	RUNTIME_ITEM_TYPE_MERITORIOUS_MEDAL_AUXILIARY_ITEM = 135,
	RUNTIME_ITEM_TYPE_EPIC_BOOSTER = 136,
	RUNTIME_ITEM_TYPE_POTION_OF_WAR = 137,
	RUNTIME_ITEM_TYPE_FORCE_GEM = 138,
	RUNTIME_ITEM_TYPE_FORCE_GEM_PACKAGE = 139,
	RUNTIME_ITEM_TYPE_TALISMAN = 140,
	RUNTIME_ITEM_TYPE_DUMMY_COSTUME = 141,
	RUNTIME_ITEM_TYPE_COSTUME_SAFETY_KIT = 142,
	RUNTIME_ITEM_TYPE_COSTUME_SEAL_STONE = 143,
	RUNTIME_ITEM_TYPE_UNIQUE_COSTUME = 144,
	RUNTIME_ITEM_TYPE_UPGRADE_TOKEN = 145,
	RUNTIME_ITEM_TYPE_HEADGEAR3 = 146,
	RUNTIME_ITEM_TYPE_WAR_COIN = 147,
	RUNTIME_ITEM_TYPE_RUNE_SLOT_EXTENDER = 148,
	RUNTIME_ITEM_TYPE_CARNELIAN = 149,
	RUNTIME_ITEM_TYPE_BATTLE_STLYE_CHANGE_KIT = 150,
	RUNTIME_ITEM_TYPE_UNKNOWN_151 = 151,
	RUNTIME_ITEM_TYPE_POTION_BUFF_SKILL = 152,
	RUNTIME_ITEM_TYPE_GROUP_BINDING_CONVERTER = 153,
	RUNTIME_ITEM_TYPE_BOSS_ARENA_TOKEN = 154,
	RUNTIME_ITEM_TYPE_FEATHER_BROOCH = 155,
	RUNTIME_ITEM_TYPE_CHAOS_SAFEGUARD = 156,
	RUNTIME_ITEM_TYPE_DIVINE_CONVERTER = 157,
	RUNTIME_ITEM_TYPE_DIVINE_CORE = 158,
	RUNTIME_ITEM_TYPE_DIVINE_SEAL_STONE = 159,
	RUNTIME_ITEM_TYPE_EXTREME_SEAL_STONE = 160,
	RUNTIME_ITEM_TYPE_MEDAL_SEAL_STONE = 161,
	RUNTIME_ITEM_TYPE_DIVINE_SAFE_GUARD = 162,
	RUNTIME_ITEM_TYPE_COSTUME_EPIC_SEAL_STONE = 163,
	RUNTIME_ITEM_TYPE_COSTUME_BAG = 164,
	RUNTIME_ITEM_TYPE_HONOR_MEDAL_RESET_SELECTIVE = 165,
	RUNTIME_ITEM_TYPE_MERCENARY_SEAL_KIT = 166,
	RUNTIME_ITEM_TYPE_CHAOS_CONVERTER = 167,
	RUNTIME_ITEM_TYPE_CHAOS_SEAL_STONE = 168,
	RUNTIME_ITEM_TYPE_HOLY_WATER = 169,
	RUNTIME_ITEM_TYPE_NATION_CHANGE_ITEM = 170,
	RUNTIME_ITEM_TYPE_UPGRADE_CORE_SET = 171,
	RUNTIME_ITEM_TYPE_CHAOS_CORE_SET = 172,
	RUNTIME_ITEM_TYPE_DIVINE_CORE_SET = 173,
	RUNTIME_ITEM_TYPE_HONOR_MEDAL_SEAL_CHEST = 174,
	RUNTIME_ITEM_TYPE_POTION_STACKABLE = 175,
	RUNTIME_ITEM_TYPE_INGREDIENTS_S = 176,
	RUNTIME_ITEM_TYPE_NORMAL_S = 177,
	RUNTIME_ITEM_TYPE_TRANSFORMATION_CARD = 178,
	RUNTIME_ITEM_TYPE_TIME_REDUCER = 179,
	RUNTIME_ITEM_TYPE_SPECIAL_MASTERY_CHEST = 180,
	RUNTIME_ITEM_TYPE_MEMORIZE_EXTENDER = 181,
	RUNTIME_ITEM_TYPE_COLLECTION_CHEST = 182,
	RUNTIME_ITEM_TYPE_BROOCH = 183,
	RUNTIME_ITEM_TYPE_GACHA_TICKET = 184,
	RUNTIME_ITEM_TYPE_MATERIAL_ITEM_FOR_IMPRINT = 185,
	RUNTIME_ITEM_TYPE_ABILITY_RUNE3 = 186,
	RUNTIME_ITEM_TYPE_PROPERTY_RESTORATION_ITEM = 187,
	RUNTIME_ITEM_TYPE_NFT_COUPON = 188,
	RUNTIME_ITEM_TYPE_DIVINE_UPGRADE_TOKEN = 189,

	RUNTIME_ITEM_TYPE_COUNT,
};

enum {
	RUNTIME_ITEM_SUBTYPE_POTION_HP = 1,
	RUNTIME_ITEM_SUBTYPE_POTION_MP = 2,
	RUNTIME_ITEM_SUBTYPE_POTION_SP = 3,
	RUNTIME_ITEM_SUBTYPE_POTION_BP = 13,
	// TODO: Add missing potion types
};

enum {
	RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_ALZ = 1,
	RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_EXP = 2,
	RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_SKILLEXP = 3,
	RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_PETEXP = 4,
	RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_GUILDEXP = 5,
	RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_HONOR = 6,
	RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_AXP = 7,
	RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_WAREXP = 8,
	RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_MEDALSCORE = 12,
	RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_MXP = 16,
};

enum {
	RUNTIME_ITEM_SUBTYPE_SAVER_DP = 1,
	RUNTIME_ITEM_SUBTYPE_SAVER_AP = 2,
	RUNTIME_ITEM_SUBTYPE_SAVER_WEXP = 3,
};

enum {
	RUNTIME_ITEM_ID_CURRENCY = 13,
};

enum {
    ITEM_FLAG_NONE = 0,
    ITEM_FLAG_NO_DROP = 1 << 0,
    ITEM_FLAG_NO_TRADE = 1 << 1,
    ITEM_FLAG_NO_SELL = 1 << 2,
    ITEM_FLAG_NO_STORAGE = 1 << 3,

    ITEM_FLAG_ACCOUNT_BIND = ITEM_FLAG_NO_DROP | ITEM_FLAG_NO_TRADE,
    ITEM_FLAG_CHARACTER_BIND = ITEM_FLAG_ACCOUNT_BIND | ITEM_FLAG_NO_STORAGE,
    ITEM_FLAG_INVENTORY_BIND = ITEM_FLAG_CHARACTER_BIND | ITEM_FLAG_NO_SELL,
};

enum {
    RUNTIME_ITEM_SERIAL_WARP_CONSUMABLE = 12,
    RUNTIME_ITEM_SERIAL_WARP_PERMANENT = 944,
};

#ifndef RUNTIME_ITEM_MASK_ACCOUNT_BINDING
#define RUNTIME_ITEM_MASK_ACCOUNT_BINDING	0x1000
#define RUNTIME_ITEM_MASK_CHARACTER_BINDING 0x80000
#define RUNTIME_ITEM_MASK_TRADABLE_BINDING	0x100000
#define RUNTIME_ITEM_MASK_UPGRADE_LEVEL		(0x2000 | 0x4000 | 0x8000 | 0x10000 | 0x20000)
#endif
/* Bit 24: marca do item (a Loja de Cupom vende "Selo da Escuridao" 67108944 como 83886160 = 0x4000050 | 0x1000000). Nenhum dos 9036
   itens do cliente usa esse bit no indice (faixas 0, 0x2000000 e 0x4000000; cabal_msg 15/11), entao ele nao faz parte do indice. */
#define RUNTIME_ITEM_MASK_FLAG_24			0x1000000
/* Bit 27: peca danificada pelo Aprimoramento Extremo (cliente 0x140A1AD68); o Kit de Reparos tira */
#define RUNTIME_ITEM_MASK_DAMAGED			0x8000000
#define RUNTIME_ITEM_MASK_INDEX				~(RUNTIME_ITEM_MASK_ACCOUNT_BINDING | RUNTIME_ITEM_MASK_CHARACTER_BINDING | RUNTIME_ITEM_MASK_TRADABLE_BINDING | RUNTIME_ITEM_MASK_UPGRADE_LEVEL | RUNTIME_ITEM_MASK_FLAG_24 | RUNTIME_ITEM_MASK_DAMAGED)

/* Bit 46 do serial: "[ Transferencia de Conta Nao Permitida ]" no tooltip (cliente EP42 0x140A14ED8 -> item+0xB8, msg 2584).
   Fica fora de Item.ID, entao comparacoes por ID/indice nao mudam; so a pilha exige o mesmo serial. */
#define RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER	(1ULL << 46)

#define RUNTIME_QUEST_ITEM_INDEX_MASK		0x000FFF80
#define RUNTIME_QUEST_ITEM_INDEX_EXPONENT	7
#define RUNTIME_QUEST_ITEM_COUNT_MASK		0x0000007F

#define RTQuestItemOptions(Index, Count) ((Index << RUNTIME_QUEST_ITEM_INDEX_EXPONENT) | Count)
#define RTQuestItemGetOptions(ItemOptions) ((ItemOptions & RUNTIME_QUEST_ITEM_INDEX_MASK) >> RUNTIME_QUEST_ITEM_INDEX_EXPONENT)
#define RTQuestItemGetCount(ItemOptions) (ItemOptions & RUNTIME_QUEST_ITEM_COUNT_MASK)

struct _RTItemData {
    Int32 ItemID;
    Int32 ItemType;
    Int32 SellPrice;
    Int32 BuyPrice;
    Int32 MinLevel; 
	Int32 Options[22];
    Int32 Width;
    Int32 Height;
	Int32 MaxStackSize;
    Int32 ClientMaxStackSize;
    Int32 Grade;
    UInt8 EnchantCodeLink;
    UInt32 Property;
    Int32 LimitMythLevel; /* item.enc +464 (LimitMLv): 0 = sem dado, -1 = sem limite */
    Int32 UniqueGrade; /* item.enc +430 (cliente +596): > 0 = item unico */
    Int32 CraftGrade;  /* item.enc +435 (cliente +600): > 0 = item de criacao (Artesao/Mestre) */
};

struct _RTItem {

    union {
        struct { UInt32 ID; UInt32 Extension; };
        struct { UInt64 _1 : 12; UInt64 IsAccountBinding : 1; };  
        struct { UInt64 _2 : 19; UInt64 IsCharacterBinding : 1; UInt64 IsTradableBinding : 1; };
        struct { UInt64 _3 : 13; UInt64 UpgradeLevel : 5; };
        struct { UInt64 _4 : 32; UInt64 ExtremeLevel : 4; UInt64 DivineLevel : 4; };
        struct { UInt64 _5 : 27; UInt64 IsDamaged : 1; };
        struct { UInt64 Serial; };
    };
};
typedef struct _RTItem RTItem;

/* Arma do Legado (Missao de Guerra, WorldSvr/NationWarLegacy.c): so existe e so vale durante a guerra */
#define RUNTIME_ITEM_LEGACY_WEAPON_ID 1312
static inline Bool RTItemIsLegacyWeapon(RTItem Item) {
	return (Item.ID & (UInt32)RUNTIME_ITEM_MASK_INDEX) == RUNTIME_ITEM_LEGACY_WEAPON_ID;
}
/* Tudo o que cai do Bau do Legado: a arma e as pocoes de Esquiva, Ataque e Mestre de Guerra. So o bau as da e nada disso sai da Tierra Gloriosa. */
static inline Bool RTItemIsWarOnly(RTItem Item) {
	const UInt32 Index = Item.ID & (UInt32)RUNTIME_ITEM_MASK_INDEX;
	return Index == RUNTIME_ITEM_LEGACY_WEAPON_ID || Index == 1532 || Index == 33556186 || Index == 33556187;
}

struct _RTItemDuration {
    union {
        struct { UInt32 Serial; };
        struct {
            UInt32 Year             : 7;
            UInt32 Month            : 4;
            UInt32 Day              : 5;
            UInt32 Hour             : 5;
            UInt32 Minute           : 6;
            UInt32 DurationIndex    : 5;
        };
    };
};
typedef struct _RTItemDuration RTItemDuration;

struct _RTItemSlot {
    RTItem Item;
    UInt64 Unknown1;
	UInt64 ItemOptions;
    UInt16 SlotIndex;
    RTItemDuration ItemDuration;
};

struct _RTItemSlotAppearance {
    UInt16 SlotIndex;
    UInt32 ItemID;
    UInt32 Duration;
};

#pragma pack(pop)

RUNTIME_ITEM_PROCEDURE_BINDING(RTItemStub);
RUNTIME_ITEM_PROCEDURE_BINDING(RTItemHolyWater);
RUNTIME_ITEM_PROCEDURE_BINDING(RTItemPotion);

/* Elixir de recompensa (tipo 175) usado pelo dialogo "Usar Item" com varias unidades: quantidade pedida (u32 logo depois do slot, so vale
   de 1 ate a pilha; qualquer outra coisa conta 1) e as unidades extras depois da primeira, que sai pelo RTItemPotion. */
UInt32 RTItemStackableRewardRequestQuantity(const UInt8* Data, UInt32 DataLength, UInt64 SlotOptions);
UInt32 RTItemStackableRewardRepeat(RTRuntimeRef Runtime, RTCharacterRef Character, UInt16 SlotIndex,
                                   RTItemDataRef ItemData, UInt32 ItemIndex, UInt32 Extra);
RUNTIME_ITEM_PROCEDURE_BINDING(RTItemBuffPotion);
RUNTIME_ITEM_PROCEDURE_BINDING(RTItemResurrection);
RUNTIME_ITEM_PROCEDURE_BINDING(RTItemSkillBook);
RUNTIME_ITEM_PROCEDURE_BINDING(RTItemImmediateReward);

// RTItemDuration word of a new item: 5 bit duration type (31 = permanent) plus the expiry date when the type has a lifetime (table
// <item_duration> of caz.enc.xml) or when Days > 0 overrides it. Every place that creates an item must use this.
/* Smallest time-limited duration index that covers the days (client minutes table: 9 = 1 day ... 25 = 365 days); 31 = permanent
 * for 0 days */
Int32 RTItemDurationIndexForDays(Int32 Days);

/* Days > 0 with index 31 (permanent) or 0 uses RTItemDurationIndexForDays: never "permanent + expiry date" (cash packages of 6/8/9
 * days locked the inventory, 07/11) */
UInt32 RTItemDurationWord(Int32 DurationIndex, Int32 Days);

/* Minutos do indice de duracao; 0 = sem prazo (0, 30 e 31) ou indice invalido */
Int32 RTItemDurationMinutes(Int32 DurationIndex);
Bool RTItemDurationIsExpired(RTItemDuration Duration, Int64 NowSeconds);

typedef enum {
    RT_REMOTE_SERVICE_NONE,
    RT_REMOTE_SERVICE_SHOP,
    RT_REMOTE_SERVICE_WAREHOUSE,
    RT_REMOTE_SERVICE_AGENT_SHOP,
} RTRemoteService;

RTRemoteService RTItemRemoteService(RTItemDataRef Item);
Bool RTItemNormalizeRemoteCardDuration(RTItemDataRef Item, RTItemSlotRef Slot);

/* Itens cuja quantidade fica nos 7 bits de baixo das opcoes e o resto e outro dado: pergaminho de opcao (102) e pocao de buff
 * tipo 27. Cliente EP42 sub_1409E50FC (0x1409E5223): tipo 27 -> quantidade = opcoes & 0x7F (+0x188), valor do buff = opcoes >> 7
 * (+0x190, o "+ X%" do tooltip e o valor que entra no buff). */
static inline Bool RTItemTypeHasLowCount(UInt32 ItemType) {
	return ItemType == RUNTIME_ITEM_TYPE_FORCE_CORE_ORDER_SHEET || ItemType == RUNTIME_ITEM_TYPE_POTION_SPECIAL;
}

/* Nucleos: quando o arquivo do cliente diz que nao empilham, sao um por slot e com opcoes 0. O Pedido, a loja e a Medalha de Honra do
 * cliente comparam as opcoes com 0: um nucleo com "quantidade 1" nas opcoes nao conta como material. */
static inline Bool RTItemTypeIsCore(UInt32 ItemType) {
	return ItemType == RUNTIME_ITEM_TYPE_UPGRADE_CORE || ItemType == RUNTIME_ITEM_TYPE_FORCE_CORE ||
		ItemType == RUNTIME_ITEM_TYPE_CORE_ENHANCER || ItemType == RUNTIME_ITEM_TYPE_BIKE_UPGRADE_CORE ||
		ItemType == RUNTIME_ITEM_TYPE_BIKE_FORCE_CORE || ItemType == RUNTIME_ITEM_TYPE_EXTREME_CORE ||
		ItemType == RUNTIME_ITEM_TYPE_CHAOS_CORE;
}

static inline UInt64 RTItemStackCountMask(UInt32 ItemType) {
	if (ItemType == RUNTIME_ITEM_TYPE_POTION_STACKABLE) return 0xFFFFULL;
	if (ItemType == RUNTIME_ITEM_TYPE_QUEST_S || ItemType == RUNTIME_ITEM_TYPE_QUEST_N || RTItemTypeHasLowCount(ItemType))
		return RUNTIME_QUEST_ITEM_COUNT_MASK;
	return UINT64_MAX;
}

/* Tipos sem mascara propria (mascara = tudo) tratam as opcoes inteiras como quantidade. Itens de evento (tipo 67, Evento S/Guirlanda:
 * 0x403d70 = evento 0x3d70 + quantidade 1 nos bits altos) e elixires com metadados acima da quantidade passam de MaxStackSize: nao e
 * contagem de pilha, entao dividir/juntar so corrompe (a divisao de 999 criou 100+ pilhas "999" a partir de 0x403d70). */
/* Itens de evento (tipos 67 e 70): a quantidade fica nos bits 22..31 das opcoes (cliente EP42 sub_1409E50FC: (opcoes >> 22) & 0x3FF;
 * reconstrucao 0x1409E7xxx: opcoes = quantidade << 22 | ...), o resto (id do evento, bits baixos) e metadado. */
/* Orbe do Dragao: um por slot, opcoes = id da quest sem contagem */
#define RUNTIME_ITEM_DRAGON_ORB_ID 33556893
#define RUNTIME_ITEM_DRAGON_ORB_OPTION 2192ULL

#define RUNTIME_EVENT_ITEM_COUNT_SHIFT 22
#define RUNTIME_EVENT_ITEM_COUNT_FIELD (0x3FFULL << RUNTIME_EVENT_ITEM_COUNT_SHIFT)
static inline Bool RTItemTypeHasEventCount(UInt32 ItemType) {
	return ItemType == 67 || ItemType == 70;
}

/* Quantidade, opcoes com outra quantidade e limite da pilha, para qualquer tipo (com a regra dos itens de evento acima) */
static inline UInt64 RTItemGetStackCount(UInt32 ItemType, UInt64 Options) {
	if (RTItemTypeHasEventCount(ItemType)) return (Options & RUNTIME_EVENT_ITEM_COUNT_FIELD) >> RUNTIME_EVENT_ITEM_COUNT_SHIFT;
	return Options & RTItemStackCountMask(ItemType);
}

static inline UInt64 RTItemWithStackCount(UInt32 ItemType, UInt64 Options, UInt64 Count) {
	if (RTItemTypeHasEventCount(ItemType)) return (Options & ~RUNTIME_EVENT_ITEM_COUNT_FIELD) | (Count << RUNTIME_EVENT_ITEM_COUNT_SHIFT);
	return (Options & ~RTItemStackCountMask(ItemType)) | Count;
}

static inline UInt64 RTItemStackCountLimit(RTItemDataRef Item) {
	UInt64 Max = RTItemTypeHasEventCount(Item->ItemType) ? (RUNTIME_EVENT_ITEM_COUNT_FIELD >> RUNTIME_EVENT_ITEM_COUNT_SHIFT) : RTItemStackCountMask(Item->ItemType);
	return MIN((UInt64)Item->MaxStackSize, Max);
}

static inline Bool RTItemOptionsAreStackCount(RTItemDataRef Item, UInt64 Options) {
	if (!Item) return false;
	UInt64 Mask = RTItemStackCountMask(Item->ItemType);
	return RTItemTypeHasEventCount(Item->ItemType) || Mask != UINT64_MAX || Options <= (UInt64)Item->MaxStackSize;
}

static inline Bool RTItemMergeStackOptions(RTItemDataRef Item, RTItemSlotRef Source, RTItemSlotRef Destination) {
	if (RTItemTypeHasEventCount(Item->ItemType)) {
		UInt64 EventLimit = RTItemStackCountLimit(Item);
		UInt64 EventMetadata = Source->ItemOptions & ~RUNTIME_EVENT_ITEM_COUNT_FIELD;
		if (EventMetadata != (Destination->ItemOptions & ~RUNTIME_EVENT_ITEM_COUNT_FIELD)) return false;
		UInt64 EventDestination = MAX(1, RTItemGetStackCount(Item->ItemType, Destination->ItemOptions));
		if (EventDestination >= EventLimit) return false;
		UInt64 EventSource = MAX(1, RTItemGetStackCount(Item->ItemType, Source->ItemOptions));
		UInt64 EventMoved = MIN(EventSource, EventLimit - EventDestination);
		Destination->ItemOptions = RTItemWithStackCount(Item->ItemType, EventMetadata, EventDestination + EventMoved);
		Source->ItemOptions = RTItemWithStackCount(Item->ItemType, EventMetadata, EventSource - EventMoved);
		return true;
	}

	UInt64 Mask = RTItemStackCountMask(Item->ItemType);
	UInt64 Limit = MIN((UInt64)Item->MaxStackSize, Mask);
	UInt64 Metadata = Source->ItemOptions & ~Mask;
	if (Metadata != (Destination->ItemOptions & ~Mask) ||
		(Mask == UINT64_MAX && Source->ItemOptions != Destination->ItemOptions && Source->ItemOptions > Limit)) return false;

	UInt64 DestinationCount = MAX(1, Destination->ItemOptions & Mask);
	if (DestinationCount >= Limit) return false;
	UInt64 SourceCount = MAX(1, Source->ItemOptions & Mask);
	UInt64 Moved = MIN(SourceCount, Limit - DestinationCount);
	Destination->ItemOptions = Metadata | (DestinationCount + Moved);
	Source->ItemOptions = Metadata | (SourceCount - Moved);
	return true;
}

static inline Int32 RTItemClientMaxStackSize(RTItemDataRef ItemData) {
	if (!ItemData) return 0;
	return ItemData->ClientMaxStackSize > 0 ? ItemData->ClientMaxStackSize : ItemData->MaxStackSize;
}

/* Fill missing metadata in known Chloe material stacks and type-27 buff potions. */
UInt64 RTItemNormalizeOptions(RTItemDataRef ItemData, UInt64 Options);

EXTERN_C_END
