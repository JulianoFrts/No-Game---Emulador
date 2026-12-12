#pragma once

#include "Base.h"

EXTERN_C_BEGIN

/* Installs SIGTERM and SIGINT handlers that only request a shutdown. */
Void ShutdownInstallHandler(
    Void
);

Bool ShutdownRequested(
    Void
);

Void ShutdownRequest(
    Void
);

EXTERN_C_END
