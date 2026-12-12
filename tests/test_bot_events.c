#include "Tools/DungeonBot/BotEvents.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void Append(const char* Path, const char* Line) {
    FILE* File = fopen(Path, "ab");
    fputs(Line, File);
    fclose(File);
}

static void TestFollowsOnlyOwnInstance(void) {
    char Path[160];
    snprintf(Path, sizeof(Path), "/tmp/cabal-bot-events-%ld.jsonl", (long)getpid());
    unlink(Path);
    Append(Path, "{\"ts\":1,\"type\":\"gate_open\",\"dungeon\":4104,\"inst\":1,\"mob\":4}\n");

    BotEvents Events;
    assert(BotEventsOpen(&Events, Path, 777));
    BotEvent Event;
    assert(!BotEventsPoll(&Events, &Event));

    Append(Path, "{\"ts\":2,\"type\":\"dungeon_plan\",\"dungeon\":4104,\"inst\":1,\"owner\":555}\n");
    Append(Path, "{\"ts\":3,\"type\":\"dungeon_plan\",\"dungeon\":4104,\"inst\":2,\"owner\":777,\"gates\":[4]}\n");
    Append(Path, "{\"ts\":4,\"type\":\"gate_open\",\"dungeon\":4104,\"inst\":1,\"mob\":9}\n");
    Append(Path, "{\"ts\":5,\"type\":\"gate_open\",\"dungeon\":4104,\"inst\":2,\"mob\":4,\"cells\":12}\n");
    Append(Path, "{\"ts\":6,\"type\":\"gate_cl");

    assert(BotEventsPoll(&Events, &Event));
    assert(strcmp(Event.Type, "dungeon_plan") == 0 && Event.Instance == 2 && Event.DungeonID == 4104);
    assert(Events.Instance == 2);
    assert(BotEventsPoll(&Events, &Event));
    assert(strcmp(Event.Type, "gate_open") == 0);
    assert(BotJsonInt(Event.Line, "mob", -1) == 4);
    assert(BotJsonInt(Event.Line, "cells", -1) == 12);
    assert(BotJsonInt(Event.Line, "missing", -1) == -1);
    assert(!BotEventsPoll(&Events, &Event));

    Append(Path, "ose\",\"dungeon\":4104,\"inst\":2,\"mob\":4}\n");
    assert(BotEventsPoll(&Events, &Event));
    assert(strcmp(Event.Type, "gate_close") == 0 && BotJsonInt(Event.Line, "mob", -1) == 4);

    BotEventsClose(&Events);
    unlink(Path);
}

static void TestHeldDungeonReplaysLastUnclosedPlan(void) {
    char Path[160];
    snprintf(Path, sizeof(Path), "/tmp/cabal-bot-held-plan-%ld.jsonl", (long)getpid());
    unlink(Path);
    Append(Path, "{\"ts\":1,\"type\":\"dungeon_plan\",\"dungeon\":4378,\"inst\":0,\"owner\":111,\"tiles\":\"tiles/4378-0.bin\"}\n");
    Append(Path, "{\"ts\":2,\"type\":\"dungeon_start\",\"dungeon\":4378,\"inst\":0,\"owner\":111}\n");

    BotEvents Events;
    assert(BotEventsOpenForDungeon(&Events, Path, 222, 4378));
    assert(Events.Instance == 0);
    BotEvent Event;
    assert(BotEventsPoll(&Events, &Event));
    assert(strcmp(Event.Type, "dungeon_plan") == 0 && Event.Instance == 0);
    assert(BotJsonInt(Event.Line, "owner", 0) == 111);

    Append(Path, "{\"ts\":3,\"type\":\"mob_kill\",\"dungeon\":4378,\"inst\":0,\"mob\":1}\n");
    assert(BotEventsPoll(&Events, &Event));
    assert(strcmp(Event.Type, "mob_kill") == 0 && BotJsonInt(Event.Line, "mob", 0) == 1);
    BotEventsClose(&Events);
    unlink(Path);
}

static void TestCompletedDungeonDoesNotReplayPlan(void) {
    char Path[160];
    snprintf(Path, sizeof(Path), "/tmp/cabal-bot-ended-plan-%ld.jsonl", (long)getpid());
    unlink(Path);
    Append(Path, "{\"ts\":1,\"type\":\"dungeon_plan\",\"dungeon\":4378,\"inst\":0,\"owner\":111,\"tiles\":\"tiles/4378-0.bin\"}\n");
    Append(Path, "{\"ts\":2,\"type\":\"dungeon_start\",\"dungeon\":4378,\"inst\":0,\"owner\":111}\n");
    Append(Path, "{\"ts\":3,\"type\":\"dungeon_end\",\"dungeon\":4378,\"inst\":0,\"result\":1}\n");

    BotEvents Events;
    assert(BotEventsOpenForDungeon(&Events, Path, 222, 4378));
    assert(Events.Instance == -1);
    BotEvent Event;
    assert(!BotEventsPoll(&Events, &Event));
    BotEventsClose(&Events);
    unlink(Path);
}

static void TestJsonIntArray(void) {
    const char* Line = "{\"gates\":[4,17,30],\"bosses\":[]}";
    Int32 Values[8];
    assert(BotJsonIntArray(Line, "gates", Values, 8) == 3);
    assert(Values[0] == 4 && Values[1] == 17 && Values[2] == 30);
    assert(BotJsonIntArray(Line, "bosses", Values, 8) == 0);
    assert(BotJsonIntArray(Line, "missing", Values, 8) == -1);
}

int main(void) {
    TestFollowsOnlyOwnInstance();
    TestHeldDungeonReplaysLastUnclosedPlan();
    TestCompletedDungeonDoesNotReplayPlan();
    TestJsonIntArray();
    return 0;
}
