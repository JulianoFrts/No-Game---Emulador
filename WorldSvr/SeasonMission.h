#pragma once

#include "Base.h"
#include "Server.h"

EXTERN_C_BEGIN

/* Missao de Temporada do EP42 (S2C 3120-3126). Temporada, missoes e premios ficam em ServerData/season_mission.xml e o estado
 * por personagem em season_mission_state/season_mission_progress (migracao 0088). [SeasonMission] Enabled = 0 desliga tudo.
 * Fluxo: S2C 3126 (lista) apos o login; o cliente pede as definicoes (3120) e o progresso (3121) de cada temporada ativa.
 * Um minuto depois do prazo de resgate, os premios conquistados e nao resgatados vao para o Inventario Cash de cada personagem.
 * A entrega usa os premios do XML: so troque a temporada depois de ver "SEASON_MISSION unclaimed rewards delivered" no log. */

#define SEASON_MISSION_PAGE_COUNT           5
#define SEASON_MISSION_PAGE_REWARD_COUNT    3
#define SEASON_MISSION_SEASON_REWARD_COUNT  8
#define SEASON_MISSION_NAME_SIZE            51
#define SEASON_MISSION_PAGE_NAME_SIZE       21

/* O que falta enviar a cada cliente (ClientContext.SeasonMissionPending) */
enum {
    SEASON_MISSION_SEND_LIST        = 1 << 0,
    SEASON_MISSION_SEND_DEFINITIONS = 1 << 1,
    SEASON_MISSION_SEND_PROGRESS    = 1 << 2,
};

Void SeasonMissionLoad(ServerContextRef Server);
Void SeasonMissionOnCharacterLogin(ServerContextRef Server, ClientContextRef Client);
Void SeasonMissionUpdate(ServerContextRef Server);
/* Saida do personagem (selecao, troca de canal, desconexao): grava o progresso pendente */
Void SeasonMissionOnCharacterLeave(ServerContextRef Server, ClientContextRef Client);

/* Soma Amount as missoes do tipo (mesmos numeros do EventPass, EVENT_PASS_MISSION_*). So mexe na memoria do cliente: o aviso e
 * a gravacao saem do SeasonMissionUpdate. O ganho de AP nao precisa de chamada. */
Void SeasonMissionCount(ClientContextRef Client, UInt32 Type, UInt64 Amount);

/* Marca as definicoes/progresso para envio na proxima volta. Ignora chave de temporada desconhecida ou encerrada. */
Void SeasonMissionRequest(ClientContextRef Client, Int32 Key, Int32 SeasonID, UInt8 SendMask);

/* Resgate de premios: C2S 3123 (Missions = true, premios das missoes) e 3124 (premios da barra de temporada). Entries aponta para
 * Count registros do pacote; responde sempre com o S2C de mesmo numero. */
#define SEASON_MISSION_MAX_CLAIMS (SEASON_MISSION_MAX_MISSIONS * SEASON_MISSION_PAGE_REWARD_COUNT)
Void SeasonMissionClaim(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Bool Missions,
    const UInt8* Entries, Int32 EntriesLength, Int32 Count);

/* Compra do Premium: C2S 2569 com ServiceType 43 (emissor EP42 0x1401FCE50, despachado em OnOverlord.c) */
#define SEASON_MISSION_PREMIUM_SERVICE 43
Void SeasonMissionPremiumBuy(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 SeasonID);

EXTERN_C_END
