#pragma once
#include "RuntimeLib/Mercenary.h"
Bool MercenaryStateLoad(RTRuntimeRef Runtime,Int32 AccountID,Int32 CharacterID,struct _RTMercenaryInfo* State);
/* 1 committed, 0 known conflict, -1 unavailable/uncertain. */
Int32 MercenaryStateCommit(Int32 AccountID,Int32 CharacterID,const struct _RTMercenaryInfo* Before,
    RTCharacterInventoryInfoRef BeforeInventory,struct _RTMercenaryChange* Change);
/* Intimidade (0057 mercenary_familiarity_commit): mesmo retorno; em 1 grava a revisao nova em After */
Int32 MercenaryStateCommitFamiliarity(Int32 AccountID,Int32 CharacterID,const struct _RTMercenaryInfo* Before,struct _RTMercenaryInfo* After);
