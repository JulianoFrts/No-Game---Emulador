#pragma once
#include "Context.h"
#include "RuntimeLib/Mercenary.h"
Void MercenaryBuffUpdate(ServerContextRef Server,RTCharacterRef Owner,RTWorldRef World,Timestamp Now);
Void MercenaryBuffCancel(ServerContextRef Server,RTCharacterRef Owner,RTWorldRef World,struct _RTMercenaryActiveSlot* Active);
/* C2S 2148: RUNTIME_MERCENARY_ACTIVE_BUFF_* */
UInt32 MercenaryUseActiveBuff(ServerContextRef Server,RTCharacterRef Owner,RTWorldRef World,Timestamp Now);
