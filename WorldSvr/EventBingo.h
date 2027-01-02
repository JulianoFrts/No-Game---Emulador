#pragma once

#include "Base.h"
#include "Server.h"

EXTERN_C_BEGIN

/* Bingo e troca da NPC Yul (EP42). Semanas, cartelas, tarefas, premios e trocas ficam em ServerData/event_bingo.xml, de onde o servidor
 * monta os S2C 1002, 1008 e 1003; o estado de cada personagem (casas concluidas, resgatadas e progresso) fica em event_bingo_state
 * (migracoes 0079 e 0080). Desligado por padrao ([EventBingo] Enabled = 0). */
#define EVENT_BINGO_ID 1967
#define EVENT_BINGO_BOARDS 3
/* EVENT_BINGO_CELLS (25) esta em Context.h */
#define EVENT_BINGO_LINES 13
#define EVENT_BINGO_MAX_REWARDS 96  /* o pedido do cliente cabe em 2 KB: no maximo 66 itens */

typedef struct {
    UInt32 Period;      /* 1..64: chave do periodo (byte 0 do estado no cliente) */
    UInt32 Board;       /* 1..3: quadro em uso = quadro do periodo (periodo + CardShift no rodizio) */
    UInt32 RefreshCount;/* "Atualizar" usado (byte 1) */
    UInt32 CardShift;   /* "Mudar cartela" usado (byte 2) */
    UInt32 Completed;   /* mascara de casas concluidas */
    UInt32 ClaimedCells;
    UInt32 ClaimedLines;
    Int64 Progress[EVENT_BINGO_CELLS];
} EventBingoState;

typedef struct {
    UInt64 Item;
    UInt64 Options;
    UInt32 Duration;    /* indice de duracao do item (0 = permanente) */
} EventBingoReward;

/* Le o event_bingo.xml, monta e confere os pacotes; so liga se tudo for valido */
Void EventBingoLoad(ServerContextRef Server);
Bool EventBingoEnabled(Void);

/* S2C 1002 e 1008, uma vez por login. Nao envia na hora: o INITIALIZE (36 KB) enche o buffer de 64 KB e um SocketSend que nao cabe
 * DESCONECTA o cliente; EventBingoUpdate envia quando cada pacote cabe, e tambem conta e grava as tarefas. */
Void EventBingoOnCharacterLogin(ServerContextRef Server, ClientContextRef Client);
Void EventBingoOnCharacterLeave(ServerContextRef Server, ClientContextRef Client);
Void EventBingoUpdate(ServerContextRef Server);

/* Tarefas da cartela: PassType e um EVENT_PASS_MISSION_* (EventPass.h). So mexe na memoria do cliente */
Void EventBingoCountMission(ClientContextRef Client, UInt32 PassType, UInt64 Amount);
Void EventBingoCountYulBuy(ClientContextRef Client, UInt32 Copies);
/* Antes de uma acao que le ou muda o estado no banco: grava o progresso da memoria (false se nao gravou); depois dela: le de novo */
Bool EventBingoSaveProgress(ServerContextRef Server, ClientContextRef Client);
Void EventBingoReloadProgress(ClientContextRef Client);

/* Resposta do C2S 1003 (janela de eventos) com o estado do personagem; false se desligado (o chamador usa a lista vazia de antes) */
Bool EventBingoSendEventList(ServerContextRef Server, ClientContextRef Client);

/* Periodo semanal ativo agora (data do servidor); false fora do evento */
Bool EventBingoActivePeriod(UInt32* Period, UInt32* Board);
/* Estado do personagem no periodo (zerado se nunca gravado) com o quadro em uso; false se o banco falhou */
Bool EventBingoLoadState(Int32 CharacterID, UInt32 Period, EventBingoState* State);
/* Gemas e limite de "Atualizar" (linha 1 da tabela do cliente) e de "Mudar cartela" (linha 2) */
UInt32 EventBingoRowCost(Int32 Row);
UInt32 EventBingoRowLimit(Int32 Row);
/* Zera o estado do quadro e soma 1 em "Atualizar" (ChangeCard = false) ou em "Mudar cartela" (true); respeita o limite.
 * Devolve os contadores novos em State (Completed/Claimed zerados); false se passou do limite ou o banco recusou. */
Bool EventBingoResetCard(Int32 CharacterID, UInt32 Period, Bool ChangeCard, UInt32 Limit, EventBingoState* State);
/* Marca casas e linhas como resgatadas; false se alguma ja estava resgatada ou nao esta concluida (nada muda) */
Bool EventBingoClaim(Int32 CharacterID, UInt32 Period, UInt32 Cells, UInt32 Lines);
/* Gemas para completar um slot (linha 3 da tabela do cliente) e a marcacao da casa como concluida (false se ja estava) */
UInt32 EventBingoCompleteCost(Void);
Bool EventBingoCompleteCell(Int32 CharacterID, UInt32 Period, UInt32 Cell);
/* Recompensas das casas e linhas, na ordem: casas e depois linhas; o grupo do item e o numero de copias. Retorna a quantidade, -1 se estourar Max. */
Int32 EventBingoCollectRewards(UInt32 Board, UInt32 Cells, UInt32 Lines, EventBingoReward* Out, Int32 Max);
/* Troca da Yul (evento 1966): o catalogo vai nos blocos de produto do mesmo S2C 1003. Cada produto custa itens (preco), Alz ou os dois. */
#define EVENT_YUL_ID 1966
#define EVENT_YUL_MAX_PRODUCTS 96
#define EVENT_YUL_MAX_PRICES 4
typedef struct {
    UInt64 Item, Options;
    UInt32 Quantity;
} EventYulPrice;
typedef struct {
    UInt32 Id;              /* u32 no inicio do bloco */
    UInt64 Item, Options;   /* produto entregue */
    UInt64 Extra;           /* u64 em +21 do bloco: data ou duracao que o cliente mostra */
    UInt64 Alz;             /* u64 em +29 do bloco: preco em Alz por unidade */
    UInt32 PriceCount;
    EventYulPrice Prices[EVENT_YUL_MAX_PRICES];
} EventYulProduct;
/* A troca esta dentro das datas do evento */
Bool EventYulActive(Void);
const EventYulProduct* EventYulProductById(UInt32 Id);

/* Mascara de casas de cada uma das 13 linhas (0 = cartela cheia, 1..5 linhas, 6..10 colunas, 11 e 12 diagonais) */
UInt32 EventBingoLineMask(Int32 Line);

EXTERN_C_END
