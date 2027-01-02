#pragma once

#include "Base.h"
#include "Server.h"
#include "Achievement.h"

EXTERN_C_BEGIN

/* EventPass ("Passe de Batalha") do EP42. Temporadas, semanas, missoes, niveis e recompensas ficam em ServerData/event_pass.xml,
 * de onde o servidor monta o S2C 2999; o estado por personagem fica nas tabelas event_pass_state/event_pass_mission/
 * event_pass_claim/event_pass_effect (migracao 0081). Desligado por padrao ([EventPass] Enabled = 0). */

#define EVENT_PASS_OPCODE_SELECTION 2998
#define EVENT_PASS_OPCODE_REQUEST   2999
#define EVENT_PASS_OPCODE_PROGRESS  3001
#define EVENT_PASS_OPCODE_RESUME    3002
#define EVENT_PASS_OPCODE_SPECIAL   3003
#define EVENT_PASS_OPCODE_UPDATE    3004
#define EVENT_PASS_OPCODE_PREMIUM   3005

#define EVENT_PASS_MAX_SEASONS  32
#define EVENT_PASS_MAX_SETTINGS 64
#define EVENT_PASS_MAX_MISSIONS 512
#define EVENT_PASS_MAX_GRADES   1024
#define EVENT_PASS_MAX_REWARDS  1024

/* Tamanhos dos registros do S2C 2999 (cabecalho S2C de 6 bytes ja incluido nos S2C) */
#define EVENT_PASS_SEASON_WIRE_SIZE    91
#define EVENT_PASS_SETTING_WIRE_SIZE   17
#define EVENT_PASS_MISSION_WIRE_SIZE   104
#define EVENT_PASS_GRADE_WIRE_SIZE     12
#define EVENT_PASS_REWARD_WIRE_SIZE    40

/* Resultados do C2S 2998 (S2C 2998) conforme a referencia EP39 (SendSelectionResult) */
#define EVENT_PASS_CLAIM_RESULT_OK        0
#define EVENT_PASS_CLAIM_RESULT_GENERIC   1
#define EVENT_PASS_CLAIM_RESULT_INVENTORY 2
#define EVENT_PASS_CLAIM_RESULT_INTERNAL  4

#define EVENT_PASS_SELECTION_MAX_PACKET 0x400
#define EVENT_PASS_SELECTION_MAX_SLOTS  512

typedef struct {
    UInt32 EventPassId;
    Char Name[31];
    UInt64 Times[5];       /* datas do event_pass.xml; Times[0] e a chave da temporada no banco */
    UInt8 MissionSeason;
    UInt32 Param[4];
} EventPassSeason;

typedef struct {
    UInt32 EventPassId;
    UInt8 MissionSeason;
    UInt32 DailyGroup;
    UInt32 WeeklyGroup;
    UInt16 PointLimit;
    UInt8 Tail0;
    UInt8 Tail1;
} EventPassSetting;

typedef struct {
    UInt32 Group;          /* fields[0] = MissionGroup */
    UInt32 Index;          /* fields[1] = MissionIndex */
    UInt32 Type;           /* fields[2] = q_type */
    UInt32 Param;          /* fields[3] = parametro/quantidade */
    UInt32 Fields[26];     /* copia integral dos 26 u32 do registro de 104 bytes */
    UInt32 Target;         /* fields[24] != 0xFFFFFFFF ? fields[24] : fields[4] */
    Int32 Points;          /* fields[25] convertido para i16 (pontos da missao) */
} EventPassMission;

typedef struct {
    UInt32 EventPassId;
    UInt32 Grade;
    UInt32 RequiredPoint;
} EventPassGrade;

typedef struct {
    UInt32 EventPassId;
    UInt32 Grade;
    UInt32 Track;
    UInt32 ItemIdx;
    UInt32 ItemOpt;
    UInt32 ItemDataLow;
    UInt32 ItemDataHigh;
    UInt32 ItemCount;
    UInt32 DurationIdx;
    UInt32 SpecialReward;
} EventPassReward;

typedef struct {
    UInt32 Level;
    UInt32 Point;
    UInt32 PurchasedPoint;
    Bool Premium;
} EventPassState;

/* Le o event_pass.xml, monta e valida o S2C 2999 (e aplica/valida o AutoShift); so liga se tudo for valido */
Void EventPassLoad(ServerContextRef Server);
Bool EventPassEnabled(Void);

/* Bloco EventPass da cauda da S2C 142 (INITIALIZE) do EP42: com EventPass carregado e EmptyTable = 0 grava os
 * contadores fixos (+0x300E temporadas, +0x3012 registros de 16 B, +0x3016 registros de 10 B) e anexa os registros
 * no fim do frame (cursor = Length), antes do Armario. Os registros de 68 B trazem nivel/pontos/premium salvos da
 * temporada (3002); os de 16 B sao os grupos do mission_season atual de cada temporada com o progresso salvo (3001);
 * os de 10 B sao os niveis usados por niveis/recompensas (inclui o bonus). Devolve o novo Length (inalterado
 * se desligado, EmptyTable = 1 ou sem espaco). */
UInt32 EventPassWriteInitialize(Int32 CharacterID, UInt8* Frame, UInt32 Length, UInt32 Capacity);

/* Login escalonado: 2999 -> 3002/3005 por temporada -> 3001 das missoes salvas, um pacote por vez enquanto couber
 * no buffer de envio da conexao. EventPassUpdate e chamado no laco principal do Server.c. */
Void EventPassOnCharacterLogin(ServerContextRef Server, ClientContextRef Client);
Void EventPassUpdate(ServerContextRef Server);

/* C2S 2999: responde o 2999 S2C (com datas deslocadas) e reenvia 3002/3005; se o buffer estiver cheio, agenda para o
 * EventPassUpdate (Client->EventPassTablePending). */
Void EventPassRequestTable(ServerContextRef Server, ClientContextRef Client);

/* Missoes: q_type dos registros de 104 bytes (nomes em EventPass_msg.xml do cliente). O ID vale para os tipos com lista
 * (calabouco, item); nos outros vai 0. */
enum {
    EVENT_PASS_MISSION_GAIN_AP          = 1,
    EVENT_PASS_MISSION_GAIN_DP          = 2,
    EVENT_PASS_MISSION_USE_AP           = 3,
    EVENT_PASS_MISSION_USE_DP           = 4,
    EVENT_PASS_MISSION_LOOT_ALZ         = 5,
    EVENT_PASS_MISSION_EXTRACT_ITEM     = 6,
    EVENT_PASS_MISSION_GAIN_WEXP        = 7,
    EVENT_PASS_MISSION_USE_WEXP         = 8,
    EVENT_PASS_MISSION_LOGIN            = 9,
    EVENT_PASS_MISSION_REQUEST_CRAFT    = 11,
    EVENT_PASS_MISSION_GUILD_TREASURE   = 12,
    EVENT_PASS_MISSION_KILL_MOB         = 13,
    EVENT_PASS_MISSION_QUEST            = 14,
    EVENT_PASS_MISSION_DUNGEON_COMPLETE = 17,
    EVENT_PASS_MISSION_DUNGEON_ENTER    = 18,
    EVENT_PASS_MISSION_DAILY_QUEST      = 19,
    EVENT_PASS_MISSION_LOOT_ITEM        = 20,
    EVENT_PASS_MISSION_USE_ITEM         = 21,
    EVENT_PASS_MISSION_CHALLENGE_SCORE  = 22, /* o servidor ainda nao tem o sistema de Missao de Desafio */
    EVENT_PASS_MISSION_DAILY_DUNGEON    = 23,
    EVENT_PASS_MISSION_NATION_WAR       = 24,
    EVENT_PASS_MISSION_DUNGEON_LIST     = 25,
    EVENT_PASS_MISSION_KILL_DUNGEON_MOB = 27,
    EVENT_PASS_MISSION_REQUEST_CRAFT_2  = 32,
    EVENT_PASS_MISSION_NORMAL_UPGRADE   = 33,
    EVENT_PASS_MISSION_STELLAR_LINK     = 51,
    EVENT_PASS_MISSION_HONOR_POINT      = 53,
    EVENT_PASS_MISSION_LEVEL_UP         = 54,
    EVENT_PASS_MISSION_COUPON           = 56,
};

/* Soma Amount as missoes ativas do tipo. So mexe na memoria do cliente (pode ser chamado com um pacote em montagem): os
 * avisos 3001/3002, os pontos e a gravacao saem do EventPassUpdate. Os sistemas chamam por EventPassCount, que passa pelo
 * ponteiro do servidor. AP/DP/WEXP/honra/nivel nao precisam de chamada: o EventPassUpdate compara os valores. */
Void EventPassCountMission(ServerContextRef Server, ClientContextRef Client, UInt32 Type, UInt32 ID, UInt64 Amount);
static inline Void EventPassCount(ServerContextRef Server, ClientContextRef Client, UInt32 Type, UInt32 ID, UInt64 Amount) {
    if (Server && Client && Server->OnEventPassMission) Server->OnEventPassMission(Server, Client, Type, ID, Amount);
}

/* Mob morto pelo jogador (ou pelo mercenario dele): portoes, obstaculos e baus nao contam como monstro */
static inline Void EventPassCountKill(ServerContextRef Server, ClientContextRef Client, RTWorldRef World, RTMobRef Mob) {
    if (!World || !Mob || Mob->Spawn.MissionGate > 0 ||
        (Mob->Data && (Mob->Data->IsObstacle || Mob->Data->IsLootChest || Mob->Data->Property == 3))) return;
    AchievementCount(Server, Client, ACHIEVEMENT_ACTION_KILL, ACHIEVEMENT_TARGET_MOB, 1, Mob->Spawn.MobSpeciesID, 1);
    EventPassCount(Server, Client, EVENT_PASS_MISSION_KILL_MOB, 0, 1);
    if (World->Type == RUNTIME_WORLD_TYPE_DUNGEON || World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON) {
        EventPassCount(Server, Client, EVENT_PASS_MISSION_KILL_DUNGEON_MOB, 0, 1);
    }
}

/* Saida do personagem (selecao, troca de canal, desconexao): paga o que completou e grava o progresso pendente */
Void EventPassOnCharacterLeave(ServerContextRef Server, ClientContextRef Client);

/* Compra do Premium: C2S 2569 com ServiceType 36 (despachado em OnOverlord.c; implementado em OnEventPass.c) */
#define EVENT_PASS_PREMIUM_SERVICE 36
Void EventPassPremiumBuy(SocketRef Socket, SocketConnectionRef Connection, ClientContextRef Client,
    RTCharacterRef Character, UInt32 EventPassId);

/* Compra de pontos (botao UP): C2S 2569 com ServiceType 39 (despachado em OnOverlord.c; implementado em OnEventPass.c) */
#define EVENT_PASS_POINT_SERVICE 39
#define EVENT_PASS_POINT_STEP    5   /* o preco do pool 39 vale para cada 5 pontos (cliente 0x140188B34) */
Void EventPassPointBuy(SocketRef Socket, SocketConnectionRef Connection, ClientContextRef Client,
    RTCharacterRef Character, UInt32 EventPassId, UInt32 Points);

/* Regras de pontos/niveis: limite de compra do mission_season atual, pontos que faltam para o ultimo nivel e soma de
 * pontos com subida de nivel (mesma conta do cliente, 0x14018028C/0x140182CF0) */
Bool EventPassSeasonEnded(const EventPassSeason* Season);
UInt32 EventPassPointLimit(const EventPassSeason* Season);
UInt32 EventPassPointsToMaxLevel(UInt32 EventPassId, const EventPassState* State);
Void EventPassAddPoints(UInt32 EventPassId, EventPassState* State, UInt32 Points);

/* Consultas sobre os dados carregados */
const EventPassSeason* EventPassFindSeason(UInt32 EventPassId);
const EventPassReward* EventPassFindReward(UInt32 EventPassId, UInt32 Grade, UInt32 Track);
Bool EventPassPassForGroup(UInt32 MissionGroup, UInt32* EventPassId);
/* Maior nivel da temporada (inclui o bonus) e nivel liberado para resgate; o bonus libera no ultimo nivel normal,
 * como no cliente (0x14017F9C8) */
UInt32 EventPassMaxGrade(UInt32 EventPassId);
Bool EventPassGradeUnlocked(UInt32 EventPassId, UInt32 Level, UInt32 Grade);

/* Estado/missoes/resgates no PostgreSQL (migracao 0081). EventPassLoadState devolve estado zerado (true) quando o
 * personagem ainda nao tem linha; false apenas quando o banco falha ou os valores salvos sao invalidos. PurchasedPoint
 * volta zerado quando a linha foi gravada antes do ultimo reinicio diario do limite de compra (10:00 de Brasilia). */
Bool EventPassLoadState(Int32 CharacterID, UInt32 EventPassId, UInt64 SeasonKey, EventPassState* State);
Bool EventPassSaveState(Int32 CharacterID, UInt32 EventPassId, UInt64 SeasonKey, const EventPassState* State);
Bool EventPassSaveMissionProgress(Int32 CharacterID, UInt32 EventPassId, UInt64 SeasonKey,
    UInt32 MissionGroup, UInt32 MissionIndex, UInt32 Progress);
/* Reserva do resgate (1 = reservado agora, 0 = ja resgatado, -1 = erro do banco) e rollback da reserva */
Int32 EventPassAcquireClaim(Int32 CharacterID, UInt32 EventPassId, UInt64 SeasonKey, UInt32 Grade, UInt32 Track);
Void EventPassRollbackClaim(Int32 CharacterID, UInt32 EventPassId, UInt64 SeasonKey, UInt32 Grade, UInt32 Track);
/* Resgates ja feitos na temporada: Claims[nivel] recebe o bit 0 (faixa gratis) e o bit 1 (faixa premium); false = erro do banco */
#define EVENT_PASS_GRADE_LIMIT 1000U
Bool EventPassLoadClaims(Int32 CharacterID, UInt32 EventPassId, UInt64 SeasonKey, UInt8 Claims[EVENT_PASS_GRADE_LIMIT + 1]);
/* Efeito especial ativo (SpecialReward = id da tecnica passiva em skill.enc): o do maior nivel ja resgatado em uma temporada
 * em andamento; 0 = nenhum. O cliente so guarda um efeito por personagem (player+4680, ligado pelo S2C 3003 Kind 0). */
#define EVENT_PASS_EFFECT_LEVEL 1
UInt32 EventPassActiveEffect(Int32 CharacterID, UInt32* EventPassId);
/* Transacao do resgate em lote: as reservas entre Begin e End valem todas ou nenhuma; End(true) so devolve true se gravou */
Bool EventPassBeginClaims(Void);
Bool EventPassEndClaims(Bool Commit);

EXTERN_C_END
