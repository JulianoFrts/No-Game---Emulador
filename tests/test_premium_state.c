#define CABAL_DATABASE_POSTGRESQL
#include "../WorldSvr/PremiumServiceState.c"
#include <assert.h>

struct pg_conn { ConnStatusType status; };
struct pg_result { ExecStatusType status; int rows; int fields; int null_column; const char *values[5]; };

static struct pg_conn connection = { CONNECTION_OK };
static struct pg_result result;
static int connect_null, query_null, query_count, clear_count, finish_count;
static const ServerOptions options = { 0 };

const ServerOptions* ServerOptionsGet(void) { return &options; }
PGconn* PQconnectdbParams(const char* const* keys, const char* const* values, int expand) {
    (void)keys; (void)values; (void)expand;
    if (connect_null) return NULL;
    connection.status = CONNECTION_OK;
    return &connection;
}
ConnStatusType PQstatus(const PGconn* db) { return db->status; }
void PQfinish(PGconn* db) { assert(db == &connection); ++finish_count; }
PGresult* PQexecParams(PGconn* db, const char* sql, int count, const Oid* types,
                       const char* const* values, const int* lengths, const int* formats, int result_format) {
    (void)types; (void)lengths; (void)formats; (void)result_format;
    assert(db == &connection && count == 1 && !strcmp(values[0], "42"));
    assert(strstr(sql, "FROM services s") && strstr(sql, "premium_service_rules") && strstr(sql, "LIMIT 2"));
    ++query_count;
    return query_null ? NULL : &result;
}
ExecStatusType PQresultStatus(const PGresult* rows) { return rows->status; }
int PQntuples(const PGresult* rows) { return rows->rows; }
int PQnfields(const PGresult* rows) { return rows->fields; }
int PQgetisnull(const PGresult* rows, int row, int column) {
    (void)row;
    return rows->null_column == column;
}
char* PQgetvalue(const PGresult* rows, int row, int column) {
    (void)row;
    return (char*)rows->values[column];
}
void PQclear(PGresult* rows) { if (rows) ++clear_count; }

static void set_state(RTCharacterRef character) {
    character->PremiumServiceType = 88;
    character->PremiumExpiredAt = 999;
    character->PremiumExpPercent = 777;
    character->PremiumSkillExpPercent = 666;
    character->PremiumGPS = true;
}

static void assert_state_zero(RTCharacterRef character) {
    assert(character->PremiumServiceType == 0);
    assert(character->PremiumExpiredAt == 0);
    assert(character->PremiumExpPercent == 0);
    assert(character->PremiumSkillExpPercent == 0);
    assert(!character->PremiumGPS);
}

static void prepare_result(void) {
    result.status = PGRES_TUPLES_OK;
    result.rows = 1;
    result.fields = 5;
    result.null_column = -1;
    result.values[0] = "6";
    result.values[1] = "1793812729";
    result.values[2] = "500";
    result.values[3] = "250";
    result.values[4] = "1";
    query_null = 0;
}

static Bool load(ClientContextRef client, RTCharacterRef character) {
    set_state(character);
    Bool ok = PremiumServiceLoad(client, character);
    return ok;
}

int main(void) {
    struct _ClientContext client = { 0 };
    struct _RTCharacter character = { 0 };
    client.Account.AccountID = 42;

    /* A failed initial DB connection clears stale state and remains retryable. */
    connect_null = 1;
    assert(!load(&client, &character));
    assert_state_zero(&character);
    connect_null = 0;

    /* Valid row restores all persisted service fields exactly. */
    prepare_result();
    assert(load(&client, &character));
    assert(character.PremiumServiceType == 6);
    assert(character.PremiumExpiredAt == 1793812729);
    assert(character.PremiumExpPercent == 500);
    assert(character.PremiumSkillExpPercent == 250);
    assert(character.PremiumGPS);

    /* Empty result is a successful load and removes any earlier active state. */
    result.rows = 0;
    assert(load(&client, &character));
    assert_state_zero(&character);

    /* SQL execution errors and null results do not leave stale or partial data. */
    prepare_result(); result.status = PGRES_FATAL_ERROR;
    assert(!load(&client, &character)); assert_state_zero(&character);
    prepare_result(); query_null = 1;
    assert(!load(&client, &character)); assert_state_zero(&character);

    /* Null columns, malformed values, negatives, overflow, and duplicate rows reject. */
    prepare_result(); result.null_column = 3;
    assert(!load(&client, &character)); assert_state_zero(&character);
    prepare_result(); result.values[0] = "-6";
    assert(!load(&client, &character)); assert_state_zero(&character);
    prepare_result(); result.values[1] = "9223372036854775808";
    assert(!load(&client, &character)); assert_state_zero(&character);
    prepare_result(); result.values[0] = "4294967296";
    assert(!load(&client, &character)); assert_state_zero(&character);
    prepare_result(); result.values[2] = "100001";
    assert(!load(&client, &character)); assert_state_zero(&character);
    prepare_result(); result.values[2] = "500x";
    assert(!load(&client, &character)); assert_state_zero(&character);
    prepare_result(); result.rows = 2;
    assert(!load(&client, &character)); assert_state_zero(&character);

    /* Null character is safe; invalid request arguments do not mutate a character. */
    set_state(&character);
    assert(!PremiumServiceLoad(&client, NULL));
    assert(character.PremiumServiceType == 88 && character.PremiumExpiredAt == 999 &&
        character.PremiumExpPercent == 777 && character.PremiumSkillExpPercent == 666 && character.PremiumGPS);
    client.Account.AccountID = 0;
    assert(!PremiumServiceLoad(&client, &character));
    assert(character.PremiumServiceType == 88 && character.PremiumExpiredAt == 999 &&
        character.PremiumExpPercent == 777 && character.PremiumSkillExpPercent == 666 && character.PremiumGPS);
    assert(!PremiumServiceLoad(NULL, &character));
    assert(character.PremiumServiceType == 88 && query_count > 0 && clear_count > 0);
    return 0;
}
