#pragma once

#include "Base.h"
#include "Server.h"

EXTERN_C_BEGIN

/* Bingo CABALIDAYS (evento 1967, EP42). Dados do oficial: os pacotes da captura 20261129-184835 em ServerData/event_bingo/s2c-<opcode>.bin
 * (pacote inteiro, com o cabecalho). A cartela, as datas e as recompensas saem do proprio S2C 1003; o estado de cada personagem
 * (casas concluidas e resgatadas) fica em event_bingo_state (migracao 0079). Desligado por padrao ([EventBingo] Enabled = 0).
 * Feito: janela com o estado do personagem e resgate (C2S 1006 acao 8). Falta: contar as tarefas, concluir com Gemas, as acoes
 * 7/9/10/11 e a troca da Yul (docs/BINGO-CABALIDAYS-EP42-ANALISE.md). */
#define EVENT_BINGO_ID 1967
#define EVENT_BINGO_BOARDS 3
#define EVENT_BINGO_CELLS 25
#define EVENT_BINGO_LINES 13
#define EVENT_BINGO_MAX_REWARDS 96  /* o pedido do cliente cabe em 2 KB: no maximo 66 itens */

typedef struct {
    UInt32 Period;      /* 1..8: chave do periodo (byte 0 do estado no cliente) */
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

/* Le os arquivos e interpreta o 1003; so liga se tudo for valido */
Void EventBingoLoad(ServerContextRef Server);
Bool EventBingoEnabled(Void);

/* S2C 994, 999, 1002, 1008 e 1054 do oficial, uma vez por login. Nao envia na hora: o INITIALIZE (36 KB) enche o buffer de 64 KB e um
 * SocketSend que nao cabe DESCONECTA o cliente; EventBingoUpdate envia quando cada pacote cabe. */
Void EventBingoOnCharacterLogin(ServerContextRef Server, ClientContextRef Client);
Void EventBingoUpdate(ServerContextRef Server);

/* Resposta do C2S 1003 (janela de eventos) com o estado do personagem; false se desligado (o chamador usa a lista vazia de antes) */
Bool EventBingoSendEventList(ServerContextRef Server, ClientContextRef Client);

/* Periodo semanal ativo agora (data do servidor); false fora do evento */
Bool EventBingoActivePeriod(UInt32* Period, UInt32* Board);
/* Estado do personagem no periodo (zerado se nunca gravado) com o quadro em uso; false se o banco falhou */
Bool EventBingoLoadState(Int32 CharacterID, UInt32 Period, EventBingoState* State);
/* Gemas e limite de "Atualizar" (linha 1 da tabela do cliente) e de "Mudar cartela" (linha 2): custo 100, limite 100 usos */
UInt32 EventBingoRowCost(Int32 Row);
UInt32 EventBingoRowLimit(Int32 Row);
/* Zera o estado do quadro e soma 1 em "Atualizar" (ChangeCard = false) ou em "Mudar cartela" (true); respeita o limite.
 * Devolve os contadores novos em State (Completed/Claimed zerados); false se passou do limite ou o banco recusou. */
Bool EventBingoResetCard(Int32 CharacterID, UInt32 Period, Bool ChangeCard, UInt32 Limit, EventBingoState* State);
/* Marca casas e linhas como resgatadas; false se alguma ja estava resgatada ou nao esta concluida (nada muda) */
Bool EventBingoClaim(Int32 CharacterID, UInt32 Period, UInt32 Cells, UInt32 Lines);
/* Gemas para completar um slot (linha 3 da tabela do cliente: 300) e a marcacao da casa como concluida (false se ja estava) */
UInt32 EventBingoCompleteCost(Void);
Bool EventBingoCompleteCell(Int32 CharacterID, UInt32 Period, UInt32 Cell);
/* Recompensas das casas e linhas, na ordem: casas e depois linhas; o grupo do item e o numero de copias. Retorna a quantidade, -1 se estourar Max. */
Int32 EventBingoCollectRewards(UInt32 Board, UInt32 Cells, UInt32 Lines, EventBingoReward* Out, Int32 Max);
/* Troca da Yul (evento 1966, Guirlandas): o catalogo sai dos blocos de recompensa do mesmo S2C 1003. Cada produto custa itens (preco). */
#define EVENT_YUL_ID 1966
#define EVENT_YUL_MAX_PRODUCTS 96
#define EVENT_YUL_MAX_PRICES 4
typedef struct {
    UInt64 Item, Options;
    UInt32 Quantity;
} EventYulPrice;
typedef struct {
    UInt32 Id;              /* u32 no inicio do bloco (0..117, com saltos) */
    UInt64 Item, Options;   /* produto entregue */
    UInt64 Extra;           /* u64 em +21 do bloco (0x2a30 ou 0x386d5fa0); ainda nao decifrado */
    UInt64 Alz;             /* u64 em +29 do bloco: preco em Alz (5.000.000, 7.500.000, 15.000.000, 25.000.000 nos produtos 99, 113, 115, 117) */
    UInt32 PriceCount;
    EventYulPrice Prices[EVENT_YUL_MAX_PRICES];
} EventYulProduct;
Int32 EventYulProductCount(Void);
const EventYulProduct* EventYulProductAt(Int32 Index);
const EventYulProduct* EventYulProductById(UInt32 Id);

/* Mascara de casas de cada uma das 13 linhas (0 = cartela cheia, 1..5 linhas, 6..10 colunas, 11 e 12 diagonais) */
UInt32 EventBingoLineMask(Int32 Line);

EXTERN_C_END
