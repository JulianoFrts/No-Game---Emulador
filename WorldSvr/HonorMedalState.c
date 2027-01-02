#include "HonorMedalState.h"
#include "ClientProtocol.h"
#include "DatabaseConnection.h"
#include "Server.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* HonorMedalConnection;

static Bool HonorMedalConnectionReady(Void) {
    if (HonorMedalConnection && PQstatus(HonorMedalConnection) == CONNECTION_OK) return true;
    if (HonorMedalConnection) { PQfinish(HonorMedalConnection); HonorMedalConnection = NULL; }
    HonorMedalConnection = ServerOptionsConnectDatabase("cabal-honor-medal");
    return HonorMedalConnection && PQstatus(HonorMedalConnection) == CONNECTION_OK;
}
#endif

Bool HonorMedalStateLoad(Int32 CharacterID, struct _RTCharacterHonorMedalInfo *Info) {
    memset(Info, 0, sizeof(*Info));
    if (CharacterID <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!HonorMedalConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", CharacterID);
    const char* Params[1] = { Id };
    PGresult* Result = PQexecParams(HonorMedalConnection, "SELECT payload FROM character_honor_medal WHERE character_id = $1::int",
        1, NULL, Params, NULL, NULL, 1);
    if (!Result || PQresultStatus(Result) != PGRES_TUPLES_OK) { PQclear(Result); return false; }
    if (PQntuples(Result) == 1) {
        Int32 Length = PQgetlength(Result, 0, 0);
        if (Length == (Int32)sizeof(*Info)) memcpy(Info, PQgetvalue(Result, 0, 0), sizeof(*Info));
        else LogMessageFormat(LOG_LEVEL_ERROR, "Honor medal payload invalid: character=%d length=%d", CharacterID, Length);
    }
    PQclear(Result);
    if (Info->SlotCount > RUNTIME_HONOR_MEDAL_MAX_SLOTS) Info->SlotCount = RUNTIME_HONOR_MEDAL_MAX_SLOTS;
    return true;
#else
    return false;
#endif
}

Bool HonorMedalStateSave(Int32 CharacterID, struct _RTCharacterHonorMedalInfo *Info) {
    if (CharacterID <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!HonorMedalConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", CharacterID);
    const char* Params[2] = { Id, (const char*)Info };
    int Lengths[2] = { 0, (int)sizeof(*Info) };
    int Formats[2] = { 0, 1 };
    PGresult* Result = PQexecParams(HonorMedalConnection,
        "INSERT INTO character_honor_medal (character_id, payload) VALUES ($1::int, $2::bytea) "
        "ON CONFLICT (character_id) DO UPDATE SET payload = EXCLUDED.payload, updated_at = CURRENT_TIMESTAMP",
        2, NULL, Params, Lengths, Formats, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    if (!Ok) LogMessageFormat(LOG_LEVEL_ERROR, "Honor medal save failed: character=%d %s", CharacterID, Result ? PQresultErrorMessage(Result) : "");
    PQclear(Result);
    return Ok;
#else
    return false;
#endif
}

UInt32 HonorMedalStateWriteInitialize(RTRuntimeRef Runtime, struct _RTCharacterHonorMedalInfo *Info, UInt8 *Frame, UInt32 Length,
    UInt32 Capacity, UInt32 Offset) {
    Int32 Grade = RTHonorMedalGradeFromScore(Runtime, Info->Score);
    memcpy(Frame + 0x21C7, &Grade, 4);
    memcpy(Frame + 0x21CB, &Info->Score, 4);
    UInt32 Count = MIN(Info->SlotCount, RUNTIME_HONOR_MEDAL_MAX_SLOTS);
    UInt32 Bytes = (UInt32)sizeof(struct _RTHonorMedalSlot) * Count;
    if (!Bytes || Offset > Length || Bytes > Capacity - Length || Bytes > UINT16_MAX - Length) return Length;
    memmove(Frame + Offset + Bytes, Frame + Offset, Length - Offset);
    memcpy(Frame + Offset, Info->Slots, Bytes);
    Frame[0x21CF] = (UInt8)Count;
    ((PacketRef)Frame)->Length = (UInt16)(Length + Bytes);
    return Length + Bytes;
}
