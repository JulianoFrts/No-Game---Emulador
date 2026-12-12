#pragma once

#include "BotRun.h"

EXTERN_C_BEGIN

/* Writes <OutDir>/<DungeonID>.json: expected (dungeon_plan) vs observed (Result->Events) per
   trigger/gate/boss/quest item, plus the overall verdict. */
Bool BotReportWrite(CString OutDir, Int32 DungeonID, const BotRunResult* Result);

/* Scans every <OutDir>/*.json this call wrote and (re)builds <OutDir>/resumo.md. */
Bool BotReportWriteSummary(CString OutDir);

EXTERN_C_END
