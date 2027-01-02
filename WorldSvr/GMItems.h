#pragma once

#include "Base.h"
#include "Context.h"

EXTERN_C_BEGIN

/* Itens pelo GM (so Nation 3), no chat e depois no painel do jogo:
     !item add <id> [quantidade] [jogador]
     !item ver <slot> [jogador]
     !item edit <slot> <campo> <valor> [jogador]   campos: qtd, refino, extremo, divino, opcoes, vinculo
     !item del <slot> [jogador]
   Slot = posicao no inventario contando de 1 (aba 2 comeca no 65). O jogador precisa estar online no mesmo canal. Toda mudanca e
   gravada em gm_item_log antes de acontecer; sem o registro ela e recusada. */
Void GMItemsRegister(ServerContextRef Server);

EXTERN_C_END
