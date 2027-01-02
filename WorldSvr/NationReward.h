#pragma once

#include "Base.h"
#include "Server.h"

EXTERN_C_BEGIN

/* Recompensa da Nacao (War.enc reward_set 1, help 173/174 do cliente): a nacao que vence a Missao de Guerra de domingo tem, por 7 dias e em
 * todos os canais, +10% de EXP, EXP Tecnica, drop e AXP, mesmo quem nao participou, e usa de graca os teleportes de recompensa.
 * O resultado fica no banco (tabela nation_war_reward) e cada canal o le de tempo em tempo. */

/* Uma vez por segundo: le o banco, aplica o bonus a quem esta no canal e avisa quando muda */
Void NationRewardUpdate(ServerContextRef Server);
/* Bandeira da barra de icones e donos dos teleportes (S2C 621) */
Void NationRewardSend(ServerContextRef Server, ClientContextRef Client);
/* Grava o resultado. Winner 0 = retira o premio atual. false = banco indisponivel. */
Bool NationRewardGrant(ServerContextRef Server, UInt8 Winner, Int32 WarMapID);
/* Nacao com o premio agora; 0 = nenhuma */
UInt8 NationRewardWinner(Void);
/* Ponto do GPS (1..N) que e teleporte de recompensa: a vencedora usa de graca, os outros gastam uma Pedra de Teleporte */
Bool NationRewardIsWarpPoint(Int32 PointIndex);

#define NATION_REWARD_WARP_ITEM 1833 /* "Permite utilizar o Teleporte de Recompensa da Nacao" */

EXTERN_C_END
