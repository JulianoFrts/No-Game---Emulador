#pragma once

#include <RuntimeLib/RuntimeLib.h>
#include <string.h>
#include <time.h>

EXTERN_C_BEGIN

struct _ServerContext;
struct _ClientContext;

#define LEGACY_TICKET_ACTION_COOLDOWN_MS 2000

/* Weekday 0 = Sunday .. 6 = Saturday, local time ([LegacyTicket] ResetWeekday/ResetHour). */
static inline UInt64 LegacyTicketComputeNextReset(Int64 NowEpoch, Int32 UtcOffsetHours, Int32 Weekday, Int32 Hour) {
    time_t LocalEpoch = (time_t)(NowEpoch + (Int64)UtcOffsetHours * 3600);
    struct tm LocalTm = { 0 };
#ifdef _WIN32
    gmtime_s(&LocalTm, &LocalEpoch);
#else
    gmtime_r(&LocalEpoch, &LocalTm);
#endif
    Int64 DayStartLocal = (Int64)LocalEpoch -
        ((Int64)LocalTm.tm_hour * 3600 + (Int64)LocalTm.tm_min * 60 + (Int64)LocalTm.tm_sec);
    Int32 DaysUntilReset = (Weekday - LocalTm.tm_wday + 7) % 7;
    Int64 CandidateLocal = DayStartLocal + (Int64)DaysUntilReset * 86400 + (Int64)Hour * 3600;
    if (CandidateLocal <= (Int64)LocalEpoch) {
        CandidateLocal += 7 * 86400;
    }
    return (UInt64)(CandidateLocal - (Int64)UtcOffsetHours * 3600);
}

static inline UInt32 LegacyTicketComputeGrade(UInt32 Points) {
    if (Points >= 750) return 6;
    if (Points >= 600) return 5;
    if (Points >= 450) return 4;
    if (Points >= 300) return 3;
    if (Points >= 150) return 2;
    return 1;
}

static inline UInt32 LegacyTicketWriteInitialize(
    const struct _RTCharacterLegacyTicketState* State,
    UInt8* Frame,
    UInt32 Length,
    UInt32 Capacity
) {
    if (!State || !Frame || Length < 0x34c3U || Length > Capacity || Length > 65535U) return Length;

    UInt32 SlotCount = MIN(State->RewardSlotCount, (UInt32)RUNTIME_LEGACY_TICKET_MAX_SLOTS);
    UInt32 Bytes = SlotCount * (UInt32)sizeof(struct _RTLegacyTicketSlot);
    if (Bytes > Capacity - Length || Bytes > 65535U - Length) {
        SlotCount = 0;
        Bytes = 0;
    }

    UInt64 NextResetAt = State->NextResetAt;
    UInt32 CurrentPoints = State->CurrentPoints;
    UInt32 CurrentRunCount = State->CurrentRunCount;
    UInt32 WireSlotCount = SlotCount;

    memcpy(Frame + 0x3036, &NextResetAt, sizeof(UInt64));
    memcpy(Frame + 0x303e, &CurrentPoints, sizeof(UInt32));
    memcpy(Frame + 0x3042, &CurrentRunCount, sizeof(UInt32));
    memcpy(Frame + 0x3046, &WireSlotCount, sizeof(UInt32));

    if (Bytes > 0) {
        memcpy(Frame + Length, State->Slots, Bytes);
    }

    UInt16 NewLength = (UInt16)(Length + Bytes);
    memcpy(Frame + 2, &NewLength, sizeof(NewLength));
    return (UInt32)NewLength;
}

Bool LegacyTicketLoadData(CString RuntimeDataPath);
UInt32 LegacyTicketLookupDungeonPoints(Int32 DungeonID);
Void LegacyTicketLoadCharacter(struct _ClientContext* Client, RTCharacterRef Character);
Bool LegacyTicketSaveCharacter(Int32 CharacterDatabaseID, const struct _RTCharacterLegacyTicketState* State);
Void LegacyTicketOnDungeonComplete(RTCharacterRef Character, Int32 DungeonID);
Void LegacyTicketUpdateAll(struct _ServerContext* Server);

EXTERN_C_END
