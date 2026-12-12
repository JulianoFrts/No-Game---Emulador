/* The MariaDB driver is tested even when CoreLib is built for PostgreSQL */
#undef CABAL_DATABASE_POSTGRESQL
#include "../CoreLib/Database.c"

/* mysql_stmt_* are replaced with --wrap; no database server is used. */
enum { BLOB_LENGTH = 15364 };
static UInt8 blob[BLOB_LENGTH];
static int fetch_calls, bind_calls, truncate_int;

int __wrap_mysql_stmt_fetch(MYSQL_STMT *stmt) {
    (void)stmt;
    if (fetch_calls++ > 0) return MYSQL_NO_DATA;
    return MYSQL_DATA_TRUNCATED;
}

int __wrap_mysql_stmt_fetch_column(MYSQL_STMT *stmt, MYSQL_BIND *bind, unsigned int column, unsigned long offset) {
    (void)stmt; (void)column; (void)offset;
    assert(bind->buffer_length >= BLOB_LENGTH);
    memcpy(bind->buffer, blob, BLOB_LENGTH);
    *bind->length = BLOB_LENGTH;
    return 0;
}

my_bool __wrap_mysql_stmt_bind_result(MYSQL_STMT *stmt, MYSQL_BIND *bind) {
    (void)stmt; (void)bind;
    bind_calls++;
    return 0;
}

const char *__wrap_mysql_error(MYSQL *mysql) {
    (void)mysql;
    return "";
}

static void setup(struct _Statement *statement, struct _Database *database, MYSQL_BIND *results, struct _Buffer *values) {
    memset(statement, 0, sizeof(*statement));
    memset(results, 0, sizeof(MYSQL_BIND) * 2);
    memset(values, 0, sizeof(struct _Buffer) * 2);
    statement->Database = database;
    statement->ResultCount = 2;
    statement->Results = results;
    statement->ResultValues = values;

    /* Column 0: BLOB with the initial fixed buffer, as DatabaseCreateStatement prepares it */
    values[0].Buffered = true;
    values[0].Value.Buffer = malloc(DATABASE_RESULT_BUFFER_SIZE);
    memcpy(values[0].Value.Buffer, blob, DATABASE_RESULT_BUFFER_SIZE);
    values[0].Length = BLOB_LENGTH;
    results[0].buffer = values[0].Value.Buffer;
    results[0].buffer_length = DATABASE_RESULT_BUFFER_SIZE;
    results[0].length = &values[0].Length;

    /* Column 1: fixed size integer */
    values[1].Length = truncate_int ? 16 : sizeof(Int32);
    results[1].buffer = &values[1].Value;
    results[1].buffer_length = sizeof(values[1].Value);
    results[1].length = &values[1].Length;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    for (int i = 0; i < BLOB_LENGTH; ++i) blob[i] = (UInt8)(i * 31 + 7);

    struct _Database database = {0};
    struct _Statement statement;
    MYSQL_BIND results[2];
    struct _Buffer values[2];

    if (strcmp(argv[1], "blob") == 0) {
        setup(&statement, &database, results, values);
        assert(StatementFetchResult(&statement));
        assert(bind_calls == 1);
        assert(results[0].buffer_length == BLOB_LENGTH);

        static UInt8 out[BLOB_LENGTH + 16];
        memset(out, 0xCC, sizeof(out));
        Int32 length = 0;
        StatementReadResultBinary(&statement, 0, BLOB_LENGTH, out, &length);
        assert(length == BLOB_LENGTH);
        assert(memcmp(out, blob, BLOB_LENGTH) == 0);
        assert(out[BLOB_LENGTH] == 0xCC);

        /* A shorter destination is never overrun */
        memset(out, 0xCC, sizeof(out));
        StatementReadResultBinary(&statement, 0, 1414, out, &length);
        assert(length == 1414 && memcmp(out, blob, 1414) == 0 && out[1414] == 0xCC);

        assert(!StatementFetchResult(&statement));
    } else {
        truncate_int = 1;
        setup(&statement, &database, results, values);
        values[0].Length = 10;
        assert(!StatementFetchResult(&statement));
    }

    free(values[0].Value.Buffer);
    return 0;
}
