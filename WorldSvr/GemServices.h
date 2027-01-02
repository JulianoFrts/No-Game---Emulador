#pragma once
#include "ClientProtocol.h"
#include "Context.h"

/* Servicos avulsos com Gems (EP42, C2S 2569). Precos em ForceGemPrices.h. */
#define GEM_SERVICE_TELEPORT 2 /* Teletransporte Ilimitado: GPS por 30 dias, gravado em character_gem_teleport (0091) */
#define GEM_SERVICE_MEMBER 4   /* ir ate um membro do grupo (emissor 0x1408B5440) */
#define GEM_SERVICE_POINT 5    /* registrar Ponto de Teletransporte (emissor 0x1408B73F0), gravado em character_gem_points (0092) */
#define GEM_SERVICE_REVIVE 6   /* reviver onde morreu (emissor 0x1408B521C) */

#define GEM_SERVICE_WAR_EXP 13 /* "Aumento WEXP" da janela Reportar da Missao de Guerra (emissor 0x1408B4990) */
#define GEM_SERVICE_DUNGEON_TIME 18 /* Refil do Tempo de Calabouco (emissor 0x14089E328), gravado em character_dungeon_time_charges (0101) */

/* Juramentos do grupo pagos com Gems (PartyOath.c; janela 0x6EA0500 do cliente). Indice do preco = indice de duracao (2 = 120 min) */
#define GEM_SERVICE_OATH_SACRIFICE 8
#define GEM_SERVICE_OATH_SOUL 9
#define GEM_SERVICE_OATH_PROTECTION 10

/* O servico tem preco e o saldo cobre? Avisa o cliente quando faltam Gems */
Bool GemServiceCanPay(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 Service, Int32 Index);
/* Cobra o servico e manda o saldo novo. false = nada foi cobrado */
Bool GemServiceSpend(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 Service, Int32 Index);

/* NpcID do C2S 244 desses servicos */
#define GEM_WARP_NPC_ID_MEMBER 69 /* acao 42 do cliente (0x1408FF1A4) */
#define GEM_WARP_NPC_ID_POINT 202 /* acao 44 do cliente (0x1409001EC): codigo do ponto em +13 */

/* Data = o que vem depois do Action */
Void GemServiceTeleportBuy(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const UInt8* Data, Int32 Length);
Void GemServiceRevive(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const UInt8* Data, Int32 Length);
Void GemServicePointBuy(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const UInt8* Data, Int32 Length);
Void GemServiceMemberBuy(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const UInt8* Data, Int32 Length);
Void GemServiceDungeonTimeBuy(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const UInt8* Data, Int32 Length);
Void GemServiceWarExpBuy(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const UInt8* Data, Int32 Length);
/* Servico que o servidor nao tem: avisa que falhou e nao cobra */
Void GemServiceRefuse(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 Service);

/* C2S 244 dos teletransportes acima: move o personagem no servidor; a resposta S2C 244 fica com o OnWarp.c. false = recusado */
Bool GemServicePointWarp(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const C2S_DATA_WARP* Packet);
Bool GemServiceMemberWarp(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character);

/* Login: fim do Teletransporte Ilimitado, 0 = nao tem. false = banco indisponivel */
Bool GemServiceTeleportLoad(Int32 CharacterID, Timestamp* OutExpiredAt);
/* Login: pontos registrados que ainda valem (Points com RUNTIME_CHARACTER_MAX_GEM_POINTS posicoes). false = banco indisponivel */
Bool GemServicePointsLoad(Int32 CharacterID, RTGemPoint* Points, Int32* OutCount);
/* Gems e talismas: manda o cliente levantar o personagem que o servidor reviveu no lugar (S2C 2095; a volta e o WARP 203) */
Void GemServiceReviveStandUp(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character);
/* A cada ciclo: avisa o fim do Teletransporte Ilimitado e dos pontos registrados */
Void GemServicesUpdate(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character);
