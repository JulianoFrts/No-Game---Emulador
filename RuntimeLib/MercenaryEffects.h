#pragma once
#include "Mercenary.h"
#include "BattleSystem.h"

Int32 RTMercenaryEffectValue(const Float32 Value[2],UInt8 Level);
Void RTMercenaryApplyAttributes(RTRuntimeDataContextRef Data,const struct _RTMercenaryActiveInfo* Active,Int32* Values,Timestamp Now);
/* Proprios + recebidos de outros membros do grupo, um por buff_group */
Void RTMercenaryApplyAllAttributes(RTRuntimeDataContextRef Data,const struct _RTMercenaryActiveInfo* Active,
    const struct _RTMercenaryReceivedInfo* Received,Int32* Values,Timestamp Now);
RTDataMercenaryLevelRef RTMercenaryGetLevel(RTRuntimeDataContextRef Data,UInt32 ID,UInt8 Grade,UInt8 Level);
