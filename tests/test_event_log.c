#include "RuntimeLib/Runtime.h"
#include "RuntimeLib/EventLog.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int CountLines(const char* Path, char Lines[][512], int Max) {
    FILE* File = fopen(Path, "rb");
    if (!File) return -1;
    int Count = 0;
    while (Count < Max && fgets(Lines[Count], 512, File)) Count++;
    fclose(File);
    return Count;
}

static void TestDisabledWritesNothing(void) {
    RTEventLogClose();
    assert(!RTEventLogEnabled());
    RTEventLogWrite("gate_open", 4104, 1, "\"mob\":4,\"cells\":12");
}

static void TestWritesOneLinePerEvent(void) {
    char Path[160];
    snprintf(Path, sizeof(Path), "/tmp/cabal-event-log-%ld.jsonl", (long)getpid());
    unlink(Path);
    assert(RTEventLogOpen(Path));
    assert(RTEventLogEnabled());
    RTEventLogWrite("gate_open", 4104, 2, "\"mob\":4,\"cells\":12");
    RTEventLogWrite("dungeon_end", 4104, 2, NULL);

    char Lines[4][512];
    assert(CountLines(Path, Lines, 4) == 2);
    assert(strstr(Lines[0], "\"type\":\"gate_open\""));
    assert(strstr(Lines[0], "\"dungeon\":4104"));
    assert(strstr(Lines[0], "\"inst\":2"));
    assert(strstr(Lines[0], "\"mob\":4"));
    assert(Lines[0][0] == '{' && strstr(Lines[0], "}\n"));
    assert(strstr(Lines[1], "\"type\":\"dungeon_end\""));
    assert(strstr(Lines[1], "}\n") && !strstr(Lines[1], ",}"));
    RTEventLogClose();
    assert(!RTEventLogEnabled());
    unlink(Path);
}

static void TestInvalidPathDoesNotCrash(void) {
    assert(!RTEventLogOpen("/nonexistent-dir-cabal/x.jsonl"));
    assert(!RTEventLogEnabled());
}

static void TestDungeonEventsRequireTelemetryAllowlist(void) {
    char Path[160];
    snprintf(Path, sizeof(Path), "/tmp/cabal-event-filter-%ld.jsonl", (long)getpid());
    unlink(Path);
    assert(RTEventLogOpen(Path));

    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = 700;
    RTDungeonEmitEvent(Runtime, World, "dungeon_start", "\"owner\":10");

    char Lines[4][512];
    assert(CountLines(Path, Lines, 4) == 0);
    World->TelemetryEnabled = true;
    RTDungeonEmitEvent(Runtime, World, "dungeon_start", "\"owner\":10");
    assert(CountLines(Path, Lines, 4) == 1);
    assert(strstr(Lines[0], "\"owner\":10"));

    RTEventLogClose();
    unlink(Path);
}

static void TestTriggerFiredIsLogged(void) {
    char Path[160];
    snprintf(Path, sizeof(Path), "/tmp/cabal-event-trigger-%ld.jsonl", (long)getpid());
    unlink(Path);
    assert(RTEventLogOpen(Path));

    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 700;
    static struct _RTDungeonTriggerData Trigger = { .DungeonID = 700, .TriggerID = 5, .ActionGroupID = 3 };
    static struct _RTDungeonTriggerActionData Action = {
        .DungeonID = 700, .ActionGroupID = 3,
        .ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_EVENT_CALL, .TargetID = 99 };
    Data->TriggerCount = 1;
    Data->TriggerData = &Trigger;
    Data->TriggerActionCount = 1;
    Data->TriggerActionData = &Action;

    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->TelemetryEnabled = true;
    World->DungeonID = 700;
    assert(RTDungeonTriggerEvent(Runtime, World, 5));

    char Lines[8][512];
    int Count = CountLines(Path, Lines, 8);
    Bool Found = false;
    for (int Index = 0; Index < Count; Index++) {
        if (strstr(Lines[Index], "\"type\":\"trigger_fired\"") && strstr(Lines[Index], "\"trigger\":5") &&
            strstr(Lines[Index], "\"group\":3") && strstr(Lines[Index], "\"dungeon\":700") &&
            strstr(Lines[Index], "\"inst\":0")) Found = true;
    }
    assert(Found);
    RTEventLogClose();
    unlink(Path);
}

int main(void) {
    TestTriggerFiredIsLogged();
    TestDungeonEventsRequireTelemetryAllowlist();
    TestDisabledWritesNothing();
    TestWritesOneLinePerEvent();
    TestInvalidPathDoesNotCrash();
    return 0;
}
