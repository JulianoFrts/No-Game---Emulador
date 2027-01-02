#include "DatabaseConnection.h"
#include "QuestTracking.h"
#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
#include <stdlib.h>

/* Same connection settings as the character settings store (OnSettings.c); the table comes from SQL/PostgreSQL/MasterDB/0008. */
static PGconn* TrackingConnection;

static Bool TrackingConnectionReady(Void) {
    if (TrackingConnection && PQstatus(TrackingConnection) == CONNECTION_OK) return true;
    if (TrackingConnection) { PQfinish(TrackingConnection); TrackingConnection = NULL; }
    TrackingConnection = ServerOptionsConnectDatabase("cabal-quest-tracking");
    if (!TrackingConnection || PQstatus(TrackingConnection) != CONNECTION_OK) return false;

    return true;
}

Bool QuestTrackingGet(Int32 CharacterID, UInt16 QuestIndex) {
    if (!TrackingConnectionReady()) return true;
    char Id[16], Quest[16];
    snprintf(Id, sizeof(Id), "%d", CharacterID);
    snprintf(Quest, sizeof(Quest), "%u", (unsigned)QuestIndex);
    const char* Params[2] = {Id, Quest};
    PGresult* Result = PQexecParams(TrackingConnection,
        "SELECT tracked FROM character_quest_tracking WHERE character_id=$1::int AND quest_index=$2::int",
        2, NULL, Params, NULL, NULL, 0);
    Bool Tracked = true;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) Tracked = PQgetvalue(Result, 0, 0)[0] == 't';
    PQclear(Result);
    return Tracked;
}

Void QuestTrackingSet(Int32 CharacterID, UInt16 QuestIndex, Bool Tracked) {
    if (!TrackingConnectionReady()) return;
    char Id[16], Quest[16];
    snprintf(Id, sizeof(Id), "%d", CharacterID);
    snprintf(Quest, sizeof(Quest), "%u", (unsigned)QuestIndex);
    const char* Params[3] = {Id, Quest, Tracked ? "true" : "false"};
    PGresult* Result = PQexecParams(TrackingConnection,
        "INSERT INTO character_quest_tracking(character_id,quest_index,tracked) VALUES($1::int,$2::int,$3::boolean) "
        "ON CONFLICT (character_id,quest_index) DO UPDATE SET tracked=EXCLUDED.tracked",
        3, NULL, Params, NULL, NULL, 0);
    if (!Result || PQresultStatus(Result) != PGRES_COMMAND_OK) LogMessageFormat(LOG_LEVEL_ERROR, "Quest tracking store failed for character %d quest %u", CharacterID, (unsigned)QuestIndex);
    PQclear(Result);
}
#else
Bool QuestTrackingGet(Int32 CharacterID, UInt16 QuestIndex) { (void)CharacterID; (void)QuestIndex; return true; }
Void QuestTrackingSet(Int32 CharacterID, UInt16 QuestIndex, Bool Tracked) { (void)CharacterID; (void)QuestIndex; (void)Tracked; }
#endif
