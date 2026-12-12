#pragma once

#include <CoreLib/CoreLib.h>

EXTERN_C_BEGIN

#define CLIENT_RSA_PAYLOAD_LENGTH 162

#define MAX_HOSTNAME_LENGTH 64
#define MAX_USERNAME_LENGTH 16
#define MAX_PASSWORD_LENGTH 16
#define MAX_PASSWORD_SALT_LENGTH 64
#define MAX_PASSWORD_HASH_LENGTH 64
#define MAX_EMAIL_LENGTH 256
#define MAX_SERVER_COUNT 128
#define MAX_SESSIONKEY_LENGTH 32
#define MAX_ADDRESSIP_LENGTH 16
#define MAX_DESCRIPTION_LENGTH 256
#define MAX_CREDENTIALS_LENGTH 32

#define MAX_CHARACTER_COUNT 16
#define MIN_CHARACTER_NAME_LENGTH 4
#define MAX_CHARACTER_NAME_LENGTH 16
#define MIN_GUILD_NAME_LENGTH 3
#define MAX_GUILD_NAME_LENGTH 16
#define MAX_CHARACTER_QUICK_SLOT_COUNT 296
#define MAX_CHARACTER_NORMAL_FACE_COUNT 4
#define MAX_CHARACTER_NORMAL_HAIR_COUNT 7
#define MAX_CHARACTER_NORMAL_HAIR_COLOR_COUNT 8

#define MAX_SECRET_SHOP_COUNT 5

#define TERRAIN_SIZE				256
#define TERRAIN_SIZE_EXPONENT		8
#define TILE_SIZE					16
#define TILE_SIZE_EXPONENT			4
#define TILE_SIZE_MASK				0x0000000F

#define MOVEMENT_ERROR_TOLERANCE_SQUARE 256

#define MAX_WAYPOINT_COUNT 32

#define MIN_SUBPASSWORD_LENGTH 4
#define MAX_SUBPASSWORD_LENGTH 10
#define MIN_SUBPASSWORD_ANSWER_LENGTH 1
#define MAX_SUBPASSWORD_ANSWER_LENGTH 16

#define SERVER_CHARACTER_CHUNK_VIEW_RADIUS ServerOptionsGet()->CharacterViewRadius
#define SERVER_CHARACTER_VIEW_REFRESH_DELAY ServerOptionsGet()->CharacterViewRefreshMs
#define SERVER_CHARACTER_MAX_BUY_ITEM_COUNT		50
#define SERVER_CHARACTER_MAX_SELL_ITEM_COUNT	512

#define SERVER_DBSYNC_TIMEOUT_PRIORITY_LOW ServerOptionsGet()->SaveLowPriorityMs
#define SERVER_DBSYNC_TIMEOUT_PRIORITY_HIGH ServerOptionsGet()->SaveHighPriorityMs
#define SERVER_DBSYNC_TIMEOUT_ACK ServerOptionsGet()->SaveAckTimeoutMs
#define SERVER_SHUTDOWN_TIMEOUT ServerOptionsGet()->ShutdownTimeoutMs
#define SERVER_CHARACTER_TRANSFER_TIMEOUT ServerOptionsGet()->CharacterTransferTimeoutMs
#define SERVER_MAX_CHARACTER_TRANSFER_COUNT  256

// Paleta de Cores Canonicas do Cliente (D3DCOLOR / ARGB)
#define CHAT_COLOR_NORMAL                       0xFFEEEEEEU // Branco claro (Chat Normal / Geral)
#define CHAT_COLOR_PARTY                        0xFFFFACBBU // Rosa suave (Chat Grupo)
#define CHAT_COLOR_GUILD                        0xFF8CFF80U // Verde limao claro (Chat Guilda)
#define CHAT_COLOR_WHISPER                      0xFF8888FFU // Lavanda / Roxo claro (Sussurro)
#define CHAT_COLOR_TRADE                        0xFFFFC262U // Laranja suave (Negociacao)
#define CHAT_COLOR_SHOUT                        0xFF3D97F3U // Azul celeste (Grito / Loud)
#define CHAT_COLOR_CHANNEL                      0xFFFFFE8AU // Amarelo claro (Canal)
#define CHAT_COLOR_GAME_SOLO                    0xFF4BD500U // Verde vivo (TYPE_GAME / INFO_EXP_SOLO)
#define CHAT_COLOR_GAME_PARTY                   0xFF1BF5AAU // Cyan esmeralda (TYPE_GAME2 / INFO_EXP_GRUPO)
#define CHAT_COLOR_WARNING                      0xFFFF1616U // Vermelho alerta (Avisos/Penalidades)
#define CHAT_COLOR_GM                           0xFFFF4840U // Coral avermelhado (Mensagem de GM)
#define CHAT_COLOR_MEGAPHONE                    0xFF41EEFDU // Ciano eletrico (Megafone)
#define CHAT_COLOR_UNIQUE_DROP                  0xFFFEAC2CU // Dourado / Ambar (Drop de Item Unico)

// Tags Oficiais de Formatacao de Cor de Texto in-game do Cabal
#define CHAT_TAG_WHITE                          "_$0#"      // Branco
#define CHAT_TAG_YELLOW                         "_$1#"      // Amarelo claro
#define CHAT_TAG_ORANGE                         "_$2#"      // Laranja
#define CHAT_TAG_RED                            "_$3#"      // Vermelho alerta
#define CHAT_TAG_GREEN                          "_$4#"      // Verde (EXP Solo)
#define CHAT_TAG_CYAN                           "_$5#"      // Cyan / Esmeralda (EXP Grupo)
#define CHAT_TAG_BLUE                           "_$6#"      // Azul suave
#define CHAT_TAG_PURPLE                         "_$7#"      // Roxo suave
#define CHAT_TAG_GOLD                           "_$8#"      // Dourado
#define CHAT_TAG_RESET                          "$"         // Fechamento de tag de cor

// Helper Macros para Formatacao Segura de Strings Coloridas
#define FORMAT_CHAT_EXP_GROUP(text)             CHAT_TAG_CYAN text CHAT_TAG_RESET
#define FORMAT_CHAT_EXP_SOLO(text)              CHAT_TAG_GREEN text CHAT_TAG_RESET
#define FORMAT_CHAT_WARNING(text)               CHAT_TAG_RED text CHAT_TAG_RESET
#define FORMAT_CHAT_NOTICE(text)                CHAT_TAG_YELLOW text CHAT_TAG_RESET

// Itens e Kinds Especiais Canonicos
#define ITEM_KIND_MEMORY_FRAGMENT               70368777739753ULL
#define ITEM_ID_MEMORY_FRAGMENT                 33557993U

EXTERN_C_END