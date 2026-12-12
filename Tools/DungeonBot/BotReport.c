#include "BotReport.h"
#include "BotEvents.h"
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define REPORT_MAX_EXPECTED 256
#define REPORT_LINE_SIZE 65536

typedef struct {
    Int32 Values[REPORT_MAX_EXPECTED];
    Int32 Count;
} ReportIDs;

static Void ReportSetFirstFailure(Char* Buffer, size_t Capacity, CString Format, ...) {
    if (Buffer[0]) return;
    va_list Arguments;
    va_start(Arguments, Format);
    vsnprintf(Buffer, Capacity, Format, Arguments);
    va_end(Arguments);
}

static const char* ReportFindArray(CString Json, CString Key) {
    const char* Cursor = Json ? BotJsonFind(Json, Key) : NULL;
    while (Cursor && (*Cursor == ' ' || *Cursor == '\t' || *Cursor == '\r' || *Cursor == '\n')) Cursor++;
    return Cursor && *Cursor == '[' ? Cursor + 1 : NULL;
}

/* Copies a complete JSON object from an array without depending on member order. */
static Bool ReportNextObject(const char** Cursor, Char* Out, size_t Capacity) {
    const char* Start = *Cursor;
    while (*Start && (*Start == ' ' || *Start == '\t' || *Start == '\r' || *Start == '\n' || *Start == ',')) Start++;
    if (!*Start || *Start == ']') { *Cursor = Start; return false; }
    if (*Start != '{') { *Cursor = Start + 1; return false; }

    const char* End = Start;
    Int32 Depth = 0;
    Bool InString = false, Escaped = false;
    for (; *End; End++) {
        Char C = *End;
        if (InString) {
            if (Escaped) Escaped = false;
            else if (C == '\\') Escaped = true;
            else if (C == '"') InString = false;
            continue;
        }
        if (C == '"') InString = true;
        else if (C == '{') Depth++;
        else if (C == '}' && --Depth == 0) { End++; break; }
    }
    if (Depth != 0) { *Cursor = Start + strlen(Start); return false; }
    size_t Length = (size_t)(End - Start);
    if (!Capacity || Length >= Capacity) { *Cursor = End; return false; }
    memcpy(Out, Start, Length);
    Out[Length] = '\0';
    *Cursor = End;
    return true;
}

static ReportIDs ReportReadNumberArray(CString Json, CString Key) {
    ReportIDs Result = { 0 };
    const char* Cursor = ReportFindArray(Json, Key);
    if (!Cursor) return Result;
    while (*Cursor && *Cursor != ']' && Result.Count < REPORT_MAX_EXPECTED) {
        char* End = NULL;
        long Value = strtol(Cursor, &End, 10);
        if (End == Cursor) { Cursor++; continue; }
        Result.Values[Result.Count++] = (Int32)Value;
        Cursor = End;
    }
    return Result;
}

static ReportIDs ReportReadObjectIDArray(CString Json, CString ArrayKey, CString IDKey) {
    ReportIDs Result = { 0 };
    const char* Cursor = ReportFindArray(Json, ArrayKey);
    Char Object[2048];
    while (Cursor && *Cursor && *Cursor != ']' && Result.Count < REPORT_MAX_EXPECTED) {
        const char* Before = Cursor;
        if (!ReportNextObject(&Cursor, Object, sizeof(Object))) {
            if (Cursor == Before || !*Cursor || *Cursor == ']') break;
            continue;
        }
        Int64 Value = BotJsonInt(Object, IDKey, INT64_MIN);
        if (Value >= INT32_MIN && Value <= INT32_MAX) Result.Values[Result.Count++] = (Int32)Value;
    }
    return Result;
}

static Bool ReportEventHasValue(const BotRunResult* Result, CString Type, CString Key, Int32 Value) {
    for (Int32 Index = 0; Index < Result->EventCount; Index++) {
        CString Line = Result->Events[Index];
        if (Line && strstr(Line, Type) && BotJsonInt(Line, Key, INT64_MIN) == Value) return true;
    }
    return false;
}

static Bool ReportGateIsOpenAtEnd(const BotRunResult* Result, Int32 MobID) {
    Bool Seen = false, Open = false;
    for (Int32 Index = 0; Index < Result->EventCount; Index++) {
        CString Line = Result->Events[Index];
        if (!Line || BotJsonInt(Line, "mob", INT64_MIN) != MobID) continue;
        if (strstr(Line, "\"type\":\"gate_open\"")) { Seen = true; Open = true; }
        else if (strstr(Line, "\"type\":\"gate_close\"")) { Seen = true; Open = false; }
    }
    return Seen && Open;
}

static ReportIDs ReportReadQuestItems(CString Plan) {
    ReportIDs Items = { 0 };
    const char* Quests = ReportFindArray(Plan, "quests");
    Char Quest[8192];
    while (Quests && *Quests && *Quests != ']' && Items.Count < REPORT_MAX_EXPECTED) {
        const char* Before = Quests;
        if (!ReportNextObject(&Quests, Quest, sizeof(Quest))) {
            if (Quests == Before || !*Quests || *Quests == ']') break;
            continue;
        }
        const char* Cursor = ReportFindArray(Quest, "items");
        Char Item[512];
        while (Cursor && *Cursor && *Cursor != ']' && Items.Count < REPORT_MAX_EXPECTED) {
            const char* ItemBefore = Cursor;
            if (!ReportNextObject(&Cursor, Item, sizeof(Item))) {
                if (Cursor == ItemBefore || !*Cursor || *Cursor == ']') break;
                continue;
            }
            Int64 ID = BotJsonInt(Item, "item", INT64_MIN);
            if (ID >= INT32_MIN && ID <= INT32_MAX) Items.Values[Items.Count++] = (Int32)ID;
        }
    }
    return Items;
}

static Void ReportJsonString(FILE* File, const Char* Value) {
    fputc('"', File);
    for (const unsigned char* Cursor = (const unsigned char*)(Value ? Value : ""); *Cursor; Cursor++) {
        switch (*Cursor) {
            case '"': fputs("\\\"", File); break;
            case '\\': fputs("\\\\", File); break;
            case '\n': fputs("\\n", File); break;
            case '\r': fputs("\\r", File); break;
            case '\t': fputs("\\t", File); break;
            default: if (*Cursor < 0x20) fprintf(File, "\\u%04x", *Cursor); else fputc(*Cursor, File);
        }
    }
    fputc('"', File);
}

static Bool ReportMakeDirectory(CString Path) {
    if (mkdir(Path, 0755) == 0 || errno == EEXIST) return true;
    return false;
}

static Bool ReportReasonIsComplete(BotRunReason Reason) {
    return Reason == BOT_RUN_COMPLETED;
}

Bool BotReportWrite(CString OutDir, Int32 DungeonID, const BotRunResult* Result) {
    if (!OutDir || !OutDir[0] || DungeonID <= 0 || !Result || !ReportMakeDirectory(OutDir)) return false;

    Char Path[1024];
    if (snprintf(Path, sizeof(Path), "%s/%d.json", OutDir, DungeonID) >= (Int32)sizeof(Path)) return false;
    FILE* File = fopen(Path, "wb");
    if (!File) return false;

    const Bool HasPlan = Result->Plan && Result->Plan[0];
    ReportIDs Triggers = ReportReadObjectIDArray(Result->Plan, "triggers", "trigger");
    ReportIDs Gates = ReportReadNumberArray(Result->Plan, "gates");
    ReportIDs Bosses = ReportReadNumberArray(Result->Plan, "bosses");
    ReportIDs Items = ReportReadQuestItems(Result->Plan);
    Int32 SeenTriggers = 0, SeenGates = 0, SeenBosses = 0, SeenItems = 0;
    Char FirstFailure[256] = "";
    const Bool Complete = ReportReasonIsComplete(Result->Reason);

    if (HasPlan) {
        for (Int32 Index = 0; Index < Triggers.Count; Index++) {
            if (ReportEventHasValue(Result, "\"type\":\"trigger_fired\"", "trigger", Triggers.Values[Index])) SeenTriggers++;
            else if (Complete) ReportSetFirstFailure(FirstFailure, sizeof(FirstFailure), "trigger %d nao disparou", Triggers.Values[Index]);
        }
        for (Int32 Index = 0; Index < Gates.Count; Index++) {
            if (ReportGateIsOpenAtEnd(Result, Gates.Values[Index])) SeenGates++;
            else if (Complete) ReportSetFirstFailure(FirstFailure, sizeof(FirstFailure), "gate mob=%d nao permaneceu aberto", Gates.Values[Index]);
        }
        for (Int32 Index = 0; Index < Bosses.Count; Index++) {
            if (ReportEventHasValue(Result, "\"type\":\"mob_kill\"", "mob", Bosses.Values[Index])) SeenBosses++;
            else if (Complete) ReportSetFirstFailure(FirstFailure, sizeof(FirstFailure), "boss mob=%d nao derrotado", Bosses.Values[Index]);
        }
        for (Int32 Index = 0; Index < Items.Count; Index++) {
            if (ReportEventHasValue(Result, "\"type\":\"quest_item_loot\"", "item", Items.Values[Index])) SeenItems++;
            else if (Complete) ReportSetFirstFailure(FirstFailure, sizeof(FirstFailure), "item de quest %d nao obtido", Items.Values[Index]);
        }
    }

    Bool EntryRefusedBeforePlan = !HasPlan && Result->Reason == BOT_RUN_ENTRY_REFUSED;
    if (EntryRefusedBeforePlan) ReportSetFirstFailure(FirstFailure, sizeof(FirstFailure), "entrada recusada antes de obter plano/telemetria");
    CString Verdict = !HasPlan ? (EntryRefusedBeforePlan ? "NAO_VALIDADO" : "NAO_IMPLEMENTADO")
        : FirstFailure[0] ? "FALHA" : Complete ? "OK" : "INCOMPLETO";
    CString Conclusion = !HasPlan ? (EntryRefusedBeforePlan ? "NAO_VALIDADO" : "NAO_IMPLEMENTADO")
        : Complete ? (FirstFailure[0] ? "FALHA" : "OK") : "INCOMPLETO";
    CString TriggerStatus = !HasPlan ? "nao_disponivel" : "";
    Char TriggerText[48], GateText[48], BossText[48], ItemText[48];
    if (TriggerStatus[0]) snprintf(TriggerText, sizeof(TriggerText), "%s", TriggerStatus);
    else if (!Complete && Triggers.Count) snprintf(TriggerText, sizeof(TriggerText), "%d/%d (nao_exercitado)", SeenTriggers, Triggers.Count);
    else snprintf(TriggerText, sizeof(TriggerText), "%d/%d", SeenTriggers, Triggers.Count);
    if (!Complete && Gates.Count && !SeenGates) snprintf(GateText, sizeof(GateText), "%d/%d (nao_exercitado)", SeenGates, Gates.Count);
    else snprintf(GateText, sizeof(GateText), "%d/%d", SeenGates, Gates.Count);
    if (!Complete && Bosses.Count && !SeenBosses) snprintf(BossText, sizeof(BossText), "%d/%d (nao_exercitado)", SeenBosses, Bosses.Count);
    else snprintf(BossText, sizeof(BossText), "%d/%d", SeenBosses, Bosses.Count);
    if (!Complete && Items.Count && !SeenItems) snprintf(ItemText, sizeof(ItemText), "%d/%d (nao_exercitado)", SeenItems, Items.Count);
    else snprintf(ItemText, sizeof(ItemText), "%d/%d", SeenItems, Items.Count);

    fputs("{\n  \"dungeon\":", File); fprintf(File, "%d", DungeonID);
    fputs(",\n  \"verdict\":", File); ReportJsonString(File, Verdict);
    fputs(",\n  \"execution_status\":", File); ReportJsonString(File, BotRunReasonName(Result->Reason));
    fputs(",\n  \"detail\":", File); ReportJsonString(File, Result->Detail);
    fputs(",\n  \"triggers\":", File); ReportJsonString(File, TriggerText);
    fputs(",\n  \"gates\":", File); ReportJsonString(File, GateText);
    fputs(",\n  \"bosses\":", File); ReportJsonString(File, BossText);
    fputs(",\n  \"quest_items\":", File); ReportJsonString(File, ItemText);
    fputs(",\n  \"conclusion\":", File); ReportJsonString(File, Conclusion);
    fputs(",\n  \"first_failure\":", File);
    if (FirstFailure[0]) ReportJsonString(File, FirstFailure); else fputs("null", File);
    fprintf(File, ",\n  \"attacks\":%d,\n  \"mobs_killed\":%d,\n  \"event_count\":%d,\n  \"elapsed_ms\":%llu\n}\n",
        Result->Attacks, Result->MobsKilled, Result->EventCount, (unsigned long long)Result->ElapsedMs);
    Bool Success = fclose(File) == 0;
    return Success;
}

static CString ReportReadJsonString(CString Json, CString Key, Char* Out, size_t Capacity) {
    const char* Cursor = BotJsonFind(Json, Key);
    if (!Cursor || *Cursor != '"' || !Capacity) { if (Capacity) Out[0] = '\0'; return NULL; }
    Cursor++;
    size_t Used = 0;
    while (*Cursor && *Cursor != '"' && Used + 1 < Capacity) {
        if (*Cursor == '\\' && Cursor[1]) Cursor++;
        Out[Used++] = *Cursor++;
    }
    Out[Used] = '\0';
    return Out;
}

Bool BotReportWriteSummary(CString OutDir) {
    if (!OutDir || !OutDir[0]) return false;
    Char Path[1024];
    if (snprintf(Path, sizeof(Path), "%s/resumo.md", OutDir) >= (Int32)sizeof(Path)) return false;
    FILE* Summary = fopen(Path, "wb");
    if (!Summary) return false;
    fputs("# Resultado dos testes de dungeon\n\n| Dungeon | Triggers | Gates | Bosses | Itens quest | Conclusão | Veredito | Primeira falha |\n|---:|---:|---:|---:|---:|---|---|---|\n", Summary);

    DIR* Directory = opendir(OutDir);
    if (!Directory) { fclose(Summary); return false; }
    struct dirent* Entry;
    Bool Success = true;
    while ((Entry = readdir(Directory))) {
        size_t NameLength = strlen(Entry->d_name);
        if (NameLength < 6 || strcmp(Entry->d_name + NameLength - 5, ".json") != 0) continue;
        Char ReportPath[1200], Text[REPORT_LINE_SIZE];
        if (snprintf(ReportPath, sizeof(ReportPath), "%s/%s", OutDir, Entry->d_name) >= (Int32)sizeof(ReportPath)) continue;
        FILE* Report = fopen(ReportPath, "rb");
        if (!Report) { Success = false; continue; }
        size_t Read = fread(Text, 1, sizeof(Text) - 1, Report);
        Text[Read] = '\0';
        fclose(Report);

        Char TriggersText[64], GatesText[64], BossesText[64], ItemsText[64];
        Char ConclusionText[64], VerdictText[64], FailureText[256];
        ReportReadJsonString(Text, "triggers", TriggersText, sizeof(TriggersText));
        ReportReadJsonString(Text, "gates", GatesText, sizeof(GatesText));
        ReportReadJsonString(Text, "bosses", BossesText, sizeof(BossesText));
        ReportReadJsonString(Text, "quest_items", ItemsText, sizeof(ItemsText));
        ReportReadJsonString(Text, "conclusion", ConclusionText, sizeof(ConclusionText));
        ReportReadJsonString(Text, "verdict", VerdictText, sizeof(VerdictText));
        if (!ReportReadJsonString(Text, "first_failure", FailureText, sizeof(FailureText))) snprintf(FailureText, sizeof(FailureText), "-");
        fprintf(Summary, "| %.*s | %s | %s | %s | %s | %s | %s | %s |\n",
            (int)(NameLength - 5), Entry->d_name, TriggersText, GatesText, BossesText, ItemsText,
            ConclusionText, VerdictText, FailureText[0] ? FailureText : "-");
    }
    closedir(Directory);
    if (fclose(Summary) != 0) Success = false;
    return Success;
}
