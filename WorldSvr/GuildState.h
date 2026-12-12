#pragma once

#include "Base.h"

EXTERN_C_BEGIN

Bool ServerLoadCharacterGuild(Int32 CharacterID, UInt32* GuildID, Char* GuildName, Int32 MaxNameLen);
Bool ServerLoadCharacterGuildInfo(Int32 CharacterID, UInt32* GuildID, Char* GuildName, Int32 MaxNameLen, UInt32* GuildLevel, UInt32* GuildPermissions);

Int32 ServerGuildCreate(Int32 CharacterID, const Char* GuildName);

EXTERN_C_END
