#include "Tools/DungeonBot/BotReport.h"
#include "Tools/DungeonBot/BotRun.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef FIXTURES_DIR
#define FIXTURES_DIR "fixtures/dungeonbot"
#endif

/* Loads a fixture: the first "dungeon_plan" line becomes Result->Plan, every other line is
   appended to Result->Events (as BotRunResultFree expects to own them). */
static void LoadFixture(CString Path, BotRunResult* Result, BotRunReason Reason) {
    memset(Result, 0, sizeof(*Result));
    Result->Reason = Reason;
    FILE* File = fopen(Path, "rb");
    assert(File);
    static char Line[4096];
    while (fgets(Line, sizeof(Line), File)) {
        size_t Length = strlen(Line);
        while (Length > 0 && (Line[Length - 1] == '\n' || Line[Length - 1] == '\r')) Line[--Length] = '\0';
        if (!Length) continue;
        if (!Result->Plan && strstr(Line, "\"type\":\"dungeon_plan\"")) {
            Result->Plan = strdup(Line);
            continue;
        }
        if (Result->EventCount == Result->EventCapacity) {
            Result->EventCapacity = Result->EventCapacity ? Result->EventCapacity * 2 : 16;
            Result->Events = realloc(Result->Events, sizeof(char*) * (size_t)Result->EventCapacity);
        }
        Result->Events[Result->EventCount++] = strdup(Line);
    }
    fclose(File);
}

static char* ReadAll(const char* Path, long* Size) {
    FILE* File = fopen(Path, "rb");
    if (!File) return NULL;
    fseek(File, 0, SEEK_END);
    *Size = ftell(File);
    fseek(File, 0, SEEK_SET);
    char* Data = calloc(1, (size_t)*Size + 1);
    assert(fread(Data, 1, (size_t)*Size, File) == (size_t)*Size);
    fclose(File);
    return Data;
}

static void TestOldBugVerdictIsFailureCitingGate(void) {
    char Dir[160];
    snprintf(Dir, sizeof(Dir), "/tmp/cabal-report-%ld", (long)getpid());
    mkdir(Dir, 0755);
    BotRunResult Result;
    LoadFixture(FIXTURES_DIR "/old-bug-4104.jsonl", &Result, BOT_RUN_COMPLETED);

    assert(BotReportWrite(Dir, 4104, &Result));

    char Path[200];
    snprintf(Path, sizeof(Path), "%s/4104.json", Dir);
    long Size = 0;
    char* Text = ReadAll(Path, &Size);
    assert(Text);
    assert(strstr(Text, "\"verdict\":\"FALHA\""));
    assert(strstr(Text, "\"first_failure\"") && strstr(Text, "gate mob=4"));
    assert(strstr(Text, "\"gates\":\"0/1\""));
    assert(strstr(Text, "\"triggers\":\"2/2\""));
    assert(strstr(Text, "\"bosses\":\"1/1\""));
    free(Text);
    BotRunResultFree(&Result);
}

static void TestCompleteDungeonVerdictIsOk(void) {
    char Dir[160];
    snprintf(Dir, sizeof(Dir), "/tmp/cabal-report-%ld-ok", (long)getpid());
    mkdir(Dir, 0755);
    BotRunResult Result;
    LoadFixture(FIXTURES_DIR "/complete.jsonl", &Result, BOT_RUN_COMPLETED);

    assert(BotReportWrite(Dir, 4096, &Result));

    char Path[200];
    snprintf(Path, sizeof(Path), "%s/4096.json", Dir);
    long Size = 0;
    char* Text = ReadAll(Path, &Size);
    assert(Text);
    assert(strstr(Text, "\"verdict\":\"OK\""));
    assert(strstr(Text, "\"triggers\":\"1/1\""));
    assert(strstr(Text, "\"gates\":\"1/1\""));
    assert(strstr(Text, "\"bosses\":\"1/1\""));
    assert(strstr(Text, "\"quest_items\":\"1/1\""));
    assert(strstr(Text, "\"conclusion\":\"OK\""));
    free(Text);
    BotRunResultFree(&Result);
}

static void TestNoPlanVerdictIsNotImplemented(void) {
    char Dir[160];
    snprintf(Dir, sizeof(Dir), "/tmp/cabal-report-%ld-noplan", (long)getpid());
    mkdir(Dir, 0755);
    BotRunResult Result;
    LoadFixture(FIXTURES_DIR "/no-plan.jsonl", &Result, BOT_RUN_NO_PLAN);

    assert(BotReportWrite(Dir, 293, &Result));

    char Path[200];
    snprintf(Path, sizeof(Path), "%s/293.json", Dir);
    long Size = 0;
    char* Text = ReadAll(Path, &Size);
    assert(Text);
    assert(strstr(Text, "\"verdict\":\"NAO_IMPLEMENTADO\""));
    free(Text);
    BotRunResultFree(&Result);
}

static void TestIncompleteRunMarksUnexercisedNotFailed(void) {
    char Dir[160];
    snprintf(Dir, sizeof(Dir), "/tmp/cabal-report-%ld-stall", (long)getpid());
    mkdir(Dir, 0755);
    BotRunResult Result;
    memset(&Result, 0, sizeof(Result));
    Result.Reason = BOT_RUN_STALLED;
    Result.Plan = strdup(
        "{\"type\":\"dungeon_plan\",\"dungeon\":9000,\"inst\":0,\"world\":1,\"owner\":1,"
        "\"tiles\":\"tiles/9000-0.bin\",\"triggers\":[{\"trigger\":1,\"group\":1}],\"actions\":[],"
        "\"gates\":[4],\"bosses\":[21],\"mobs\":[],\"parts\":[],\"quests\":[]}");

    assert(BotReportWrite(Dir, 9000, &Result));

    char Path[200];
    snprintf(Path, sizeof(Path), "%s/9000.json", Dir);
    long Size = 0;
    char* Text = ReadAll(Path, &Size);
    assert(Text);
    assert(strstr(Text, "\"verdict\":\"INCOMPLETO\""));
    assert(strstr(Text, "\"conclusion\":\"INCOMPLETO\""));
    assert(strstr(Text, "\"triggers\":\"0/1 (nao_exercitado)\"") ||
           strstr(Text, "\"triggers_detail\":\"nao_exercitado"));
    free(Text);
    BotRunResultFree(&Result);
}

static void TestSummaryListsEveryDungeonWithVerdict(void) {
    char Dir[160];
    snprintf(Dir, sizeof(Dir), "/tmp/cabal-report-%ld-sum", (long)getpid());
    mkdir(Dir, 0755);
    BotRunResult A, B;
    LoadFixture(FIXTURES_DIR "/old-bug-4104.jsonl", &A, BOT_RUN_COMPLETED);
    LoadFixture(FIXTURES_DIR "/complete.jsonl", &B, BOT_RUN_COMPLETED);
    assert(BotReportWrite(Dir, 4104, &A));
    assert(BotReportWrite(Dir, 4096, &B));
    assert(BotReportWriteSummary(Dir));

    char Path[200];
    snprintf(Path, sizeof(Path), "%s/resumo.md", Dir);
    long Size = 0;
    char* Text = ReadAll(Path, &Size);
    assert(Text);
    assert(strstr(Text, "| Dungeon | Triggers | Gates | Bosses | Itens quest | Conclusão | Veredito | Primeira falha |"));
    assert(strstr(Text, "| 4104 |") && strstr(Text, "FALHA"));
    assert(strstr(Text, "| 4096 |") && strstr(Text, "OK"));
    free(Text);
    BotRunResultFree(&A);
    BotRunResultFree(&B);
}

int main(void) {
    TestOldBugVerdictIsFailureCitingGate();
    TestCompleteDungeonVerdictIsOk();
    TestNoPlanVerdictIsNotImplemented();
    TestIncompleteRunMarksUnexercisedNotFailed();
    TestSummaryListsEveryDungeonWithVerdict();
    return 0;
}
