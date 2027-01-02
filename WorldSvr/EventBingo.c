#include "EventBingo.h"
#include "ClientProtocol.h"
#include "ClientSocket.h"
#include "DatabaseConnection.h"
#include "EventPass.h"
#include "Notification.h"
#include <CoreLib/Archive.h>
#include <CoreLib/ParsePrimitives.h>
#include <CoreLib/ServerDataArchive.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Pacotes do login, na ordem de envio, e o da janela de eventos (guardado depois deles em kBlobs) */
#define EVENT_BINGO_EVENTS_OPCODE 1002  /* cabecalho dos eventos: tipo, datas, NPC e nome */
#define EVENT_BINGO_IDS_OPCODE    1008  /* ids dos eventos em andamento */
#define EVENT_BINGO_LIST_OPCODE   1003  /* conteudo da janela */
#define EVENT_BINGO_LOGIN_COUNT 2
#define EVENT_BINGO_BLOB_COUNT (EVENT_BINGO_LOGIN_COUNT + 1)
#define EVENT_BINGO_MAX_BLOB 0x8000     /* tem de caber com folga no buffer de envio de 64 KB */
#define EVENT_BINGO_LOGIN_DELAY_MS 1000 /* o cliente ainda carrega o mapa */
#define EVENT_BINGO_MAX_PERIODS 16
#define EVENT_BINGO_MAX_PERIOD_NO 64    /* CHECK da tabela event_bingo_state */
#define EVENT_BINGO_MAX_ITEMS 512
#define EVENT_BINGO_MAX_CLAIM 66        /* itens que cabem no pedido de resgate do cliente */
#define EVENT_BINGO_STATE_SIZE 245      /* subbloco de estado do tipo 8: 20 B de cabecalho + 25 x 9 B */
#define EVENT_BINGO_TICK_MS 1000
#define EVENT_BINGO_FLUSH_MS 30000
#define EVENT_BINGO_MINUTE_MS 60000

/* Tipo do evento no cliente e NPC que abre os dois (mundo, NPC): com mais de um evento, ele mostra a lista */
#define EVENT_BINGO_TYPE 8
#define EVENT_YUL_TYPE 2
#define EVENT_NPC_WORLD 1
#define EVENT_NPC_ID 49

/* Tipos de tarefa das casas (event_bingo_msg do cliente) que este servidor sabe contar */
enum {
    BINGO_TASK_PLAY_HOURS       = 2,
    BINGO_TASK_DUNGEON_ENTER    = 4,
    BINGO_TASK_DUNGEON_COMPLETE = 5,
    BINGO_TASK_QUEST            = 11,
    BINGO_TASK_UPGRADE          = 13,
    BINGO_TASK_USE_AP           = 19,
    BINGO_TASK_LOOT_ALZ         = 21,
    BINGO_TASK_HONOR            = 25,
    BINGO_TASK_KILL_MOB         = 29,
    BINGO_TASK_GUILD_TREASURE   = 35,
    BINGO_TASK_DAILY_DUNGEON    = 37,
    BINGO_TASK_YUL_BUY          = 38,
    BINGO_TASK_STELLAR_LINK     = 40,
    BINGO_TASK_KILL_DUNGEON_MOB = 44,
    BINGO_TASK_GAIN_WEXP        = 45,
    BINGO_TASK_USE_WEXP         = 46,
    BINGO_TASK_LEVEL_UP         = 48,
};

typedef struct {
    UInt16 Opcode;
    Int32 Length;
    UInt8* Data;
} EventBingoBlob;

typedef struct {
    UInt64 Start, End;
    UInt32 No, Board;
} EventBingoPeriod;

typedef struct {
    UInt32 Id, Group;
    EventBingoReward Reward;
} EventBingoItem;

static EventBingoBlob kBlobs[EVENT_BINGO_BLOB_COUNT];
static Bool kEventBingoEnabled = false;

/* Tarefa de cada casa: tipo e meta. As horas de jogo contam em minutos */
typedef struct {
    UInt32 Type;
    Int64 Target;
} EventBingoTask;
static EventBingoTask kTasks[EVENT_BINGO_BOARDS + 1][EVENT_BINGO_CELLS];

/* Dados lidos do S2C 1003 montado */
static struct {
    Int32 StateOffset;  /* byte "flag" do subbloco de estado dentro do 1003 */
    UInt32 RowCost[EVENT_BINGO_BOARDS + 1]; /* tabela de 13 B, em Gemas: linha 1 = atualizar, 2 = mudar cartela, 3 = completar o slot */
    UInt32 RowLimit[EVENT_BINGO_BOARDS + 1];/* usos maximos (u32 em +9 da linha), 0 = sem limite */
    Int32 PeriodCount;
    EventBingoPeriod Periods[EVENT_BINGO_MAX_PERIODS];
    UInt32 CellReward[EVENT_BINGO_BOARDS + 1][EVENT_BINGO_CELLS];
    UInt32 LineReward[EVENT_BINGO_BOARDS + 1][EVENT_BINGO_LINES];
    Int32 ItemCount;
    EventBingoItem Items[EVENT_BINGO_MAX_ITEMS];
    Int32 YulCount;
    EventYulProduct Yul[EVENT_YUL_MAX_PRODUCTS];
    UInt64 YulStart, YulEnd;
} kBingo;

Bool EventYulActive(Void) {
    UInt64 Now = (UInt64)time(NULL);
    return kEventBingoEnabled && Now >= kBingo.YulStart && Now <= kBingo.YulEnd;
}

const EventYulProduct* EventYulProductById(UInt32 Id) {
    for (Int32 Index = 0; Index < kBingo.YulCount; Index++) if (kBingo.Yul[Index].Id == Id) return &kBingo.Yul[Index];
    return NULL;
}

Bool EventBingoEnabled(Void) {
    return kEventBingoEnabled;
}

UInt32 EventBingoLineMask(Int32 Line) {
    static const UInt32 Masks[EVENT_BINGO_LINES] = {
        0x1ffffff, 0x1f, 0x3e0, 0x7c00, 0xf8000, 0x1f00000, 0x108421, 0x210842, 0x421084, 0x842108, 0x1084210, 0x1041041, 0x111110
    };
    return Line >= 0 && Line < EVENT_BINGO_LINES ? Masks[Line] : 0;
}

static UInt16 Rd16(const UInt8* P) { UInt16 V; memcpy(&V, P, sizeof(V)); return V; }
static UInt32 Rd32(const UInt8* P) { UInt32 V; memcpy(&V, P, sizeof(V)); return V; }
static UInt64 Rd64(const UInt8* P) { UInt64 V; memcpy(&V, P, sizeof(V)); return V; }
static Void Wr16(UInt8* P, UInt16 V) { memcpy(P, &V, sizeof(V)); }
static Void Wr32(UInt8* P, UInt32 V) { memcpy(P, &V, sizeof(V)); }
static Void Wr64(UInt8* P, UInt64 V) { memcpy(P, &V, sizeof(V)); }

static Void EventBingoFree(Void) {
    for (Int32 Index = 0; Index < EVENT_BINGO_BLOB_COUNT; Index++) {
        free(kBlobs[Index].Data);
        memset(&kBlobs[Index], 0, sizeof(kBlobs[Index]));
    }
    memset(&kBingo, 0, sizeof(kBingo));
    memset(kTasks, 0, sizeof(kTasks));
    kEventBingoEnabled = false;
}

/* ---------- leitura de event_bingo.xml: monta os bytes dos S2C 1002, 1008 e 1003 ---------- */

/* Pacote vazio, so com o cabecalho; EventBingoFinish grava o tamanho */
static Bool EventBingoBegin(EventBingoBlob* Blob, UInt16 Opcode) {
    Blob->Data = (UInt8*)calloc(1, EVENT_BINGO_MAX_BLOB);
    if (!Blob->Data) return false;
    Blob->Opcode = Opcode;
    Blob->Length = 6;
    Wr16(Blob->Data, 0xB7E2);
    Wr16(Blob->Data + 4, Opcode);
    return true;
}

static Void EventBingoFinish(EventBingoBlob* Blob) {
    Wr16(Blob->Data + 2, (UInt16)Blob->Length);
}

/* Proximo registro zerado do pacote; NULL quando passa do tamanho maximo */
static UInt8* EventBingoAppend(EventBingoBlob* Blob, Int32 Size) {
    if (Size < 0 || Blob->Length + Size > EVENT_BINGO_MAX_BLOB) return NULL;
    UInt8* Record = Blob->Data + Blob->Length;
    Blob->Length += Size;
    return Record;
}

/* Texto com o NUL no fim; o cliente corta em Limit. O XML e UTF-8 e o cliente le Latin-1: acento de 2 bytes vira 1 */
static Bool EventBingoAppendText(EventBingoBlob* Blob, const Char* Text, size_t Limit) {
    const UInt8* Source = (const UInt8*)Text;
    size_t Length = 0;
    for (size_t Index = 0; Source[Index]; Index++, Length++) {
        if (Source[Index] < 0x80) continue;
        if ((Source[Index] != 0xC2 && Source[Index] != 0xC3) || (Source[Index + 1] & 0xC0) != 0x80) return false;
        Index++;
    }
    UInt8* Record = Length > 0 && Length < Limit ? EventBingoAppend(Blob, (Int32)Length + 1) : NULL;
    if (!Record) return false;
    for (size_t Index = 0; Source[Index]; Index++) {
        if (Source[Index] < 0x80) { *Record++ = Source[Index]; continue; }
        *Record++ = (UInt8)(((Source[Index] & 0x03) << 6) | (Source[Index + 1] & 0x3F));
        Index++;
    }
    return true;
}

/* O texto destas tarefas nao tem quantidade: o parametro e o calabouco ou o item (0 = qualquer um) e a meta e uma vez */
static Bool EventBingoTaskIsSingle(UInt32 Type) {
    return Type == BINGO_TASK_DUNGEON_ENTER || Type == BINGO_TASK_DUNGEON_COMPLETE || Type == BINGO_TASK_UPGRADE;
}

static Bool EventBingoTaskSupported(UInt32 Type) {
    switch (Type) {
        case BINGO_TASK_PLAY_HOURS:
        case BINGO_TASK_DUNGEON_ENTER:
        case BINGO_TASK_DUNGEON_COMPLETE:
        case BINGO_TASK_QUEST:
        case BINGO_TASK_UPGRADE:
        case BINGO_TASK_USE_AP:
        case BINGO_TASK_LOOT_ALZ:
        case BINGO_TASK_HONOR:
        case BINGO_TASK_KILL_MOB:
        case BINGO_TASK_GUILD_TREASURE:
        case BINGO_TASK_DAILY_DUNGEON:
        case BINGO_TASK_YUL_BUY:
        case BINGO_TASK_STELLAR_LINK:
        case BINGO_TASK_KILL_DUNGEON_MOB:
        case BINGO_TASK_GAIN_WEXP:
        case BINGO_TASK_USE_WEXP:
        case BINGO_TASK_LEVEL_UP:
            return true;
        default:
            return false;
    }
}

/* Uma das tres linhas da tabela de custos: 1 = atualizar, 2 = mudar cartela, 3 = completar o slot */
static Bool EventBingoAddCost(Archive* Xml, Int32 Node, EventBingoBlob* List, UInt32 Row, CString CostName, CString LimitName) {
    UInt32 Cost = 0, Limit = 0;
    if (!ParseAttributeUInt32(Xml, Node, CostName, &Cost) || Cost < 1) return false;
    if (LimitName && (!ParseAttributeUInt32(Xml, Node, LimitName, &Limit) || Limit < 1 || Limit > 255)) return false;
    UInt8* Record = EventBingoAppend(List, 13);
    if (!Record) return false;
    Wr32(Record, Row);
    Wr32(Record + 4, Cost);
    Record[8] = 1;
    Wr32(Record + 9, Limit);
    return true;
}

/* As semanas: as cartelas de <rotation>, repetidas "rounds" vezes, uma depois da outra */
static Bool EventBingoAddPeriods(Archive* Xml, Int32 Node, EventBingoBlob* List, UInt16* Count, UInt64* StartTime, UInt64* EndTime) {
    UInt32 Boards[EVENT_BINGO_MAX_PERIODS], BoardCount = 0, Days = 0, First = 0, Rounds = 0;
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Xml, Node, "rotation"); It; It = ArchiveQueryNodeIteratorNext(Xml, It)) {
        if (BoardCount == EVENT_BINGO_MAX_PERIODS || !ParseAttributeUInt32(Xml, It->Index, "board", &Boards[BoardCount]) ||
            Boards[BoardCount] < 1 || Boards[BoardCount] > EVENT_BINGO_BOARDS) return false;
        BoardCount++;
    }
    if (!ParseAttributeUInt64(Xml, Node, "start_time", StartTime) || !ParseAttributeUInt32(Xml, Node, "period_days", &Days) ||
        !ParseAttributeUInt32(Xml, Node, "first_period", &First) || !ParseAttributeUInt32(Xml, Node, "rounds", &Rounds) ||
        *StartTime < 1 || *StartTime > 0xFFFFFFFFULL || Days < 1 || Days > 365 || BoardCount < 1 ||
        Rounds < 1 || Rounds > EVENT_BINGO_MAX_PERIODS || BoardCount * Rounds > EVENT_BINGO_MAX_PERIODS ||
        First < 1 || First > EVENT_BINGO_MAX_PERIOD_NO || First + BoardCount * Rounds - 1 > EVENT_BINGO_MAX_PERIOD_NO) return false;
    UInt64 Seconds = (UInt64)Days * 86400ULL;
    for (UInt32 Index = 0; Index < BoardCount * Rounds; Index++) {
        UInt8* Record = EventBingoAppend(List, 21);
        if (!Record) return false;
        Record[0] = (UInt8)(First + Index);
        Wr64(Record + 1, *StartTime + Seconds * Index);
        Wr64(Record + 9, *StartTime + Seconds * (Index + 1) - 1);
        Wr32(Record + 17, Boards[Index % BoardCount]);
        *Count += 1;
    }
    *EndTime = *StartTime + Seconds * (BoardCount * Rounds) - 1;
    return true;
}

/* Casas (21 B) e linhas (9 B) dos tres quadros; cada quadro precisa das 25 casas e das 13 linhas */
static Bool EventBingoAddCells(Archive* Xml, Int32 Node, EventBingoBlob* List, UInt16* Count) {
    for (ArchiveIterator* Board = ArchiveQueryNodeIteratorFirst(Xml, Node, "board"); Board; Board = ArchiveQueryNodeIteratorNext(Xml, Board)) {
        UInt32 Number = 0, Seen = 0;
        if (!ParseAttributeUInt32(Xml, Board->Index, "number", &Number) || Number < 1 || Number > EVENT_BINGO_BOARDS ||
            kTasks[Number][0].Type) return false;
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Xml, Board->Index, "cell"); It; It = ArchiveQueryNodeIteratorNext(Xml, It)) {
            UInt32 Cell = 0, Type = 0, Target = 0, Reward = 0;
            if (!ParseAttributeUInt32(Xml, It->Index, "number", &Cell) || !ParseAttributeUInt32(Xml, It->Index, "type", &Type) ||
                !ParseAttributeUInt32(Xml, It->Index, "target", &Target) || !ParseAttributeUInt32(Xml, It->Index, "reward", &Reward) ||
                Cell >= EVENT_BINGO_CELLS || (Seen & (1u << Cell)) || !EventBingoTaskSupported(Type) || Target < 1 || Reward < 1 ||
                (EventBingoTaskIsSingle(Type) && Target != 1)) return false;
            UInt8* Record = EventBingoAppend(List, 21);
            if (!Record) return false;
            Wr32(Record, Number);
            Record[4] = (UInt8)Cell;
            Wr32(Record + 5, Type);
            Wr64(Record + 9, EventBingoTaskIsSingle(Type) ? 0 : Target);
            Wr32(Record + 17, Reward);
            kTasks[Number][Cell].Type = Type;
            kTasks[Number][Cell].Target = Type == BINGO_TASK_PLAY_HOURS ? (Int64)Target * 60 : (Int64)Target;
            Seen |= 1u << Cell;
            *Count += 1;
        }
        if (Seen != (1u << EVENT_BINGO_CELLS) - 1) return false;
    }
    return *Count == EVENT_BINGO_BOARDS * EVENT_BINGO_CELLS;
}

static Bool EventBingoAddLines(Archive* Xml, Int32 Node, EventBingoBlob* List, UInt16* Count) {
    for (ArchiveIterator* Board = ArchiveQueryNodeIteratorFirst(Xml, Node, "board"); Board; Board = ArchiveQueryNodeIteratorNext(Xml, Board)) {
        UInt32 Number = 0, Seen = 0;
        if (!ParseAttributeUInt32(Xml, Board->Index, "number", &Number)) return false;
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Xml, Board->Index, "line"); It; It = ArchiveQueryNodeIteratorNext(Xml, It)) {
            UInt32 Line = 0, Reward = 0;
            if (!ParseAttributeUInt32(Xml, It->Index, "number", &Line) || !ParseAttributeUInt32(Xml, It->Index, "reward", &Reward) ||
                Line >= EVENT_BINGO_LINES || (Seen & (1u << Line)) || Reward < 1) return false;
            UInt8* Record = EventBingoAppend(List, 9);
            if (!Record) return false;
            Wr32(Record, Number);
            Record[4] = (UInt8)Line;
            Wr32(Record + 5, Reward);
            Seen |= 1u << Line;
            *Count += 1;
        }
        if (Seen != (1u << EVENT_BINGO_LINES) - 1) return false;
    }
    return *Count == EVENT_BINGO_BOARDS * EVENT_BINGO_LINES;
}

static Bool EventBingoAddRewards(Archive* Xml, Int32 Node, EventBingoBlob* List, UInt16* Count) {
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Xml, Node, "reward"); It; It = ArchiveQueryNodeIteratorNext(Xml, It)) {
        UInt32 Id = 0, Quantity = 0, Copies = 1, Duration = 0;
        UInt64 Item = 0;
        if (!ParseAttributeUInt32(Xml, It->Index, "id", &Id) || !ParseAttributeUInt64(Xml, It->Index, "item", &Item) || Id < 1 || Item < 1) return false;
        ParseAttributeUInt32(Xml, It->Index, "count", &Quantity);
        ParseAttributeUInt32(Xml, It->Index, "copies", &Copies);
        ParseAttributeUInt32(Xml, It->Index, "duration", &Duration);
        if (Quantity > 0xFFFFU || Copies < 1 || Copies > EVENT_BINGO_MAX_CLAIM || *Count == EVENT_BINGO_MAX_ITEMS) return false;
        UInt8* Record = EventBingoAppend(List, 28);
        if (!Record) return false;
        Wr32(Record, Id);
        Wr32(Record + 4, Copies);
        Wr64(Record + 8, Item);
        Wr64(Record + 16, Quantity);
        Wr32(Record + 24, Duration);
        *Count += 1;
    }
    return *Count > 0;
}

/* Inicio de um registro do 1003: id, uma pagina de texto e um u32 em 0 */
static Bool EventBingoAddHeader(Archive* Xml, Int32 Node, EventBingoBlob* List, UInt32 Id) {
    Char Page[1024] = { 0 };
    UInt8* Record = EventBingoAppend(List, 6);
    if (!Record || !ParseAttributeString(Xml, Node, "page", Page, sizeof(Page))) return false;
    Wr32(Record, Id);
    Wr16(Record + 4, 1);
    return EventBingoAppendText(List, Page, 850) && EventBingoAppend(List, 4);
}

/* Registro do Bingo: sem produtos, bloco do tipo 8, subbloco de estado (preenchido a cada envio) e subbloco de datas vazio */
static const Char* EventBingoAddCard(Archive* Xml, Int32 Node, EventBingoBlob* List, UInt64* StartTime, UInt64* EndTime) {
    if (!EventBingoAddHeader(Xml, Node, List, EVENT_BINGO_ID)) return "bingo page";
    if (!EventBingoAppend(List, 2)) return "size";
    Int32 Block = List->Length;
    UInt16 Counts[5] = { 3, 0, 0, 0, 0 };
    if (!EventBingoAppend(List, 11)) return "size";
    List->Data[Block] = 1;
    if (!EventBingoAddCost(Xml, Node, List, 1, "refresh_cost", "refresh_limit") ||
        !EventBingoAddCost(Xml, Node, List, 2, "change_cost", "change_limit") ||
        !EventBingoAddCost(Xml, Node, List, 3, "complete_cost", NULL)) return "bingo costs";
    if (!EventBingoAddPeriods(Xml, Node, List, &Counts[1], StartTime, EndTime)) return "bingo periods";
    if (!EventBingoAddCells(Xml, Node, List, &Counts[2])) return "board cells";
    if (!EventBingoAddLines(Xml, Node, List, &Counts[3])) return "board lines";
    if (!EventBingoAddRewards(Xml, Node, List, &Counts[4])) return "reward";
    for (Int32 Index = 0; Index < 5; Index++) Wr16(List->Data + Block + 1 + 2 * Index, Counts[Index]);
    UInt8* State = EventBingoAppend(List, 3 + EVENT_BINGO_STATE_SIZE + 3);
    if (!State) return "size";
    State[0] = 1;
    Wr16(State + 1, EVENT_BINGO_STATE_SIZE);
    return NULL;
}

/* Registro da Yul: um bloco de 49 B por produto, seguido dos precos de 20 B. O produto pode custar so Alz. "options" sao as opcoes
   inteiras do item; "count" e o atalho para item empilhavel comum */
static const Char* EventBingoAddYul(Archive* Xml, Int32 Node, EventBingoBlob* List) {
    if (!EventBingoAddHeader(Xml, Node, List, EVENT_YUL_ID)) return "yul page";
    Int32 CountOffset = List->Length;
    if (!EventBingoAppend(List, 2)) return "size";
    UInt16 Count = 0;
    Int64 LastId = -1;
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Xml, Node, "product"); It; It = ArchiveQueryNodeIteratorNext(Xml, It)) {
        UInt32 Id = 0, Quantity = 0, PriceGroup = 0;
        UInt64 Item = 0, Options = 0, Alz = 0;
        /* Ids em ordem crescente: garante que nao ha repetido */
        if (Count == EVENT_YUL_MAX_PRODUCTS || !ParseAttributeUInt32(Xml, It->Index, "id", &Id) || (Int64)Id <= LastId || Id > 0xFFFFU ||
            !ParseAttributeUInt64(Xml, It->Index, "item", &Item) || Item < 1) return "product";
        ParseAttributeUInt32(Xml, It->Index, "count", &Quantity);
        ParseAttributeUInt64(Xml, It->Index, "options", &Options);
        ParseAttributeUInt32(Xml, It->Index, "price_group", &PriceGroup);
        ParseAttributeUInt64(Xml, It->Index, "alz", &Alz);
        if (Quantity > 0xFFFFU || (Quantity && Options) || Alz > 1000000000000ULL) return "product";
        Int32 Block = List->Length;
        if (!EventBingoAppend(List, 49)) return "size";
        UInt16 Prices = 0;
        for (ArchiveIterator* Price = ArchiveQueryNodeIteratorFirst(Xml, It->Index, "price"); Price; Price = ArchiveQueryNodeIteratorNext(Xml, Price)) {
            UInt64 PriceItem = 0, PriceOptions = 0;
            UInt32 PriceQuantity = 0;
            if (Prices == EVENT_YUL_MAX_PRICES || !ParseAttributeUInt64(Xml, Price->Index, "item", &PriceItem) || PriceItem < 1 ||
                !ParseAttributeUInt32(Xml, Price->Index, "quantity", &PriceQuantity) || PriceQuantity < 1 || PriceQuantity > 0xFFFFU) return "price";
            ParseAttributeUInt64(Xml, Price->Index, "options", &PriceOptions);
            UInt8* Entry = EventBingoAppend(List, 20);
            if (!Entry) return "size";
            Wr64(Entry, PriceItem);
            Wr64(Entry + 8, PriceOptions);
            Wr32(Entry + 16, PriceQuantity);
            Prices++;
        }
        if (!Prices && !Alz) return "price";
        UInt8* Record = List->Data + Block;
        Wr32(Record, Id);
        Wr64(Record + 4, Item);
        Wr64(Record + 12, Options ? Options : Quantity);
        Wr64(Record + 21, 10800); /* duracao mostrada pelo cliente; o byte +20 em 0 deixa o item permanente */
        Wr64(Record + 29, Alz);
        Wr16(Record + 39, Prices);
        Wr32(Record + 45, PriceGroup); /* produtos com o mesmo preco tem o mesmo numero */
        LastId = Id;
        Count++;
    }
    if (!Count) return "product";
    Wr16(List->Data + CountOffset, Count);
    /* Bloco do tipo (1 B) e os dois subblocos vazios */
    return EventBingoAppend(List, 1 + 3 + 3) ? NULL : "size";
}

/* Itens do evento (<item>), a primeira lista do registro do 1002: o cliente mostra este nome, descricao e icone no lugar dos genericos.
   u64 item, u64 opcoes, u32 modelo da caixa (-1 = nenhum), u32 item do icone, u8 0, nome e descricao */
static Bool EventBingoAddEventItems(Archive* Xml, Int32 Node, EventBingoBlob* Events) {
    Int32 CountOffset = Events->Length;
    UInt16 Count = 0;
    if (!EventBingoAppend(Events, 2)) return false;
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Xml, Node, "item"); It; It = ArchiveQueryNodeIteratorNext(Xml, It)) {
        UInt64 Item = 0, Options = 0;
        UInt32 Box = 0xFFFFFFFFU, Icon = 0;
        Char Name[1024] = { 0 }, Description[1024] = { 0 };
        if (!ParseAttributeUInt64(Xml, It->Index, "item", &Item) || !ParseAttributeUInt64(Xml, It->Index, "options", &Options) ||
            !ParseAttributeUInt32(Xml, It->Index, "icon", &Icon) || !ParseAttributeString(Xml, It->Index, "name", Name, sizeof(Name)) ||
            !ParseAttributeString(Xml, It->Index, "description", Description, sizeof(Description)) || Item < 1 || Options < 1) return false;
        ParseAttributeUInt32(Xml, It->Index, "box", &Box);
        UInt8* Record = EventBingoAppend(Events, 25);
        if (!Record) return false;
        Wr64(Record, Item);
        Wr64(Record + 8, Options);
        Wr32(Record + 16, Box);
        Wr32(Record + 20, Icon);
        if (!EventBingoAppendText(Events, Name, 64) || !EventBingoAppendText(Events, Description, 256)) return false;
        Count++;
    }
    Wr16(Events->Data + CountOffset, Count);
    return true;
}

/* Registro do S2C 1002: 190 B, o nome com NUL, a lista de itens e duas listas vazias */
static Bool EventBingoAddEvent(Archive* Xml, Int32 Node, EventBingoBlob* Events, UInt32 Id, UInt32 Type, UInt32 Order,
    UInt64 StartTime, UInt64 EndTime) {
    Char Name[1024] = { 0 };
    UInt8* Record = EventBingoAppend(Events, 190);
    if (!Record || !ParseAttributeString(Xml, Node, "name", Name, sizeof(Name))) return false;
    Wr32(Record, Id);
    Wr32(Record + 4, Type);
    Wr32(Record + 8, Order);
    Wr64(Record + 12, StartTime);
    Wr64(Record + 20, EndTime);
    Wr64(Record + 28, EndTime);
    Wr32(Record + 36, EVENT_NPC_WORLD);
    Wr32(Record + 40, EVENT_NPC_ID);
    return EventBingoAppendText(Events, Name, 128) && EventBingoAddEventItems(Xml, Node, Events) && EventBingoAppend(Events, 4);
}

/* Monta os tres pacotes em kBlobs; devolve NULL ou o nome da parte invalida */
static const Char* EventBingoBuild(Archive* Xml) {
    EventBingoBlob* Events = &kBlobs[0];
    EventBingoBlob* Ids = &kBlobs[1];
    EventBingoBlob* List = &kBlobs[EVENT_BINGO_LOGIN_COUNT];
    Int32 Root = ArchiveNodeGetChildByPath(Xml, -1, "event_bingo");
    if (Root < 0) return "event_bingo";
    Int32 Bingo = ArchiveNodeGetChildByPath(Xml, Root, "bingo");
    Int32 Yul = ArchiveNodeGetChildByPath(Xml, Root, "yul");
    if (Bingo < 0) return "bingo";
    if (Yul < 0) return "yul";
    if (!EventBingoBegin(Events, EVENT_BINGO_EVENTS_OPCODE) || !EventBingoBegin(Ids, EVENT_BINGO_IDS_OPCODE) ||
        !EventBingoBegin(List, EVENT_BINGO_LIST_OPCODE)) return "memory";

    /* 1003: u8 resultado, u8 numero de eventos, u32 pontos de evento do jogador */
    UInt8* Header = EventBingoAppend(List, 6);
    Header[1] = 2;
    UInt64 StartTime = 0, EndTime = 0;
    const Char* Invalid = EventBingoAddCard(Xml, Bingo, List, &StartTime, &EndTime);
    if (!Invalid) Invalid = EventBingoAddYul(Xml, Yul, List);
    if (Invalid) return Invalid;

    /* 1002: dois bytes sem uso, u8 ligado, u8 numero de eventos */
    Header = EventBingoAppend(Events, 4);
    Header[2] = 1;
    Header[3] = 2;
    if (!EventBingoAddEvent(Xml, Bingo, Events, EVENT_BINGO_ID, EVENT_BINGO_TYPE, 1, StartTime, EndTime)) return "bingo name";
    /* A Yul tem datas proprias; sem elas, valem as do Bingo */
    kBingo.YulStart = StartTime;
    kBingo.YulEnd = EndTime;
    ParseAttributeUInt64(Xml, Yul, "start_time", &kBingo.YulStart);
    ParseAttributeUInt64(Xml, Yul, "end_time", &kBingo.YulEnd);
    if (kBingo.YulStart < 1 || kBingo.YulEnd <= kBingo.YulStart || kBingo.YulEnd > 0xFFFFFFFFULL) return "yul dates";
    if (!EventBingoAddEvent(Xml, Yul, Events, EVENT_YUL_ID, EVENT_YUL_TYPE, 2, kBingo.YulStart, kBingo.YulEnd)) return "yul name or item";

    Header = EventBingoAppend(Ids, 9);
    Header[0] = 2;
    Wr32(Header + 1, EVENT_BINGO_ID);
    Wr32(Header + 5, EVENT_YUL_ID);

    for (Int32 Index = 0; Index < EVENT_BINGO_BLOB_COUNT; Index++) EventBingoFinish(&kBlobs[Index]);
    return NULL;
}

/* Le de volta o S2C 1003 montado e preenche as listas do servidor */
static Bool EventBingoParseList(const UInt8* B, Int32 L) {
    if (L < 12) return false;
    Int32 Pos = 12;
    for (Int32 Record = 0; Record < B[7]; Record++) {
        if (Pos + 6 > L) return false;
        UInt32 Id = Rd32(B + Pos);
        UInt16 Pages = Rd16(B + Pos + 4);
        Pos += 6;
        for (UInt16 Page = 0; Page < Pages; Page++) {
            while (Pos < L && B[Pos]) Pos++;
            Pos++;
        }
        if (Pos + 6 > L) return false;
        UInt16 Blocks = Rd16(B + Pos + 4);
        Pos += 6;
        for (UInt16 Block = 0; Block < Blocks; Block++) {
            if (Pos + 49 > L) return false;
            UInt16 Prices = Rd16(B + Pos + 39);
            if (Pos + 49 + 20 * (Int32)Prices > L) return false;
            if (Id == EVENT_YUL_ID && kBingo.YulCount < EVENT_YUL_MAX_PRODUCTS) {
                EventYulProduct* Product = &kBingo.Yul[kBingo.YulCount++];
                Product->Id = Rd32(B + Pos);
                Product->Item = Rd64(B + Pos + 4);
                Product->Options = Rd64(B + Pos + 12);
                Product->Extra = Rd64(B + Pos + 21);
                Product->Alz = Rd64(B + Pos + 29);
                Product->PriceCount = Prices < EVENT_YUL_MAX_PRICES ? Prices : EVENT_YUL_MAX_PRICES;
                for (UInt32 Price = 0; Price < Product->PriceCount; Price++) {
                    const UInt8* Entry = B + Pos + 49 + 20 * Price;
                    Product->Prices[Price].Item = Rd64(Entry);
                    Product->Prices[Price].Options = Rd64(Entry + 8);
                    Product->Prices[Price].Quantity = Rd32(Entry + 16);
                }
            }
            Pos += 49 + 20 * (Int32)Prices;
        }
        if (Pos >= L) return false;
        if (Id == EVENT_BINGO_ID) {
            if (Pos + 11 > L) return false;
            UInt16 N[5];
            for (Int32 Index = 0; Index < 5; Index++) N[Index] = Rd16(B + Pos + 1 + 2 * Index);
            Int32 Size = 11 + N[0] * 13 + N[1] * 21 + N[2] * 21 + N[3] * 9 + N[4] * 28;
            if (Pos + Size + 3 > L || N[1] > EVENT_BINGO_MAX_PERIODS || N[4] > EVENT_BINGO_MAX_ITEMS) return false;
            for (Int32 Index = 0; Index < N[0]; Index++) {
                const UInt8* Row = B + Pos + 11 + Index * 13;
                UInt32 RowId = Rd32(Row);
                if (RowId >= 1 && RowId <= EVENT_BINGO_BOARDS) {
                    kBingo.RowCost[RowId] = Rd32(Row + 4);
                    kBingo.RowLimit[RowId] = Rd32(Row + 9);
                }
            }
            const UInt8* P = B + Pos + 11 + N[0] * 13;
            for (Int32 Index = 0; Index < N[1]; Index++, P += 21) {
                kBingo.Periods[Index].No = P[0];
                kBingo.Periods[Index].Start = Rd64(P + 1);
                kBingo.Periods[Index].End = Rd64(P + 9);
                kBingo.Periods[Index].Board = Rd32(P + 17);
            }
            kBingo.PeriodCount = N[1];
            for (Int32 Index = 0; Index < N[2]; Index++, P += 21) {
                UInt32 Board = Rd32(P);
                if (Board >= 1 && Board <= EVENT_BINGO_BOARDS && P[4] < EVENT_BINGO_CELLS) kBingo.CellReward[Board][P[4]] = Rd32(P + 17);
            }
            for (Int32 Index = 0; Index < N[3]; Index++, P += 9) {
                UInt32 Board = Rd32(P);
                if (Board >= 1 && Board <= EVENT_BINGO_BOARDS && P[4] < EVENT_BINGO_LINES) kBingo.LineReward[Board][P[4]] = Rd32(P + 5);
            }
            for (Int32 Index = 0; Index < N[4]; Index++, P += 28) {
                EventBingoItem* Item = &kBingo.Items[Index];
                Item->Id = Rd32(P);
                Item->Group = Rd32(P + 4);
                Item->Reward.Item = Rd64(P + 8);
                Item->Reward.Options = Rd64(P + 16);
                Item->Reward.Duration = Rd32(P + 24);
            }
            kBingo.ItemCount = N[4];
            Pos += Size;
            /* Subbloco de estado: u8 flag, u16 tamanho (245) e o conteudo */
            if (B[Pos] != 1 || Rd16(B + Pos + 1) != EVENT_BINGO_STATE_SIZE) return false;
            kBingo.StateOffset = Pos;
            Pos += 3 + EVENT_BINGO_STATE_SIZE;
            if (Pos + 3 > L) return false;
            Pos += 3 + Rd16(B + Pos + 1); /* segundo subbloco; segue para os registros seguintes (a Yul vem depois do Bingo) */
            continue;
        }
        Pos += 1; /* bloco do tipo do evento: 1 B fora do Bingo */
        for (Int32 Sub = 0; Sub < 2; Sub++) {
            if (Pos + 3 > L) return false;
            Pos += 3 + Rd16(B + Pos + 1);
        }
    }
    return kBingo.PeriodCount > 0;
}

static Void EventBingoCheckItem(RTRuntimeRef Runtime, const Char* Use, UInt64 Item) {
    if (!RTRuntimeGetItemDataByIndex(Runtime, (UInt32)(Item & RUNTIME_ITEM_MASK_INDEX))) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_BINGO: unknown %s item %llu", Use, (unsigned long long)Item);
    }
}

/* Toda casa e toda linha precisa ter premio, e a cartela inteira precisa caber num pedido de resgate */
static Bool EventBingoCheckRewards(Void) {
    EventBingoReward Rewards[EVENT_BINGO_MAX_CLAIM];
    for (UInt32 Board = 1; Board <= EVENT_BINGO_BOARDS; Board++) {
        for (Int32 Cell = 0; Cell < EVENT_BINGO_CELLS; Cell++) {
            if (EventBingoCollectRewards(Board, 1u << Cell, 0, Rewards, EVENT_BINGO_MAX_CLAIM) < 1) return false;
        }
        for (Int32 Line = 0; Line < EVENT_BINGO_LINES; Line++) {
            if (EventBingoCollectRewards(Board, 0, 1u << Line, Rewards, EVENT_BINGO_MAX_CLAIM) < 1) return false;
        }
        if (EventBingoCollectRewards(Board, (1u << EVENT_BINGO_CELLS) - 1, (1u << EVENT_BINGO_LINES) - 1, Rewards, EVENT_BINGO_MAX_CLAIM) < 0) return false;
    }
    return true;
}

Void EventBingoLoad(ServerContextRef Server) {
    EventBingoFree();
    if (!Server || !Server->Config->EventBingo.Enabled) return;
    Char Path[MAX_PATH] = { 0 };
    PathCombine(Server->Config->WorldSvr.ServerDataPath, "event_bingo.xml", Path);
    if (!ServerDataArchiveExists(Path)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_BINGO disabled: file missing: %s", Path);
        return;
    }
    Archive Xml = { 0 };
    if (!ServerDataLoadArchive(&Xml, Path, false)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_BINGO disabled: failed to parse: %s", Path);
        return;
    }
    const Char* Invalid = EventBingoBuild(&Xml);
    ArchiveUnload(&Xml);
    const EventBingoBlob* List = &kBlobs[EVENT_BINGO_LOGIN_COUNT];
    if (!Invalid && !EventBingoParseList(List->Data, List->Length)) Invalid = "event list";
    if (!Invalid && !EventBingoCheckRewards()) Invalid = "reward id";
    if (Invalid) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_BINGO disabled: invalid <%s> in %s", Invalid, Path);
        EventBingoFree();
        return;
    }
    for (Int32 Index = 0; Index < kBingo.ItemCount; Index++) EventBingoCheckItem(Server->Runtime, "reward", kBingo.Items[Index].Reward.Item);
    for (Int32 Index = 0; Index < kBingo.YulCount; Index++) {
        EventBingoCheckItem(Server->Runtime, "product", kBingo.Yul[Index].Item);
        for (UInt32 Price = 0; Price < kBingo.Yul[Index].PriceCount; Price++) {
            EventBingoCheckItem(Server->Runtime, "price", kBingo.Yul[Index].Prices[Price].Item);
        }
    }
    kEventBingoEnabled = true;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_BINGO enabled: list=%d bytes periods=%d reward_items=%d yul_products=%d active=%d",
        List->Length, kBingo.PeriodCount, kBingo.ItemCount, kBingo.YulCount, EventBingoActivePeriod(NULL, NULL) ? 1 : 0);
}

Bool EventBingoActivePeriod(UInt32* Period, UInt32* Board) {
    if (!kEventBingoEnabled) return false;
    UInt64 Now = (UInt64)time(NULL);
    for (Int32 Index = 0; Index < kBingo.PeriodCount; Index++) {
        const EventBingoPeriod* Entry = &kBingo.Periods[Index];
        if (Now >= Entry->Start && Now <= Entry->End && Entry->Board >= 1 && Entry->Board <= EVENT_BINGO_BOARDS) {
            if (Period) *Period = Entry->No;
            if (Board) *Board = Entry->Board;
            return true;
        }
    }
    return false;
}

Int32 EventBingoCollectRewards(UInt32 Board, UInt32 Cells, UInt32 Lines, EventBingoReward* Out, Int32 Max) {
    if (Board < 1 || Board > EVENT_BINGO_BOARDS) return -1;
    Int32 Count = 0;
    for (Int32 Pass = 0; Pass < 2; Pass++) {
        Int32 Limit = Pass == 0 ? EVENT_BINGO_CELLS : EVENT_BINGO_LINES;
        UInt32 Mask = Pass == 0 ? Cells : Lines;
        for (Int32 Index = 0; Index < Limit; Index++) {
            if (!(Mask & (1u << Index))) continue;
            UInt32 RewardId = Pass == 0 ? kBingo.CellReward[Board][Index] : kBingo.LineReward[Board][Index];
            for (Int32 Item = 0; Item < kBingo.ItemCount; Item++) {
                if (kBingo.Items[Item].Id != RewardId) continue;
                /* O "grupo" do item e a quantidade de copias, cada uma em um espaco do inventario (como nos pedidos do cliente) */
                UInt32 Copies = kBingo.Items[Item].Group > 0 ? kBingo.Items[Item].Group : 1;
                for (UInt32 Copy = 0; Copy < Copies; Copy++) {
                    if (Count >= Max) return -1;
                    Out[Count++] = kBingo.Items[Item].Reward;
                }
            }
        }
    }
    return Count;
}

/* ---------- estado por personagem (event_bingo_state) ---------- */
#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* EventBingoDatabase(Void) {
    static PGconn* DB;
    if (DB && PQstatus(DB) != CONNECTION_OK) { PQfinish(DB); DB = NULL; }
    if (!DB) DB = ServerOptionsConnectDatabase("cabal-event-bingo");
    return DB && PQstatus(DB) == CONNECTION_OK ? DB : NULL;
}
#endif

UInt32 EventBingoRowCost(Int32 Row) {
    return Row >= 1 && Row <= EVENT_BINGO_BOARDS ? kBingo.RowCost[Row] : 0;
}

UInt32 EventBingoRowLimit(Int32 Row) {
    return Row >= 1 && Row <= EVENT_BINGO_BOARDS ? kBingo.RowLimit[Row] : 0;
}

/* Quadro em uso: o cliente (0x14009BF94) acha o periodo na tabela de periodos e anda "Mudar cartela" posicoes no rodizio */
static UInt32 EventBingoBoardFor(UInt32 Period, UInt32 Shift) {
    for (Int32 Index = 0; Index < kBingo.PeriodCount; Index++) {
        if (kBingo.Periods[Index].No != Period) continue;
        UInt32 Board = kBingo.Periods[(Index + Shift) % kBingo.PeriodCount].Board;
        return Board >= 1 && Board <= EVENT_BINGO_BOARDS ? Board : 1;
    }
    return 1;
}

Bool EventBingoLoadState(Int32 CharacterID, UInt32 Period, EventBingoState* State) {
    memset(State, 0, sizeof(*State));
    State->Period = Period;
    State->Board = EventBingoBoardFor(Period, 0);
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = EventBingoDatabase();
    if (!DB) return false;
    Char Character[16], PeriodText[16];
    snprintf(Character, sizeof(Character), "%d", CharacterID);
    snprintf(PeriodText, sizeof(PeriodText), "%u", (unsigned)Period);
    const Char* Values[] = { Character, PeriodText };
    PGresult* Rows = PQexecParams(DB,
        "SELECT completed_cells, claimed_cells, claimed_lines, progress::text, refresh_count, card_shift FROM event_bingo_state "
        "WHERE character_id = $1::int AND event_id = 1967 AND period_no = $2::int",
        2, NULL, Values, NULL, NULL, 0);
    if (!Rows || PQresultStatus(Rows) != PGRES_TUPLES_OK) { PQclear(Rows); return false; }
    if (PQntuples(Rows) == 1) {
        State->Completed = (UInt32)strtoul(PQgetvalue(Rows, 0, 0), NULL, 10);
        State->ClaimedCells = (UInt32)strtoul(PQgetvalue(Rows, 0, 1), NULL, 10);
        State->ClaimedLines = (UInt32)strtoul(PQgetvalue(Rows, 0, 2), NULL, 10);
        State->RefreshCount = (UInt32)strtoul(PQgetvalue(Rows, 0, 4), NULL, 10);
        State->CardShift = (UInt32)strtoul(PQgetvalue(Rows, 0, 5), NULL, 10);
        State->Board = EventBingoBoardFor(Period, State->CardShift);
        const Char* Text = PQgetvalue(Rows, 0, 3);
        for (Int32 Index = 0; Index < EVENT_BINGO_CELLS && Text && *Text; Index++) {
            while (*Text == '{' || *Text == ',') Text++;
            Char* End = NULL;
            State->Progress[Index] = strtoll(Text, &End, 10);
            if (End == Text) break;
            Text = End;
        }
    }
    PQclear(Rows);
    return true;
#else
    return false;
#endif
}

Bool EventBingoResetCard(Int32 CharacterID, UInt32 Period, Bool ChangeCard, UInt32 Limit, EventBingoState* State) {
    memset(State, 0, sizeof(*State));
    State->Period = Period;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = EventBingoDatabase();
    if (!DB) return false;
    Char Character[16], PeriodText[16], RefreshText[4], ShiftText[4], LimitText[16];
    snprintf(Character, sizeof(Character), "%d", CharacterID);
    snprintf(PeriodText, sizeof(PeriodText), "%u", (unsigned)Period);
    snprintf(RefreshText, sizeof(RefreshText), "%d", ChangeCard ? 0 : 1);
    snprintf(ShiftText, sizeof(ShiftText), "%d", ChangeCard ? 1 : 0);
    snprintf(LimitText, sizeof(LimitText), "%u", (unsigned)(Limit > 255 ? 255 : Limit));
    const Char* Values[] = { Character, PeriodText, RefreshText, ShiftText, LimitText };
    /* Uma instrucao so: soma o contador (dentro do limite) e zera casas, resgates e progresso do quadro */
    PGresult* Rows = PQexecParams(DB,
        "INSERT INTO event_bingo_state (character_id, event_id, period_no, refresh_count, card_shift) "
        "VALUES ($1::int, 1967, $2::int, $3::int, $4::int) "
        "ON CONFLICT (character_id, event_id, period_no) DO UPDATE SET "
        "completed_cells = 0, claimed_cells = 0, claimed_lines = 0, progress = array_fill(0::bigint, ARRAY[25]), "
        "refresh_count = event_bingo_state.refresh_count + $3::int, card_shift = event_bingo_state.card_shift + $4::int, "
        "updated_at = floor(extract(epoch FROM statement_timestamp()))::bigint "
        "WHERE event_bingo_state.refresh_count + $3::int <= $5::int AND event_bingo_state.card_shift + $4::int <= $5::int "
        "RETURNING refresh_count, card_shift",
        5, NULL, Values, NULL, NULL, 0);
    Bool Done = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1;
    if (Done) {
        State->RefreshCount = (UInt32)strtoul(PQgetvalue(Rows, 0, 0), NULL, 10);
        State->CardShift = (UInt32)strtoul(PQgetvalue(Rows, 0, 1), NULL, 10);
        State->Board = EventBingoBoardFor(Period, State->CardShift);
    }
    PQclear(Rows);
    return Done;
#else
    return false;
#endif
}

Bool EventBingoClaim(Int32 CharacterID, UInt32 Period, UInt32 Cells, UInt32 Lines) {
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = EventBingoDatabase();
    if (!DB) return false;
    Char Character[16], PeriodText[16], CellsText[16], LinesText[16];
    snprintf(Character, sizeof(Character), "%d", CharacterID);
    snprintf(PeriodText, sizeof(PeriodText), "%u", (unsigned)Period);
    snprintf(CellsText, sizeof(CellsText), "%u", (unsigned)Cells);
    snprintf(LinesText, sizeof(LinesText), "%u", (unsigned)Lines);
    const Char* Values[] = { Character, PeriodText, CellsText, LinesText };
    /* Uma instrucao so: confere que as casas estao concluidas e ainda nao resgatadas e grava o resgate */
    PGresult* Rows = PQexecParams(DB,
        "UPDATE event_bingo_state SET claimed_cells = claimed_cells | $3::int, claimed_lines = claimed_lines | $4::int, "
        "updated_at = floor(extract(epoch FROM statement_timestamp()))::bigint "
        "WHERE character_id = $1::int AND event_id = 1967 AND period_no = $2::int "
        "AND (claimed_cells & $3::int) = 0 AND (claimed_lines & $4::int) = 0 AND (completed_cells & $3::int) = $3::int "
        "RETURNING 1",
        4, NULL, Values, NULL, NULL, 0);
    Bool Done = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1;
    PQclear(Rows);
    return Done;
#else
    return false;
#endif
}

UInt32 EventBingoCompleteCost(Void) {
    return kBingo.RowCost[3];
}

Bool EventBingoCompleteCell(Int32 CharacterID, UInt32 Period, UInt32 Cell) {
    if (Cell >= EVENT_BINGO_CELLS) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = EventBingoDatabase();
    if (!DB) return false;
    Char Character[16], PeriodText[16], CellText[16];
    snprintf(Character, sizeof(Character), "%d", CharacterID);
    snprintf(PeriodText, sizeof(PeriodText), "%u", (unsigned)Period);
    snprintf(CellText, sizeof(CellText), "%u", (unsigned)Cell);
    const Char* Values[] = { Character, PeriodText, CellText };
    /* Uma instrucao so: marca a casa se ainda nao estava concluida (nao cobra duas vezes) */
    PGresult* Rows = PQexecParams(DB,
        "INSERT INTO event_bingo_state (character_id, event_id, period_no, completed_cells) "
        "VALUES ($1::int, 1967, $2::int, (1 << $3::int)) "
        "ON CONFLICT (character_id, event_id, period_no) DO UPDATE SET "
        "completed_cells = event_bingo_state.completed_cells | (1 << $3::int), "
        "updated_at = floor(extract(epoch FROM statement_timestamp()))::bigint "
        "WHERE (event_bingo_state.completed_cells & (1 << $3::int)) = 0 RETURNING 1",
        3, NULL, Values, NULL, NULL, 0);
    Bool Done = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1;
    PQclear(Rows);
    return Done;
#else
    return false;
#endif
}

/* ---------- contagem das tarefas ---------- */

/* Grava o progresso que esta na memoria. As casas concluidas so somam: "Atualizar" e "Mudar cartela" zeram no banco e recarregam */
static Bool EventBingoFlush(ClientContextRef Client) {
    if (!Client->EventBingo.Loaded || !Client->EventBingo.Dirty) return true;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = EventBingoDatabase();
    Bool Done = false;
    if (DB) {
        Char Character[16], PeriodText[16], CompletedText[16], Progress[EVENT_BINGO_CELLS * 21 + 3];
        snprintf(Character, sizeof(Character), "%d", Client->CharacterDatabaseID);
        snprintf(PeriodText, sizeof(PeriodText), "%u", (unsigned)Client->EventBingo.Period);
        snprintf(CompletedText, sizeof(CompletedText), "%u", (unsigned)Client->EventBingo.Completed);
        size_t Length = 0;
        for (Int32 Cell = 0; Cell < EVENT_BINGO_CELLS; Cell++) {
            Length += (size_t)snprintf(Progress + Length, sizeof(Progress) - Length, "%c%lld", Cell ? ',' : '{',
                (long long)Client->EventBingo.Progress[Cell]);
        }
        snprintf(Progress + Length, sizeof(Progress) - Length, "}");
        const Char* Values[] = { Character, PeriodText, CompletedText, Progress };
        PGresult* Result = PQexecParams(DB,
            "INSERT INTO event_bingo_state (character_id, event_id, period_no, completed_cells, progress) "
            "VALUES ($1::int, 1967, $2::int, $3::int, $4::bigint[]) "
            "ON CONFLICT (character_id, event_id, period_no) DO UPDATE SET "
            "completed_cells = event_bingo_state.completed_cells | EXCLUDED.completed_cells, progress = EXCLUDED.progress, "
            "updated_at = floor(extract(epoch FROM statement_timestamp()))::bigint",
            4, NULL, Values, NULL, NULL, 0);
        Done = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
        PQclear(Result);
    }
    if (!Done) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_BINGO progress not saved: character=%d", Client->CharacterDatabaseID);
        return false;
    }
    Client->EventBingo.Dirty = false;
    return true;
#else
    return false;
#endif
}

static Bool EventBingoTrack(ClientContextRef Client, UInt32 Period) {
    EventBingoState State;
    Client->EventBingo.Loaded = false;
    if (!EventBingoLoadState(Client->CharacterDatabaseID, Period, &State)) return false;
    Client->EventBingo.Period = State.Period;
    Client->EventBingo.Board = State.Board;
    Client->EventBingo.Completed = State.Completed;
    memcpy(Client->EventBingo.Progress, State.Progress, sizeof(Client->EventBingo.Progress));
    Client->EventBingo.Dirty = false;
    Client->EventBingo.Loaded = true;
    return true;
}

static Void EventBingoAddTask(ClientContextRef Client, UInt32 Type, UInt64 Amount) {
    if (!Client || !Client->EventBingo.Loaded || !Amount || Client->EventBingo.Board < 1 || Client->EventBingo.Board > EVENT_BINGO_BOARDS) return;
    for (Int32 Cell = 0; Cell < EVENT_BINGO_CELLS; Cell++) {
        const EventBingoTask* Task = &kTasks[Client->EventBingo.Board][Cell];
        if (Task->Type != Type || (Client->EventBingo.Completed & (1u << Cell))) continue;
        Int64 Value = MAX(0, Client->EventBingo.Progress[Cell]);
        Int64 Left = Task->Target - Value;
        Value = Left <= 0 || Amount >= (UInt64)Left ? Task->Target : Value + (Int64)Amount;
        Client->EventBingo.Progress[Cell] = Value;
        Client->EventBingo.Dirty = true;
        if (Value == Task->Target) {
            Client->EventBingo.Completed |= 1u << Cell;
            LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_BINGO cell complete: character=%d period=%u board=%u cell=%d type=%u",
                Client->CharacterDatabaseID, (unsigned)Client->EventBingo.Period, (unsigned)Client->EventBingo.Board, Cell, (unsigned)Type);
        }
    }
}

Void EventBingoCountMission(ClientContextRef Client, UInt32 PassType, UInt64 Amount) {
    static const struct { UInt32 Pass, Task; } Map[] = {
        { EVENT_PASS_MISSION_QUEST,            BINGO_TASK_QUEST },
        { EVENT_PASS_MISSION_KILL_MOB,         BINGO_TASK_KILL_MOB },
        { EVENT_PASS_MISSION_KILL_DUNGEON_MOB, BINGO_TASK_KILL_DUNGEON_MOB },
        { EVENT_PASS_MISSION_DUNGEON_ENTER,    BINGO_TASK_DUNGEON_ENTER },
        { EVENT_PASS_MISSION_DUNGEON_COMPLETE, BINGO_TASK_DUNGEON_COMPLETE },
        { EVENT_PASS_MISSION_DAILY_DUNGEON,    BINGO_TASK_DAILY_DUNGEON },
        { EVENT_PASS_MISSION_LOOT_ALZ,         BINGO_TASK_LOOT_ALZ },
        { EVENT_PASS_MISSION_GUILD_TREASURE,   BINGO_TASK_GUILD_TREASURE },
        { EVENT_PASS_MISSION_STELLAR_LINK,     BINGO_TASK_STELLAR_LINK },
        { EVENT_PASS_MISSION_NORMAL_UPGRADE,   BINGO_TASK_UPGRADE },
    };
    for (size_t Index = 0; Index < sizeof(Map) / sizeof(Map[0]); Index++) {
        if (Map[Index].Pass == PassType) EventBingoAddTask(Client, Map[Index].Task, Amount);
    }
}

Void EventBingoCountYulBuy(ClientContextRef Client, UInt32 Copies) {
    EventBingoAddTask(Client, BINGO_TASK_YUL_BUY, Copies);
}

/* AP, WEXP, honra e nivel mudam em muitos lugares: conta pela diferenca desde a ultima volta. Baseline so anota os valores;
 * false = o personagem ainda nao esta no mundo */
static Bool EventBingoCountResources(ServerContextRef Server, ClientContextRef Client, Bool Baseline) {
    static const UInt32 GainTasks[4] = { 0, BINGO_TASK_GAIN_WEXP, BINGO_TASK_HONOR, BINGO_TASK_LEVEL_UP };
    static const UInt32 UseTasks[4] = { BINGO_TASK_USE_AP, BINGO_TASK_USE_WEXP, 0, 0 };
    RTCharacterRef Character = Server->Runtime && Client->CharacterEntity.Serial > 0 ?
        RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity) : NULL;
    if (!Character) return false;
    Int64 Values[4] = {
        (Int64)Character->Info.Ability.Point,
        (Int64)Character->Info.Honor.Exp,
        (Int64)Character->Info.Honor.Point,
        (Int64)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level,
    };
    for (Int32 Index = 0; Index < 4; Index++) {
        Int64 Change = Baseline ? 0 : Values[Index] - Client->EventBingo.Resources[Index];
        if (Change > 0 && GainTasks[Index]) EventBingoAddTask(Client, GainTasks[Index], (UInt64)Change);
        else if (Change < 0 && UseTasks[Index]) EventBingoAddTask(Client, UseTasks[Index], (UInt64)-Change);
        Client->EventBingo.Resources[Index] = Values[Index];
    }
    return true;
}

/* Uma volta por segundo: abre a semana atual, conta tempo de jogo e recursos e grava de tempos em tempos */
static Void EventBingoTick(ServerContextRef Server, ClientContextRef Client, Timestamp Now) {
    if (!Client->EventBingo.NextTick || Now < Client->EventBingo.NextTick) return;
    Client->EventBingo.NextTick = Now + EVENT_BINGO_TICK_MS;
    UInt32 Period = 0;
    Bool Active = EventBingoActivePeriod(&Period, NULL);
    if (Client->EventBingo.Loaded && (!Active || Period != Client->EventBingo.Period)) {
        if (!EventBingoFlush(Client)) {
            Client->EventBingo.NextTick = Now + EVENT_BINGO_FLUSH_MS;
            return;
        }
        Client->EventBingo.Loaded = false;
    }
    if (!Active) return;
    if (!Client->EventBingo.Loaded) {
        if (!EventBingoCountResources(Server, Client, true)) return;
        if (!EventBingoTrack(Client, Period)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_BINGO progress not readable, retrying: character=%d", Client->CharacterDatabaseID);
            Client->EventBingo.NextTick = Now + EVENT_BINGO_FLUSH_MS;
            return;
        }
        Client->EventBingo.MinuteAt = Now + EVENT_BINGO_MINUTE_MS;
        Client->EventBingo.FlushAt = Now + EVENT_BINGO_FLUSH_MS;
        return;
    }
    EventBingoCountResources(Server, Client, false);
    if (Now >= Client->EventBingo.MinuteAt) {
        EventBingoAddTask(Client, BINGO_TASK_PLAY_HOURS, 1);
        Client->EventBingo.MinuteAt = Now + EVENT_BINGO_MINUTE_MS;
    }
    if (Now >= Client->EventBingo.FlushAt) {
        EventBingoFlush(Client);
        Client->EventBingo.FlushAt = Now + EVENT_BINGO_FLUSH_MS;
    }
}

Bool EventBingoSaveProgress(ServerContextRef Server, ClientContextRef Client) {
    if (!Server || !Client || !Client->EventBingo.Loaded) return true;
    EventBingoCountResources(Server, Client, false);
    return EventBingoFlush(Client);
}

Void EventBingoReloadProgress(ClientContextRef Client) {
    if (Client && Client->EventBingo.Loaded) EventBingoTrack(Client, Client->EventBingo.Period);
}

Void EventBingoOnCharacterLeave(ServerContextRef Server, ClientContextRef Client) {
    if (!Server || !Client) return;
    EventBingoSaveProgress(Server, Client);
    memset(&Client->EventBingo, 0, sizeof(Client->EventBingo));
    Client->EventBingoSendTimestamp = 0;
}

/* ---------- envio ---------- */
static Void EventBingoSendBytes(ServerContextRef Server, ClientContextRef Client, const UInt8* Data, Int32 Length) {
    if (!Server || !Server->ClientSocket || !Client || !Client->Connection) return;
    if (Client->Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) return;
    PacketRef Packet = _PacketInit(Length, false);
    memcpy(Packet, Data, Length);
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

Void EventBingoOnCharacterLogin(ServerContextRef Server, ClientContextRef Client) {
    (Void)Server;
    if (!Client) return;
    memset(&Client->EventBingo, 0, sizeof(Client->EventBingo));
    if (!kEventBingoEnabled) return;
    Client->EventBingoSendTimestamp = GetMonotonicMilliseconds() + EVENT_BINGO_LOGIN_DELAY_MS;
    Client->EventBingoNextBlob = 0;
    Client->EventBingo.NextTick = Client->EventBingoSendTimestamp;
}

/* Cabe no buffer de envio da conexao? (SocketSend desconecta quando nao cabe) */
static Bool EventBingoFits(const SocketConnectionRef Connection, Int32 Length) {
    return Connection && Length <= SOCKET_MAX_PACKET_SIZE - Connection->WriteBufferOffset;
}

Void EventBingoUpdate(ServerContextRef Server) {
    if (!kEventBingoEnabled || !Server || !Server->ClientSocket) return;
    Timestamp Now = GetMonotonicMilliseconds();
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index += 1) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client) continue;
        if (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) { Client->EventBingoSendTimestamp = 0; continue; }
        EventBingoTick(Server, Client, Now);
        if (!Client->EventBingoSendTimestamp || Now < Client->EventBingoSendTimestamp) continue;
        /* Em ordem, um por vez enquanto couber; o que nao couber espera a proxima volta (o buffer esvazia ao enviar) */
        while (Client->EventBingoNextBlob < EVENT_BINGO_LOGIN_COUNT && EventBingoFits(Connection, kBlobs[Client->EventBingoNextBlob].Length)) {
            const EventBingoBlob* Blob = &kBlobs[Client->EventBingoNextBlob];
            EventBingoSendBytes(Server, Client, Blob->Data, Blob->Length);
            Client->EventBingoNextBlob += 1;
        }
        if (Client->EventBingoNextBlob >= EVENT_BINGO_LOGIN_COUNT) {
            Client->EventBingoSendTimestamp = 0;
            LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_BINGO login packets sent: account=%d character=%d",
                Client->Account.AccountID, Client->CharacterDatabaseID);
        }
    }
}

/* O S2C 1003 montado no inicio, com o subbloco de estado preenchido com o do personagem:
 * u8 quadro, u8, u8, u32 casas concluidas (+3), u32 linhas completas (+7), u32 casas resgatadas (+11), u32 linhas resgatadas (+15),
 * u8 25 e 25 x (u8 casa, u64 progresso) */
Bool EventBingoSendEventList(ServerContextRef Server, ClientContextRef Client) {
    if (!kEventBingoEnabled || !Client || !EventBingoFits(Client->Connection, kBlobs[EVENT_BINGO_LOGIN_COUNT].Length)) return false;
    const EventBingoBlob* List = &kBlobs[EVENT_BINGO_LOGIN_COUNT];
    UInt8* Copy = (UInt8*)malloc(List->Length);
    if (!Copy) return false;
    memcpy(Copy, List->Data, List->Length);

    UInt32 Period = 0, Board = 1;
    EventBingoState State;
    memset(&State, 0, sizeof(State));
    State.Period = kBingo.Periods[0].No;
    State.Board = 1;
    if (EventBingoActivePeriod(&Period, &Board)) {
        EventBingoSaveProgress(Server, Client);
        if (!EventBingoLoadState(Client->CharacterDatabaseID, Period, &State)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_BINGO: state not readable for character=%d, sending an empty board", Client->CharacterDatabaseID);
            memset(&State, 0, sizeof(State));
            State.Period = Period;
            State.Board = Board;
        }
    }
    UInt8* Payload = Copy + kBingo.StateOffset + 3;
    memset(Payload, 0, EVENT_BINGO_STATE_SIZE);
    /* Bytes 0..2: chave do periodo, "Atualizar" usado e "Mudar cartela" usado (0x1409C44EC) */
    Payload[0] = (UInt8)State.Period;
    Payload[1] = (UInt8)State.RefreshCount;
    Payload[2] = (UInt8)State.CardShift;
    /* Campos do estado no cliente (0x14009C890): +3 casas concluidas, +7 linhas completas, +11 casas resgatadas, +15 linhas resgatadas */
    UInt32 CompletedLines = 0;
    for (Int32 Line = 0; Line < EVENT_BINGO_LINES; Line++) {
        UInt32 Mask = EventBingoLineMask(Line);
        if ((Mask & State.Completed) == Mask) CompletedLines |= 1u << Line;
    }
    Wr32(Payload + 3, State.Completed);
    Wr32(Payload + 7, CompletedLines);
    Wr32(Payload + 11, State.ClaimedCells);
    Wr32(Payload + 15, State.ClaimedLines);
    Payload[19] = EVENT_BINGO_CELLS;
    for (Int32 Index = 0; Index < EVENT_BINGO_CELLS; Index++) {
        Int64 Progress = MAX(0, State.Progress[Index]);
        if (kTasks[State.Board][Index].Type == BINGO_TASK_PLAY_HOURS) Progress /= 60;
        Payload[20 + 9 * Index] = (UInt8)Index;
        Wr64(Payload + 21 + 9 * Index, (UInt64)Progress);
    }
    EventBingoSendBytes(Server, Client, Copy, List->Length);
    free(Copy);
    return true;
}
