#include "AltarState.h"
#include "RuntimeLib/Runtime.h"
#include "RuntimeLib/Character.h"
#include "DatabaseConnection.h"
#include <errno.h>

#define ALTAR_MATERIAL_TOTAL (RUNTIME_ALTAR_OBJECT_COUNT * RUNTIME_ALTAR_MATERIAL_COUNT)
#define ALTAR_ARRAY_TEXT_SIZE 640

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* AltarDatabase(Void) {
    static PGconn* DB;
    if (DB && PQstatus(DB) != CONNECTION_OK) { PQfinish(DB); DB = NULL; }
    if (!DB) DB = ServerOptionsConnectDatabase("cabal-altar");
    return DB && PQstatus(DB) == CONNECTION_OK ? DB : NULL;
}

/* Le exatamente Count numeros separados por virgula */
static Bool AltarParseNumbers(const Char* Text, Int32 Count, Int64 Max, Int64* Out) {
    for (Int32 Index = 0; Index < Count; Index++) {
        if (!Text || *Text < '0' || *Text > '9') return false;
        Char* End = NULL;
        errno = 0;
        long long Value = strtoll(Text, &End, 10);
        if (errno || Value < 0 || Value > Max || *End != (Index + 1 < Count ? ',' : '\0')) return false;
        Out[Index] = Value;
        Text = End + 1;
    }
    return true;
}

static Void AltarFormatArray(Char Text[ALTAR_ARRAY_TEXT_SIZE], const Int64* Values, Int32 Count) {
    Int32 Length = 0;
    for (Int32 Index = 0; Index < Count; Index++) {
        Length += snprintf(Text + Length, ALTAR_ARRAY_TEXT_SIZE - Length, "%c%lld", Index ? ',' : '{', (long long)Values[Index]);
    }
    snprintf(Text + Length, ALTAR_ARRAY_TEXT_SIZE - Length, "}");
}
#endif

Bool AltarStateLoad(Int32 AccountID, Int32 CharacterID, struct _RTAltarInfo* Info) {
    RTAltarReset(Info);
    if (AccountID <= 0 || CharacterID <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = AltarDatabase();
    if (!DB) return false;
    Char AccountText[16], CharacterText[16];
    snprintf(AccountText, sizeof(AccountText), "%d", AccountID);
    snprintf(CharacterText, sizeof(CharacterText), "%d", CharacterID);
    const Char* Values[] = { AccountText, CharacterText };
    PGresult* Rows = PQexecParams(DB,
        "SELECT a.revision, a.condition_points, a.condition_time, array_to_string(a.object_levels, ','), "
        "array_to_string(a.object_materials, ','), array_to_string(a.orb_points, ','), array_to_string(a.orb_times, ','), "
        "a.main_pilgrim, array_to_string(a.pilgrim_ranks, ','), array_to_string(a.pilgrim_exp, ','), array_to_string(a.pilgrim_talks, ',') "
        "FROM characters c LEFT JOIN character_altar a ON a.character_id = c.id "
        "WHERE c.account_id = $1::int AND c.id = $2::int",
        2, NULL, Values, NULL, NULL, 0);
    Bool Ok = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1;
    if (Ok && !PQgetisnull(Rows, 0, 0)) {
        Int64 Revision = 0, Points = 0, Time = 0;
        Int64 Levels[RUNTIME_ALTAR_OBJECT_COUNT], Materials[ALTAR_MATERIAL_TOTAL];
        Int64 OrbPoints[RUNTIME_ALTAR_ORB_COUNT], OrbTimes[RUNTIME_ALTAR_ORB_COUNT];
        Int64 MainPilgrim = 0, Ranks[RUNTIME_ALTAR_PILGRIM_COUNT], Exp[RUNTIME_ALTAR_PILGRIM_COUNT], Talks[RUNTIME_ALTAR_PILGRIM_COUNT];
        Ok =AltarParseNumbers(PQgetvalue(Rows, 0, 0), 1, INT64_MAX - 1, &Revision) &&
            AltarParseNumbers(PQgetvalue(Rows, 0, 1), 1, INT32_MAX, &Points) &&
            AltarParseNumbers(PQgetvalue(Rows, 0, 2), 1, INT64_MAX - 1, &Time) &&
            AltarParseNumbers(PQgetvalue(Rows, 0, 3), RUNTIME_ALTAR_OBJECT_COUNT, INT32_MAX, Levels) &&
            AltarParseNumbers(PQgetvalue(Rows, 0, 4), ALTAR_MATERIAL_TOTAL, INT32_MAX, Materials) &&
            AltarParseNumbers(PQgetvalue(Rows, 0, 5), RUNTIME_ALTAR_ORB_COUNT, INT32_MAX, OrbPoints) &&
            AltarParseNumbers(PQgetvalue(Rows, 0, 6), RUNTIME_ALTAR_ORB_COUNT, INT64_MAX - 1, OrbTimes) &&
            AltarParseNumbers(PQgetvalue(Rows, 0, 7), 1, RUNTIME_ALTAR_PILGRIM_COUNT, &MainPilgrim) &&
            AltarParseNumbers(PQgetvalue(Rows, 0, 8), RUNTIME_ALTAR_PILGRIM_COUNT, INT32_MAX, Ranks) &&
            AltarParseNumbers(PQgetvalue(Rows, 0, 9), RUNTIME_ALTAR_PILGRIM_COUNT, INT32_MAX, Exp) &&
            AltarParseNumbers(PQgetvalue(Rows, 0, 10), RUNTIME_ALTAR_PILGRIM_COUNT, INT32_MAX, Talks);
        if (Ok) {
            Info->MainPilgrim = (Int32)MainPilgrim;
            for (Int32 Index = 0; Index < RUNTIME_ALTAR_PILGRIM_COUNT; Index++) {
                Info->PilgrimRanks[Index] = (Int32)Ranks[Index];
                Info->PilgrimExp[Index] = (Int32)Exp[Index];
                Info->PilgrimTalks[Index] = (Int32)Talks[Index];
            }
            Info->Revision = (UInt64)Revision;
            Info->ConditionPoints = (Int32)Points;
            Info->ConditionTime = Time;
            for (Int32 Index = 0; Index < RUNTIME_ALTAR_OBJECT_COUNT; Index++) Info->ObjectLevels[Index] = (Int32)Levels[Index];
            for (Int32 Index = 0; Index < ALTAR_MATERIAL_TOTAL; Index++) {
                Info->Materials[Index / RUNTIME_ALTAR_MATERIAL_COUNT][Index % RUNTIME_ALTAR_MATERIAL_COUNT] = (Int32)Materials[Index];
            }
            for (Int32 Index = 0; Index < RUNTIME_ALTAR_ORB_COUNT; Index++) {
                Info->OrbPoints[Index] = (Int32)OrbPoints[Index];
                Info->OrbTimes[Index] = OrbTimes[Index];
            }
            Ok = RTAltarValidate(Info);
        }
    }
    if (Rows) PQclear(Rows);
    if (!Ok) RTAltarReset(Info);
    Info->Loaded = Ok;
    return Ok;
#else
    return false;
#endif
}

Int32 AltarStateCommit(Int32 AccountID, Int32 CharacterID, struct _RTAltarInfo* After,
    RTCharacterInventoryInfoRef BeforeInventory, RTCharacterInventoryInfoRef AfterInventory) {
    if (AccountID <= 0 || CharacterID <= 0 || !RTAltarValidate(After) || !BeforeInventory != !AfterInventory) return 0;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = AltarDatabase();
    if (!DB) return -1;
    Int64 Levels[RUNTIME_ALTAR_OBJECT_COUNT], Materials[ALTAR_MATERIAL_TOTAL];
    Int64 OrbPoints[RUNTIME_ALTAR_ORB_COUNT], OrbTimes[RUNTIME_ALTAR_ORB_COUNT];
    for (Int32 Index = 0; Index < RUNTIME_ALTAR_OBJECT_COUNT; Index++) Levels[Index] = After->ObjectLevels[Index];
    for (Int32 Index = 0; Index < ALTAR_MATERIAL_TOTAL; Index++) {
        Materials[Index] = After->Materials[Index / RUNTIME_ALTAR_MATERIAL_COUNT][Index % RUNTIME_ALTAR_MATERIAL_COUNT];
    }
    for (Int32 Index = 0; Index < RUNTIME_ALTAR_ORB_COUNT; Index++) {
        OrbPoints[Index] = After->OrbPoints[Index];
        OrbTimes[Index] = After->OrbTimes[Index];
    }
    Int64 Ranks[RUNTIME_ALTAR_PILGRIM_COUNT], Exp[RUNTIME_ALTAR_PILGRIM_COUNT], Talks[RUNTIME_ALTAR_PILGRIM_COUNT];
    for (Int32 Index = 0; Index < RUNTIME_ALTAR_PILGRIM_COUNT; Index++) {
        Ranks[Index] = After->PilgrimRanks[Index];
        Exp[Index] = After->PilgrimExp[Index];
        Talks[Index] = After->PilgrimTalks[Index];
    }

    Char MainText[16], RanksText[ALTAR_ARRAY_TEXT_SIZE], ExpText[ALTAR_ARRAY_TEXT_SIZE], TalksText[ALTAR_ARRAY_TEXT_SIZE];
    snprintf(MainText, sizeof(MainText), "%d", After->MainPilgrim);
    AltarFormatArray(RanksText, Ranks, RUNTIME_ALTAR_PILGRIM_COUNT);
    AltarFormatArray(ExpText, Exp, RUNTIME_ALTAR_PILGRIM_COUNT);
    AltarFormatArray(TalksText, Talks, RUNTIME_ALTAR_PILGRIM_COUNT);
    Char AccountText[16], CharacterText[16], RevisionText[32], PointsText[16], TimeText[32];
    Char LevelsText[ALTAR_ARRAY_TEXT_SIZE], MaterialsText[ALTAR_ARRAY_TEXT_SIZE];
    Char OrbPointsText[ALTAR_ARRAY_TEXT_SIZE], OrbTimesText[ALTAR_ARRAY_TEXT_SIZE];
    snprintf(AccountText, sizeof(AccountText), "%d", AccountID);
    snprintf(CharacterText, sizeof(CharacterText), "%d", CharacterID);
    snprintf(RevisionText, sizeof(RevisionText), "%llu", (unsigned long long)After->Revision);
    snprintf(PointsText, sizeof(PointsText), "%d", After->ConditionPoints);
    snprintf(TimeText, sizeof(TimeText), "%lld", (long long)After->ConditionTime);
    AltarFormatArray(LevelsText, Levels, RUNTIME_ALTAR_OBJECT_COUNT);
    AltarFormatArray(MaterialsText, Materials, ALTAR_MATERIAL_TOTAL);
    AltarFormatArray(OrbPointsText, OrbPoints, RUNTIME_ALTAR_ORB_COUNT);
    AltarFormatArray(OrbTimesText, OrbTimes, RUNTIME_ALTAR_ORB_COUNT);

    const Char* Values[] = { AccountText, CharacterText, RevisionText, (const Char*)BeforeInventory, (const Char*)AfterInventory,
        PointsText, TimeText, LevelsText, MaterialsText, OrbPointsText, OrbTimesText, MainText, RanksText, ExpText, TalksText };
    const Int32 InventoryLength = BeforeInventory ? (Int32)sizeof(struct _RTCharacterInventoryInfo) : 0;
    const Int32 Lengths[15] = { 0, 0, 0, InventoryLength, InventoryLength };
    const Int32 Formats[15] = { 0, 0, 0, 1, 1 };
    PGresult* Rows = PQexecParams(DB,
        "SELECT altar_commit($1::int, $2::int, $3::bigint, $4::bytea, $5::bytea, $6::int, $7::bigint, "
        "$8::int[], $9::int[], $10::int[], $11::bigint[], $12::int, $13::int[], $14::int[], $15::int[])::text",
        15, NULL, Values, Lengths, Formats, 0);
    Int32 Status = -1;
    if (Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1 && !PQgetisnull(Rows, 0, 0)) {
        Int64 Revision = 0;
        if (!strcmp(PQgetvalue(Rows, 0, 0), "-1")) Status = 0;
        else if (AltarParseNumbers(PQgetvalue(Rows, 0, 0), 1, INT64_MAX - 1, &Revision) && (UInt64)Revision == After->Revision + 1) {
            After->Revision = (UInt64)Revision;
            Status = 1;
        }
    }
    if (Status < 0) LogMessageFormat(LOG_LEVEL_ERROR, "Altar commit failed: character=%d error=%s", CharacterID, PQerrorMessage(DB));
    if (Rows) PQclear(Rows);
    return Status;
#else
    return -1;
#endif
}
