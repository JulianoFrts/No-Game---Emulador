#pragma once

#include "Context.h"

/* Dominio Mitico automatico. Pela janela Auto o jogador escolhe ate 3 options do slot, o nivel minimo e quantos Pontos Miticos
 * gastar; o servidor repete o aprendizado normal do slot (RTCharacterMythLearnSlot) ate cair uma delas ou ate o limite. O cliente
 * recebe uma unica resposta 2959, no fim, e a comparacao dele permite restaurar a propriedade de antes do Auto. */
Void MythAutoUpdate(ServerContextRef Server);

/* Responde o S2C 2959 (e o 2962 quando deu certo) com o estado atual do slot (OnMyth.c) */
Void MythSendSlotLearn(
    SocketRef Socket,
    SocketConnectionRef Connection,
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 PageIndex,
    UInt8 SlotIndex,
    Bool Success
);
