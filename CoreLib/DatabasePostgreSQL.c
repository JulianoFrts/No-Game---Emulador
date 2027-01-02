#ifdef CABAL_DATABASE_POSTGRESQL

#include <stdarg.h>
#include <libpq-fe.h>

#include "Diagnostic.h"
#include "Database.h"

#define DATABASE_STATEMENT_BUCKET_SIZE	64
#define DATABASE_QUERY_BUFFER_SIZE		4096

/* PostgreSQL type oids used by the read functions, see pg_type.dat */
#define DATABASE_OID_BOOL		16
#define DATABASE_OID_BYTEA		17
#define DATABASE_OID_INT8		20
#define DATABASE_OID_INT2		21
#define DATABASE_OID_INT4		23

struct _Database {
	PGconn* Connection;
	struct _StatementBucket* FirstBucket;
	struct _StatementBucket* LastBucket;
	Int32 StatementCount;
	Int64 LastInsertID;
};

struct _Parameter {
	Bool Null;
	Bool Binary;
	Int32 Length;
	Int32 Capacity;
	Char* Buffer;
};

struct _Statement {
	DatabaseRef Database;
	Char Name[16];
	Int32 ParameterCount;
	struct _Parameter* Parameters;
	CString* ParameterValues;
	Int32* ParameterLengths;
	Int32* ParameterFormats;
	PGresult* Result;
	Int32 ResultRow;
	Int32 ResultCount;
};

struct _StatementBucket {
	Int32 Count;
	struct _Statement Statements[DATABASE_STATEMENT_BUCKET_SIZE];
	struct _StatementBucket* NextBucket;
};

static Void StatementClearResult(
	StatementRef Statement
) {
	if (Statement->Result) PQclear(Statement->Result);
	Statement->Result = NULL;
	Statement->ResultRow = -1;
	Statement->ResultCount = 0;
}

DatabaseRef DatabaseConnect(
	CString Host,
	CString Username,
	CString Password,
	CString Database,
	UInt16 Port
) {
	Char PortString[8] = { 0 };
	snprintf(PortString, sizeof(PortString), "%u", (UInt32)Port);

	const char* Keywords[] = { "host", "user", "password", "dbname", "port", "client_encoding", NULL };
	const char* Values[] = { Host, Username, Password, Database, PortString, "UTF8", NULL };

	PGconn* Connection = PQconnectdbParams(Keywords, Values, 0);
	if (!Connection || PQstatus(Connection) != CONNECTION_OK) {
		LogMessageFormat(
			LOG_LEVEL_ERROR,
			"Database connection failed: %s",
			Connection ? PQerrorMessage(Connection) : "out of memory"
		);
		if (Connection) PQfinish(Connection);
		return NULL;
	}

	DatabaseRef Result = (DatabaseRef)malloc(sizeof(struct _Database));
	assert(Result);
	Result->Connection = Connection;
	Result->FirstBucket = malloc(sizeof(struct _StatementBucket));
	assert(Result->FirstBucket);
	memset(Result->FirstBucket, 0, sizeof(struct _StatementBucket));
	Result->LastBucket = Result->FirstBucket;
	Result->StatementCount = 0;
	Result->LastInsertID = 0;
	return Result;
}

Void DatabaseDisconnect(
	DatabaseRef Database
) {
	struct _StatementBucket* Bucket = Database->FirstBucket;
	while (Bucket) {
		for (Int32 StatementIndex = 0; StatementIndex < Bucket->Count; StatementIndex++) {
			StatementRef Statement = &Bucket->Statements[StatementIndex];
			StatementClearResult(Statement);

			for (Int32 ParameterIndex = 0; ParameterIndex < Statement->ParameterCount; ParameterIndex++) {
				free(Statement->Parameters[ParameterIndex].Buffer);
			}

			free(Statement->Parameters);
			free(Statement->ParameterValues);
			free(Statement->ParameterLengths);
			free(Statement->ParameterFormats);
		}

		struct _StatementBucket* NextBucket = Bucket->NextBucket;
		free(Bucket);
		Bucket = NextBucket;
	}

	PQfinish(Database->Connection);
	free(Database);
}

static Bool DatabaseExecuteCommand(
	DatabaseRef Database,
	CString Command
) {
	PGresult* Result = PQexec(Database->Connection, Command);
	Bool Success = PQresultStatus(Result) == PGRES_COMMAND_OK;
	if (!Success) {
		LogMessageFormat(
			LOG_LEVEL_ERROR,
			"Database command %s failed: %s",
			Command,
			PQerrorMessage(Database->Connection)
		);
	}

	PQclear(Result);
	return Success;
}

Bool DatabaseBeginTransaction(
	DatabaseRef Database
) {
	return DatabaseExecuteCommand(Database, "BEGIN;");
}

Bool DatabaseCommitTransaction(
	DatabaseRef Database
) {
	return DatabaseExecuteCommand(Database, "COMMIT;");
}

Bool DatabaseRollbackTransaction(
	DatabaseRef Database
) {
	return DatabaseExecuteCommand(Database, "ROLLBACK;");
}

/* Statements are written for MySQL: `name` becomes "name" and ? becomes $1, $2, ... outside of string literals. */
Bool DatabaseTranslateQuery(
	CString Query,
	Char* Result,
	Int32 Length
) {
	Int32 Offset = 0;
	Int32 ParameterIndex = 0;
	Bool Literal = false;

	for (CString Cursor = Query; *Cursor; Cursor++) {
		Char Value = *Cursor;
		if (Value == '\'') Literal = !Literal;

		if (!Literal && Value == '`') {
			Value = '"';
		}
		else if (!Literal && Value == '?') {
			ParameterIndex += 1;
			Int32 Written = snprintf(&Result[Offset], Length - Offset, "$%d", ParameterIndex);
			if (Written < 0 || Written >= Length - Offset) return false;
			Offset += Written;
			continue;
		}

		if (Offset + 1 >= Length) return false;
		Result[Offset++] = Value;
	}

	Result[Offset] = '\0';
	return true;
}

StatementRef DatabaseCreateStatement(
	DatabaseRef Database,
	CString Query
) {
	if (Database->LastBucket->Count + 1 >= DATABASE_STATEMENT_BUCKET_SIZE) {
		Database->LastBucket->NextBucket = malloc(sizeof(struct _StatementBucket));
		assert(Database->LastBucket->NextBucket);
		memset(Database->LastBucket->NextBucket, 0, sizeof(struct _StatementBucket));
		Database->LastBucket = Database->LastBucket->NextBucket;
	}

	StatementRef Statement = &Database->LastBucket->Statements[Database->LastBucket->Count];
	memset(Statement, 0, sizeof(struct _Statement));
	Statement->Database = Database;
	Statement->ResultRow = -1;
	snprintf(Statement->Name, sizeof(Statement->Name), "s%d", Database->StatementCount);

	Char Buffer[DATABASE_QUERY_BUFFER_SIZE];
	if (!DatabaseTranslateQuery(Query, Buffer, sizeof(Buffer))) {
		LogMessageFormat(LOG_LEVEL_ERROR, "Database query too long: %s", Query);
		return NULL;
	}

	PGresult* Result = PQprepare(Database->Connection, Statement->Name, Buffer, 0, NULL);
	Bool Success = PQresultStatus(Result) == PGRES_COMMAND_OK;
	PQclear(Result);
	if (!Success) goto error;

	Result = PQdescribePrepared(Database->Connection, Statement->Name);
	Success = PQresultStatus(Result) == PGRES_COMMAND_OK;
	Statement->ParameterCount = Success ? PQnparams(Result) : 0;
	PQclear(Result);
	if (!Success) goto error;

	if (Statement->ParameterCount > 0) {
		Statement->Parameters = calloc(Statement->ParameterCount, sizeof(struct _Parameter));
		Statement->ParameterValues = calloc(Statement->ParameterCount, sizeof(CString));
		Statement->ParameterLengths = calloc(Statement->ParameterCount, sizeof(Int32));
		Statement->ParameterFormats = calloc(Statement->ParameterCount, sizeof(Int32));
		if (!Statement->Parameters || !Statement->ParameterValues || !Statement->ParameterLengths || !Statement->ParameterFormats) {
			FatalError("Memory allocation failed!");
		}

		for (Int32 Index = 0; Index < Statement->ParameterCount; Index++) {
			Statement->Parameters[Index].Null = true;
		}
	}

	Database->StatementCount += 1;
	Database->LastBucket->Count += 1;
	return Statement;

error:
	LogMessageFormat(
		LOG_LEVEL_ERROR,
		"Database create Statement failed: %s",
		PQerrorMessage(Database->Connection)
	);
	return NULL;
}

Int64 DatabaseGetLastInsertID(
	DatabaseRef Database
) {
	return Database->LastInsertID;
}

static Void StatementBindParameter(
	StatementRef Statement,
	Int32 Index,
	Bool Binary,
	const Void* Value,
	Int32 Length
) {
	assert(0 <= Index && Index < Statement->ParameterCount);

	struct _Parameter* Parameter = &Statement->Parameters[Index];
	if (Parameter->Capacity < Length + 1) {
		Char* Buffer = realloc(Parameter->Buffer, Length + 1);
		if (!Buffer) FatalError("Memory allocation failed!");

		Parameter->Buffer = Buffer;
		Parameter->Capacity = Length + 1;
	}

	memcpy(Parameter->Buffer, Value, Length);
	Parameter->Buffer[Length] = '\0';
	Parameter->Null = false;
	Parameter->Binary = Binary;
	Parameter->Length = Length;
}

static Void StatementBindParameterText(
	StatementRef Statement,
	Int32 Index,
	CString Format,
	...
) {
	Char Buffer[32];
	va_list Arguments;
	va_start(Arguments, Format);
	Int32 Length = vsnprintf(Buffer, sizeof(Buffer), Format, Arguments);
	va_end(Arguments);
	assert(0 <= Length && Length < (Int32)sizeof(Buffer));

	StatementBindParameter(Statement, Index, false, Buffer, Length);
}

Void StatementBindParameterBinary(
	StatementRef Statement,
	Int32 Index,
	Void* Value,
	Int32 Length
) {
	StatementBindParameter(Statement, Index, true, Value, Length);
}

Void StatementBindParameterBool(
	StatementRef Statement,
	Int32 Index,
	Bool Value
) {
	StatementBindParameterText(Statement, Index, "%s", Value ? "t" : "f");
}

Void StatementBindParameterString(
	StatementRef Statement,
	Int32 Index,
	CString Value
) {
	StatementBindParameter(Statement, Index, false, Value, (Int32)strlen(Value));
}

Void StatementBindParameterUInt8(
	StatementRef Statement,
	Int32 Index,
	UInt8 Value
) {
	StatementBindParameterText(Statement, Index, "%u", (UInt32)Value);
}

Void StatementBindParameterUInt16(
	StatementRef Statement,
	Int32 Index,
	UInt16 Value
) {
	StatementBindParameterText(Statement, Index, "%u", (UInt32)Value);
}

Void StatementBindParameterUInt32(
	StatementRef Statement,
	Int32 Index,
	UInt32 Value
) {
	StatementBindParameterText(Statement, Index, "%u", Value);
}

Void StatementBindParameterUInt64(
	StatementRef Statement,
	Int32 Index,
	UInt64 Value
) {
	StatementBindParameterText(Statement, Index, "%llu", (unsigned long long)Value);
}

Void StatementBindParameterInt8(
	StatementRef Statement,
	Int32 Index,
	Int8 Value
) {
	StatementBindParameterText(Statement, Index, "%d", (Int32)Value);
}

Void StatementBindParameterInt16(
	StatementRef Statement,
	Int32 Index,
	Int16 Value
) {
	StatementBindParameterText(Statement, Index, "%d", (Int32)Value);
}

Void StatementBindParameterInt32(
	StatementRef Statement,
	Int32 Index,
	Int32 Value
) {
	StatementBindParameterText(Statement, Index, "%d", Value);
}

Void StatementBindParameterInt64(
	StatementRef Statement,
	Int32 Index,
	Int64 Value
) {
	StatementBindParameterText(Statement, Index, "%lld", (long long)Value);
}

Void StatementBindParameterFloat32(
	StatementRef Statement,
	Int32 Index,
	Float32 Value
) {
	StatementBindParameterText(Statement, Index, "%.9g", (Float64)Value);
}

Void StatementBindParameterFloat64(
	StatementRef Statement,
	Int32 Index,
	Float64 Value
) {
	StatementBindParameterText(Statement, Index, "%.17g", Value);
}

Bool StatementExecute(
	StatementRef Statement
) {
	StatementClearResult(Statement);

	for (Int32 Index = 0; Index < Statement->ParameterCount; Index++) {
		struct _Parameter* Parameter = &Statement->Parameters[Index];
		Statement->ParameterValues[Index] = Parameter->Null ? NULL : Parameter->Buffer;
		Statement->ParameterLengths[Index] = Parameter->Length;
		Statement->ParameterFormats[Index] = Parameter->Binary ? 1 : 0;
	}

	// Results are requested in binary format, integers are converted in StatementReadResultInteger
	Statement->Result = PQexecPrepared(
		Statement->Database->Connection,
		Statement->Name,
		Statement->ParameterCount,
		(const char* const*)Statement->ParameterValues,
		Statement->ParameterLengths,
		Statement->ParameterFormats,
		1
	);

	ExecStatusType Status = PQresultStatus(Statement->Result);
	if (Status != PGRES_COMMAND_OK && Status != PGRES_TUPLES_OK) {
		LogMessageFormat(
			LOG_LEVEL_ERROR,
			"Database Statement execution failed: %s",
			PQerrorMessage(Statement->Database->Connection)
		);
		StatementClearResult(Statement);
		return false;
	}

	Statement->ResultCount = PQntuples(Statement->Result);

	// INSERT ... RETURNING "id" replaces mysql_insert_id
	if (strncmp(PQcmdStatus(Statement->Result), "INSERT", 6) == 0 &&
		Statement->ResultCount == 1 &&
		PQnfields(Statement->Result) == 1) {
		Statement->ResultRow = 0;
		StatementReadResultInt64(Statement, 0, &Statement->Database->LastInsertID);
		Statement->ResultRow = -1;
	}

	return true;
}

Bool StatementFetchResult(
	StatementRef Statement
) {
	if (!Statement->Result || Statement->ResultRow + 1 >= Statement->ResultCount) return false;

	Statement->ResultRow += 1;
	return true;
}

Void StatementFlushResults(
	StatementRef Statement
) {
	StatementClearResult(Statement);
}

Int64 StatementLastInsertID(
	StatementRef Statement
) {
	return Statement->Database->LastInsertID;
}

Int64 StatementGetAffectedRowCount(
	StatementRef Statement
) {
	if (!Statement->Result) return 0;

	CString Count = PQcmdTuples(Statement->Result);
	return (Count && *Count) ? strtoll(Count, NULL, 10) : 0;
}

static Bool StatementHasValue(
	StatementRef Statement,
	Int32 Index
) {
	assert(Statement->Result && 0 <= Statement->ResultRow && Statement->ResultRow < Statement->ResultCount);
	assert(0 <= Index && Index < PQnfields(Statement->Result));
	return !PQgetisnull(Statement->Result, Statement->ResultRow, Index);
}

Int32 StatementGetResultLength(
	StatementRef Statement,
	Int32 Index
) {
	if (!StatementHasValue(Statement, Index)) return 0;

	return PQgetlength(Statement->Result, Statement->ResultRow, Index);
}

static Int64 StatementReadResultInteger(
	StatementRef Statement,
	Int32 Index
) {
	if (!StatementHasValue(Statement, Index)) return 0;

	const UInt8* Value = (const UInt8*)PQgetvalue(Statement->Result, Statement->ResultRow, Index);
	Int32 Length = PQgetlength(Statement->Result, Statement->ResultRow, Index);

	switch (PQftype(Statement->Result, Index)) {
	case DATABASE_OID_BOOL:
	case DATABASE_OID_INT2:
	case DATABASE_OID_INT4:
	case DATABASE_OID_INT8: {
		// Binary integers are big endian and sign extended from their own width
		UInt64 Result = (Length > 0 && (Value[0] & 0x80) && PQftype(Statement->Result, Index) != DATABASE_OID_BOOL) ? UINT64_MAX : 0;
		for (Int32 Offset = 0; Offset < Length; Offset++) {
			Result = (Result << 8) | Value[Offset];
		}
		return (Int64)Result;
	}

	default:
		LogMessageFormat(
			LOG_LEVEL_ERROR,
			"Database result column %d has unsupported type %u for an integer",
			Index,
			(UInt32)PQftype(Statement->Result, Index)
		);
		return 0;
	}
}

Void StatementReadResultBinary(
	StatementRef Statement,
	Int32 Index,
	Int32 MaxLength,
	Void* Result,
	Int32* Length
) {
	Int32 ResultLength = StatementGetResultLength(Statement, Index);
	if (ResultLength != MaxLength) {
		LogMessageFormat(
			LOG_LEVEL_ERROR,
			"Database binary column %d has length %d, expected %d",
			Index,
			ResultLength,
			MaxLength
		);
	}

	ResultLength = MIN(ResultLength, MaxLength);
	if (ResultLength > 0) {
		memcpy(Result, PQgetvalue(Statement->Result, Statement->ResultRow, Index), ResultLength);
	}

	if (Length != NULL)
		*Length = ResultLength;
}

Void StatementReadResultBool(
	StatementRef Statement,
	Int32 Index,
	Bool* Result
) {
	*Result = StatementReadResultInteger(Statement, Index) != 0;
}

Void StatementReadResultString(
	StatementRef Statement,
	Int32 Index,
	Int32 MaxLength,
	CString Result
) {
	Int32 ResultLength = StatementGetResultLength(Statement, Index);
	if (ResultLength < 1) {
		if (MaxLength > 0) Result[0] = 0;
		return;
	}

	assert(ResultLength <= MaxLength);
	ResultLength = MIN(ResultLength, MaxLength);
	memcpy(Result, PQgetvalue(Statement->Result, Statement->ResultRow, Index), sizeof(Char) * ResultLength);
	if (ResultLength < MaxLength) Result[ResultLength] = 0;
}

Void StatementReadResultUInt8(
	StatementRef Statement,
	Int32 Index,
	UInt8* Result
) {
	*Result = (UInt8)StatementReadResultInteger(Statement, Index);
}

Void StatementReadResultUInt16(
	StatementRef Statement,
	Int32 Index,
	UInt16* Result
) {
	*Result = (UInt16)StatementReadResultInteger(Statement, Index);
}

Void StatementReadResultUInt32(
	StatementRef Statement,
	Int32 Index,
	UInt32* Result
) {
	*Result = (UInt32)StatementReadResultInteger(Statement, Index);
}

Void StatementReadResultUInt64(
	StatementRef Statement,
	Int32 Index,
	UInt64* Result
) {
	*Result = (UInt64)StatementReadResultInteger(Statement, Index);
}

Void StatementReadResultInt8(
	StatementRef Statement,
	Int32 Index,
	Int8* Result
) {
	*Result = (Int8)StatementReadResultInteger(Statement, Index);
}

Void StatementReadResultInt16(
	StatementRef Statement,
	Int32 Index,
	Int16* Result
) {
	*Result = (Int16)StatementReadResultInteger(Statement, Index);
}

Void StatementReadResultInt32(
	StatementRef Statement,
	Int32 Index,
	Int32* Result
) {
	*Result = (Int32)StatementReadResultInteger(Statement, Index);
}

Void StatementReadResultInt64(
	StatementRef Statement,
	Int32 Index,
	Int64* Result
) {
	*Result = StatementReadResultInteger(Statement, Index);
}

Void StatementReadResultFloat32(
	StatementRef Statement,
	Int32 Index,
	Float32* Result
) {
	// No float columns exist in the schema yet
	LogMessage(LOG_LEVEL_ERROR, "Database float results are not supported");
	*Result = 0;
}

Void StatementReadResultFloat64(
	StatementRef Statement,
	Int32 Index,
	Float64* Result
) {
	LogMessage(LOG_LEVEL_ERROR, "Database float results are not supported");
	*Result = 0;
}

Void StatementReadResultTimestamp(
	StatementRef Statement,
	Int32 Index,
	Timestamp* Result
) {
	*Result = (Timestamp)StatementReadResultInteger(Statement, Index);
}

#endif
