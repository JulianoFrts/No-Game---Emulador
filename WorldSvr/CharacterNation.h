#pragma once

#include "ClientProtocol.h"

Void ServerLoadCharacterNations(Int32 AccountID, GAME_DATA_CHARACTER_INDEX* Characters);
UInt8 ServerLoadCharacterNation(Int32 AccountID, Int32 CharacterID);
Bool ServerSaveCharacterNation(Int32 CharacterID, UInt8 Nation);
