#include "BotEvents.h"
#include <stdlib.h>
#include <string.h>

const char* BotJsonFind(const char* Line, const char* Key) {
    Char Pattern[96];
    snprintf(Pattern, sizeof(Pattern), "\"%s\":", Key);
    const char* Found = strstr(Line, Pattern);
    return Found ? Found + strlen(Pattern) : NULL;
}

Int64 BotJsonInt(const char* Line, const char* Key, Int64 Default) {
    const char* Value = BotJsonFind(Line, Key);
    if (!Value) return Default;
    char* End = NULL;
    long long Number = strtoll(Value, &End, 10);
    return End == Value ? Default : (Int64)Number;
}

Int32 BotJsonIntArray(const char* Line, const char* Key, Int32* Values, Int32 Max) {
    const char* Cursor = BotJsonFind(Line, Key);
    if (!Cursor || *Cursor != '[') return -1;
    Cursor++;
    Int32 Count = 0;
    while (*Cursor && *Cursor != ']') {
        char* End = NULL;
        long Number = strtol(Cursor, &End, 10);
        if (End == Cursor) break;
        if (Count < Max) Values[Count] = (Int32)Number;
        Count++;
        Cursor = End;
        if (*Cursor == ',') Cursor++;
    }
    return Count < Max ? Count : Max;
}

static Bool BotEventTypeIs(CString Line, CString Expected) {
    const char* Type = BotJsonFind(Line, "type");
    size_t Length = strlen(Expected);
    return Type && *Type == '"' && strncmp(Type + 1, Expected, Length) == 0 && Type[Length + 1] == '"';
}

static Char* BotEventsFindUnclosedPlan(CString Path, Int32 DungeonID, Int32* Instance) {
    FILE* History = fopen(Path, "rb");
    if (!History) return NULL;

    Char* Line = NULL;
    size_t Capacity = 0;
    Char* CandidatePlan = NULL;
    Int32 CandidateInstance = -1;
    UInt32 CandidateOwner = 0;
    Bool Started = false, Ended = false;
    while (getline(&Line, &Capacity, History) >= 0) {
        if (BotJsonInt(Line, "dungeon", 0) != DungeonID) continue;
        Int32 EventInstance = (Int32)BotJsonInt(Line, "inst", -1);
        if (BotEventTypeIs(Line, "dungeon_plan")) {
            free(CandidatePlan);
            CandidatePlan = strdup(Line);
            CandidateInstance = EventInstance;
            CandidateOwner = (UInt32)BotJsonInt(Line, "owner", 0);
            Started = false;
            Ended = false;
        } else if (CandidatePlan && EventInstance == CandidateInstance &&
            BotEventTypeIs(Line, "dungeon_start") && (UInt32)BotJsonInt(Line, "owner", 0) == CandidateOwner) {
            Started = true;
        } else if (CandidatePlan && EventInstance == CandidateInstance && BotEventTypeIs(Line, "dungeon_end")) {
            Ended = true;
        }
    }
    free(Line);
    fclose(History);

    if (!CandidatePlan || !Started || Ended || CandidateInstance < 0) {
        free(CandidatePlan);
        return NULL;
    }
    *Instance = CandidateInstance;
    return CandidatePlan;
}

Bool BotEventsOpenForDungeon(BotEvents* Events, CString Path, UInt32 OwnerSerial, Int32 DungeonID) {
    memset(Events, 0, sizeof(*Events));
    Events->Instance = -1;
    Events->OwnerSerial = OwnerSerial;
    Events->File = fopen(Path, "rb");
    if (!Events->File) return false;
    fseek(Events->File, 0, SEEK_END);
    Events->Offset = ftell(Events->File);
    if (DungeonID > 0) {
        Events->ReplayPlan = BotEventsFindUnclosedPlan(Path, DungeonID, &Events->Instance);
        if (Events->ReplayPlan) Events->ReplayPlanDungeonID = DungeonID;
    }
    return true;
}

Bool BotEventsOpen(BotEvents* Events, CString Path, UInt32 OwnerSerial) {
    return BotEventsOpenForDungeon(Events, Path, OwnerSerial, 0);
}

Void BotEventsClose(BotEvents* Events) {
    if (Events->File) fclose(Events->File);
    free(Events->Pending);
    free(Events->ReplayPlan);
    memset(Events, 0, sizeof(*Events));
    Events->Instance = -1;
}

Void BotEventsResetInstance(BotEvents* Events) {
    Events->Instance = -1;
}

/* Reads one complete line into Pending; partial lines stay buffered until the writer finishes them. */
static Bool BotEventsReadLine(BotEvents* Events) {
    for (;;) {
        Char* Newline = Events->Pending ? memchr(Events->Pending, '\n', (size_t)Events->PendingLength) : NULL;
        if (Newline) return true;

        clearerr(Events->File);
        fseek(Events->File, Events->Offset, SEEK_SET);
        Char Chunk[65536];
        size_t Count = fread(Chunk, 1, sizeof(Chunk), Events->File);
        if (Count == 0) return false;
        Events->Offset += (long)Count;
        if (Events->PendingLength + (Int32)Count + 1 > Events->PendingCapacity) {
            Int32 Capacity = (Events->PendingLength + (Int32)Count + 1) * 2;
            Char* Grown = realloc(Events->Pending, (size_t)Capacity);
            if (!Grown) return false;
            Events->Pending = Grown;
            Events->PendingCapacity = Capacity;
        }
        memcpy(Events->Pending + Events->PendingLength, Chunk, Count);
        Events->PendingLength += (Int32)Count;
    }
}

Bool BotEventsPoll(BotEvents* Events, BotEvent* Event) {
    static Char* Line = NULL;
    static Int32 LineCapacity = 0;

    /* A held instance does not emit dungeon_plan again after reconnect. Replay the
       allowlisted, unclosed plan once so the bot can resume with its matching tile grid. */
    if (Events->ReplayPlan) {
        size_t Length = strlen(Events->ReplayPlan);
        while (Length && (Events->ReplayPlan[Length - 1] == '\n' || Events->ReplayPlan[Length - 1] == '\r')) Length--;
        if ((Int32)Length + 1 > LineCapacity) {
            LineCapacity = (Int32)(Length + 1) * 2;
            Line = realloc(Line, (size_t)LineCapacity);
            if (!Line) return false;
        }
        memcpy(Line, Events->ReplayPlan, Length);
        Line[Length] = '\0';
        free(Events->ReplayPlan);
        Events->ReplayPlan = NULL;
        memset(Event, 0, sizeof(*Event));
        snprintf(Event->Type, sizeof(Event->Type), "dungeon_plan");
        Event->DungeonID = Events->ReplayPlanDungeonID;
        Event->Instance = Events->Instance;
        Event->Line = Line;
        return true;
    }

    while (Events->File && BotEventsReadLine(Events)) {
        Char* Newline = memchr(Events->Pending, '\n', (size_t)Events->PendingLength);
        Int32 Length = (Int32)(Newline - Events->Pending);
        if (Length + 1 > LineCapacity) {
            LineCapacity = (Length + 1) * 2;
            Line = realloc(Line, (size_t)LineCapacity);
            if (!Line) return false;
        }
        memcpy(Line, Events->Pending, (size_t)Length);
        Line[Length] = '\0';
        Events->PendingLength -= Length + 1;
        memmove(Events->Pending, Newline + 1, (size_t)Events->PendingLength);

        memset(Event, 0, sizeof(*Event));
        const char* Type = BotJsonFind(Line, "type");
        if (!Type || *Type != '"') continue;
        const char* TypeEnd = strchr(Type + 1, '"');
        if (!TypeEnd) continue;
        snprintf(Event->Type, sizeof(Event->Type), "%.*s", (int)(TypeEnd - Type - 1), Type + 1);
        Event->DungeonID = (Int32)BotJsonInt(Line, "dungeon", 0);
        Event->Instance = (Int32)BotJsonInt(Line, "inst", -1);
        Event->Line = Line;

        Bool Claims = !strcmp(Event->Type, "dungeon_plan") || !strcmp(Event->Type, "dungeon_start");
        if (Claims && (UInt32)BotJsonInt(Line, "owner", 0) == Events->OwnerSerial && Events->OwnerSerial) {
            Events->Instance = Event->Instance;
        }
        if (Events->Instance < 0 || Event->Instance != Events->Instance) continue;
        return true;
    }
    return false;
}
