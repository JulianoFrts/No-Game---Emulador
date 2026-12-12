#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <string.h>

/* A mission gate (SpawnDefault=1) must appear when the instance starts; only after its scripted death
   (IsPermanentDeath, set by RTWorldDespawnMob for gates) it must stay gone. Regression 13/11: the 12/11
   respawn fix blocked the first spawn too, so 4104 gates never existed and wave 2 never started. */
static void TestGateSpawnsOnceThenStaysDead(void) {
    struct _RTMob Gate;
    memset(&Gate, 0, sizeof(Gate));
    Gate.Spawn.SpawnDefault = 1;
    Gate.Spawn.MissionGate = 1;
    Gate.RemainingSpawnCount = 1;
    assert(RTMobCanRespawn(&Gate));

    Gate.IsPermanentDeath = true;
    assert(!RTMobCanRespawn(&Gate));
}

static void TestNonDefaultGateWaitsForScript(void) {
    struct _RTMob Gate;
    memset(&Gate, 0, sizeof(Gate));
    Gate.Spawn.SpawnDefault = 0;
    Gate.Spawn.MissionGate = 1;
    Gate.IsInfiniteSpawn = true;
    assert(!RTMobCanRespawn(&Gate));
}

int main(void) {
    TestGateSpawnsOnceThenStaysDead();
    TestNonDefaultGateWaitsForScript();
    for (Int32 Dungeon = 4111; Dungeon <= 4117; Dungeon++) {
        Bool IsArena = Dungeon <= 4116;
        assert(RTDungeonIsChaosEntranceGate(Dungeon, 0) == IsArena);
        assert(!RTDungeonIsChaosEntranceGate(Dungeon, 1));
        assert(RTDungeonChaosEntranceBlocksExit(Dungeon, 111, 113) == IsArena);
        assert(!RTDungeonChaosEntranceBlocksExit(Dungeon, 113, 111));
        assert(RTDungeonChaosEntranceBlocksAttack(Dungeon, 0, 112) == IsArena);
        assert(!RTDungeonChaosEntranceBlocksAttack(Dungeon, 0, 113));
        assert(!RTDungeonChaosEntranceBlocksAttack(Dungeon, 1, 111));
    }
    assert(RTDungeonIsChaosEntranceGate(4348, 0));
    assert(RTDungeonChaosEntranceBlocksExit(4348, 112, 113));
    assert(!RTDungeonChaosEntranceBlocksExit(4348, 112, 110));
    return 0;
}
