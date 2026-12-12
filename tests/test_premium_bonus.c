#include "RuntimeLib/PremiumBonus.h"
#include <assert.h>
#include <limits.h>
int main(void){
 assert(PremiumBonusApply(100,50,200,100,INT32_MAX)==150);
 assert(PremiumBonusApply(1,50,200,100,INT32_MAX)==1);
 assert(PremiumBonusApply(100,100,200,200,INT32_MAX)==200);
 assert(PremiumBonusApply(100,100,200,201,INT32_MAX)==100);
 assert(PremiumBonusApply(100,100,0,100,INT32_MAX)==100);
 assert(PremiumBonusApply(0,100,200,100,INT32_MAX)==0);
 assert(PremiumBonusApply(INT32_MAX,100,200,100,INT32_MAX)==INT32_MAX);
 assert(PremiumBonusApply(UINT64_MAX,100000,200,100,UINT64_MAX)==UINT64_MAX);
 assert(PremiumBonusApply(100,100001,200,100,INT32_MAX)==100);
 return 0;
}
