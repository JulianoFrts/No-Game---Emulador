#pragma once
#include <stdint.h>
/* Account benefit percentages are configuration, not client-provided totals.
   Use quotient/remainder to avoid overflow before applying the bonus. */
static inline uint64_t PremiumBonusApply(uint64_t Value,uint32_t Percent,
    uint64_t Expires,uint64_t Now,uint64_t Maximum) {
    if (Value>Maximum) Value=Maximum;
    if (!Expires || Now>Expires || !Percent || Percent>100000) return Value;
    uint64_t Room=Maximum-Value,Quotient=Value/100;
    if (Quotient>Room/Percent) return Maximum;
    uint64_t Bonus=Quotient*Percent,Tail=((Value%100)*Percent)/100;
    if (Tail>Room-Bonus) return Maximum;
    return Value+Bonus+Tail;
}
