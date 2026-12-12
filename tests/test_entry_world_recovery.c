#include <assert.h>
#include <stddef.h>
#include "../WorldSvr/EntryWorldRecovery.h"

enum { WORLD_GLOBAL = 0, WORLD_DUNGEON = 1, WORLD_QUEST_DUNGEON = 2 };

static int resolve(int type, const EntryWorldRecoveryCandidate* candidates, int count,
                   int warpCount, EntryWorldRecoveryPosition* position) {
    return EntryWorldRecoveryResolve(type, WORLD_GLOBAL, WORLD_DUNGEON,
        WORLD_QUEST_DUNGEON, candidates, count, warpCount, NULL, position);
}

int main(void) {
    EntryWorldRecoveryPosition position = { 42, 40, 175 };
    const EntryWorldRecoveryCandidate centralReturn = { 10, 30, WORLD_DUNGEON, 146, 236 };
    const EntryWorldRecoveryCandidate desertExit = { 12, 2, WORLD_GLOBAL, 69, 247 };
    assert(resolve(WORLD_GLOBAL, NULL, 0, 0, &position) == ENTRY_WORLD_RECOVERY_KEEP);
    assert(position.WorldID == 42 && position.X == 40 && position.Y == 175);

    EntryWorldRecoveryCandidate choices[] = {
        { 3, 5, WORLD_GLOBAL, 40, 175 }, /* FailWarp */
        { 2, 7, WORLD_GLOBAL, 20, 30 },  /* DeadWarp */
        { 1, 8, WORLD_GLOBAL, 10, 11 },  /* ReturnWarp */
    };
    position = (EntryWorldRecoveryPosition){ 91, 12, 13 };
    assert(resolve(WORLD_QUEST_DUNGEON, choices, 3, 3, &position) == ENTRY_WORLD_RECOVERY_WARP);
    assert(position.WorldID == 5 && position.X == 40 && position.Y == 175);

    /* Invalid fail warp falls through to the next valid source. */
    choices[0].WarpIndex = 0;
    assert(resolve(WORLD_DUNGEON, choices, 3, 3, &position) == ENTRY_WORLD_RECOVERY_WARP);
    assert(position.WorldID == 7 && position.X == 20 && position.Y == 30);

    /* Invalid fail and dead entries fall through to the configured return warp. */
    choices[0].WarpIndex = 4;
    choices[1].WarpIndex = 0;
    assert(resolve(WORLD_DUNGEON, choices, 3, 3, &position) == ENTRY_WORLD_RECOVERY_WARP);
    assert(position.WorldID == 8 && position.X == 10 && position.Y == 11);

    /* Index, destination type, and world-coordinate bounds are all checked. */
    choices[0] = (EntryWorldRecoveryCandidate){ 4, 5, WORLD_GLOBAL, 1, 1 };
    choices[1] = (EntryWorldRecoveryCandidate){ 2, 7, WORLD_DUNGEON, 2, 2 };
    choices[2] = (EntryWorldRecoveryCandidate){ 1, 8, WORLD_GLOBAL, 256, 3 };
    position = (EntryWorldRecoveryPosition){ 91, 12, 13 };
    assert(resolve(WORLD_QUEST_DUNGEON, choices, 3, 3, &position) == ENTRY_WORLD_RECOVERY_REJECT);
    assert(position.WorldID == 91 && position.X == 12 && position.Y == 13);

    choices[2] = (EntryWorldRecoveryCandidate){ 1, 8, WORLD_GLOBAL, 0, 255 };
    assert(resolve(WORLD_QUEST_DUNGEON, choices, 3, 3, &position) == ENTRY_WORLD_RECOVERY_WARP);
    assert(position.WorldID == 8 && position.X == 0 && position.Y == 255);

    /* A missing instance/world exit uses the verified central recovery destination. */
    choices[0] = (EntryWorldRecoveryCandidate){ 869, 177, -1, 80, 108 };
    choices[1] = choices[0];
    choices[2] = choices[0];
    position = (EntryWorldRecoveryPosition){ 176, 80, 108 };
    assert(EntryWorldRecoveryResolve(WORLD_QUEST_DUNGEON, WORLD_GLOBAL, WORLD_DUNGEON,
        WORLD_QUEST_DUNGEON, choices, 3, 879, &desertExit, &position) == ENTRY_WORLD_RECOVERY_WARP);
    assert(position.WorldID == 2 && position.X == 69 && position.Y == 247);

    position = (EntryWorldRecoveryPosition){ 42, 300, 12 };
    assert(resolve(WORLD_GLOBAL, NULL, 0, 0, &position) == ENTRY_WORLD_RECOVERY_REJECT);
    assert(position.WorldID == 42 && position.X == 300 && position.Y == 12);
    assert(resolve(99, choices, 3, 3, &position) == ENTRY_WORLD_RECOVERY_REJECT);
    assert(resolve(WORLD_DUNGEON, NULL, 0, 3, &position) == ENTRY_WORLD_RECOVERY_REJECT);

    position = (EntryWorldRecoveryPosition){ 30, 36, 98 };
    assert(EntryWorldRecoveryResolve(WORLD_DUNGEON, WORLD_GLOBAL, WORLD_DUNGEON,
        WORLD_QUEST_DUNGEON, &centralReturn, 1, 12, &desertExit, &position) == ENTRY_WORLD_RECOVERY_KEEP);
    assert(position.WorldID == 30 && position.X == 36 && position.Y == 98);

    position = (EntryWorldRecoveryPosition){ 29, 13, 16 };
    assert(EntryWorldRecoveryResolve(WORLD_QUEST_DUNGEON, WORLD_GLOBAL, WORLD_DUNGEON,
        WORLD_QUEST_DUNGEON, &centralReturn, 1, 12, &desertExit, &position) == ENTRY_WORLD_RECOVERY_WARP);
    assert(position.WorldID == 30 && position.X == 146 && position.Y == 236);
    return 0;
}
