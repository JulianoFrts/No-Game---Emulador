#pragma once

#include "Base.h"
#include "Context.h"

EXTERN_C_BEGIN

Void ServerRun(
    ServerContextRef Server,
    CString ConfigFilePath
);

EXTERN_C_END
