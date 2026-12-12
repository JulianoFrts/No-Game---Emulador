#include "OptionsFixture.h"
#include "RuntimeLib/Runtime.h"
#include "WorldSvr/TestBot.h"
#include <string.h>

static void PrepareCharacter(RTCharacterRef Character, Bool TestBotGM) {
    memset(Character, 0, sizeof(*Character));
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 1000;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 1000;
    Character->TestBotGM = TestBotGM;
}

static void TestGMTakesNoDamage(void) {
    static struct _RTCharacter Character;
    PrepareCharacter(&Character, true);
    RTCharacterApplyDamage(NULL, &Character, (RTEntity){ 0 }, 500);
    assert(Character.Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 1000);
    assert(Character.Info.Resource.DiffHP == 0);
}

static void TestNormalTakesDamage(void) {
    static struct _RTCharacter Character;
    PrepareCharacter(&Character, false);
    RTCharacterApplyDamage(NULL, &Character, (RTEntity){ 0 }, 500);
    assert(Character.Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 500);
}

static void TestOneHitKillOnlyForGM(void) {
    LoadOptionsFixture("[TestBot]\nEnabled=1\nOneHitKill=1\n");
    assert(TestBotMobDamage(true, 90000, 120) == 90000);
    assert(TestBotMobDamage(false, 90000, 120) == 120);
}

static void TestOneHitKillDisabled(void) {
    LoadOptionsFixture("[TestBot]\nEnabled=1\nOneHitKill=0\n");
    assert(TestBotMobDamage(true, 90000, 120) == 120);
}

static void TestOneHitKillNeedsEnabled(void) {
    LoadOptionsFixture("[TestBot]\nEnabled=0\nOneHitKill=1\n");
    assert(TestBotMobDamage(true, 90000, 120) == 120);
}

int main(void) {
    TestGMTakesNoDamage();
    TestNormalTakesDamage();
    TestOneHitKillOnlyForGM();
    TestOneHitKillDisabled();
    TestOneHitKillNeedsEnabled();
    return 0;
}
