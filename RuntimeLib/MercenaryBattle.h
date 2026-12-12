#pragma once
#include "Mercenary.h"

struct _RTMercenaryHit { UInt8 Type; UInt32 Damage; };
struct _RTMercenaryTargetHit { UInt32 Entity; UInt8 Type; UInt32 Damage; UInt64 HP; };
#define RUNTIME_MERCENARY_MAX_HIT_TARGETS 64

/* Fixed damage, independent of the owner's attack and target defense. BR
 * 125236 confirms base_value and base_value*(100+critical_damage)/100. */
Bool RTMercenaryRollDamage(RTDataMercenaryAttackLevelRef Data,UInt32 HitRoll,UInt32 CriticalRoll,struct _RTMercenaryHit* Hit);
RTDataMercenaryAttackLevelRef RTMercenaryGetAttack(RTRuntimeDataContextRef Data,const struct _RTMercenaryActiveSlot* Active);
