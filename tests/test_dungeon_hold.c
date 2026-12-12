#ifndef CABAL_DATABASE_POSTGRESQL
#define CABAL_DATABASE_POSTGRESQL
#endif
#include "../WorldSvr/DungeonHold.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct pg_conn { ConnStatusType status; };
struct pg_result {
    ExecStatusType status;
    int rows;
    int fields;
    const char* values[4];
    char cmd_tuples[16];
};

static struct pg_conn mock_conn = { CONNECTION_OK };
static struct pg_result mock_result;

static int query_count = 0;
static int update_count = 0;
static int insert_count = 0;
static int select_count = 0;
static int last_param_count = 0;
static char last_sql[512];
static char last_values[4][64];
static char last_update_sql[512];
static char last_update_values[4][64];
static char last_insert_sql[512];
static char last_insert_values[4][64];

static const char* select_values[4] = { NULL, NULL, NULL, NULL };
static int select_rows = 0;
static ExecStatusType select_status = PGRES_TUPLES_OK;
static ExecStatusType write_status = PGRES_COMMAND_OK;
static const char* write_cmd_tuples = "1";

PGconn* PQconnectdbParams(const char* const* keys, const char* const* values, int expand) {
    (void)keys; (void)values; (void)expand;
    mock_conn.status = CONNECTION_OK;
    return &mock_conn;
}

ConnStatusType PQstatus(const PGconn* db) {
    return db ? db->status : CONNECTION_BAD;
}

void PQfinish(PGconn* db) {
    (void)db;
}

PGresult* PQexecParams(
    PGconn* db,
    const char* sql,
    int nParams,
    const Oid* paramTypes,
    const char* const* paramValues,
    const int* paramLengths,
    const int* paramFormats,
    int resultFormat
) {
    (void)paramTypes; (void)paramLengths; (void)paramFormats; (void)resultFormat;
    assert(db == &mock_conn);
    assert(sql != NULL);
    query_count++;
    last_param_count = nParams;
    snprintf(last_sql, sizeof(last_sql), "%s", sql);
    memset(last_values, 0, sizeof(last_values));
    for (int i = 0; i < nParams && i < 4; i++) {
        snprintf(last_values[i], sizeof(last_values[i]), "%s", paramValues[i] ? paramValues[i] : "");
    }

    memset(&mock_result, 0, sizeof(mock_result));
    if (strncmp(sql, "SELECT", 6) == 0) {
        select_count++;
        mock_result.status = select_status;
        mock_result.rows = select_rows;
        mock_result.fields = 3;
        for (int i = 0; i < 4; i++) mock_result.values[i] = select_values[i];
    } else if (strncmp(sql, "UPDATE", 6) == 0) {
        update_count++;
        snprintf(last_update_sql, sizeof(last_update_sql), "%s", sql);
        memcpy(last_update_values, last_values, sizeof(last_update_values));
        mock_result.status = write_status;
        snprintf(mock_result.cmd_tuples, sizeof(mock_result.cmd_tuples), "%s", write_cmd_tuples);
    } else if (strncmp(sql, "INSERT", 6) == 0) {
        insert_count++;
        snprintf(last_insert_sql, sizeof(last_insert_sql), "%s", sql);
        memcpy(last_insert_values, last_values, sizeof(last_insert_values));
        mock_result.status = write_status;
        snprintf(mock_result.cmd_tuples, sizeof(mock_result.cmd_tuples), "%s", write_cmd_tuples);
    } else {
        mock_result.status = write_status;
    }
    return &mock_result;
}

ExecStatusType PQresultStatus(const PGresult* res) {
    return res ? res->status : PGRES_FATAL_ERROR;
}

int PQntuples(const PGresult* res) {
    return res ? res->rows : 0;
}

char* PQgetvalue(const PGresult* res, int row, int col) {
    (void)row;
    assert(res && col >= 0 && col < 4);
    return (char*)res->values[col];
}

char* PQcmdTuples(PGresult* res) {
    return res ? res->cmd_tuples : (char*)"";
}

void PQclear(PGresult* res) {
    (void)res;
}

static void reset_mock_counters(void) {
    query_count = 0;
    update_count = 0;
    insert_count = 0;
    select_count = 0;
    last_param_count = 0;
    memset(last_sql, 0, sizeof(last_sql));
    memset(last_values, 0, sizeof(last_values));
    memset(last_update_sql, 0, sizeof(last_update_sql));
    memset(last_update_values, 0, sizeof(last_update_values));
    memset(last_insert_sql, 0, sizeof(last_insert_sql));
    memset(last_insert_values, 0, sizeof(last_insert_values));
    select_status = PGRES_TUPLES_OK;
    write_status = PGRES_COMMAND_OK;
    write_cmd_tuples = "1";
    select_rows = 0;
    memset(select_values, 0, sizeof(select_values));
}

static Void IgnoreEvent(RTRuntimeRef Runtime, RTEventRef Event, Void* UserData) {
    (void)Runtime; (void)Event; (void)UserData;
}

int main(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(IgnoreEvent, NULL);
    assert(Runtime != NULL);

    struct _Config Config;
    memset(&Config, 0, sizeof(Config));
    Config.WorldSvr.WorldID = 5;

    struct _ServerContext Server;
    memset(&Server, 0, sizeof(Server));
    Server.Config = &Config;
    Server.Runtime = Runtime;

    struct _ClientContext Client;
    memset(&Client, 0, sizeof(Client));
    Client.CharacterDatabaseID = 1;

    RTCharacterRef Character = RTRuntimeCreateCharacter(Runtime);
    assert(Character != NULL);
    Character->DungeonHoldKey = 1;
    Character->Info.Position.WorldID = 157;
    Character->Movement.PositionCurrent.X = 42;
    Character->Movement.PositionCurrent.Y = 84;

    RTWorldRef World = &Runtime->Dungeons[0];
    Runtime->DungeonInstanceCount = 1;
    memset(World, 0, sizeof(*World));
    World->Type = RUNTIME_WORLD_TYPE_DUNGEON;
    World->WorldIndex = 157;
    World->DungeonID = 4369;
    World->Active = true;
    World->Closed = false;
    World->CharacterCount = 1;
    World->Characters[0] = Character->ID;
    World->DungeonDeadline = GetMonotonicMilliseconds() + 1200000;

    /* 1. Normal solo exit: creates hold in RAM and inserts positive expiry seconds */
    reset_mock_counters();
    assert(DungeonHoldOnExit(&Server, &Client, Character) == true);
    assert(World->HoldKey == 1);
    assert(insert_count == 1);
    assert(strstr(last_insert_sql, "INSERT INTO dungeon_instance_hold") != NULL);
    assert(strcmp(last_insert_values[0], "1") == 0);
    assert(strcmp(last_insert_values[1], "5") == 0);
    assert(strcmp(last_insert_values[2], "4369") == 0);
    assert(atoi(last_insert_values[3]) > 0);

    /* 2. Shutdown exit: SERVER_FLAGS_SHUTTING_DOWN prevents RAM hold and writes expired (-1s) preserving dungeon_id */
    reset_mock_counters();
    World->HoldKey = 0;
    World->HoldUntil = 0;
    World->DungeonPaused = false;
    World->DungeonPausedAt = 0;
    Server.Flags |= SERVER_FLAGS_SHUTTING_DOWN;
    assert(DungeonHoldOnExit(&Server, &Client, Character) == false);
    assert(World->HoldKey == 0);
    assert(insert_count == 1);
    assert(strstr(last_insert_sql, "INSERT INTO dungeon_instance_hold") != NULL);
    assert(strcmp(last_insert_values[0], "1") == 0);
    assert(strcmp(last_insert_values[1], "5") == 0);
    assert(strcmp(last_insert_values[2], "4369") == 0);
    assert(strcmp(last_insert_values[3], "-1") == 0);
    Server.Flags &= ~SERVER_FLAGS_SHUTTING_DOWN;

    /* 3. Channel expiration on startup/shutdown: expires active holds matching local WorldID */
    reset_mock_counters();
    DungeonHoldExpireChannel(&Server);
    assert(update_count == 1);
    assert(strstr(last_update_sql, "UPDATE dungeon_instance_hold") != NULL);
    assert(strstr(last_update_sql, "expires_at = now() - interval '1 second'") != NULL);
    assert(strstr(last_update_sql, "WHERE channel = $1::smallint AND expires_at > now()") != NULL);
    assert(strcmp(last_update_values[0], "5") == 0);

    /* 4. Same-channel notice WITHOUT RAM instance: suppressed, PartyInfoData zeroed, DB row expired */
    reset_mock_counters();
    World->Active = false;
    World->HoldKey = 0;
    World->HoldUntil = 0;
    World->CharacterCount = 0;
    select_rows = 1;
    select_values[0] = "5";
    select_values[1] = "4369";
    select_values[2] = "1795367188";
    UInt8 PartyInfoData[782];
    memset(PartyInfoData, 0, sizeof(PartyInfoData));
    assert(DungeonHoldWriteNotice(&Server, Character, 1, PartyInfoData, sizeof(PartyInfoData)) == false);
    for (size_t i = 0; i < sizeof(PartyInfoData); i++) assert(PartyInfoData[i] == 0);
    assert(update_count == 1);
    assert(strstr(last_update_sql, "WHERE character_id = $1::int AND expires_at > now()") != NULL);
    assert(strcmp(last_update_values[0], "1") == 0);

    /* 5. Same-channel notice WITH active RAM instance: preserved and fills S2C 2056 offsets */
    reset_mock_counters();
    select_rows = 1;
    select_values[0] = "5";
    select_values[1] = "4369";
    select_values[2] = "1795367188";
    World->Active = true;
    World->Closed = false;
    World->DungeonID = 4369;
    World->CharacterCount = 0;
    World->HoldKey = 1;
    World->HoldUntil = GetMonotonicMilliseconds() + 600000;
    memset(PartyInfoData, 0, sizeof(PartyInfoData));
    assert(DungeonHoldWriteNotice(&Server, Character, 1, PartyInfoData, sizeof(PartyInfoData)) == true);
    assert(update_count == 0);
    UInt32 NoticeDungeon = 0;
    UInt64 NoticeExpires = 0;
    memcpy(&NoticeDungeon, PartyInfoData + DUNGEON_HOLD_NOTICE_DUNGEON, 4);
    memcpy(&NoticeExpires, PartyInfoData + DUNGEON_HOLD_NOTICE_EXPIRES, 8);
    assert(PartyInfoData[DUNGEON_HOLD_NOTICE_CHANNEL] == 5);
    assert(NoticeDungeon == 4369);
    assert(NoticeExpires == 1795367188ULL);

    /* 6. Cross-channel notice (DB channel=5 while local WorldID=1, no RAM instance locally): preserved */
    reset_mock_counters();
    Config.WorldSvr.WorldID = 1;
    World->Active = false;
    World->HoldKey = 0;
    select_rows = 1;
    select_values[0] = "5";
    select_values[1] = "4369";
    select_values[2] = "1795367188";
    memset(PartyInfoData, 0, sizeof(PartyInfoData));
    assert(DungeonHoldWriteNotice(&Server, Character, 1, PartyInfoData, sizeof(PartyInfoData)) == true);
    assert(update_count == 0);
    memcpy(&NoticeDungeon, PartyInfoData + DUNGEON_HOLD_NOTICE_DUNGEON, 4);
    memcpy(&NoticeExpires, PartyInfoData + DUNGEON_HOLD_NOTICE_EXPIRES, 8);
    assert(PartyInfoData[DUNGEON_HOLD_NOTICE_CHANNEL] == 5);
    assert(NoticeDungeon == 4369);
    assert(NoticeExpires == 1795367188ULL);

    /* 7. DungeonHoldLastDungeon preserves last dungeon_id for clean exit placement */
    reset_mock_counters();
    select_rows = 1;
    select_values[0] = "4369";
    assert(DungeonHoldLastDungeon(1) == 4369);
    assert(select_count == 1);
    assert(strcmp(last_values[0], "1") == 0);

    printf("dungeon hold ok\n");
    return 0;
}
