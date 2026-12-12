#pragma once

#include "CoreLib/Base.h"

EXTERN_C_BEGIN

typedef struct {
    Int32 Width;
    Int32 Height;
    UInt8* Blocked;
} BotGrid;

typedef struct {
    Int16 X;
    Int16 Y;
} BotPoint;

Bool BotGridInit(BotGrid* Grid, Int32 Width, Int32 Height);
/* Tile dump written by the WorldSvr (RTDungeonDumpTiles): UInt32 W, UInt32 H, W*H bytes (1 = wall). */
Bool BotGridLoad(BotGrid* Grid, CString Path);
Void BotGridFree(BotGrid* Grid);
Void BotGridSetBlocked(BotGrid* Grid, Int32 X, Int32 Y, Bool Blocked);
/* Outside the grid counts as blocked. */
Bool BotGridIsBlocked(const BotGrid* Grid, Int32 X, Int32 Y);

/* Chebyshev distance <= Range. */
Bool BotPathWithinRange(Int32 X, Int32 Y, Int32 TargetX, Int32 TargetY, Int32 Range);

/* A* over 8 directions without cutting wall corners. Fills Out with the steps after the start,
   ending on the first tile within Range of the target. 0 = already in range or no path. */
Int32 BotPathFind(const BotGrid* Grid, Int32 StartX, Int32 StartY, Int32 TargetX, Int32 TargetY, Int32 Range,
    BotPoint* Out, Int32 Max);

EXTERN_C_END
