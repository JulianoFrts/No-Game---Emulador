#include "BotSession.h"
#include "BotRun.h"
#include "BotReport.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    BotSession* Session;
    BotEvents Events;
    Char Directory[512];
} BotLive;

static Bool LiveSend(Void* Context, const Void* Packet) {
    return BotConnSend(&((BotLive*)Context)->Session->World, Packet);
}

static Int32 LivePoll(Void* Context, Int32 TimeoutMs, UInt8** Packet) {
    return BotConnPoll(&((BotLive*)Context)->Session->World, TimeoutMs, Packet);
}

static Bool LivePollEvent(Void* Context, BotEvent* Event) {
    return BotEventsPoll(&((BotLive*)Context)->Events, Event);
}

static Bool LiveLoadGrid(Void* Context, CString Relative, BotGrid* Grid) {
    Char Path[1024];
    snprintf(Path, sizeof(Path), "%s/%s", ((BotLive*)Context)->Directory, Relative);
    return BotGridLoad(Grid, Path);
}

static UInt64 LiveNow(Void* Context) {
    (void)Context;
    struct timespec Now;
    clock_gettime(CLOCK_MONOTONIC, &Now);
    return (UInt64)Now.tv_sec * 1000 + (UInt64)Now.tv_nsec / 1000000;
}

static Void LiveSleep(Void* Context, Int32 Milliseconds) {
    (void)Context;
    usleep((useconds_t)Milliseconds * 1000);
}

/* Most recent "dungeon_entry" for DungeonID in the event log (written by the WorldSvr at startup). */
static Bool FindEntry(CString EventLog, Int32 DungeonID, BotEntry* Entry) {
    FILE* File = fopen(EventLog, "rb");
    if (!File) return false;
    static Char Line[65536];
    Bool Found = false;
    while (fgets(Line, sizeof(Line), File)) {
        if (!strstr(Line, "\"type\":\"dungeon_entry\"") || BotJsonInt(Line, "dungeon", 0) != DungeonID) continue;
        Entry->DungeonID = DungeonID;
        Entry->EntryWorld = (Int32)BotJsonInt(Line, "entry_world", 0);
        Entry->NpcID = (Int32)BotJsonInt(Line, "npc", 0);
        Entry->Order = (Int32)BotJsonInt(Line, "order", 0);
        Entry->EntryItemID = (UInt32)BotJsonInt(Line, "entry_item", 0);
        Found = true;
    }
    fclose(File);
    return Found;
}

/* DungeonBot: headless protocol client that plays emulator dungeons and reports observed behavior.
   Credentials are read only through the named environment variable, never from command-line arguments. */

static Bool SplitHostPort(CString Text, Char* Host, Int32 HostLength, Int32* Port) {
    CString Colon = Text ? strrchr(Text, ':') : NULL;
    if (!Colon || Colon == Text) return false;
    snprintf(Host, (size_t)HostLength, "%.*s", (int)(Colon - Text), Text);
    *Port = atoi(Colon + 1);
    return *Port > 0 && *Port < 65536;
}

static Void PrintUsage(Void) {
    fprintf(stderr,
        "uso: DungeonBot --auth host:port --world host:port --user U --password-env VAR\n"
        "                --server N --channel N --character-id N [--slot N]\n"
        "                [--dungeon ID|--all] [--portal-dungeon ID] [--events FILE] [--out DIR] [--stall-sec 60]\n");
}

int main(int argc, char** argv) {
    static Char AuthHost[256], WorldHost[256];
    BotSessionOptions Options = { 0 };
    CString PasswordVariable = NULL;
    CString EventLog = NULL;
    CString OutDir = NULL;
    Int32 DungeonID = 0, PortalDungeonID = 0, StallSeconds = 60;

    for (Int32 Index = 1; Index < argc; Index++) {
        CString Name = argv[Index];
        CString Value = Index + 1 < argc ? argv[Index + 1] : NULL;
        if (!strcmp(Name, "--all")) { DungeonID = -1; continue; }
        if (!Value) { PrintUsage(); return 2; }
        Index++;
        if (!strcmp(Name, "--auth")) {
            if (!SplitHostPort(Value, AuthHost, sizeof(AuthHost), &Options.Auth.AuthPort)) { PrintUsage(); return 2; }
            Options.Auth.AuthHost = AuthHost;
        } else if (!strcmp(Name, "--world")) {
            if (!SplitHostPort(Value, WorldHost, sizeof(WorldHost), &Options.WorldPort)) { PrintUsage(); return 2; }
            Options.WorldHost = WorldHost;
        } else if (!strcmp(Name, "--user")) Options.Auth.User = Value;
        else if (!strcmp(Name, "--password-env")) PasswordVariable = Value;
        else if (!strcmp(Name, "--server")) Options.Auth.ServerID = atoi(Value);
        else if (!strcmp(Name, "--channel")) Options.Auth.WorldID = atoi(Value);
        else if (!strcmp(Name, "--character-id")) Options.CharacterID = atoi(Value);
        else if (!strcmp(Name, "--slot")) Options.Slot = atoi(Value);
        else if (!strcmp(Name, "--dungeon")) DungeonID = atoi(Value);
        else if (!strcmp(Name, "--portal-dungeon")) {
            Char* End = NULL;
            long ID = strtol(Value, &End, 10);
            if (*End || ID <= 0 || ID > INT32_MAX) { PrintUsage(); return 2; }
            PortalDungeonID = (Int32)ID;
        }
        else if (!strcmp(Name, "--events")) EventLog = Value;
        else if (!strcmp(Name, "--stall-sec")) StallSeconds = atoi(Value);
        else if (!strcmp(Name, "--out")) OutDir = Value;
        else { PrintUsage(); return 2; }
    }

    Options.Auth.Password = PasswordVariable ? getenv(PasswordVariable) : NULL;
    if (!Options.Auth.AuthHost || !Options.WorldHost || !Options.Auth.User || !Options.Auth.Password ||
        Options.Auth.ServerID <= 0 || Options.Auth.WorldID <= 0 || Options.CharacterID <= 0) {
        PrintUsage();
        return 2;
    }

    static BotSession Session;
    Char Error[160] = "";
    if (!BotSessionEnter(&Options, &Session, Error, sizeof(Error))) {
        fprintf(stderr, "falha ao entrar no mundo: %s\n", Error);
        return 1;
    }
    printf("world entered character=%d entity=%u map=%d x=%d y=%d level=%d\n",
        Options.CharacterID, Session.EntitySerial, Session.MapID, Session.X, Session.Y, Session.Level);
    if (getenv("DUNGEONBOT_TRACE_INVENTORY")) {
        static const UInt32 MandaratTickets[] = { 67109013, 67109014, 67109015, 67109016, 67109017, 67109018 };
        printf("inventory_items=%d\n", Session.Inventory.Count);
        for (UInt32 Index = 0; Index < sizeof(MandaratTickets) / sizeof(MandaratTickets[0]); Index++) {
            printf("mandarat_ticket_%u_slot=%d\n", MandaratTickets[Index],
                BotInventoryFindItemSlot(&Session.Inventory, MandaratTickets[Index]));
        }
    }

    if (DungeonID == 0) {
        BotConnClose(&Session.World);
        return 0;
    }
    if (DungeonID < 0 || !EventLog) {
        fprintf(stderr, "--all e o relatório ainda não estão implementados; use --dungeon ID --events ARQUIVO\n");
        BotConnClose(&Session.World);
        return 3;
    }

    static BotLive Live;
    Live.Session = &Session;
    snprintf(Live.Directory, sizeof(Live.Directory), "%s", EventLog);
    Char* Slash = strrchr(Live.Directory, '/');
    if (Slash) *Slash = '\0'; else snprintf(Live.Directory, sizeof(Live.Directory), ".");
    if (!BotEventsOpenForDungeon(&Live.Events, EventLog, Session.EntitySerial, DungeonID)) {
        fprintf(stderr, "EventLog não encontrado: %s\n", EventLog);
        BotConnClose(&Session.World);
        return 1;
    }

    BotEntry Entry;
    Bool HasEntry = FindEntry(EventLog, PortalDungeonID ? PortalDungeonID : DungeonID, &Entry);
    if (HasEntry) Entry.DungeonID = DungeonID;
    Int32 EntryItemSlot = HasEntry ? BotInventoryFindItemSlot(&Session.Inventory, Entry.EntryItemID) : -1;
    if (HasEntry && Entry.EntryItemID) {
        printf("entry_item=%u slot=%d inventory_items=%d\n", Entry.EntryItemID, EntryItemSlot,
            Session.Inventory.Count);
    }
    BotIO IO = { &Live, LiveSend, LivePoll, LivePollEvent, LiveLoadGrid, LiveNow, LiveSleep };
    BotRunOptions RunOptions = { .StallMs = StallSeconds * 1000, .MapID = Session.MapID, .X = Session.X,
        .Y = Session.Y, .EntryItemSlot = EntryItemSlot };
    static BotRunResult Result;
    BotRunDungeon(&IO, &RunOptions, HasEntry ? &Entry : NULL, &Result);

    printf("dungeon=%d resultado=%s detalhe=\"%s\" eventos=%d ataques=%d mortes=%d tempo=%llus\n",
        DungeonID, BotRunReasonName(Result.Reason), Result.Detail, Result.EventCount, Result.Attacks,
        Result.MobsKilled, (unsigned long long)(Result.ElapsedMs / 1000));
    printf("quests: %s | itens_de_quest=%d conversas_npc=%d\n", Result.QuestSummary[0] ? Result.QuestSummary : "nenhuma",
        Result.QuestItemsLooted, Result.NpcTalks);
    for (Int32 Index = 0; Index < Result.EventCount; Index++) printf("  %s\n", Result.Events[Index]);
    if (OutDir && (!BotReportWrite(OutDir, DungeonID, &Result) || !BotReportWriteSummary(OutDir))) {
        fprintf(stderr, "falha ao gravar relatório em %s\n", OutDir);
        BotRunResultFree(&Result);
        BotEventsClose(&Live.Events);
        BotConnClose(&Session.World);
        return 5;
    }
    if (OutDir) printf("relatorio=%s/%d.json\n", OutDir, DungeonID);
    Int32 Code = Result.Reason == BOT_RUN_COMPLETED ? 0 : 4;
    BotRunResultFree(&Result);
    BotEventsClose(&Live.Events);
    BotConnClose(&Session.World);
    return Code;
}
