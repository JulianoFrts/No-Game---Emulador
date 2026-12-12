#pragma once
#include "Context.h"
Bool PremiumServiceQueue(ClientContextRef Client,RTCharacterRef Character,UInt16 SlotIndex);
Void PremiumServiceProcess(ServerContextRef Server,ClientContextRef Client,RTCharacterRef Character);
Bool PremiumServiceLoad(ClientContextRef Client,RTCharacterRef Character);
Void PremiumServiceSendBenefits(ServerContextRef Server,ClientContextRef Client,RTCharacterRef Character);
Void PremiumServiceSendState(ServerContextRef Server,ClientContextRef Client,RTCharacterRef Character);

