#pragma once

#include "Base.h"
#include "Context.h"

EXTERN_C_BEGIN

/* Habilidade da Alma: estado por personagem em character_soul_ability (migracao 0041). Payload = struct _RTCharacterSoulAbilityInfo. */

// Le o estado do banco (zerado quando nao existe); false so quando o banco falha
Bool AbilityStateLoad(Int32 CharacterID, struct _RTCharacterSoulAbilityInfo *Info);
Bool AbilityStateSave(Int32 CharacterID, struct _RTCharacterSoulAbilityInfo *Info);
/* Converte o payload antigo de 1062 bytes (48/32/48) para o formato atual (60/30/48) */
Bool AbilityStateDecodeLegacy(const UInt8* Data, Int32 Length, struct _RTCharacterSoulAbilityInfo *Info);
/* Extensor de slot de runa (tipo 148, opcao 0 = aba 1 Essencia, 2 Suprema, 3 Karma): +1 slot. 0 ok, 58 no teto (S2C 285). */
#define ABILITY_SLOT_EXTEND_LIMIT 58
UInt8 AbilityExtendSlots(struct _RTCharacterSoulAbilityInfo *Info, Int32 Tab);

/* INITIALIZE EP42 (leitor 0x14088e0a6..0x14088e1fd): contagens e slots extras em +0x3C8..+0x3CD e os registros logo depois das
   quickslots (Essencia 8 B, Combinado 12 B, Karma 6 B), antes das Contas Bentas. Devolve o tamanho novo do quadro. */
UInt32 AbilityStateWriteInitialize(struct _RTCharacterSoulAbilityInfo *Info, UInt8 *Frame, UInt32 Length, UInt32 Capacity, UInt32 Offset,
    UInt32 *OutBytes);

EXTERN_C_END
