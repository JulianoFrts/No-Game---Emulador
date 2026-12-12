#pragma once

/* Pure validation for a saved world position before character initialization. */
typedef struct _EntryWorldRecoveryCandidate {
    int WarpIndex; /* one based, as stored by world/dungeon data */
    int WorldID;
    int WorldType;
    int X;
    int Y;
} EntryWorldRecoveryCandidate;

typedef struct _EntryWorldRecoveryPosition {
    int WorldID;
    int X;
    int Y;
} EntryWorldRecoveryPosition;

enum {
    ENTRY_WORLD_RECOVERY_REJECT = 0,
    ENTRY_WORLD_RECOVERY_KEEP = 1,
    ENTRY_WORLD_RECOVERY_WARP = 2,
};

enum {
    ENTRY_WORLD_TELEPORT_CENTER = 30,
    ENTRY_WORLD_TELEPORT_CENTER_DESERT_EXIT = 12,
};

/*
 * Global maps are retained unchanged. Prefer the configured dungeon and world
 * exits. If those exits are unavailable, use the verified desert exit from the
 * Teleport Center so an expired or missing instance cannot strand the character.
 */
static inline int EntryWorldRecoveryResolve(
    int savedWorldType,
    int globalWorldType,
    int dungeonWorldType,
    int questDungeonWorldType,
    const EntryWorldRecoveryCandidate* candidates,
    int candidateCount,
    int warpIndexCount,
    const EntryWorldRecoveryCandidate* centralExit,
    EntryWorldRecoveryPosition* position
) {
    if (!position) return ENTRY_WORLD_RECOVERY_REJECT;

    if (savedWorldType == globalWorldType || position->WorldID == ENTRY_WORLD_TELEPORT_CENTER) {
        if (position->WorldID < 0 || position->WorldID >= 256 ||
            position->X < 0 || position->X >= 256 ||
            position->Y < 0 || position->Y >= 256) {
            return ENTRY_WORLD_RECOVERY_REJECT;
        }
        return ENTRY_WORLD_RECOVERY_KEEP;
    }

    if (savedWorldType != dungeonWorldType && savedWorldType != questDungeonWorldType) {
        return ENTRY_WORLD_RECOVERY_REJECT;
    }
    if (!candidates || candidateCount < 0) candidateCount = 0;
    for (int i = 0; i < candidateCount; ++i) {
        const EntryWorldRecoveryCandidate* candidate = &candidates[i];
        if (candidate->WarpIndex < 1 || candidate->WarpIndex > warpIndexCount) continue;
        if (candidate->WorldType != globalWorldType && candidate->WorldID != ENTRY_WORLD_TELEPORT_CENTER) continue;
        if (candidate->WorldID < 0 || candidate->WorldID >= 256 ||
            candidate->X < 0 || candidate->X >= 256 ||
            candidate->Y < 0 || candidate->Y >= 256) continue;

        position->WorldID = candidate->WorldID;
        position->X = candidate->X;
        position->Y = candidate->Y;
        return ENTRY_WORLD_RECOVERY_WARP;
    }

    if (centralExit && centralExit->WarpIndex >= 1 && centralExit->WarpIndex <= warpIndexCount &&
        centralExit->WorldType == globalWorldType && centralExit->WorldID >= 0 && centralExit->WorldID < 256 &&
        centralExit->X >= 0 && centralExit->X < 256 && centralExit->Y >= 0 && centralExit->Y < 256) {
        position->WorldID = centralExit->WorldID;
        position->X = centralExit->X;
        position->Y = centralExit->Y;
        return ENTRY_WORLD_RECOVERY_WARP;
    }
    return ENTRY_WORLD_RECOVERY_REJECT;
}
