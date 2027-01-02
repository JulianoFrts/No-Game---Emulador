#pragma once

#include <CoreLib/CoreLib.h>

EXTERN_C_BEGIN

enum {
    ACCOUNT_STATUS_NORMAL = 0x20,
    ACCOUNT_STATUS_INVALID_CREDENTIALS,
    ACCOUNT_STATUS_ALREADY_LOGGED_IN,
    ACCOUNT_STATUS_OUT_OF_SERVICE,
    ACCOUNT_STATUS_ACCOUNT_EXPIRED,
    ACCOUNT_STATUS_IP_BANNED,
    ACCOUNT_STATUS_ACCOUNT_BANNED,
    ACCOUNT_STATUS_TEST_SERVER_TRIAL,
    ACCOUNT_STATUS_PC_CAFE,
    ACCOUNT_STATUS_ACCOUNT_NOT_VERIFIED,
    ACCOUNT_STATUS_ACCOUNT_IS_DELETED,
    ACCOUNT_STATUS_ACCOUNT_IS_LOCKED,
};

enum {
    LOGIN_STATUS_ERROR = 0,
    LOGIN_STATUS_SUCCESS = 1,
};

enum {
    SERVER_STATUS_ONLINE,
    SERVER_STATUS_MAINTENANCE,
    SERVER_STATUS_UNAVAILABLE,
};

enum {
    SYSTEM_MESSAGE_NONE,
    SYSTEM_MESSAGE_DUAL_LOGIN,
    SYSTEM_MESSAGE_DISCONNECTED,
    SYSTEM_MESSAGE_LOGIN_SUCCESS = 0x09,
};

enum {
    CREATE_CHARACTER_STATUS_DBERROR                 = 1,
    CREATE_CHARACTER_STATUS_NAME_OCCUPIED           = 3,
    CREATE_CHARACTER_STATUS_NAME_VALIDATION_FAILED  = 4,
    CREATE_CHARACTER_STATUS_NOT_ALLOWED             = 5,
    CREATE_CHARACTER_STATUS_SUCCESS                 = 0xA8,
};

enum {
    WORLD_TYPE_NONE             = 0x00,
    WORLD_TYPE_PREMIUM          = 0x04,
    WORLD_TYPE_NATION           = 0x08,
    WORLD_TYPE_WAR              = 0x10,
    WORLD_TYPE_RESTRICTED       = 0x20,
    WORLD_TYPE_WAR_LOBBY_START  = 0x40,
    WORLD_TYPE_WAR_LOBBY_END    = 0x80,
    WORLD_TYPE_WAR_LOBBY_CLOSED = 0x100,
    WORLD_TYPE_WAR_CLOSED       = 0x200,
    WORLD_TYPE_TRADE            = 0x400,
    WORLD_TYPE_RULING_BOSS      = 0x80000, /* Canal dos Chefes Governantes (icone BossChannel, cliente sub_1405B9914) */
};

enum {
    STORAGE_TYPE_INVENTORY = 0,
    STORAGE_TYPE_EQUIPMENT = 1,
    STORAGE_TYPE_WAREHOUSE = 2,
};

enum {
    DBSYNC_CHARACTER_DATA           = 1 << 0,
    DBSYNC_CHARACTER_EQUIPMENT      = 1 << 1,
    DBSYNC_CHARACTER_INVENTORY      = 1 << 2,
    DBSYNC_CHARACTER_SKILLSLOT      = 1 << 3,
    DBSYNC_CHARACTER_QUICKSLOT      = 1 << 4,
    DBSYNC_CHARACTER_QUESTDATA      = 1 << 5,
    DBSYNC_CHARACTER_QUESTFLAG      = 1 << 6,
    DBSYNC_CHARACTER_ACHIEVEMENT    = 1 << 7,
    DBSYNC_CHARACTER_ESSENCERUNE    = 1 << 8,
    DBSYNC_CHARACTER_BLENDEDRUNE    = 1 << 9,
    DBSYNC_CHARACTER_HONORMEDAL     = 1 << 10,
    DBSYNC_CHARACTER_OVERLORD       = 1 << 11,
    DBSYNC_CHARACTER_TRANSFORM      = 1 << 12,
    DBSYNC_CHARACTER_TRANSCENDENCE  = 1 << 13,
    DBSYNC_CHARACTER_MERCENARY      = 1 << 14,
    DBSYNC_CHARACTER_CRAFT          = 1 << 15,

    DBSYNC_ACCOUNT_ACHIEVEMENT      = 1 << 16,
    DBSYNC_ACCOUNT_WAREHOUSE        = 1 << 17,
    DBSYNC_ACCOUNT_MERIT            = 1 << 18,
    DBSYNC_ACCOUNT_COLLECTION       = 1 << 19,
};

enum {
    CHARACTER_SUBPASSWORD_TYPE_CHARACTER = 1,
};

enum {
    CHARACTER_NATION_MASK_NONE          = 0,
    CHARACTER_NATION_MASK_NEUTRAL       = 1 << 0,
    CHARACTER_NATION_MASK_CAPELLA       = 1 << 1,
    CHARACTER_NATION_MASK_PROCYON       = 1 << 2,
    CHARACTER_NATION_MASK_GAMEMASTER    = 1 << 3,
};

enum {
    EQUIPMENT_SLOT_INDEX_HELMED                         = 0,
    EQUIPMENT_SLOT_INDEX_SUIT                           = 1,
    EQUIPMENT_SLOT_INDEX_GLOVES                         = 2,
    EQUIPMENT_SLOT_INDEX_BOOTS                          = 3,
    EQUIPMENT_SLOT_INDEX_WEAPON_LEFT_HAND               = 4,
    EQUIPMENT_SLOT_INDEX_WEAPON_RIGHT_HAND              = 5,
    EQUIPMENT_SLOT_INDEX_EPAULET                        = 6,
    EQUIPMENT_SLOT_INDEX_AMULETT                        = 7,
    EQUIPMENT_SLOT_INDEX_RING_TOP_LEFT                  = 8,
    EQUIPMENT_SLOT_INDEX_RING_TOP_RIGHT                 = 9,
    EQUIPMENT_SLOT_INDEX_VEHICLE                        = 10,
    EQUIPMENT_SLOT_INDEX_PET                            = 11,

    EQUIPMENT_SLOT_INDEX_EARRING_LEFT                   = 13,
    EQUIPMENT_SLOT_INDEX_EARRING_RIGHT                  = 14,
    EQUIPMENT_SLOT_INDEX_BRACELET_LEFT                  = 15,
    EQUIPMENT_SLOT_INDEX_BRACELET_RIGHT                 = 16,
    EQUIPMENT_SLOT_INDEX_RING_LEFT_BOTTOM               = 17,
    EQUIPMENT_SLOT_INDEX_RING_RIGHT_BOTTOM              = 18,
    EQUIPMENT_SLOT_INDEX_BELT                           = 19,
    EQUIPMENT_SLOT_INDEX_PET_EXTENDER                   = 20,
    EQUIPMENT_SLOT_INDEX_CHARM                          = 21,
    EQUIPMENT_SLOT_INDEX_EFFECTOR_LEFT                  = 22,
    EQUIPMENT_SLOT_INDEX_EFFECTOR_RIGHT                 = 23,
    EQUIPMENT_SLOT_INDEX_LINKED_WEAPON                  = 24,
    EQUIPMENT_SLOT_INDEX_DISPLAYED_COSTUME_SLOT_4       = 25,
    EQUIPMENT_SLOT_INDEX_DISPLAYED_COSTUME_SLOT_3       = 26,
    EQUIPMENT_SLOT_INDEX_DISPLAYED_COSTUME_SLOT_2       = 27,
    EQUIPMENT_SLOT_INDEX_APPLIED_COSTUME_SLOT_1         = 28,
    EQUIPMENT_SLOT_INDEX_DIALOG_BUBBLE                  = 29,
    EQUIPMENT_SLOT_INDEX_TALISMAN                       = 30,
    EQUIPMENT_SLOT_INDEX_DISPLAYED_COSTUME_SLOT_1       = 31,
    EQUIPMENT_SLOT_INDEX_CARNELIAN                      = 32,
    EQUIPMENT_SLOT_INDEX_ARCANA_LEFT                    = 33,
    EQUIPMENT_SLOT_INDEX_ARCANA_RIGHT                   = 34,

    EQUIPMENT_SLOT_INDEX_DISPLAYED_COSTUME_VEHICLE      = 36,
    EQUIPMENT_SLOT_INDEX_APPLIED_COSTUME_FORCE_WING     = 37,
    EQUIPMENT_SLOT_INDEX_DISPLAYED_COSTUME_FORCE_WING   = 38,
    EQUIPMENT_SLOT_INDEX_DISPLAYED_PET                  = 39,
    EQUIPMENT_SLOT_INDEX_BADGE                          = 40,
    EQUIPMENT_SLOT_INDEX_CUBE_SLOT_1                    = 41,
    EQUIPMENT_SLOT_INDEX_CUBE_SLOT_2                    = 42,
    EQUIPMENT_SLOT_INDEX_CUBE_SLOT_3                    = 43,

};

enum CABAL_CHAT_MSG_TYPE {
    CHAT_MSG_TYPE_NORMAL            = 0,  // Chat local / proximo (balao branco)
    CHAT_MSG_TYPE_PARTY             = 1,  // Chat exclusivo de grupo / party (rosa)
    CHAT_MSG_TYPE_GUILD             = 2,  // Chat de guilda (verde claro)
    CHAT_MSG_TYPE_WHISPER           = 3,  // Sussurro privado (lilas)
    CHAT_MSG_TYPE_TRADE             = 4,  // Canal de comercio / troca (laranja)
    CHAT_MSG_TYPE_SHOUT             = 5,  // Grito / Loud na regiao (azul)
    CHAT_MSG_TYPE_CHANNEL           = 6,  // Mensagem geral do canal (amarelo)
    CHAT_MSG_TYPE_GAME_SOLO         = 7,  // INFO_EXP_SOLO / Mensagens de sistema gerais (verde vivo)
    CHAT_MSG_TYPE_OPERATOR          = 8,  // Avisos de operadores do servidor
    CHAT_MSG_TYPE_GM                = 9,  // Mensagem oficial de Game Master (vermelho)
    CHAT_MSG_TYPE_ALLY              = 10, // Alianca de grupos / federacao
    CHAT_MSG_TYPE_LOGIN             = 11, // Avisos da tela de login e boas-vindas
    CHAT_MSG_TYPE_GAME_PARTY        = 12, // INFO_EXP_GRUPO / Bonus de grupo EXP (cyan esmeralda)
    CHAT_MSG_TYPE_EVENT             = 13, // Alertas e mensagens de eventos ativos
    CHAT_MSG_TYPE_DISABLE           = 14, // Mensagens desabilitadas / bloqueadas
    CHAT_MSG_TYPE_UNDERATTACK       = 15, // Alerta de ataque sofrido em guerra de missao
    CHAT_MSG_TYPE_GUILD_NOTICE      = 16, // Notificacao fixa no quadro da guilda
    CHAT_MSG_TYPE_GUILD_DESC        = 17, // Mensagem descritiva de guilda
    CHAT_MSG_TYPE_BUDDY_DESC        = 18, // Mensagens de lista de amigos
    CHAT_MSG_TYPE_WARNING           = 19, // Alertas vermelhos de perigo / infracao
    CHAT_MSG_TYPE_LOTTERY           = 20, // Mensagens de dados/sorteios (/lottery)
    CHAT_MSG_TYPE_BROADCAST_AUTO    = 21, // Transmissao automatizada de sistema
    CHAT_MSG_TYPE_BROADCAST_MANUAL_NOTI = 22,  // Anuncio global manual do GM (semi-noticia)
    CHAT_MSG_TYPE_BROADCAST_MANUAL_EVENT = 23, // Anuncio de evento / novidade
    CHAT_MSG_TYPE_AGENTSHOP         = 24, // Alertas de compras/vendas do leilao
    CHAT_MSG_TYPE_LORD_BROADCAST    = 25, // Transmissao do Lorde da Guerra
    CHAT_MSG_TYPE_INSTANCE_LORD_BROADCAST = 26, // Transmissao delegada do Lorde
    CHAT_MSG_TYPE_GM_CMD_BROADCAST  = 27, // Broadcast vermelho de comando de GM
    CHAT_MSG_TYPE_FORCECALIBUR_BROADCAST = 28, // Mensagens da Force Calibur
    CHAT_MSG_TYPE_SYSTEM_BOARDCAST  = 29, // Broadcast de sistema geral
    CHAT_MSG_TYPE_NEED_PARTY        = 30, // Procura-se grupo
    CHAT_MSG_TYPE_BLENDED_MSG_ATTACK = 31,
    CHAT_MSG_TYPE_BLENDED_MSG_ATTACKED = 32,
    CHAT_MSG_TYPE_UNIQUE_DROP       = 33, // Notificacao global de drop de item raro/unico
    CHAT_MSG_TYPE_MEGAPHONE         = 34, // Mensagem mundial de megafone (cyan eletrico)
    CHAT_MSG_TYPE_MISSION           = 35, // Mensagens de coleta e abate de missoes
    CHAT_MSG_TYPE_COUNT
};

#define CHAT_NORMAL                     CHAT_MSG_TYPE_NORMAL
#define CHAT_PARTY                      CHAT_MSG_TYPE_PARTY
#define CHAT_GUILD                      CHAT_MSG_TYPE_GUILD
#define CHAT_WHISPER                    CHAT_MSG_TYPE_WHISPER
#define CHAT_TRADE                      CHAT_MSG_TYPE_TRADE
#define CHAT_SHOUT                      CHAT_MSG_TYPE_SHOUT
#define CHAT_CHANNEL                    CHAT_MSG_TYPE_CHANNEL
#define CHAT_GAME_SOLO                  CHAT_MSG_TYPE_GAME_SOLO
#define CHAT_OPERATOR                   CHAT_MSG_TYPE_OPERATOR
#define CHAT_GM                         CHAT_MSG_TYPE_GM
#define CHAT_GAME_PARTY                 CHAT_MSG_TYPE_GAME_PARTY
#define CHAT_WARNING                    CHAT_MSG_TYPE_WARNING
#define CHAT_UNIQUE_DROP                CHAT_MSG_TYPE_UNIQUE_DROP
#define CHAT_MEGAPHONE                  CHAT_MSG_TYPE_MEGAPHONE

enum CABAL_CHANNEL_TYPE {
    CHANNEL_TYPE_NORMAL                 = 0x0001, // Canal livre convencional
    CHANNEL_TYPE_PREMIUM                = 0x0004, // Exclusivo servico Premium
    CHANNEL_TYPE_NATION                 = 0x0008, // Capella / Procyon
    CHANNEL_TYPE_WAR_TIER_1             = 0x0010, // Guerra de Missao Lv 52..79
    CHANNEL_TYPE_WAR_TIER_2             = 0x0020, // Guerra de Missao Lv 80..109
    CHANNEL_TYPE_WAR_TIER_3             = 0x0040, // Guerra de Missao Lv 110..139
    CHANNEL_TYPE_WAR_TIER_4             = 0x0080, // Guerra de Missao Lv 140..169
    CHANNEL_TYPE_WAR_TIER_5             = 0x0100, // Guerra de Missao Lv 170..199
    CHANNEL_TYPE_WAR_TIER_6             = 0x0200, // Guerra de Missao Lv 200
    CHANNEL_TYPE_TRADE                  = 0x0400, // Canal de mercado / comercio
    CHANNEL_TYPE_PK_FREE                = 0x0800, // PK livre sem penalidade
};

enum CABAL_ITEM_DURATION_TYPE {
    ITEM_DURATION_PERMANENT             = 0, // Permanente
    ITEM_DURATION_HOURS                 = 1, // Durabilidade em horas cronometradas
    ITEM_DURATION_DAYS                  = 2, // Durabilidade em dias corridos
    ITEM_DURATION_EXPIRE_TIMESTAMP      = 3, // Data e hora exatas de expiracao (Unix timestamp)
    ITEM_DURATION_USAGE_COUNT           = 4, // Quantidade de usos restantes
};

enum CABAL_DUNGEON_CATEGORY {
    DUNGEON_CATEGORY_MISSION            = 0, // Dungeons de missao comuns
    DUNGEON_CATEGORY_DX                 = 1, // Dungeons DX (Facil, Medio, Dificil, Desperto)
    DUNGEON_CATEGORY_CHAOS_ARENA        = 2, // Arena do Caos Nv 1..7
    DUNGEON_CATEGORY_AWAKENED           = 3, // Calaboucos Despertos
    DUNGEON_CATEGORY_MAD                = 4, // Calaboucos de Obtencao de MXP (Get_Mxp)
    DUNGEON_CATEGORY_SOLO_RAID          = 5, // Incursoes Solo (Pandemonio, etc.)
    DUNGEON_CATEGORY_ETERNAL_ARENA      = 6, // Arena Eterna
};

enum CABAL_DUNGEON_CLEAR_STATUS {
    DUNGEON_CLEAR_STATUS_FAILED         = 0, // Falha / tempo esgotado
    DUNGEON_CLEAR_STATUS_SUCCESS        = 1, // Sucesso / concluido com exito
    DUNGEON_CLEAR_STATUS_ABORTED        = 2, // Abandonado pelo jogador
};

enum CABAL_OVERLORD_ACTION {
    OVERLORD_ACTION_LEARN_POINT         = 1,
    OVERLORD_ACTION_RESET_POINTS        = 2,
    OVERLORD_ACTION_MYTH_REBIRTH        = 32, // Action 32: Ressurreicao do Dominio Mitico
};

#define ACTION_MYTH_REBIRTH             OVERLORD_ACTION_MYTH_REBIRTH

EXTERN_C_END