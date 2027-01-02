#pragma once

#include "Base.h"
#include "Context.h"
#include "ClientProtocol.h"

EXTERN_C_BEGIN

/* Colecao (EP23+). Dados do Collection.enc do cliente; estado por CONTA em account_collection (migracao 0044), payload = registros
   struct _CollectionSlot. Liberada pela quest collection_quest (3049) de cada personagem. Bonus por colecao: ability_value1/2/3 do
   Collection_reward com 30/60/100% das missoes completas. */

Bool CollectionLoadData(CString RuntimeDataPath);

// Le o estado da conta (vazio quando nao existe); false so quando o banco falha
Bool CollectionLoad(ClientContextRef Client);
Void CollectionUnload(ClientContextRef Client);

/* INITIALIZE EP42 (leitor 0x1408903D5): u16 contagem em +0x2280 e registros de 17 bytes na area variavel depois dos da Caixa de
   Presente e antes do Armario. Devolve o tamanho novo do quadro. */
UInt32 CollectionWriteInitialize(ClientContextRef Client, UInt8 *Frame, UInt32 Length, UInt32 Capacity);

// Recalcula as forcas de bonus do personagem (Character->CollectionForces); true quando mudou algo
Bool CollectionApplyForces(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character);

EXTERN_C_END
