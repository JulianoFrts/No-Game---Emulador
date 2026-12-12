#pragma once

#include "Context.h"

EXTERN_C_BEGIN

/* Buffs, Aura/BM e resfriamentos guardados entre sessoes (capturas oficiais 20261121-194604 e 20261121-201804):
 * - o restante e guardado na saida do canal (logout, troca de canal, selecao de personagem) e nao corre deslogado;
 * - no login os resfriamentos voltam pelo INITIALIZE (u16 em +8516, registros {u16 skill, u32 ms} antes do Merito) e os buffs
 *   pelo S2C 2110 (receptor 0x140908BAC: BM em +30, Aura em +33, registros de 96 bytes {u32 skill, u32 nivel, u32 ms});
 * - a pausa do calabouco congela os dois (RTDungeonResume empurra os prazos).
 * Banco: character_timer_state (migracao 0059), lida e apagada no login. */

/* Tempos do server_skill_cooltime_data.xml (CabalOVA EP36): SkillIdx e Lv1..Lv20 em ms */
Bool CharacterTimersLoadData(CString ServerDataPath);
Timestamp CharacterTimersCooldownMs(Int32 SkillID, Int32 SkillLevel);
Void CharacterTimersStartCooldown(RTCharacterRef Character, Int32 SkillID, Int32 SkillLevel, Timestamp Now);
Bool CharacterTimersIsOnCooldown(RTCharacterRef Character, Int32 SkillID, Timestamp Now);
Void CharacterTimersApplyDungeonReentryCooldowns(RTRuntimeRef Runtime, RTCharacterRef Character, Timestamp Now);

/* Serializacao do estado (exposta para os testes). Reference = instante a partir do qual o restante e medido. */
Int32 CharacterTimersEncode(RTCharacterRef Character, UInt32 OwnCharacterIndex, Timestamp Reference, UInt8* Buffer, Int32 Capacity);
Int32 CharacterTimersDecode(RTRuntimeRef Runtime, RTCharacterRef Character, UInt32 OwnCharacterIndex, Timestamp Now,
                            const UInt8* Buffer, Int32 Length);

Bool CharacterTimersSave(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 CharacterID, UInt32 OwnCharacterIndex);
/* Login: le e apaga a linha (devolve o tamanho, 0 sem linha, -1 erro); depois de criado o personagem, Restore aplica */
Int32 CharacterTimersFetch(Int32 CharacterID, UInt8* Buffer, Int32 Capacity);
Int32 CharacterTimersRestore(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 CharacterID, UInt32 OwnCharacterIndex,
                             const UInt8* Buffer, Int32 Length);

/* Resfriamentos no INITIALIZE legado (montado antes do personagem existir): acrescenta os registros dos dados lidos */
Int32 CharacterTimersAppendCooldowns(const UInt8* Buffer, Int32 Length, Timestamp Now);
Void CharacterTimersWriteCooldownCount(UInt8* Frame, Int32 Count);

/* S2C 2110 para o proprio cliente; o oficial manda em todo login, mesmo sem nenhum efeito */
Void CharacterTimersSendBuffList(ServerContextRef Server, SocketConnectionRef Connection, RTCharacterRef Character, Timestamp Now);

EXTERN_C_END
