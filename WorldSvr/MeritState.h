#pragma once

#include "Base.h"
#include "Context.h"

EXTERN_C_BEGIN

/* Merito: estado por personagem em character_merit (migracao 0040). O payload e o bloco do INITIALIZE EP42: os 78 bytes fixos de +0x2156
   (Ouro, Platina, Diamante) seguidos dos registros na ordem do leitor do cliente. */

#define MERIT_FIXED_OFFSET 0x2156
#define MERIT_FIXED_SIZE 0x4e

// Monta o bloco fixo (78 bytes) e os registros; devolve o tamanho dos registros (0 quando Records e NULL so conta)
Int32 MeritSerialize(struct _RTCharacterMeritInfo *Info, UInt8 *Fixed, UInt8 *Records, Int32 Capacity);
// Le o estado do banco (zerado quando nao existe); false so quando o banco falha
Bool MeritLoad(Int32 CharacterID, struct _RTCharacterMeritInfo *Info);
// Grava quando Dirty
Bool MeritSave(Int32 CharacterID, struct _RTCharacterMeritInfo *Info);
// Conclui aberturas de slot vencidas e avisa o cliente (S2C 2834 Platina / 3036 Diamante); chamado no laco do servidor
Void MeritUpdateOpenSlots(SocketRef Socket, SocketConnectionRef Connection, ClientContextRef Client, RTRuntimeRef Runtime, RTCharacterRef Character);

// A cada segundo, para quem tem slot abrindo (WorldSvr/Server.c)
Void MeritUpdateAll(ServerContextRef Server);

EXTERN_C_END
