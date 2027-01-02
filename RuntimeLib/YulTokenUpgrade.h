#pragma once

#include "Upgrade.h"

enum {
    RT_YUL_TOKEN_HIGH = 33555309,
    RT_YUL_TOKEN_HIGHEST = 33555310,
    RT_YUL_TOKEN_CHAOS = 33555311
};

enum {
    RT_YUL_CORE_NORMAL,
    RT_YUL_CORE_ENHANCED,
    RT_YUL_CORE_SUPERIOR
};

typedef struct {
    Int32 CoreCount;
    Int32 Normal[RUNTIME_UPGRADE_RATE_TYPE_COUNT];
    Int32 EnhancedDelta[RUNTIME_UPGRADE_RATE_TYPE_COUNT];
    Int32 SuperiorDelta[RUNTIME_UPGRADE_RATE_TYPE_COUNT];
} RTYulUpgradeRate;

typedef struct {
    Int32 Level;
    UInt8 Result;
} RTYulUpgradeOutcome;

const RTYulUpgradeRate *RTYulUpgradeGetRate(Int32 Token, Int32 Level);
Bool RTYulUpgradeRoll(Int32 Token, Int32 Level, Int32 Core, Bool Safeguard,
                     Int32 Roll, RTYulUpgradeOutcome *Outcome);
