#pragma once

#include "Base.h"

EXTERN_C_BEGIN

/* Test bot expectations for a dungeon instance: writes a "dungeon_plan" event (triggers, gates,
   bosses, mobs, pattern parts) and the instance tile grid next to the event log. No-op when the
   event log is closed. */
Void RTDungeonDumpPlan(RTRuntimeRef Runtime, RTWorldRef World);

/* One "dungeon_entry" event per quest-dungeon/dungeon warp: entry world, portal NPC and the order the
   EP42 client sends in C2S WARP. Written once at startup so the bot can reach any dungeon. */
Void RTDungeonDumpEntries(RTRuntimeRef Runtime);

/* One "dungeon_summary" event per loaded dungeon definition: spawn/trigger/action/gate counts and
   each pattern part objective ("<pp>:m<species>x<required>" / "<pp>:n<npc>"), with the legacy
   species:required form already normalized. Lets the official data be compared with what the
   server really loaded. */
Void RTDungeonDumpSummaries(RTRuntimeRef Runtime);

/* One "quest_summary" event per loaded quest: type, party flag, level, mission mobs ("species:count"),
   items (raw values), dungeons, dungeon entries and NPC set size. Compared with the official Quest.scp. */
Void RTQuestDumpSummaries(RTRuntimeRef Runtime);

/* Rewrites the instance tile dump (after a gate opens or closes). */
Void RTDungeonRefreshTiles(RTRuntimeRef Runtime, RTWorldRef World);

/* UInt32 Width, UInt32 Height, then Width*Height bytes: 1 = wall, 0 = walkable. */
Bool RTDungeonDumpTiles(RTWorldRef World, CString Path);

EXTERN_C_END
