#include "OptionsFixture.h"
#include "WorldSvr/TestBot.h"

static void TestDisabledRejectsAll(void) {
    LoadOptionsFixture("[TestBot]\nEnabled=0\nAccountIDs=7\n");
    assert(!TestBotIsAccount(7));
}

static void TestListedAccount(void) {
    LoadOptionsFixture("[TestBot]\nEnabled=1\nAccountIDs=3,7,12\n");
    assert(TestBotIsAccount(7));
    assert(TestBotIsAccount(12));
    assert(!TestBotIsAccount(8));
    assert(!TestBotIsAccount(1));
}

static void TestEmptyList(void) {
    LoadOptionsFixture("[TestBot]\nEnabled=1\nAccountIDs=\n");
    assert(!TestBotIsAccount(0));
    assert(!TestBotIsAccount(7));
}

static void TestWhitespace(void) {
    LoadOptionsFixture("[TestBot]\nEnabled=1\nAccountIDs= 3 , 7\n");
    assert(TestBotIsAccount(3));
    assert(TestBotIsAccount(7));
}

static void TestTelemetryAllowlistIndependentOfTestBot(void) {
    LoadOptionsFixture("[TestBot]\nEnabled=0\nAccountIDs=7\nTelemetryAccountIDs=3, 7, 12\n");
    assert(!TestBotIsAccount(7));
    assert(TestBotIsTelemetryAccount(3));
    assert(TestBotIsTelemetryAccount(7));
    assert(TestBotIsTelemetryAccount(12));
    assert(!TestBotIsTelemetryAccount(8));
    assert(!TestBotIsTelemetryAccount(0));
}

static void TestDefaults(void) {
    LoadOptionsFixture("[WorldSvr]\n");
    assert(ServerOptionsGet()->TestBotEnabled == 0);
    assert(ServerOptionsGet()->TestBotOneHitKill == 1);
    assert(ServerOptionsGet()->TestBotEventLog[0] == '\0');
    assert(ServerOptionsGet()->TestBotTelemetryAccountIDs[0] == '\0');
}

int main(void) {
    TestDisabledRejectsAll();
    TestListedAccount();
    TestEmptyList();
    TestWhitespace();
    TestTelemetryAllowlistIndependentOfTestBot();
    TestDefaults();
    return 0;
}
