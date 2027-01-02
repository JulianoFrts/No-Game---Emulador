#pragma once

#include "Base.h"
#include "Server.h"

EXTERN_C_BEGIN

/* Missao de Guerra (Nation War) no Tierra Gloriosa, etapa 1: canais por faixa de nivel, agenda, lobby e contador.
 *
 * Modelo: um canal proprio por faixa de nivel ([NationWar] Channels), cada um com o seu lobby. Esses canais ficam sempre conectados ao
 * Master, mas escondidos da lista de canais (IPC_WORLD_NATION_WAR STATE) fora do horario; aparecem do inicio do lobby ate o fim da
 * guerra, e no fim quem estiver dentro e desconectado. O GM abre/fecha de qualquer canal com !war start/stop (IPC COMMAND via Master).
 *
 * O que o cliente EP42 espera (reverse de unpacked_CabalMain.exe, resultados/analise_guerra_canais.md):
 * - Lista de canais (S2C 2112 e a do login), entrada de 103 bytes (receptor sub_1405C1864): +22 nivel minimo, +23 faixa
 *   (mostra "Lv. min-(min+faixa)"), +100 warmap_id do War.enc (nome "Guerra de Missao" e grupo dos canais de guerra).
 * - S2C 464 +96..+152: chave da guerra e ate 4 pares {chave, mapa do lobby, mapa da batalha} (qword_141501D30). O cliente compara
 *   com o MAPA atual: sub_14093EEDC = "estou no mapa do lobby" (abre o timer), sub_1409351B8 = "estou no mapa da batalha".
 *   Tierra Gloriosa: {1, 16, 15}.
 * - S2C 600 (NFY_WAR_TIMER): Int32 com os segundos que faltam para a proxima fase (0x1408C1A04 -> sub_1405F86A4).
 * - S2C 142 (INITIALIZE) +12/+20: o mesmo contador, lido na entrada do mundo quando o canal esta na lista do 464.
 *
 * Horario oficial (help_id 162 do cliente): 00:00, 04:00, 08:00, 12:00, 16:00 e 20:00; lobby de 10 min e guerra de 30 min.
 * Falta (etapas 2..4): entrar no campo do Tierra Gloriosa e taxa (S2C 614), fortalezas, torres e placar (603/604/607/612),
 * fim e recompensas. */

#define NATION_WAR_MAX_TIMES 24
#define NATION_WAR_MAX_CHANNELS 8
#define NATION_WAR_MAX_CHANNEL_PAIRS 4

enum {
    NATION_WAR_PHASE_IDLE = 0,  /* fora do horario: o contador aponta para a abertura do proximo lobby */
    NATION_WAR_PHASE_LOBBY = 1, /* lobby aberto: o contador aponta para o inicio da guerra */
    NATION_WAR_PHASE_WAR = 2,   /* guerra: o contador aponta para o fim */
    /* Depois do fim (por tempo ou Called Game); nao fazem parte da agenda e o canal ja esta fora da lista */
    NATION_WAR_PHASE_RESULT = 3,  /* resultado no campo: o contador aponta para a ida ao lobby */
    NATION_WAR_PHASE_CLOSING = 4, /* lobby final: o contador aponta para o fechamento do canal */
};

typedef struct {
    Int32 StartMinuteOfDay; /* 0..1439, hora local */
} NationWarTime;

typedef struct {
    Int32 WorldID;
    Int32 WarMapID;
    Int32 MinLevel;
    Int32 MaxLevel;
} NationWarChannel;

/* Fase do dia e segundos que faltam para a proxima mudanca. SecondsOfDay = hora local em segundos (0..86399). Funcao pura, para testes. */
Int32 NationWarPhaseAt(
    const NationWarTime* Times,
    Int32 TimeCount,
    Int32 LobbySeconds,
    Int32 WarSeconds,
    Int32 SecondsOfDay,
    Int32* OutRemainingSeconds
);

/* Le "HH:MM,HH:MM,..." em Times (ordenado, sem repetidos). Devolve quantos horarios validos leu. */
Int32 NationWarParseTimes(const Char* Text, NationWarTime* Times, Int32 MaxCount);
/* Le "WorldID:warmap:min:max,..." em Channels. Devolve quantos canais validos leu (WorldID 1..255, warmap 1..255, 1 <= min <= max <= 255). */
Int32 NationWarParseChannels(const Char* Text, NationWarChannel* Channels, Int32 MaxCount);

/* Le a configuracao [NationWar] e preenche Server->Channel* (faixa anunciada ao Master). Chamar uma vez na inicializacao. */
Void NationWarLoad(ServerContextRef Server);
/* Uma vez por segundo: segue a agenda, avisa os jogadores e tira o canal do Master fora do horario (so nos canais de guerra). */
Void NationWarUpdate(ServerContextRef Server);
/* Comando de GM recebido de outro canal pelo Master (IPC_NATION_WAR_ACTION_START/STOP). So age num canal de guerra. */
Void NationWarApplyCommand(ServerContextRef Server, UInt8 Action);
/* Aviso de mudanca de fase vindo do canal de guerra pelo Master: mostra a todos os jogadores deste canal (o canal de guerra ja avisou os seus). */
Void NationWarApplyNotice(ServerContextRef Server, UInt8 Phase, Int32 Remaining, UInt8 SourceWorldID);
/* Posicao de entrada num canal de guerra com o lobby/guerra aberto: mundo [NationWar] EntryWorldID (Tierra Gloriosa) no ponto da
 * nacao (warp_index GPS desse mundo). Salvo no mapa da guerra fora disso: Central de Teletransporte (mundo 30). false = mantem. */
Bool NationWarEntryPosition(ServerContextRef Server, RTRuntimeRef Runtime, UInt8 Nation, Int32 SavedWorldID,
                            Int32* OutWorldID, Int32* OutX, Int32* OutY);
/* Regras de entrada (Etapa 2). Resultados = Result do S2C 681 que o cliente traduz: 17 msg 1230 (nivel), 20 msg var 350 (taxa). */
enum {
    NATION_WAR_ENTRY_OK = 0,
    NATION_WAR_ENTRY_NO_NATION = 13, /* msg 1156; o cliente ja barra na selecao de personagem (msg 822) */
    NATION_WAR_ENTRY_LEVEL = 17,
    NATION_WAR_ENTRY_FEE = 20,
};
/* Taxa de entrada do canal de guerra WorldID (War.enc entry_expenses do warmap do canal); 0 = gratis ou canal comum. */
Int64 NationWarEntryFee(Int32 WorldID);
/* Pode entrar no canal de guerra WorldID? GM (nacao 3) sempre pode; quem ja pagou nesta guerra (neste canal) nao paga de novo. */
Int32 NationWarCheckEntry(ServerContextRef Server, Int32 WorldID, Int32 CharacterID, Int32 Level, UInt8 Nation, UInt64 Alz, Int64* OutFee);
/* Entrada no canal de guerra: confere as regras e desconta a taxa de *Alz uma vez por guerra. false = recusado (mandar para fora). */
Bool NationWarChargeEntry(ServerContextRef Server, Int32 CharacterID, Int32 Level, UInt8 Nation, UInt64* Alz, Int64* OutCharged);
/* Saida do mapa da guerra/lobby: Central de Teletransporte. */
Bool NationWarExitPosition(RTRuntimeRef Runtime, UInt8 Nation, Int32* OutWorldID, Int32* OutX, Int32* OutY);
Void NationWarSetFeeForTest(Int32 WarMapID, Int64 Fee);
/* Fim da guerra: leva o jogador do campo ao lado da nacao no lobby (C2S 244 com NpcID 64, que o cliente manda ao receber o S2C 617).
 * false = a guerra nao acabou ou ele nao esta no campo. */
Bool NationWarWarpToLobby(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character);
/* Lobby final: prazo para o cliente voltar sozinho ao canal de origem (S2C 599) e a lista de canais que ele consulta para isso (S2C 2112).
 * Nao faz nada fora do lobby final. */
Void NationWarSendReturn(ServerContextRef Server, ClientContextRef Client);
/* Entrada no mundo: manda o contador (S2C 600) a quem esta num canal de guerra. */
Void NationWarOnCharacterEnterWorld(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character);

/* Preenche os campos de guerra do S2C 464. Out* apontam para os bytes +96 (chave), +100 (quantidade) e +104 (pares). */
Void NationWarFillEnvironment(ServerContextRef Server, UInt32* OutServerKey, UInt8* OutPairCount, UInt32 (*OutPairs)[3]);
/* Preenche o contador do S2C 142 (+12 segundos, +20 relativo). Nao mexe em nada fora dos canais de guerra. */
Void NationWarFillInitialize(ServerContextRef Server, UInt8* WarBlock, Int32 WarBlockLength);

/* Comando de GM "!war [status|start|stop]". Devolve o texto da resposta em Out. */
Void NationWarHandleCommand(ServerContextRef Server, const Char* Args, UInt16 ArgsLength, Char* Out, Int32 OutLength);

/* Etapa 3, campo de batalha (WorldSvr/NationWarField.c): fortalezas do War.enc com Barreira (900) e Guardiao (897..899); com a
 * Barreira quebrada, clicar no Nucleo do Legado captura para a nacao de quem clicou. */
/* Respostas do Nucleo (S2C 651/652/653); a mensagem de cada codigo esta no ClientProtocolDefinition.h */
enum {
    NATION_WAR_CORE_OK = 0,
    NATION_WAR_CORE_BUSY = 17,       /* captura: ha Barreira ou Guardiao; criar: ja existe */
    NATION_WAR_CORE_NATION = 18,
    NATION_WAR_CORE_FORBIDDEN = 19,  /* captura: sem autorizacao; Guardiao: so o lider do grupo */
    NATION_WAR_CORE_NO_POINTS = 20,
    NATION_WAR_CORE_NO_BARRIER = 21,
    NATION_WAR_CORE_NO_ALZ = 23,
};
/* Client NULL = bot: captura para a nacao, sem pontos pessoais */
Int32 NationWarFieldCapture(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 FortID);
Int32 NationWarFieldCreateBarrier(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 FortID);
Int32 NationWarFieldCreateGuardian(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 FortID, Bool PayAlz);
/* Donos das fortalezas, placar e pontos de guerra para um jogador (S2C 650, 612 e 613) */
Void NationWarFieldSendState(ServerContextRef Server, ClientContextRef Client);
/* Leva o jogador do lobby ao mapa da guerra: troca forcada para o proprio canal (S2C 681). Definido em OnWarChannelEntry.c. */
Bool NationWarWarpClient(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 WorldID, Int32 X, Int32 Y);
Void NationWarFieldLoad(ServerContextRef Server, Int32 WarMapID, Int32 WorldID);
Void NationWarFieldStart(ServerContextRef Server);
Void NationWarFieldStop(ServerContextRef Server);
Void NationWarFieldUpdate(ServerContextRef Server, Int64 Now);
Void NationWarFieldSendScore(ServerContextRef Server, ClientContextRef Client);
Void NationWarFieldBroadcastScore(ServerContextRef Server);
Int32 NationWarFieldScore(UInt8 Nation);
Bool NationWarFieldIsActive(Void);
/* Called Game: a nacao que tem pelo menos um ponto (base ou fortaleza) quando a outra ficou sem nenhum, ou a que alcancou a pontuacao
 * maxima (500.000); 0 = a guerra continua. Pontos neutros nao impedem. */
UInt8 NationWarFieldCalledWinner(Void);
/* Dono da base (fort_id 1 e 2) ou fortaleza: 0 neutra, 1 Capella, 2 Procyon */
UInt8 NationWarFieldFortOwner(Int32 FortID);
Int32 NationWarFieldNationPoints(UInt8 Nation);
/* Gasta e avisa o cliente (S2C 613 / 614); false = nao tem o bastante e nada muda */
Bool NationWarFieldSpendPoints(ServerContextRef Server, UInt8 Nation, Int32 Amount);
Bool NationWarFieldSpendAlz(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int64 Amount);

/* Quantidades de uma nacao para a janela "Reportar"; tirar antes do NationWarFieldStop, que apaga tudo */
typedef struct {
    Int32 Score;
    Int32 Headquarters;
    Int32 Fortresses;
    Int32 TowersDestroyed;
    Int32 GuardiansDestroyed;
    Int32 EnemiesDefeated;
    Int32 TowersLeft;
} NationWarSummary;
Void NationWarFieldSummary(UInt8 Nation, NationWarSummary* Out);

/* Monstros do mapa da guerra (NationWarField.c), usados tambem pelo Bau do Legado */
Int32 NationWarFieldCreateMob(RTRuntimeRef Runtime, RTWorldRef World, Int32 EntityIndex, Int32 Species, Int32 X, Int32 Y, Int32 AreaSize);
RTMobRef NationWarFieldMob(ServerContextRef Server, Int32 MobIndex);
Void NationWarFieldSpawnMob(RTMobRef Mob, UInt8 Nation);
Void NationWarFieldDespawnMob(ServerContextRef Server, RTMobRef Mob);

/* O campo visto pelos bots: 0 e 1 = bases, o resto = fortalezas */
typedef struct {
    Int32 FortID;
    Bool IsBase;
    UInt8 Owner;     /* 0 neutra, 1 Capella, 2 Procyon */
    Int32 X;         /* Nucleo ou Insignia */
    Int32 Y;
    RTMobRef Target; /* o que derrubar agora (Guardiao, Barreira ou Insignia); NULL = nada de pe */
    Bool CanCapture; /* fortaleza sem Guardiao nem Barreira: falta clicar no Nucleo */
    Bool Attacked;   /* perdeu vida nos ultimos segundos */
} NationWarPoint;
Int32 NationWarFieldPointCount(Void);
Bool NationWarFieldPoint(ServerContextRef Server, Int32 Index, NationWarPoint* Out);
/* Base (1 ou 2) cujo portao fecha esta celula; 0 = nenhum portao ali */
Int32 NationWarFieldGateCell(Int32 X, Int32 Y, Int32* OutMmid);
/* Portao de pe que nao deixa esta nacao passar pela celula; NULL = passagem livre */
RTMobRef NationWarFieldClosedGate(ServerContextRef Server, Int32 X, Int32 Y, UInt8 Nation);

/* Bots da Tierra Gloriosa (WorldSvr/NationWarBots.c) */
/* A cada volta do servidor. InWar = a batalha esta aberta e aceita bots; false tira todos do mapa. */
Void NationWarBotsUpdate(ServerContextRef Server, Bool InWar, Int32 Level);
/* !war bots on|off: vale ate o servidor reiniciar */
Void NationWarBotsEnable(Bool Enabled);
Int32 NationWarBotsCount(UInt8 Nation);
/* Ponto de entrada da nacao no mapa da guerra (Warp.enc) */
Bool NationWarBasePosition(RTRuntimeRef Runtime, Int32 WorldID, UInt8 Nation, Int32* OutX, Int32* OutY);
/* Depois de renascer ou se teletransportar para a propria base: se o inimigo a tomou, leva ao ponto da nacao mais perto de From */
Void NationWarLeaveLostBase(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 FromX, Int32 FromY);

/* Combate entre personagens no campo da guerra (WorldSvr/NationWarCombat.c) */
Bool NationWarIsEnemy(RTCharacterRef Character, RTCharacterRef Target);
/* Personagem (jogador ou bot) derrotado por outro da nacao Nation: "Derrote Inimigo" da janela Reportar */
Void NationWarFieldCountKill(UInt8 Nation);
/* Mostra um golpe normal ja aplicado a quem esta em volta; a vitima ve o dano e a vida que sobrou (0 = morreu) */
Void NationWarNotifyHit(ServerContextRef Server, RTWorldRef World, RTCharacterRef Character, RTCharacterRef Target, UInt8 AttackType, Int32 Damage);
/* C2S 175 com uma habilidade de ataque. Request = o pacote inteiro. false = fora da guerra ou sem alvo conhecido: nada foi feito. */
Bool NationWarSkillToCharacter(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, RTCharacterSkillDataRef Skill,
    Int32 SkillLevel, const Void* Request, Int32 RequestLength);

/* Bau e Arma do Legado (WorldSvr/NationWarLegacy.c) */
Void NationWarLegacyLoad(ServerContextRef Server, Int32 WorldID);
Void NationWarLegacyStart(ServerContextRef Server);
/* Fim da guerra: some com os baus e com tudo o que caiu deles, do chao e dos jogadores */
Void NationWarLegacyStop(ServerContextRef Server);
Void NationWarLegacyUpdate(ServerContextRef Server);
/* Fortaleza ou base tomada: nasce o bau dela, so para a nacao que tomou */
Void NationWarLegacyOnCapture(ServerContextRef Server, Int32 FortID, UInt8 Nation);
Bool NationWarLegacyHolds(RTCharacterRef Character);
/* Mapa carregado: quem saiu do campo (lobby, Central de Teletransporte) perde tudo o que veio do bau */
Void NationWarLegacyOnMapReady(ServerContextRef Server, ClientContextRef Client);
/* Login em qualquer canal, o da guerra tambem: queda e troca de canal apagam tudo o que veio do bau. Chamar antes de montar o S2C 142. */
Void NationWarLegacyPurge(RTCharacterEquipmentInfoRef Equipment, RTCharacterInventoryInfoRef Inventory, Int32 CharacterID,
    Bool* OutEquipment, Bool* OutInventory);

/* Torres Arcanas (WorldSvr/NationWarTower.c) */
Void NationWarTowerCount(UInt8 Nation, Int32* OutDestroyed, Int32* OutStanding);
Void NationWarTowerLoad(ServerContextRef Server, Int32 WarMapID, Int32 WorldID);
Void NationWarTowerStart(ServerContextRef Server);
Void NationWarTowerStop(ServerContextRef Server);
Void NationWarTowerUpdate(ServerContextRef Server);
/* A fortaleza mudou de dona: as torres da antiga caem */
Void NationWarTowerOnFortLost(ServerContextRef Server, Int32 FortID);
/* Torres de pe e icones do mapa para um jogador (S2C 198 e 668), depois que o mapa dele carregou */
Void NationWarTowerSendList(ServerContextRef Server, ClientContextRef Client);
/* O jogador mudou de area: o cliente apaga as torres que ficam longe, entao as que entram na vista vao de novo */
Void NationWarTowerOnViewChanged(ServerContextRef Server, ClientContextRef Client, Int32 OldChunkX, Int32 OldChunkY);
/* Golpe de um jogador numa torre (alvo de tipo 5). Skill NULL = ataque normal. OutHP = vida que sobrou. false = errou, longe ou da propria nacao. */
Bool NationWarTowerHit(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, UInt32 TowerIndex,
    RTCharacterSkillDataRef Skill, Int32 SkillLevel, Int32 Reach, struct _RTBattleResult* Result, UInt64* OutHP);
UInt64 NationWarTowerHP(UInt32 TowerIndex);

/* Paineis e torres vistos pelos bots (NationWarBots.c) */
enum { /* ft_type do War.enc */
    WAR_TOWER_TYPE_TELEPORT = 1,
    WAR_TOWER_TYPE_REVIVE = 2,
    WAR_TOWER_TYPE_ATTACK = 3,
    WAR_TOWER_TYPE_BUFF = 4,
    WAR_TOWER_TYPE_DEBUFF = 5,
};
typedef struct {
    Int32 PanelID;
    Int32 FortID;
    Int32 X;
    Int32 Y;
    Int32 Kind;     /* WAR_TOWER_TYPE_*; 0 = painel vazio */
    UInt8 Nation;
    Bool Ready;     /* construida e de pe */
    Int32 Radius;   /* alcance para usar a torre */
    Int32 Interval; /* espera do teleporte ou da ressurreicao, em ms */
} NationWarPanel;
Int32 NationWarTowerPanelCount(Void);
Void NationWarTowerPanel(Int32 Index, NationWarPanel* Out);
/* O bot comeca a construir no painel vazio, sem custo: nem Alz, nem os pontos da nacao. Tem que ficar parado e vivo ate o fim. */
Bool NationWarTowerBotBuild(ServerContextRef Server, RTCharacterRef Character, Int32 PanelID, Int32 Kind);
Bool NationWarTowerBotWorking(RTCharacterRef Character);
Void NationWarTowerBotCancel(ServerContextRef Server, RTCharacterRef Character);

/* Lista de membros, pontos pessoais e ranking (WorldSvr/NationWarRoster.c) */
/* Pontos pessoais por acao, na unidade que o cliente mostra (1 ponto = 11000 na rede). Valores do servidor: no War_Default chamar o
 * Guardiao vale 11000 (Guardian_Spawn_Score, 1 ponto) e a torre 40% disso, que na tela da zero. */
#define WAR_SCORE_DIVISOR 11000
#define WAR_SCORE_TOWER_BUILT 10
#define WAR_SCORE_GUARDIAN_SPAWN 20
#define WAR_SCORE_BARRIER_BUILT 5
#define WAR_SCORE_CAPTURE 50
#define WAR_SCORE_TOWER_DESTROYED 30
#define WAR_SCORE_BARRIER_DESTROYED 20
#define WAR_SCORE_GUARDIAN_DESTROYED 50
#define WAR_SCORE_GATE_DESTROYED 20
#define WAR_SCORE_INSIGNIA_DESTROYED 100
/* Placar da nacao e Pontos de Guerra por torre inimiga destruida (o do Guardiao e pelo tamanho da fortaleza). Valores do servidor. */
#define WAR_NATION_SCORE_TOWER 100
/* Soma os pontos do jogador e avisa no chat. Craft = Pontos de criacao; senao, de ataque. Action completa "Voce ganhou N pontos por ...". */
Void NationWarRosterAward(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 Points, Bool Craft, const Char* Action);
/* Placar e Pontos de Guerra da nacao por uma acao do jogador. Reason do S2C 612: 4 torre destruida, 5 Guardiao derrotado. */
Void NationWarFieldAwardNation(ServerContextRef Server, ClientContextRef Client, UInt8 Nation, Int32 Amount, Int32 Reason);
/* "Aumento WEXP" da janela Reportar (GemServices.c): Percent do WEXP ganho na ultima guerra, uma vez por guerra, ate o canal fechar.
 * 0 = nada para aumentar, -1 = ja aumentou nesta guerra. */
Int64 NationWarRosterBoostAmount(Int32 CharacterID, RTCharacterRef Character, Int32 Percent);
Void NationWarRosterBoostApply(Int32 CharacterID, RTCharacterRef Character, Int64 Amount);
/* Uma vez por segundo, com o lobby ou a guerra aberta */
Void NationWarRosterUpdate(ServerContextRef Server);
/* Inicio da guerra: zera os pontos */
Void NationWarRosterReset(Void);
Void NationWarRosterClear(Void);
/* Alz gasto na guerra (Guardiao, torre, conserto): Despesa Pessoal */
Void NationWarRosterAddExpense(Int32 CharacterID, Int64 Amount);
Int64 NationWarRosterNationExpense(UInt8 Nation);
/* Fim da guerra: soma o WEXP, calcula os premios e manda a parte pessoal da janela "Reportar" (S2C 625 e 616). Winner 0 = empate (so WEXP). */
Void NationWarRosterReward(ServerContextRef Server, UInt8 Winner, Int64 EntryFee);
/* Alz e Tkt Troca Medalha de Merito calculados acima, pelo correio; chamar depois que a janela abriu e sempre antes de NationWarRosterReset/Clear */
Void NationWarRosterMailRewards(ServerContextRef Server);
Void NationWarRosterSendAll(ServerContextRef Server, ClientContextRef Client);
/* Participantes e vagas por nacao (0 = Capella, 1 = Procyon) que todo S2C 604 leva */
Void NationWarFieldFillParticipants(ServerContextRef Server, UInt32* OutParticipants, Int32* OutVacancies);
/* O mapa do jogador terminou de carregar: torres e lista de membros */
Void NationWarOnMapReady(ServerContextRef Server, ClientContextRef Client);

/* !war forts: estado de cada fortaleza para o GM (canal de guerra) */
Void NationWarFieldStatus(ServerContextRef Server, ClientContextRef Client);

/* Testes: fixa o "agora" (UTC, 0 = relogio real) e zera o estado */
Void NationWarSetNowForTest(Int64 Now);
Void NationWarResetState(Void);

EXTERN_C_END
