#include <signal.h>

#include "Shutdown.h"

static volatile sig_atomic_t kShutdownRequested = 0;

static Void ShutdownOnSignal(
    Int32 Signal
) {
    kShutdownRequested = 1;
    signal(Signal, ShutdownOnSignal);
}

Void ShutdownInstallHandler(
    Void
) {
    signal(SIGTERM, ShutdownOnSignal);
    signal(SIGINT, ShutdownOnSignal);
}

Bool ShutdownRequested(
    Void
) {
    return kShutdownRequested != 0;
}

Void ShutdownRequest(
    Void
) {
    kShutdownRequested = 1;
}
