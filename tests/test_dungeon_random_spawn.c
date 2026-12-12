#include "RuntimeLib/Runtime.h"
#include <assert.h>

/* [RandomSpawn] (MissionDungeon2.scp): a group of TgtAction=10 candidates spawns only Min..Max of them. */
static Int32 Bits(UInt64 Mask) {
    Int32 Count = 0;
    for (; Mask; Mask &= Mask - 1) Count++;
    return Count;
}

static void TestPicksBetweenMinAndMaxWithinCandidates(void) {
    Int32 Seed = 1234;
    Bool SawMin = false, SawMax = false;
    for (Int32 Round = 0; Round < 500; Round++) {
        UInt64 Mask = RTDungeonRandomSpawnMask(&Seed, 12, 9, 12);
        Int32 Count = Bits(Mask);
        assert(Count >= 9 && Count <= 12);
        assert((Mask >> 12) == 0);
        SawMin |= Count == 9;
        SawMax |= Count == 12;
    }
    assert(SawMin && SawMax);
}

static void TestClampsToCandidateCount(void) {
    Int32 Seed = 7;
    assert(Bits(RTDungeonRandomSpawnMask(&Seed, 5, 9, 12)) == 5);
    assert(RTDungeonRandomSpawnMask(&Seed, 0, 1, 2) == 0);
}

int main(void) {
    TestPicksBetweenMinAndMaxWithinCandidates();
    TestClampsToCandidateCount();
    return 0;
}
