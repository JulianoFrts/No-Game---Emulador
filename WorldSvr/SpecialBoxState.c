#include "SpecialBoxState.h"
#include "SpecialBoxRules.h"
#include "ClientProtocol.h"
#include "DatabaseConnection.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Caixa de Presente (Especial): estado por personagem (character_special_box, migracao 0039). So o tempo online conta. */

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* SpecialBoxConnection;

static Bool SpecialBoxConnectionReady(Void) {
    if (SpecialBoxConnection && PQstatus(SpecialBoxConnection) == CONNECTION_OK) return true;
    if (SpecialBoxConnection) { PQfinish(SpecialBoxConnection); SpecialBoxConnection = NULL; }
    SpecialBoxConnection = ServerOptionsConnectDatabase("cabal-special-box");
    return SpecialBoxConnection && PQstatus(SpecialBoxConnection) == CONNECTION_OK;
}
#endif

Int64 SpecialBoxElapsed(ClientContextRef Client, Int32 Box) {
    if (!Client || Box < 0 || Box > SPECIAL_BOX_SPECIAL_SLOT) return 0;
    Int64 Elapsed = Client->SpecialBoxes[Box].Elapsed + (Int64)(GetTimestamp() - Client->SpecialBoxClock);
    if (Elapsed < 0) Elapsed = 0;
    if (Elapsed > Client->SpecialBoxes[Box].Total) Elapsed = Client->SpecialBoxes[Box].Total;
    return Elapsed;
}

Void SpecialBoxSetElapsed(ClientContextRef Client, Int32 Box, Int64 Elapsed) {
    if (!Client || Box < 0 || Box > SPECIAL_BOX_SPECIAL_SLOT) return;
    Client->SpecialBoxes[Box].Elapsed = Elapsed - (Int64)(GetTimestamp() - Client->SpecialBoxClock);
}

Void SpecialBoxRestart(ClientContextRef Client, Int32 Box) {
    if (!Client || Box < 0 || Box >= SPECIAL_BOX_COUNT) return;
    // [SpecialBox] TimerPercent no ini encurta o tempo oficial (decisao do usuario 15/11: 25%)
    Int64 Percent = (Int64)ServerOptionsGet()->SpecialBoxTimerPercent;
    if (Percent < 1 || Percent > 100) Percent = 100;
    // Mais o Tempo Bonus que o cliente vem usando: ele abre a caixa com esse tempo de antecedencia
    Int64 Seconds = (Int64)SpecialBoxPickTimer(Box, (UInt32)rand() % 100) * Percent / 100 + Client->SpecialBoxBonusSeen;
    Client->SpecialBoxes[Box].Total = SpecialBoxEnabled(Box) ? (Seconds < 1 ? 1 : Seconds) : SPECIAL_BOX_LOCKED_SECONDS;
    SpecialBoxSetElapsed(Client, Box, 0);
    Client->SpecialBoxes[Box].Rolled = false;
    Client->SpecialBoxes[Box].RewardItem = 0;
    Client->SpecialBoxes[Box].RewardOptions = 0;
    Client->SpecialBoxes[Box].RewardDuration = 0;
}

Bool SpecialBoxLoad(ClientContextRef Client) {
    if (!Client || Client->CharacterDatabaseID <= 0) return false;
    memset(Client->SpecialBoxes, 0, sizeof(Client->SpecialBoxes));
    Client->SpecialBoxPoints = 0;
    Client->SpecialBoxBonusSeen = 0;
    Client->SpecialBoxClock = GetTimestamp();
    Client->SpecialBoxLoaded = false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!SpecialBoxConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", Client->CharacterDatabaseID);
    const char* Params[1] = { Id };
    // Novo dia: a contagem de aberturas (preco em Gems e bonus) recomeca
    PGresult* Result = PQexecParams(SpecialBoxConnection,
        "UPDATE character_special_box SET received_count = 0, reset_count = 0, "
        "play_date = (CURRENT_TIMESTAMP AT TIME ZONE 'America/Sao_Paulo')::date "
        "WHERE character_id = $1::int AND play_date < (CURRENT_TIMESTAMP AT TIME ZONE 'America/Sao_Paulo')::date",
        1, NULL, Params, NULL, NULL, 0);
    PQclear(Result);
    Result = PQexecParams(SpecialBoxConnection,
        "SELECT box_index, received_count, reset_count, elapsed_seconds, total_seconds, rolled::int, "
        "reward_item::text, reward_options::text, reward_duration::text FROM character_special_box WHERE character_id = $1::int",
        1, NULL, Params, NULL, NULL, 0);
    if (!Result || PQresultStatus(Result) != PGRES_TUPLES_OK) { PQclear(Result); return false; }
    Bool Found[SPECIAL_BOX_SPECIAL_SLOT + 1] = { 0 };
    for (Int32 Row = 0; Row < PQntuples(Result); Row++) {
        Int32 Box = atoi(PQgetvalue(Result, Row, 0));
        if (Box < 0 || Box > SPECIAL_BOX_SPECIAL_SLOT) continue;
        Found[Box] = true;
        Int32 RawReceived = atoi(PQgetvalue(Result, Row, 1));
        Client->SpecialBoxes[Box].ReceivedCount = RawReceived >= 0 ? RawReceived % 20 : 0;
        Client->SpecialBoxes[Box].ResetCount = atoi(PQgetvalue(Result, Row, 2));
        Client->SpecialBoxes[Box].Elapsed = strtoll(PQgetvalue(Result, Row, 3), NULL, 10);
        Client->SpecialBoxes[Box].Total = strtoll(PQgetvalue(Result, Row, 4), NULL, 10);
        Client->SpecialBoxes[Box].Rolled = atoi(PQgetvalue(Result, Row, 5)) != 0;
        Client->SpecialBoxes[Box].RewardItem = strtoull(PQgetvalue(Result, Row, 6), NULL, 10);
        Client->SpecialBoxes[Box].RewardOptions = strtoull(PQgetvalue(Result, Row, 7), NULL, 10);
        Client->SpecialBoxes[Box].RewardDuration = (UInt32)strtoul(PQgetvalue(Result, Row, 8), NULL, 10);
    }
    PQclear(Result);
    Result = PQexecParams(SpecialBoxConnection, "SELECT points FROM character_special_box_points WHERE character_id = $1::int",
        1, NULL, Params, NULL, NULL, 0);
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) Client->SpecialBoxPoints = atoi(PQgetvalue(Result, 0, 0));
    PQclear(Result);
    Client->SpecialBoxLoaded = true;
    for (Int32 Box = 0; Box < SPECIAL_BOX_COUNT; Box++) {
        // Caixa travada: nunca fica pronta (nao grava nada)
        if (!SpecialBoxEnabled(Box)) { SpecialBoxRestart(Client, Box); continue; }
        // Primeira vez (ou caixa liberada depois, ou vinda travada): sorteia o tempo e grava
        if (!Found[Box] || Client->SpecialBoxes[Box].Total <= 0 || Client->SpecialBoxes[Box].Total >= SPECIAL_BOX_LOCKED_SECONDS) {
            SpecialBoxRestart(Client, Box);
            SpecialBoxSave(Client, Box);
            continue;
        }
        // TimerPercent reduzido depois: rodada sorteada com o tempo antigo encolhe na mesma proporcao (maior tempo oficial = 5400 s)
        Int64 Percent = (Int64)ServerOptionsGet()->SpecialBoxTimerPercent;
        Int64 Longest = 5400 * (Percent < 1 || Percent > 100 ? 100 : Percent) / 100;
        if (Client->SpecialBoxes[Box].Total > Longest) {
            Client->SpecialBoxes[Box].Elapsed = Client->SpecialBoxes[Box].Elapsed * Longest / Client->SpecialBoxes[Box].Total;
            Client->SpecialBoxes[Box].Total = Longest;
            SpecialBoxSave(Client, Box);
        }
    }
    return true;
#else
    return false;
#endif
}

Bool SpecialBoxSave(ClientContextRef Client, Int32 Box) {
    if (!Client || !Client->SpecialBoxLoaded || Box < 0 || Box > SPECIAL_BOX_SPECIAL_SLOT) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!SpecialBoxConnectionReady()) return false;
    char Id[16], Index[8], Received[16], Reset[16], Elapsed[24], Total[24], Rolled[4], Item[24], Options[24], Duration[16];
    snprintf(Id, sizeof(Id), "%d", Client->CharacterDatabaseID);
    snprintf(Index, sizeof(Index), "%d", Box);
    snprintf(Received, sizeof(Received), "%d", Client->SpecialBoxes[Box].ReceivedCount);
    snprintf(Reset, sizeof(Reset), "%d", Client->SpecialBoxes[Box].ResetCount);
    snprintf(Elapsed, sizeof(Elapsed), "%lld", (long long)SpecialBoxElapsed(Client, Box));
    snprintf(Total, sizeof(Total), "%lld", (long long)Client->SpecialBoxes[Box].Total);
    snprintf(Rolled, sizeof(Rolled), "%d", Client->SpecialBoxes[Box].Rolled ? 1 : 0);
    snprintf(Item, sizeof(Item), "%llu", (unsigned long long)Client->SpecialBoxes[Box].RewardItem);
    snprintf(Options, sizeof(Options), "%llu", (unsigned long long)Client->SpecialBoxes[Box].RewardOptions);
    snprintf(Duration, sizeof(Duration), "%u", Client->SpecialBoxes[Box].RewardDuration);
    const char* Params[10] = { Id, Index, Received, Reset, Elapsed, Total, Rolled, Item, Options, Duration };
    PGresult* Result = PQexecParams(SpecialBoxConnection,
        "INSERT INTO character_special_box (character_id, box_index, received_count, reset_count, elapsed_seconds, total_seconds, "
        "rolled, reward_item, reward_options, reward_duration) VALUES ($1::int, $2::smallint, $3::int, $4::int, $5::bigint, $6::bigint, "
        "$7::int <> 0, $8::bigint, $9::bigint, $10::bigint) ON CONFLICT (character_id, box_index) DO UPDATE SET "
        "received_count = EXCLUDED.received_count, reset_count = EXCLUDED.reset_count, elapsed_seconds = EXCLUDED.elapsed_seconds, "
        "total_seconds = EXCLUDED.total_seconds, rolled = EXCLUDED.rolled, reward_item = EXCLUDED.reward_item, "
        "reward_options = EXCLUDED.reward_options, reward_duration = EXCLUDED.reward_duration",
        10, NULL, Params, NULL, NULL, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    if (!Ok) LogMessageFormat(LOG_LEVEL_ERROR, "Special box save failed: character=%d box=%d", Client->CharacterDatabaseID, Box);
    PQclear(Result);
    return Ok;
#else
    return false;
#endif
}

Bool SpecialBoxSavePoints(ClientContextRef Client) {
    if (!Client || !Client->SpecialBoxLoaded) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!SpecialBoxConnectionReady()) return false;
    char Id[16], Points[16];
    snprintf(Id, sizeof(Id), "%d", Client->CharacterDatabaseID);
    snprintf(Points, sizeof(Points), "%d", Client->SpecialBoxPoints);
    const char* Params[2] = { Id, Points };
    PGresult* Result = PQexecParams(SpecialBoxConnection,
        "INSERT INTO character_special_box_points (character_id, points) VALUES ($1::int, $2::int) "
        "ON CONFLICT (character_id) DO UPDATE SET points = EXCLUDED.points",
        2, NULL, Params, NULL, NULL, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    PQclear(Result);
    return Ok;
#else
    return false;
#endif
}

Void SpecialBoxSaveAll(ClientContextRef Client) {
    if (!Client || !Client->SpecialBoxLoaded) return;
    for (Int32 Box = 0; Box < SPECIAL_BOX_COUNT; Box++) if (SpecialBoxEnabled(Box)) SpecialBoxSave(Client, Box);
    Client->SpecialBoxLoaded = false;
}

UInt32 SpecialBoxWriteInitialize(ClientContextRef Client, UInt8 *Frame, UInt32 Length, UInt32 Capacity) {
    UInt32 Bytes = SPECIAL_BOX_COUNT * SPECIAL_BOX_RECORD_SIZE;
    if (!Client || !Frame || Length > Capacity || Bytes > Capacity - Length || Length + Bytes > 65535) return Length;
    if (!SpecialBoxLoad(Client)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Special box state unavailable for character %d", Client->CharacterDatabaseID);
        return Length;
    }
    UInt16 Points = (UInt16)(Client->SpecialBoxPoints > SPECIAL_BOX_POINT_GOAL ? SPECIAL_BOX_POINT_GOAL : Client->SpecialBoxPoints);
    memcpy(Frame + 0x2259, &Points, 2);
    Frame[0x225b] = SPECIAL_BOX_COUNT;
    for (Int32 Box = 0; Box < SPECIAL_BOX_COUNT; Box++) {
        Bool Enabled = SpecialBoxEnabled(Box);
        Int16 ReceivedCount = Client->SpecialBoxes[Box].ReceivedCount >= 0
            ? (Int16)(Client->SpecialBoxes[Box].ReceivedCount % 20)
            : 0;
        SpecialBoxWriteRecord(Frame + Length + Box * SPECIAL_BOX_RECORD_SIZE, (UInt8)Box,
            ReceivedCount, (Int16)Client->SpecialBoxes[Box].ResetCount,
            (UInt64)SpecialBoxElapsed(Client, Box), (UInt64)Client->SpecialBoxes[Box].Total, Enabled ? 1 : 0);
    }
    ((PacketRef)Frame)->Length = (UInt16)(Length + Bytes);
    return Length + Bytes;
}

Void SpecialBoxSendPrices(SocketRef Socket, SocketConnectionRef Connection) {
    S2C_DATA_GIFTBOX_PRICE_LIST* Response = PacketInit(S2C_DATA_GIFTBOX_PRICE_LIST);
    Response->Command = S2C_GIFTBOX_PRICE_LIST;
    Response->Count = SPECIAL_BOX_COUNT;
    for (Int32 Box = 0; Box < SPECIAL_BOX_COUNT; Box++) {
        Int32 Header[2] = { Box, SPECIAL_BOX_PRICE_COUNT };
        PacketAppendMemoryCopy(Header, (Int32)sizeof(Header));
        PacketAppendMemoryCopy(kSpecialBoxPrices[Box], (Int32)sizeof(kSpecialBoxPrices[Box]));
    }
    SocketSend(Socket, Connection, Response);
}
