#pragma once

#include "Base.h"
#include "RuntimeLib/Runtime.h"

EXTERN_C_BEGIN

/* Cubos e caixas (item tipo 34, RUNTIME_ITEM_TYPE_LOTTO): o item.enc traz so os ids das tabelas de sorteio; o conteudo vem de
 * ServerData/server_lottery_item_pool.xml (convertido do breaklee, ver o .NOTICE.txt). Opcoes do item em pares a partir de 0, 4,
 * 6, 8 e 10: o 1o valor e a tabela (um sorteio por tabela; Cubo de Encantamento Altissimo = 337 x4), o 2o fica sem uso (como no
 * breaklee). Id no xml = tabela + 15 (validado pelos nomes: 1783 Caixa do Caos - Dragona (Guardiao) -> caixas de Dragona do
 * Guardiao). Opcao 12 = 1 (pacotes de livros de tecnica e caixas diarias): os segundos valores tambem sao tabelas, ate 10 sorteios
 * (31/12: "Livros de Tecnica Suporte MA" so entregava 5 dos 10 livros). Opcoes 13/14/15 (e +3, +6): material exigido (item, opcoes, quantidade), ex. Lampada Ofuscante.
 * Entrega no cliente EP42: S2C 414 (receptor 0x1408FAAC0, slot + 51). 1o teste no jogo (07/11) com slots do inventario: os itens
 * apareceram, mas a lista da janela "Usar Caixa Misteriosa" ficou vazia e o cliente disse "Voce so pode abrir o inventario
 * temporario se tiver um item nele" -> os resultados vao para o inventario temporario (slot 640 + indice), como no breaklee. */
#define ITEM_LOTTO_POOL_OFFSET 15
#define ITEM_LOTTO_MAX_DRAWS 10
#define ITEM_LOTTO_PACK_OPTION 12
#define ITEM_LOTTO_MAX_MATERIALS 3
#define ITEM_LOTTO_MATERIAL_OPTION 13
/* Resultados ainda nao recolhidos: ate uma aba no inventario temporario. No cliente EP42 (10 abas) o temporario comeca no slot
 * 640, a mesma base da extracao (ITEM_EXTRACTION_RESULT_SLOT_FIRST); no servidor isso e o indice 640 - TOTAL_SIZE do temporario,
 * a conversao que o MOVE_INVENTORY_ITEM_LIST faz ao recolher. */
#define ITEM_LOTTO_RESULT_SLOT_FIRST 640
#define ITEM_LOTTO_TEMPORARY_FIRST (ITEM_LOTTO_RESULT_SLOT_FIRST - RUNTIME_INVENTORY_TOTAL_SIZE)
#define ITEM_LOTTO_TEMPORARY_SLOT_COUNT 10

/* Presentes de evento (item tipo 69, "Evento Loteria": Presente Nv1..Nv4 da Yul): o id da tabela e a propria ItemOptions do item
 * (0x3d71..0x3d74 no EP42). Tabelas em ServerData/event_lottery_pool.xml (ServerLoadEventLotteryData); guardadas aqui com o id
 * somado a esta base para nao colidir com as tabelas dos cubos. Entrega igual a dos cubos (S2C 414 no inventario temporario). */
#define ITEM_LOTTO_EVENT_POOL_BASE 1000000

enum {
    ITEM_LOTTO_ERROR_INVALID = -1,
    ITEM_LOTTO_ERROR_NO_POOL = -2,
    ITEM_LOTTO_ERROR_NO_SPACE = -3,
    ITEM_LOTTO_ERROR_MATERIAL = -4,
};

Void ItemLottoReset(Void);
Bool ItemLottoAddItem(Int32 PoolID, UInt64 ItemID, UInt64 ItemOptions, Int32 DurationIndex, Int32 OptionPool, Int32 Rate);
Int32 ItemLottoPoolCount(Void);
Int32 ItemLottoItemCount(Void);

/* Tabelas (ja com o deslocamento) sorteadas pelo item, na ordem; retorna quantas */
Int32 ItemLottoPools(RTItemDataRef ItemData, Int32* Pools, Int32 Capacity);

/* Sorteia um item da tabela pelo Rate (tabela sem pesos: todos iguais). Out recebe id, opcoes e duracao; false = tabela vazia */
Bool ItemLottoDraw(RTRuntimeRef Runtime, Int32 PoolID, Int32* Seed, struct _RTItemSlot* Out);

/* Abre o cubo do slot: confere tabelas, materiais e espaco, consome o cubo e os materiais e coloca os itens no inventario
 * temporario. Tudo ou nada. Retorna quantos itens (em Placed, SlotIndex = 640 + indice no temporario) ou ITEM_LOTTO_ERROR_*. */
Int32 ItemLottoOpen(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 SlotIndex,
    Int32* Seed,
    struct _RTItemSlot* Placed,
    Int32 Capacity
);

EXTERN_C_END
