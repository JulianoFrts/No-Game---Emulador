#include "EventBingo.h"
#include "ClientProtocol.h"
#include "ClientSocket.h"
#include "DatabaseConnection.h"
#include "Notification.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Opcodes oficiais enviados no login, na ordem da captura, e o da janela de eventos */
static const UInt16 kLoginOpcodes[] = { 994, 999, 1002, 1008, 1054 };
#define EVENT_BINGO_LOGIN_COUNT ((Int32)(sizeof(kLoginOpcodes) / sizeof(kLoginOpcodes[0])))
#define EVENT_BINGO_BLOB_COUNT (EVENT_BINGO_LOGIN_COUNT + 1)
#define EVENT_BINGO_LIST_OPCODE 1003
#define EVENT_BINGO_MAX_BLOB 0x1FFF0
#define EVENT_BINGO_LOGIN_DELAY_MS 1000 /* oficial: no mesmo segundo do INITIALIZE; o cliente ainda carrega o mapa */
#define EVENT_BINGO_MAX_PERIODS 16
#define EVENT_BINGO_MAX_ITEMS 512
#define EVENT_BINGO_STATE_SIZE 245      /* subbloco de estado do tipo 8: 20 B de cabecalho + 25 x 9 B */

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

/* Dados lidos do S2C 1003 do oficial */
static struct {
    Int32 StateOffset;  /* byte "flag" do subbloco de estado dentro do 1003 */
    UInt32 RowCost[EVENT_BINGO_BOARDS + 1]; /* tabela de 13 B: linha 1 = atualizar (100 Gemas), 2 = mudar cartela (100), 3 = completar o slot (300) */
    UInt32 RowLimit[EVENT_BINGO_BOARDS + 1];/* usos maximos (u32 em +9 da linha): 100, 100, 0 */
    Int32 PeriodCount;
    EventBingoPeriod Periods[EVENT_BINGO_MAX_PERIODS];
    UInt32 CellReward[EVENT_BINGO_BOARDS + 1][EVENT_BINGO_CELLS];
    UInt32 LineReward[EVENT_BINGO_BOARDS + 1][EVENT_BINGO_LINES];
    Int32 ItemCount;
    EventBingoItem Items[EVENT_BINGO_MAX_ITEMS];
    Int32 YulCount;
    EventYulProduct Yul[EVENT_YUL_MAX_PRODUCTS];
} kBingo;

Int32 EventYulProductCount(Void) { return kBingo.YulCount; }
const EventYulProduct* EventYulProductAt(Int32 Index) { return Index >= 0 && Index < kBingo.YulCount ? &kBingo.Yul[Index] : NULL; }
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
static Void Wr32(UInt8* P, UInt32 V) { memcpy(P, &V, sizeof(V)); }
static Void Wr64(UInt8* P, UInt64 V) { memcpy(P, &V, sizeof(V)); }

static Void EventBingoFree(Void) {
    for (Int32 Index = 0; Index < EVENT_BINGO_BLOB_COUNT; Index++) {
        free(kBlobs[Index].Data);
        memset(&kBlobs[Index], 0, sizeof(kBlobs[Index]));
    }
    memset(&kBingo, 0, sizeof(kBingo));
    kEventBingoEnabled = false;
}

/* Pacote S2C inteiro: magico 0xB7E2 (cabecalho de 6 bytes) ou 0xC8F3 (8 bytes), tamanho e opcode conferem com o nome do arquivo */
static Bool EventBingoValidate(const UInt8* Data, Int32 Length, UInt16 Opcode) {
    if (Length < 6) return false;
    UInt16 Magic = Rd16(Data);
    UInt16 Size = Rd16(Data + 2);
    Int32 CommandOffset = Magic == 0xB7E2 ? 4 : (Magic == 0xC8F3 ? 6 : -1);
    if (CommandOffset < 0 || Length < CommandOffset + 2 || Size != Length) return false;
    return Rd16(Data + CommandOffset) == Opcode;
}

static Bool EventBingoReadBlob(const Char* Directory, UInt16 Opcode, EventBingoBlob* Blob) {
    Char Path[MAX_PATH];
    snprintf(Path, sizeof(Path), "%s/event_bingo/s2c-%u.bin", Directory, (unsigned)Opcode);
    FILE* File = fopen(Path, "rb");
    if (!File) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_BINGO disabled: %s not readable", Path);
        return false;
    }
    UInt8* Data = (UInt8*)malloc(EVENT_BINGO_MAX_BLOB);
    Int32 Length = Data ? (Int32)fread(Data, 1, EVENT_BINGO_MAX_BLOB, File) : 0;
    fclose(File);
    if (!Data || !EventBingoValidate(Data, Length, Opcode)) {
        free(Data);
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_BINGO disabled: %s is not a valid S2C %u packet (bytes=%d)", Path, (unsigned)Opcode, Length);
        return false;
    }
    Blob->Opcode = Opcode;
    Blob->Length = Length;
    Blob->Data = Data;
    return true;
}

/* Interpreta o S2C 1003 (layout do cliente, docs/BINGO-CABALIDAYS-EP42-ANALISE.md) ate o registro 1967 e le a cartela */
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
        Pos += 1; /* bloco de tipo 5 */
        for (Int32 Sub = 0; Sub < 2; Sub++) {
            if (Pos + 3 > L) return false;
            Pos += 3 + Rd16(B + Pos + 1);
        }
    }
    return kBingo.PeriodCount > 0;
}

Void EventBingoLoad(ServerContextRef Server) {
    EventBingoFree();
    if (!Server || !Server->Config->EventBingo.Enabled) return;
    const Char* Directory = Server->Config->WorldSvr.ServerDataPath;
    for (Int32 Index = 0; Index < EVENT_BINGO_BLOB_COUNT; Index++) {
        UInt16 Opcode = Index < EVENT_BINGO_LOGIN_COUNT ? kLoginOpcodes[Index] : EVENT_BINGO_LIST_OPCODE;
        if (!EventBingoReadBlob(Directory, Opcode, &kBlobs[Index])) {
            EventBingoFree();
            return;
        }
    }
    const EventBingoBlob* List = &kBlobs[EVENT_BINGO_LOGIN_COUNT];
    if (!EventBingoParseList(List->Data, List->Length)) {
        LogMessage(LOG_LEVEL_ERROR, "EVENT_BINGO disabled: S2C 1003 does not contain a valid Bingo record");
        EventBingoFree();
        return;
    }
    kEventBingoEnabled = true;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_BINGO enabled: event=%d list=%d bytes periods=%d reward_items=%d",
        EVENT_BINGO_ID, List->Length, kBingo.PeriodCount, kBingo.ItemCount);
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
                /* O "grupo" do item e a quantidade de copias, cada uma em um espaco do inventario (conferido com os pedidos do cliente:
                 * casa 16 = 1 + 4, linha 12 = 5 + 5, cartela cheia = 9 + 2) */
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
    if (!kEventBingoEnabled || !Client) return;
    Client->EventBingoSendTimestamp = GetMonotonicMilliseconds() + EVENT_BINGO_LOGIN_DELAY_MS;
    Client->EventBingoNextBlob = 0;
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
        if (!Client || !Client->EventBingoSendTimestamp || Now < Client->EventBingoSendTimestamp) continue;
        if (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) { Client->EventBingoSendTimestamp = 0; continue; }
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

/* O 1003 oficial com o subbloco de estado do jogador trocado pelo do personagem:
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
        Payload[20 + 9 * Index] = (UInt8)Index;
        Wr64(Payload + 21 + 9 * Index, (UInt64)(State.Progress[Index] < 0 ? 0 : State.Progress[Index]));
    }
    EventBingoSendBytes(Server, Client, Copy, List->Length);
    free(Copy);
    return true;
}
