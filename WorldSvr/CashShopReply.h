#pragma once

#include "Base.h"
#include "Context.h"

EXTERN_C_BEGIN

// OnGetCashBalance.c: sends the cash shop purchase replies whose delay has passed (the delay lets the ChatSvr S2C 2068 reach the client
// first, so the shop redraws its Gems counter with the new balance)
Void CashShopFlushPendingReplies(ServerContextRef Server);

EXTERN_C_END
