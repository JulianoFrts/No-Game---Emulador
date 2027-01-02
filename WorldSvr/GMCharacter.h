#pragma once

#include "Base.h"
#include "Context.h"

EXTERN_C_BEGIN

/* Personagem pelo GM (so Nation 3), no chat e na aba Personagem do painel do jogo:
     !char ver [jogador]
     !char <campo> <valor> [jogador]   campos: nivel, alz, gems, atributos, tecnica, ap, miticos, honra
   O valor e o total que fica, nao uma soma. O jogador precisa estar online no mesmo canal. Toda mudanca e gravada em
   gm_character_log antes de acontecer; sem o registro ela e recusada. */
Void GMCharacterRegister(ServerContextRef Server);

/* S2C 4004: os valores do personagem para o painel; Target NULL = jogador nao encontrado */
Void GMCharacterSendInfo(ServerContextRef Server, ClientContextRef GM, ClientContextRef Target);

EXTERN_C_END
