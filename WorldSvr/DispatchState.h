#pragma once
#include "ClientSocket.h"
#include "RuntimeLib/Dispatch.h"

/* Despacho de pets no PostgreSQL (migracoes 0084 a 0086 e 0089). Sem linha salva = grau 1, sem missoes. */
Bool DispatchStateLoad(Int32 AccountID, Int32 CharacterID, struct _RTDispatchInfo* Info);

/* Grava o despacho e, se BeforeInventory nao for NULL, o inventario na mesma transacao.
 * 1 = gravado (After->Revision atualizada), 0 = recusado sem mudar nada, -1 = incerto ou banco fora. */
Int32 DispatchStateCommit(Int32 AccountID, Int32 CharacterID, struct _RTDispatchInfo* After,
    RTCharacterInventoryInfoRef BeforeInventory, RTCharacterInventoryInfoRef AfterInventory);

/* Todos os pets do catalogo do Armario (slot 6), lidos uma vez. Devolve a quantidade; 0 = indisponivel. */
Int32 DispatchStatePetCatalog(const UInt32** Pets);

/* 1 = a conta tem todos os pets (os zeros sao ignorados), 0 = falta algum, -1 = banco fora */
Int32 DispatchStateOwnsPets(Int32 AccountID, const UInt32 Pets[RUNTIME_DISPATCH_MAX_PETS]);

/* Login: carrega, ajusta o dia, completa as missoes e grava se mudou (OnDispatch.c). Sem sucesso, Info fica vazio e Loaded = false. */
Bool DispatchPrepareLogin(Int32 AccountID, Int32 CharacterID, struct _RTDispatchInfo* Info);

/* Areia de Pontos (C2S 285). 1 = usada, 0 = recusada sem mudar nada, -1 = gravacao incerta, conexao encerrada (nao responder). */
Int32 DispatchUseTimeItem(SocketRef Socket, ClientContextRef Client, SocketConnectionRef Connection, RTRuntimeRef Runtime,
    RTCharacterRef Character, UInt32 ItemID, const Void* Packet, UInt16 Length);

/* Avisa o cliente das pesquisas: progresso a cada minuto (3079) e o fim (3077) */
Void DispatchUpdateResearch(SocketRef Socket, ClientContextRef Client, SocketConnectionRef Connection, RTCharacterRef Character);

/* Tira os atributos do buff quando ele vence; o cliente faz a mesma conta sozinho */
Void DispatchUpdateStatBuff(RTRuntimeRef Runtime, RTCharacterRef Character);

/* Avisa o cliente quando os limites de uma aba da loja de troca zeram (3100) */
Void DispatchUpdateShop(SocketRef Socket, ClientContextRef Client, SocketConnectionRef Connection, RTCharacterRef Character);
