#pragma once
#include "Base.h"

EXTERN_C_BEGIN

/* Quick view checkbox of the quest window ("Visualização de Missão Rápida", max 5, enforced by the client).
   Stored per character and quest; a quest without a record is shown checked, as before. */
Bool QuestTrackingGet(Int32 CharacterID, UInt16 QuestIndex);
Void QuestTrackingSet(Int32 CharacterID, UInt16 QuestIndex, Bool Tracked);

EXTERN_C_END
