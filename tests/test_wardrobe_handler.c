#define CABAL_DATABASE_POSTGRESQL

#include "../WorldSvr/OnWardrobe.c"
#include <assert.h>

/* The real handler is compiled into this test. Only its external I/O is mocked. */
struct pg_conn { ConnStatusType status; };
struct pg_result {
    ExecStatusType status;
    int rows;
    int empty_catalog;
};

enum MockQueryMode { MOCK_QUERY_ERROR, MOCK_EMPTY_CATALOG, MOCK_TWO_ITEMS, MOCK_TOO_MANY };
static struct pg_conn MockConnection;
static struct pg_result MockResult;
static enum MockQueryMode QueryMode;
static ConnStatusType ConnectStatus = CONNECTION_OK;
static unsigned ConnectCalls, FinishCalls, QueryCalls, ClearCalls;
static unsigned Sends, Errors;
static unsigned char SentPacket[18 + 16 * 2];
static size_t SentLength;

static void ResetIO(void) {
    Sends = Errors = 0;
    SentLength = 0;
    memset(SentPacket, 0, sizeof(SentPacket));
}

const ServerOptions* ServerOptionsGet(void) {
    static ServerOptions Options;
    return &Options;
}

PGconn* PQconnectdbParams(const char* const* Keywords, const char* const* Values, int ExpandDBName) {
    (void)Keywords; (void)Values; (void)ExpandDBName;
    ConnectCalls++;
    MockConnection.status = ConnectStatus;
    return &MockConnection;
}

ConnStatusType PQstatus(const PGconn* Connection) {
    return Connection->status;
}

void PQfinish(PGconn* Connection) {
    (void)Connection;
    FinishCalls++;
}

PGresult* PQexecParams(PGconn* Connection, const char* Command, int NParams,
                       const Oid* ParamTypes, const char* const* ParamValues,
                       const int* ParamLengths, const int* ParamFormats, int ResultFormat) {
    (void)Connection; (void)Command; (void)NParams; (void)ParamTypes;
    (void)ParamValues; (void)ParamLengths; (void)ParamFormats; (void)ResultFormat;
    QueryCalls++;
    MockResult.status = QueryMode == MOCK_QUERY_ERROR ? PGRES_FATAL_ERROR : PGRES_TUPLES_OK;
    MockResult.empty_catalog = QueryMode == MOCK_EMPTY_CATALOG;
    MockResult.rows = QueryMode == MOCK_EMPTY_CATALOG ? 1 :
                      QueryMode == MOCK_TWO_ITEMS ? 2 :
                      QueryMode == MOCK_TOO_MANY ? 4095 : 0;
    return &MockResult;
}

ExecStatusType PQresultStatus(const PGresult* Result) { return Result->status; }
int PQntuples(const PGresult* Result) { return Result->rows; }
int PQgetisnull(const PGresult* Result, int Row, int Column) {
    return Result->empty_catalog && Row == 0 && Column == 0;
}
char* PQgetvalue(const PGresult* Result, int Row, int Column) {
    static char Value[32];
    if (Column == 2) return "123";
    if (Column == 0) snprintf(Value, sizeof(Value), "%u", 101U + (unsigned)Row);
    else snprintf(Value, sizeof(Value), "%u", Row == 0 ? 10U : 20U);
    return Value;
}
void PQclear(PGresult* Result) { (void)Result; ClearCalls++; }

Void LogMessage(Int32 Level, CString Message) {
    (void)Level; (void)Message;
    Errors++;
}

Void SocketSend(SocketRef Socket, SocketConnectionRef Connection, Void* Packet) {
    (void)Socket; (void)Connection;
    PacketRef Header = Packet;
    SentLength = Header->Length;
    assert(SentLength <= sizeof(SentPacket));
    memcpy(SentPacket, Packet, SentLength);
    Sends++;
}

static UInt32 ReadU32(size_t Offset) {
    UInt32 Value;
    memcpy(&Value, SentPacket + Offset, sizeof(Value));
    return Value;
}

static void InvokeList(ClientContextRef Client, C2S_DATA_COSTUME_WAREHOUSE_LIST* Packet) {
    static struct _RTCharacter Character;
    PROC_COSTUME_WAREHOUSE_LIST(NULL, NULL, Client, NULL, NULL, &Character, Packet);
}

int main(void) {
    struct _ClientContext Client = {0};
    C2S_DATA_COSTUME_WAREHOUSE_LIST Request = {0};
    Client.Account.AccountID = 2100000001;
    Request.Signature.Length = sizeof(Request);

    /* Invalid framing must return before trying to connect or querying. */
    ResetIO();
    Request.Signature.Length--;
    InvokeList(&Client, &Request);
    assert(Sends == 0 && ConnectCalls == 0 && QueryCalls == 0);
    Request.Signature.Length = sizeof(Request);

    /* An unavailable database connection produces no packet. */
    ResetIO();
    ConnectStatus = CONNECTION_BAD;
    InvokeList(&Client, &Request);
    assert(Sends == 0 && ConnectCalls == 1 && QueryCalls == 0);

    /* Query failure logs and returns without sending. Reconnect follows bad status. */
    ResetIO();
    ConnectStatus = CONNECTION_OK;
    QueryMode = MOCK_QUERY_ERROR;
    InvokeList(&Client, &Request);
    assert(FinishCalls == 1 && ConnectCalls == 2 && QueryCalls == 1);
    assert(Sends == 0 && Errors == 1 && ClearCalls == 1);

    /* A LEFT JOIN's synthetic null catalog row still carries the wallet balance. */
    ResetIO();
    QueryMode = MOCK_EMPTY_CATALOG;
    InvokeList(&Client, &Request);
    assert(Sends == 1 && SentLength == 18);
    assert(ReadU32(6) == 1 && ReadU32(10) == 123 && ReadU32(14) == 0);

    /* Two catalog rows preserve the 35x mileage price and diamonds price. */
    ResetIO();
    QueryMode = MOCK_TWO_ITEMS;
    InvokeList(&Client, &Request);
    assert(Sends == 1 && SentLength == 50);
    assert(ReadU32(14) == 2);
    assert(ReadU32(18) == 101 && ReadU32(22) == 350 && ReadU32(26) == 10);
    assert(ReadU32(34) == 102 && ReadU32(38) == 700 && ReadU32(42) == 20);

    /* LIMIT 4095 is the sentinel that detects a catalog larger than the wire cap. */
    ResetIO();
    QueryMode = MOCK_TOO_MANY;
    InvokeList(&Client, &Request);
    assert(QueryCalls == 4 && ClearCalls == 4 && Sends == 0);

    return 0;
}
