#pragma once

#include "CoreLib/Base.h"
#include <stdio.h>

EXTERN_C_BEGIN

/* Follows the WorldSvr [TestBot] JSONL event log and keeps only the bot's own dungeon instance:
   the instance is learned from the first dungeon_plan / dungeon_start whose "owner" is the bot. */
typedef struct {
    FILE* File;
    long Offset;
    UInt32 OwnerSerial;
    Int32 Instance;
    Char* Pending;
    Int32 PendingLength;
    Int32 PendingCapacity;
    Int32 ReplayPlanDungeonID;
    Char* ReplayPlan;
} BotEvents;

typedef struct {
    Char Type[48];
    Int32 DungeonID;
    Int32 Instance;
    CString Line; /* valid until the next poll */
} BotEvent;

/* Starts at the current end of the file: older events are ignored. */
Bool BotEventsOpen(BotEvents* Events, CString Path, UInt32 OwnerSerial);
/* Also seeds the last unclosed plan for DungeonID from the allowlisted log, for a held instance resume. */
Bool BotEventsOpenForDungeon(BotEvents* Events, CString Path, UInt32 OwnerSerial, Int32 DungeonID);
Void BotEventsClose(BotEvents* Events);
/* Forget the instance (next dungeon). */
Void BotEventsResetInstance(BotEvents* Events);
Bool BotEventsPoll(BotEvents* Events, BotEvent* Event);

Int64 BotJsonInt(const char* Line, const char* Key, Int64 Default);
/* Number of values in "Key":[...], -1 when the key is missing. */
Int32 BotJsonIntArray(const char* Line, const char* Key, Int32* Values, Int32 Max);
/* Pointer just after "Key": or NULL. */
const char* BotJsonFind(const char* Line, const char* Key);

EXTERN_C_END
