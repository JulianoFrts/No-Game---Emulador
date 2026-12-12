#pragma once

#include "BotEvents.h"
#include "BotWorld.h"

EXTERN_C_BEGIN

/* Transport seen by the state machine: the real one wraps BotConn/BotEvents, tests use a fake. */
typedef struct {
    Void* Context;
    Bool (*Send)(Void* Context, const Void* Packet);
    Int32 (*Poll)(Void* Context, Int32 TimeoutMs, UInt8** Packet);
    Bool (*PollEvent)(Void* Context, BotEvent* Event);
    Bool (*LoadGrid)(Void* Context, CString RelativePath, BotGrid* Grid);
    UInt64 (*Now)(Void* Context);
    Void (*Sleep)(Void* Context, Int32 Milliseconds);
} BotIO;

typedef struct {
    Int32 StallMs;
    Int32 MapID;
    Int32 X;
    Int32 Y;
    Int32 EntryItemSlot;
} BotRunOptions;

/* From the WorldSvr "dungeon_entry" events. */
typedef struct {
    Int32 DungeonID;
    Int32 EntryWorld;
    Int32 NpcID;
    Int32 Order;
    UInt32 EntryItemID;
} BotEntry;

typedef enum {
    BOT_RUN_COMPLETED = 1,
    BOT_RUN_STALLED,
    BOT_RUN_DISCONNECTED,
    BOT_RUN_ENTRY_REFUSED,
    BOT_RUN_NO_ENTRY,
    BOT_RUN_NO_PLAN,
    BOT_RUN_COMPLETED_NO_COMBAT,
    BOT_RUN_NO_GRID, /* server accepted the end with no attack, kill or quest item: not a real clear */
} BotRunReason;

typedef struct {
    BotRunReason Reason;
    Char Detail[160];       /* last state when it stopped */
    Char* Plan;             /* dungeon_plan line (owned) */
    Char** Events;          /* every observed event line of the instance (owned) */
    Int32 EventCount;
    Int32 EventCapacity;
    Int32 Attacks;
    Int32 MobsKilled;
    Int32 QuestItemsLooted;
    Int32 NpcTalks;
    Char QuestSummary[1024]; /* "quest=status ..." for every dungeon quest of the plan */
    UInt64 ElapsedMs;
} BotRunResult;

CString BotRunReasonName(BotRunReason Reason);
Bool BotRunResultHasEvent(const BotRunResult* Result, CString Type);
Void BotRunResultFree(BotRunResult* Result);

/* Warp to the entrance, enter, clear the instance and end it. Options->MapID/X/Y are updated. */
Void BotRunDungeon(const BotIO* IO, BotRunOptions* Options, const BotEntry* Entry, BotRunResult* Result);

EXTERN_C_END
