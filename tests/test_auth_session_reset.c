#include "AuthSvr/AuthDB.h"
#include "CoreLib/Database.h"
#include <assert.h>

struct MockStatement {
    CString Query;
    Int64 AffectedRows;
};

static struct MockStatement Statements[AUTHDB_STATEMENT_COUNT];
static StatementRef LastExecuted;
static Bool ExecuteResult = true;

StatementRef __wrap_DatabaseCreateStatement(DatabaseRef Database, CString Query) {
    static Int32 NextStatement;
    (void)Database;
    assert(NextStatement < AUTHDB_STATEMENT_COUNT);
    Statements[NextStatement].Query = Query;
    return (StatementRef)&Statements[NextStatement++];
}

Bool __wrap_StatementExecute(StatementRef Statement) {
    LastExecuted = Statement;
    return ExecuteResult;
}

Int64 __wrap_StatementGetAffectedRowCount(StatementRef Statement) {
    return ((struct MockStatement*)Statement)->AffectedRows;
}

int main(void) {
    AuthDBPrepareStatements(NULL);
    assert(AuthDBReleaseAllSessions(NULL));
    assert(LastExecuted != NULL);
    assert(strcmp(((struct MockStatement*)LastExecuted)->Query,
        "UPDATE `sessions` SET `online` = FALSE WHERE `online` = TRUE;") == 0);

    ExecuteResult = false;
    assert(!AuthDBReleaseAllSessions(NULL));
    puts("Auth startup session reset statement and database failure handling: PASS");
    return 0;
}
