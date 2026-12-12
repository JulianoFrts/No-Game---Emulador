#include "Tools/DungeonBot/BotPath.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void TestPathPassesThroughGap(void) {
    BotGrid Grid;
    assert(BotGridInit(&Grid, 10, 5));
    for (Int32 Y = 0; Y < 5; Y++) BotGridSetBlocked(&Grid, 5, Y, true);
    BotGridSetBlocked(&Grid, 5, 2, false);

    BotPoint Path[64];
    Int32 Count = BotPathFind(&Grid, 1, 0, 9, 4, 0, Path, 64);
    assert(Count > 0);
    assert(Path[Count - 1].X == 9 && Path[Count - 1].Y == 4);
    Bool ThroughGap = false;
    for (Int32 Index = 0; Index < Count; Index++) {
        assert(!BotGridIsBlocked(&Grid, Path[Index].X, Path[Index].Y));
        if (Path[Index].X == 5) ThroughGap = Path[Index].Y == 2;
    }
    assert(ThroughGap);
    BotGridFree(&Grid);
}

static void TestFullWallHasNoPath(void) {
    BotGrid Grid;
    assert(BotGridInit(&Grid, 10, 5));
    for (Int32 Y = 0; Y < 5; Y++) BotGridSetBlocked(&Grid, 5, Y, true);
    BotPoint Path[64];
    assert(BotPathFind(&Grid, 1, 1, 9, 1, 0, Path, 64) == 0);
    BotGridFree(&Grid);
}

static void TestRangeStopsNextToTarget(void) {
    BotGrid Grid;
    assert(BotGridInit(&Grid, 20, 20));
    BotPoint Path[64];
    Int32 Count = BotPathFind(&Grid, 0, 0, 10, 0, 2, Path, 64);
    assert(Count == 8);
    assert(Path[Count - 1].X == 8 && Path[Count - 1].Y == 0);
    assert(BotPathFind(&Grid, 9, 0, 10, 0, 2, Path, 64) == 0 && BotPathWithinRange(9, 0, 10, 0, 2));
    BotGridFree(&Grid);
}

static void TestNoCornerCutting(void) {
    BotGrid Grid;
    assert(BotGridInit(&Grid, 3, 3));
    BotGridSetBlocked(&Grid, 1, 0, true);
    BotGridSetBlocked(&Grid, 0, 1, true);
    BotPoint Path[16];
    assert(BotPathFind(&Grid, 0, 0, 1, 1, 0, Path, 16) == 0);
    BotGridFree(&Grid);
}

static void TestLoadsServerTileDump(void) {
    char Path[160];
    snprintf(Path, sizeof(Path), "/tmp/cabal-bot-grid-%ld.bin", (long)getpid());
    FILE* File = fopen(Path, "wb");
    UInt32 Size[2] = { 4, 4 };
    UInt8 Cells[16] = { 0 };
    Cells[1 + 2 * 4] = 1;
    fwrite(Size, sizeof(Size), 1, File);
    fwrite(Cells, sizeof(Cells), 1, File);
    fclose(File);

    BotGrid Grid;
    assert(BotGridLoad(&Grid, Path));
    assert(Grid.Width == 4 && Grid.Height == 4);
    assert(BotGridIsBlocked(&Grid, 1, 2));
    assert(!BotGridIsBlocked(&Grid, 2, 1));
    assert(BotGridIsBlocked(&Grid, -1, 0) && BotGridIsBlocked(&Grid, 4, 0));
    BotGridFree(&Grid);
    unlink(Path);
    assert(!BotGridLoad(&Grid, "/nonexistent/grid.bin"));
}

int main(void) {
    TestPathPassesThroughGap();
    TestFullWallHasNoPath();
    TestRangeStopsNextToTarget();
    TestNoCornerCutting();
    TestLoadsServerTileDump();
    return 0;
}
