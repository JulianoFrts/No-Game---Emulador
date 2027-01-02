#pragma once
#include "RuntimeLib/Altar.h"

/* Altar Interior no PostgreSQL (migracoes 0082 e 0083). Sem linha salva = estado inicial (objetos no nivel 1). */
Bool AltarStateLoad(Int32 AccountID, Int32 CharacterID, struct _RTAltarInfo* Info);

/* Grava o Altar e, se BeforeInventory nao for NULL, o inventario na mesma transacao.
 * 1 = gravado (After->Revision atualizada), 0 = recusado sem mudar nada, -1 = incerto ou banco fora. */
Int32 AltarStateCommit(Int32 AccountID, Int32 CharacterID, struct _RTAltarInfo* After,
    RTCharacterInventoryInfoRef BeforeInventory, RTCharacterInventoryInfoRef AfterInventory);

/* Desconta os pontos com o tempo e refaz os atributos quando a etapa da condicao muda; o cliente faz a mesma conta sozinho (OnAltar.c) */
Void AltarUpdateBonus(RTRuntimeRef Runtime, Int32 CharacterID, RTCharacterRef Character);
