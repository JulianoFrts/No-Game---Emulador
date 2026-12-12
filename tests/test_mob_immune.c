#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <string.h>

/* cabal.enc <mission_immune id target>: the target (Locomotiva gate 8) takes no hit while the guard (mob 52, Stealky)
   is alive; once the guard dies the target can be broken, and it is immune again if the guard respawns. */
static void TestGateImmuneWhileGuardAlive(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->ImmuneLinkCount = 1;
    World->ImmuneLinks[0].GuardIndex = 52;
    World->ImmuneLinks[0].TargetIndex = 8;

    RTMobRef Gate = RTMobTableAppend(&World->MobTable);
    Gate->ID.EntityIndex = 8;
    Gate->IsSpawned = true;
    RTMobRef Guard = RTMobTableAppend(&World->MobTable);
    Guard->ID.EntityIndex = 52;
    Guard->IsSpawned = true;
    Guard->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 1000;
    RTMobRef Other = RTMobTableAppend(&World->MobTable);
    Other->ID.EntityIndex = 30;
    Other->IsSpawned = true;

    assert(RTWorldMobIsImmune(Runtime, World, Gate));
    assert(!RTWorldMobIsImmune(Runtime, World, Other));
    assert(!RTWorldMobIsImmune(Runtime, World, Guard));

    Guard->IsDead = true;
    Guard->IsSpawned = false;
    assert(!RTWorldMobIsImmune(Runtime, World, Gate));

    Guard->IsDead = false;
    Guard->IsSpawned = true;
    assert(RTWorldMobIsImmune(Runtime, World, Gate));

    /* Venomarakia (22/11): o golpe que zera a Hexia ja tira a imunidade, sem esperar o tick que tira o mob do mundo; a cada
       leva renascida a imunidade volta */
    Guard->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 0;
    Guard->IsKilled = true;
    assert(!RTWorldMobIsImmune(Runtime, World, Gate) && !RTWorldMobImmuneGuard(Runtime, World, Gate));
    Guard->IsKilled = false;
    Guard->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 1000;
    assert(RTWorldMobIsImmune(Runtime, World, Gate) && RTWorldMobImmuneGuard(Runtime, World, Gate) == Guard);
}

int main(void) {
    TestGateImmuneWhileGuardAlive();
    return 0;
}
