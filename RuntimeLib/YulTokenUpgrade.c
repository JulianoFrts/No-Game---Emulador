#include "YulTokenUpgrade.h"

/* EventUpgrade.scp, EnchantRate and EventChaosUpgrade_Rate.
 * Weights are per mille. Enhanced and Superior columns are deltas. */
static const RTYulUpgradeRate NormalRates[] = {
    { 1, { 1000, 0, 0, 0, 0, 0 }, { -1000, 1000, 0, 0, 0, 0 }, { -1000, 1000, 0, 0, 0, 0 } },
    { 1, { 1000, 0, 0, 0, 0, 0 }, { -1000, 1000, 0, 0, 0, 0 }, { -1000, 1000, 0, 0, 0, 0 } },
    { 1, { 950, 0, 0, 50, 0, 0 }, { 0, 0, 50, -50, 0, 0 }, { -550, 550, 0, 0, 0, 0 } },
    { 2, { 900, 0, 50, 50, 0, 0 }, { 25, 0, 0, -25, 0, 0 }, { -200, 225, -25, 0, 0, 0 } },
    { 2, { 800, 0, 100, 100, 0, 0 }, { 50, 0, 0, -50, 0, 0 }, { -175, 225, -50, 0, 0, 0 } },
    { 2, { 700, 0, 200, 100, 0, 0 }, { 25, 0, 25, -50, 0, 0 }, { -100, 200, -100, 0, 0, 0 } },
    { 3, { 600, 0, 249, 151, 0, 0 }, { 10, 0, 25, -35, 0, 0 }, { 0, 83, -83, 0, 0, 0 } },
    { 3, { 600, 0, 249, 151, 0, 0 }, { 10, 0, 25, -35, 0, 0 }, { 0, 83, -83, 0, 0, 0 } },
    { 3, { 330, 0, 0, 370, 150, 150 }, { 10, 0, 110, -35, -50, -35 }, { 0, 75, 15, -50, -15, -25 } },
    { 4, { 330, 0, 0, 372, 148, 150 }, { 5, 0, 80, -23, -37, -25 }, { 0, 55, 10, -35, -15, -15 } },
    { 4, { 300, 0, 0, 250, 300, 150 }, { 5, 0, 70, 15, -75, -15 }, { 0, 50, 10, -5, -45, -10 } },
    { 4, { 300, 0, 0, 250, 300, 150 }, { 5, 0, 70, 15, -75, -15 }, { 0, 50, 10, -5, -45, -10 } },
    { 5, { 260, 0, 0, 220, 320, 200 }, { 4, 0, 44, 36, -64, -20 }, { 0, 20, 8, 6, -24, -10 } },
    { 5, { 260, 0, 0, 220, 320, 200 }, { 4, 0, 44, 36, -64, -20 }, { 0, 20, 8, 6, -24, -10 } },
    { 5, { 260, 0, 0, 220, 320, 200 }, { 4, 0, 44, 36, -64, -20 }, { 5, 0, 23, 6, -24, -10 } },
    { 20, { 350, 0, 650, 0, 0, 0 }, { 20, 0, -20, 0, 0, 0 }, { 7, 20, -27, 0, 0, 0 } },
    { 30, { 300, 0, 350, 350, 0, 0 }, { 13, 0, -10, -3, 0, 0 }, { 6, 10, -6, -10, 0, 0 } },
    { 40, { 200, 0, 200, 200, 400, 0 }, { 6, 0, -5, 9, -10, 0 }, { 4, 3, 0, 3, -10, 0 } },
};

static const RTYulUpgradeRate ChaosRates[] = {
    { 1, { 1000, 0, 0, 0, 0, 0 }, {0}, {0} },
    { 1, { 950, 0, 0, 0, 0, 50 }, {0}, {0} },
    { 1, { 900, 0, 0, 0, 0, 100 }, {0}, {0} },
    { 2, { 750, 0, 0, 0, 0, 250 }, {0}, {0} },
    { 2, { 650, 0, 0, 0, 0, 350 }, {0}, {0} },
    { 2, { 600, 0, 0, 0, 0, 400 }, {0}, {0} },
    { 3, { 400, 0, 0, 0, 0, 600 }, {0}, {0} },
    { 3, { 400, 0, 0, 0, 0, 600 }, {0}, {0} },
    { 3, { 360, 0, 0, 0, 0, 640 }, {0}, {0} },
    { 4, { 360, 0, 0, 0, 0, 640 }, {0}, {0} },
    { 4, { 360, 0, 0, 0, 0, 640 }, {0}, {0} },
    { 4, { 360, 0, 0, 0, 0, 640 }, {0}, {0} },
    { 5, { 360, 0, 0, 0, 0, 640 }, {0}, {0} },
    { 5, { 360, 0, 0, 0, 0, 640 }, {0}, {0} },
    { 5, { 360, 0, 0, 0, 0, 640 }, {0}, {0} },
    { 20, { 130, 0, 870, 0, 0, 0 }, {0}, {0} },
    { 30, { 170, 0, 170, 660, 0, 0 }, {0}, {0} },
    { 40, { 140, 0, 220, 270, 370, 0 }, {0}, {0} },
};

const RTYulUpgradeRate *RTYulUpgradeGetRate(Int32 Token, Int32 Level) {
    if (Level < 0 || Level >= (Int32)(sizeof(NormalRates) / sizeof(NormalRates[0]))) return NULL;
    switch (Token) {
        case RT_YUL_TOKEN_HIGH:
        case RT_YUL_TOKEN_HIGHEST: return &NormalRates[Level];
        case RT_YUL_TOKEN_CHAOS: return &ChaosRates[Level];
        default: return NULL;
    }
}

Bool RTYulUpgradeRoll(Int32 Token, Int32 Level, Int32 Core, Bool Safeguard,
                     Int32 Roll, RTYulUpgradeOutcome *Outcome) {
    const RTYulUpgradeRate *Rate = RTYulUpgradeGetRate(Token, Level);
    Bool Chaos = Token == RT_YUL_TOKEN_CHAOS;
    if (!Rate || !Outcome || Roll < 0 || Roll >= 1000 ||
        Core < RT_YUL_CORE_NORMAL || Core > RT_YUL_CORE_SUPERIOR ||
        (Chaos && (Safeguard || Core != RT_YUL_CORE_NORMAL))) return false;

    const Int32 *Delta = Core == RT_YUL_CORE_ENHANCED ? Rate->EnhancedDelta :
                         Core == RT_YUL_CORE_SUPERIOR ? Rate->SuperiorDelta : NULL;
    static const Int32 Changes[] = {1, 2, 0, -1, -2, 0};
    for (Int32 Index = 0; Index < RUNTIME_UPGRADE_RATE_TYPE_COUNT; Index++) {
        Roll -= Rate->Normal[Index] + (Delta ? Delta[Index] : 0);
        if (Roll >= 0) continue;

        Int32 Floor = Chaos && Level >= 15 ? 15 : 0;
        Int32 Next = Changes[Index];
        if (Safeguard && Next < 0) Next = 0;
        Outcome->Level = MAX(Floor, Level + Next);

        Int32 Change = Outcome->Level - Level;
        if (Index == RUNTIME_UPGRADE_RATE_TYPE_DOWNGRADE_RESET && !Floor) {
            Outcome->Result = RUNTIME_UPGRADE_RESULT_DESTROYED;
        } else {
            static const UInt8 Results[] = {
                RUNTIME_UPGRADE_RESULT_DOWNGRADE_2,
                RUNTIME_UPGRADE_RESULT_DOWNGRADE_1,
                RUNTIME_UPGRADE_RESULT_DOWNGRADE_0,
                RUNTIME_UPGRADE_RESULT_UPGRADE_1,
                RUNTIME_UPGRADE_RESULT_UPGRADE_2
            };
            Outcome->Result = Results[Change + 2];
        }
        return true;
    }
    return false;
}
