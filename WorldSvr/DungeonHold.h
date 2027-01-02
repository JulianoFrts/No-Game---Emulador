#pragma once

#include "Context.h"

EXTERN_C_BEGIN

/* Instancia guardada (capturas oficiais 20261121-194604 e 20261121-201804):
 * - logout/troca de canal solo numa instancia ativa: ela fica 10 min (ou ate o fim do tempo da missao) para o dono voltar,
 *   com o tempo correndo; no login ele sai fora, na entrada;
 * - em TODO canal, o INITIALIZE leva o aviso no S2C 2056 sem grupo (receptor 0x1408E2D30): +772 u8 canal, +773 u32 calabouco,
 *   +777 u64 prazo unix -> "Voce tem um calabouco incompleto" e o "[Calabouco em progresso]" no menu;
 * - a volta pelo portao/menu no canal original reaproveita a instancia (RTRuntimeFindHeldDungeon, S2C 290 = 1).
 * Banco: dungeon_instance_hold (migracao 0060), para os outros canais saberem do aviso. */

/* Na saida do canal, antes do despawn: guarda se der e grava o aviso (em shutdown, nao guarda) */
Bool DungeonHoldOnExit(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character);
/* Encerra (expira) todas as instancias guardadas deste canal no banco (startup e shutdown) */
Void DungeonHoldExpireChannel(ServerContextRef Server);
/* Login: preenche o aviso no corpo do 2056 (Data = bytes depois do cabecalho de 6) se houver guarda valida;
   se o canal for o local, confirma a instancia em memoria e expira o registro obsoleto se nao existir */
Bool DungeonHoldWriteNotice(ServerContextRef Server, RTCharacterRef Character, Int32 CharacterID, UInt8* PartyInfoData, Int32 Length);
/* Calabouco de onde o personagem saiu na ultima vez (0 = nenhum): o login poe na saida dele, como o oficial */
Int32 DungeonHoldLastDungeon(Int32 CharacterID);
/* Voltou (ou a guarda acabou): apaga o aviso */
Void DungeonHoldClear(Int32 CharacterID);

EXTERN_C_END
