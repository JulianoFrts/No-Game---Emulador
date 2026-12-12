#pragma once
#include "Context.h"

/* Carrega a Configuracao de Combo do BM3 do personagem (character_bm3_combo); sem linha, fica vazia */
Bool Bm3ComboConfigLoad(RTCharacterRef Character, Int32 CharacterID);
/* Escreve as 5 predefinicoes no login EP42 (+0x3469 / +0x346D), como o oficial */
Void Bm3ComboConfigWriteInitialize(RTCharacterRef Character, UInt8* Frame);
