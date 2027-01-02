#pragma once
#include "Server.h"
Void MasterPollSessionEvictions(ServerContextRef Server);
Void MasterCancelSessionEvictionsForWorld(ServerContextRef Server, UInt8 WorldID);
