#include "RuntimeLib/YulTokenUpgrade.h"

int main(void) {
    const RTYulUpgradeRate *rate = RTYulUpgradeGetRate(RT_YUL_TOKEN_HIGH, 8);
    assert(rate && rate->CoreCount == 3);

    RTYulUpgradeOutcome outcome;
    assert(RTYulUpgradeRoll(RT_YUL_TOKEN_HIGH, 8, RT_YUL_CORE_NORMAL, false, 329, &outcome));
    assert(outcome.Level == 9 && outcome.Result == RUNTIME_UPGRADE_RESULT_UPGRADE_1);
    assert(RTYulUpgradeRoll(RT_YUL_TOKEN_HIGH, 8, RT_YUL_CORE_NORMAL, true, 700, &outcome));
    assert(outcome.Level == 8 && outcome.Result == RUNTIME_UPGRADE_RESULT_DOWNGRADE_0);
    assert(RTYulUpgradeRoll(RT_YUL_TOKEN_HIGHEST, 8, RT_YUL_CORE_NORMAL, true, 999, &outcome));
    assert(outcome.Result == RUNTIME_UPGRADE_RESULT_DESTROYED);
    assert(RTYulUpgradeRoll(RT_YUL_TOKEN_HIGH, 0, RT_YUL_CORE_ENHANCED, false, 999, &outcome));
    assert(outcome.Level == 2 && outcome.Result == RUNTIME_UPGRADE_RESULT_UPGRADE_2);
    assert(RTYulUpgradeRoll(RT_YUL_TOKEN_CHAOS, 16, RT_YUL_CORE_NORMAL, false, 400, &outcome));
    assert(outcome.Level == 15);
    assert(RTYulUpgradeRoll(RT_YUL_TOKEN_CHAOS, 17, RT_YUL_CORE_NORMAL, false, 700, &outcome));
    assert(outcome.Level == 15 && outcome.Result == RUNTIME_UPGRADE_RESULT_DOWNGRADE_2);
    assert(!RTYulUpgradeRoll(RT_YUL_TOKEN_CHAOS, 16, RT_YUL_CORE_NORMAL, true, 400, &outcome));
    assert(!RTYulUpgradeRoll(RT_YUL_TOKEN_HIGH, 18, RT_YUL_CORE_NORMAL, false, 0, &outcome));
    assert(!RTYulUpgradeRoll(42, 8, RT_YUL_CORE_NORMAL, false, 1, &outcome));
    assert(!RTYulUpgradeRoll(RT_YUL_TOKEN_HIGH, 8, RT_YUL_CORE_NORMAL, false, 1000, &outcome));
    for (Int32 level = 0; level <= 17; level++) {
        for (Int32 roll = 0; roll < 1000; roll++) {
            for (Int32 core = RT_YUL_CORE_NORMAL; core <= RT_YUL_CORE_SUPERIOR; core++) {
                assert(RTYulUpgradeRoll(RT_YUL_TOKEN_HIGH, level, core, false, roll, &outcome));
                assert(outcome.Level >= 0 && outcome.Level <= 19);
            }
            assert(RTYulUpgradeRoll(RT_YUL_TOKEN_CHAOS, level, RT_YUL_CORE_NORMAL, false, roll, &outcome));
            if (level >= 15) {
                assert(outcome.Level >= 15 && outcome.Result != RUNTIME_UPGRADE_RESULT_DESTROYED);
            }
        }
    }
    return 0;
}
