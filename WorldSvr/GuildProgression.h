#pragma once

#include "Base.h"

typedef enum {
    GUILD_PROGRESSION_RELOAD = -1,
    GUILD_PROGRESSION_REFUSED = 0,
    GUILD_PROGRESSION_APPLIED = 1,
} GuildProgressionResult;

Bool GuildIsProgressionItem(RTItemDataRef Item);
GuildProgressionResult GuildUseProgressionItem(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 AccountID,
    Int32 CharacterID,
    RTItemSlotRef Slot,
    RTItemDataRef Item
);
UInt32 GuildCreditMonsterAPContribution(Int32 CharacterID, UInt32 APCount);
