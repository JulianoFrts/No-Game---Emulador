#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "Shared/Enumerations.h"
#include "Shared/Constants.h"

// 1. Static asserts on Chat Message Types matching official client CChatMsg::MsgType
_Static_assert(CHAT_MSG_TYPE_NORMAL == 0, "CHAT_MSG_TYPE_NORMAL must be 0");
_Static_assert(CHAT_MSG_TYPE_PARTY == 1, "CHAT_MSG_TYPE_PARTY must be 1");
_Static_assert(CHAT_MSG_TYPE_GUILD == 2, "CHAT_MSG_TYPE_GUILD must be 2");
_Static_assert(CHAT_MSG_TYPE_WHISPER == 3, "CHAT_MSG_TYPE_WHISPER must be 3");
_Static_assert(CHAT_MSG_TYPE_TRADE == 4, "CHAT_MSG_TYPE_TRADE must be 4");
_Static_assert(CHAT_MSG_TYPE_SHOUT == 5, "CHAT_MSG_TYPE_SHOUT must be 5");
_Static_assert(CHAT_MSG_TYPE_CHANNEL == 6, "CHAT_MSG_TYPE_CHANNEL must be 6");
_Static_assert(CHAT_MSG_TYPE_GAME_SOLO == 7, "CHAT_MSG_TYPE_GAME_SOLO must be 7 (TYPE_GAME)");
_Static_assert(CHAT_MSG_TYPE_OPERATOR == 8, "CHAT_MSG_TYPE_OPERATOR must be 8");
_Static_assert(CHAT_MSG_TYPE_GM == 9, "CHAT_MSG_TYPE_GM must be 9");
_Static_assert(CHAT_MSG_TYPE_GAME_PARTY == 12, "CHAT_MSG_TYPE_GAME_PARTY must be 12 (TYPE_GAME2)");
_Static_assert(CHAT_MSG_TYPE_WARNING == 19, "CHAT_MSG_TYPE_WARNING must be 19");
_Static_assert(CHAT_MSG_TYPE_UNIQUE_DROP == 33, "CHAT_MSG_TYPE_UNIQUE_DROP must be 33");
_Static_assert(CHAT_MSG_TYPE_MEGAPHONE == 34, "CHAT_MSG_TYPE_MEGAPHONE must be 34");

// 2. Static asserts on Chat ARGB Colors matching client m_aColorChatMsg
_Static_assert(CHAT_COLOR_NORMAL == 0xFFEEEEEEU, "CHAT_COLOR_NORMAL mismatch");
_Static_assert(CHAT_COLOR_PARTY == 0xFFFFACBBU, "CHAT_COLOR_PARTY mismatch");
_Static_assert(CHAT_COLOR_GUILD == 0xFF8CFF80U, "CHAT_COLOR_GUILD mismatch");
_Static_assert(CHAT_COLOR_WHISPER == 0xFF8888FFU, "CHAT_COLOR_WHISPER mismatch");
_Static_assert(CHAT_COLOR_TRADE == 0xFFFFC262U, "CHAT_COLOR_TRADE mismatch");
_Static_assert(CHAT_COLOR_SHOUT == 0xFF3D97F3U, "CHAT_COLOR_SHOUT mismatch");
_Static_assert(CHAT_COLOR_CHANNEL == 0xFFFFFE8AU, "CHAT_COLOR_CHANNEL mismatch");
_Static_assert(CHAT_COLOR_GAME_SOLO == 0xFF4BD500U, "CHAT_COLOR_GAME_SOLO mismatch");
_Static_assert(CHAT_COLOR_GAME_PARTY == 0xFF1BF5AAU, "CHAT_COLOR_GAME_PARTY mismatch");
_Static_assert(CHAT_COLOR_WARNING == 0xFFFF1616U, "CHAT_COLOR_WARNING mismatch");
_Static_assert(CHAT_COLOR_GM == 0xFFFF4840U, "CHAT_COLOR_GM mismatch");
_Static_assert(CHAT_COLOR_MEGAPHONE == 0xFF41EEFDU, "CHAT_COLOR_MEGAPHONE mismatch");

// 3. Static asserts on Overlord actions
_Static_assert(OVERLORD_ACTION_LEARN_POINT == 1, "OVERLORD_ACTION_LEARN_POINT must be 1");
_Static_assert(OVERLORD_ACTION_RESET_POINTS == 2, "OVERLORD_ACTION_RESET_POINTS must be 2");
_Static_assert(OVERLORD_ACTION_MYTH_REBIRTH == 32, "OVERLORD_ACTION_MYTH_REBIRTH must be 32");

// 4. Static asserts on Item Duration Types and Special Kinds
_Static_assert(ITEM_DURATION_PERMANENT == 0, "ITEM_DURATION_PERMANENT must be 0");
_Static_assert(ITEM_DURATION_HOURS == 1, "ITEM_DURATION_HOURS must be 1");
_Static_assert(ITEM_DURATION_DAYS == 2, "ITEM_DURATION_DAYS must be 2");
_Static_assert(ITEM_DURATION_EXPIRE_TIMESTAMP == 3, "ITEM_DURATION_EXPIRE_TIMESTAMP must be 3");
_Static_assert(ITEM_DURATION_USAGE_COUNT == 4, "ITEM_DURATION_USAGE_COUNT must be 4");
_Static_assert(ITEM_KIND_MEMORY_FRAGMENT == 70368777739753ULL, "ITEM_KIND_MEMORY_FRAGMENT must match");
_Static_assert(ITEM_ID_MEMORY_FRAGMENT == 33557993U, "ITEM_ID_MEMORY_FRAGMENT must match");
_Static_assert((ITEM_KIND_MEMORY_FRAGMENT & 0xFFFFFFFULL) == (ITEM_ID_MEMORY_FRAGMENT | 0x1000U), "bound fragment kind = id + bind bit");

// 5. Static asserts on Dungeon Categories
_Static_assert(DUNGEON_CATEGORY_MISSION == 0, "DUNGEON_CATEGORY_MISSION must be 0");
_Static_assert(DUNGEON_CATEGORY_DX == 1, "DUNGEON_CATEGORY_DX must be 1");
_Static_assert(DUNGEON_CATEGORY_CHAOS_ARENA == 2, "DUNGEON_CATEGORY_CHAOS_ARENA must be 2");
_Static_assert(DUNGEON_CATEGORY_AWAKENED == 3, "DUNGEON_CATEGORY_AWAKENED must be 3");
_Static_assert(DUNGEON_CATEGORY_MAD == 4, "DUNGEON_CATEGORY_MAD must be 4");

int main(void) {
    // Dynamic runtime validation of in-game color tags
    assert(strcmp(CHAT_TAG_WHITE, "_$0#") == 0);
    assert(strcmp(CHAT_TAG_YELLOW, "_$1#") == 0);
    assert(strcmp(CHAT_TAG_ORANGE, "_$2#") == 0);
    assert(strcmp(CHAT_TAG_RED, "_$3#") == 0);
    assert(strcmp(CHAT_TAG_GREEN, "_$4#") == 0);
    assert(strcmp(CHAT_TAG_CYAN, "_$5#") == 0);
    assert(strcmp(CHAT_TAG_RESET, "$") == 0);

    // Format helper verification
    const char* ExpGroupText = FORMAT_CHAT_EXP_GROUP("Bonus de grupo 1,017,250(EXP)");
    assert(strcmp(ExpGroupText, "_$5#Bonus de grupo 1,017,250(EXP)$") == 0);

    const char* ExpSoloText = FORMAT_CHAT_EXP_SOLO("Obteve 50,000 EXP");
    assert(strcmp(ExpSoloText, "_$4#Obteve 50,000 EXP$") == 0);

    const char* WarningText = FORMAT_CHAT_WARNING("Aviso de Sistema");
    assert(strcmp(WarningText, "_$3#Aviso de Sistema$") == 0);

    // Channel flags bitmask validation
    assert((CHANNEL_TYPE_NORMAL & CHANNEL_TYPE_PREMIUM) == 0);
    assert((CHANNEL_TYPE_WAR_TIER_1 | CHANNEL_TYPE_WAR_TIER_2) == 0x0030);

    // Backward compatibility aliases validation
    assert(CHAT_NORMAL == CHAT_MSG_TYPE_NORMAL);
    assert(CHAT_PARTY == CHAT_MSG_TYPE_PARTY);
    assert(CHAT_GUILD == CHAT_MSG_TYPE_GUILD);
    assert(CHAT_WHISPER == CHAT_MSG_TYPE_WHISPER);
    assert(CHAT_TRADE == CHAT_MSG_TYPE_TRADE);
    assert(CHAT_SHOUT == CHAT_MSG_TYPE_SHOUT);
    assert(CHAT_GM == CHAT_MSG_TYPE_GM);
    assert(ACTION_MYTH_REBIRTH == 32);

    printf("[PASS] All taxonomy enums, ARGB colors, color tags and macros validated successfully!\n");
    return 0;
}
