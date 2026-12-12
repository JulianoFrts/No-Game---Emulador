#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <string.h>

/* DungeonBoost: step = elite base + requested (clamped to dungeon_boost_limit); level from the step table;
   type 1 adds Value*level, type 2 adds Value*level percent of the base. */
static RTRuntimeRef PrepareRuntime(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    struct _RTDungeonBoostData* Boost = &Runtime->DungeonBoost;
    Int32 Levels[] = { 0, 1, 2, 3, 5, 8, 11, 14, 17, 21, 25, 29, 33, 37, 41, 45, 50, 55, 60, 65, 70 };
    Boost->LevelCount = 21;
    memcpy(Boost->Levels, Levels, sizeof(Levels));
    Boost->Formulas[Boost->FormulaCount++] = (struct _RTDungeonBoostFormula){ RUNTIME_DUNGEON_BOOST_PARAM_LEVEL, 1, 1 };
    Boost->Formulas[Boost->FormulaCount++] = (struct _RTDungeonBoostFormula){ RUNTIME_DUNGEON_BOOST_PARAM_HP, 7, 2 };
    Boost->Formulas[Boost->FormulaCount++] = (struct _RTDungeonBoostFormula){ RUNTIME_DUNGEON_BOOST_PARAM_ATTACK_RATE, 120, 1 };
    Boost->Formulas[Boost->FormulaCount++] = (struct _RTDungeonBoostFormula){ RUNTIME_DUNGEON_BOOST_PARAM_EXP, 6, 2 };
    Boost->Formulas[Boost->FormulaCount++] = (struct _RTDungeonBoostFormula){ RUNTIME_DUNGEON_BOOST_PARAM_ATTACK, 4, 2 };
    Boost->Limits[Boost->LimitCount++] = (struct _RTDungeonBoostLimit){ 4276, 3 };
    Boost->Limits[Boost->LimitCount++] = (struct _RTDungeonBoostLimit){ 4119, 5 };
    return Runtime;
}

static void TestStepClampsAndAddsEliteBase(void) {
    RTRuntimeRef Runtime = PrepareRuntime();
    struct _RTDungeonData Normal = { .DungeonID = 4276 };
    struct _RTDungeonData Elite = { .DungeonID = 4119, .IsElite = 1, .EliteDungeonBoost = 10 };
    struct _RTDungeonData Unlisted = { .DungeonID = 4104 };
    assert(RTDungeonBoostStep(Runtime, &Normal, 2) == 2);
    assert(RTDungeonBoostStep(Runtime, &Normal, 9) == 3);
    assert(RTDungeonBoostStep(Runtime, &Normal, -1) == 0);
    assert(RTDungeonBoostStep(Runtime, &Elite, 0) == 10);
    assert(RTDungeonBoostStep(Runtime, &Elite, 7) == 15);
    assert(RTDungeonBoostStep(Runtime, &Unlisted, 4) == 0);
}

static void TestMobScaledByStepLevel(void) {
    RTRuntimeRef Runtime = PrepareRuntime();
    struct _RTMob Mob;
    memset(&Mob, 0, sizeof(Mob));
    Mob.Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 10000;
    Mob.Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 10000;
    Mob.Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK_RATE] = 500;
    Mob.Attributes.Values[RUNTIME_ATTRIBUTE_EXP] = 1000;

    RTMobApplyDungeonBoost(Runtime, &Mob, 4); /* step 4 -> level 5 */

    assert(Mob.BoostLevel == 5);
    assert(Mob.Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] == 13500);
    assert(Mob.Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 13500);
    assert(Mob.Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK_RATE] == 1100);
    assert(Mob.Attributes.Values[RUNTIME_ATTRIBUTE_EXP] == 1300);
    assert(Mob.BoostAttackPercent == 20);
}

static void TestStepZeroChangesNothing(void) {
    RTRuntimeRef Runtime = PrepareRuntime();
    struct _RTMob Mob;
    memset(&Mob, 0, sizeof(Mob));
    Mob.Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 10000;
    RTMobApplyDungeonBoost(Runtime, &Mob, 0);
    assert(Mob.BoostLevel == 0 && Mob.Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] == 10000);
}

int main(void) {
    TestStepClampsAndAddsEliteBase();
    TestMobScaledByStepLevel();
    TestStepZeroChangesNothing();
    return 0;
}
