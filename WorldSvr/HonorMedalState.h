#pragma once

#include "Base.h"
#include "Context.h"

EXTERN_C_BEGIN

/* Medalha de Honra: estado por personagem em character_honor_medal (migracao 0042). Payload = struct _RTCharacterHonorMedalInfo. */

// Le o estado do banco (zerado quando nao existe); false so quando o banco falha
Bool HonorMedalStateLoad(Int32 CharacterID, struct _RTCharacterHonorMedalInfo *Info);
Bool HonorMedalStateSave(Int32 CharacterID, struct _RTCharacterHonorMedalInfo *Info);

/* INITIALIZE EP42 (leitor 0x14088ff21..0x14088fffe): {u32 grau, u32 score} em +0x21C7, contagem em +0x21CF e registros de 15 bytes
   logo depois dos registros do Overlord, antes dos presets da Asa. Offset = inicio desses presets. Devolve o tamanho novo do quadro. */
UInt32 HonorMedalStateWriteInitialize(RTRuntimeRef Runtime, struct _RTCharacterHonorMedalInfo *Info, UInt8 *Frame, UInt32 Length,
    UInt32 Capacity, UInt32 Offset);

EXTERN_C_END
