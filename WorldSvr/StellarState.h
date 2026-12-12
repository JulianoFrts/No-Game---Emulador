#pragma once
#include "RuntimeLib/StellarLink.h"

Bool StellarLoadRates(RTRuntimeRef Runtime, CString ServerDataPath);
Bool StellarStateLoad(RTRuntimeRef Runtime, Int32 AccountID, Int32 CharacterID, struct _RTStellarLinkInfo* State);
/* 1 committed, 0 known conflict, -1 uncertain or unavailable. */
Int32 StellarStateCommit(Int32 AccountID, Int32 CharacterID, const struct _RTStellarLinkInfo* Before,
    RTCharacterInventoryInfoRef BeforeInventory, struct _RTStellarLinkChange* Change);

Bool StellarForceStateLoad(RTRuntimeRef Runtime, Int32 AccountID, Int32 CharacterID, struct _RTStellarForceInfo* State);
Int32 StellarForceStateCommit(Int32 AccountID, Int32 CharacterID, const struct _RTStellarForceInfo* Before,
    RTCharacterInventoryInfoRef BeforeInventory, struct _RTStellarForceChange* Change);
