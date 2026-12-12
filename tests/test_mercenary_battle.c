#include "RuntimeLib/MercenaryBattle.h"
#include "WorldSvr/MercenaryProtocol.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    /* BR 125236: Yuan hits 2000 normally and 12000 critically;
     * rhino hits 1000 / 3000. Values match the EP42 attack table. */
    struct _RTDataMercenaryAttackLevel row={.BaseValue=2000,.AttackRate=99,.CriticalRate=75,.CriticalDamage=500};
    struct _RTMercenaryHit hit;
    assert(RTMercenaryRollDamage(&row,0,0,&hit) && hit.Type==1 && hit.Damage==12000);
    assert(RTMercenaryRollDamage(&row,98,75,&hit) && hit.Type==2 && hit.Damage==2000);
    assert(RTMercenaryRollDamage(&row,99,0,&hit) && hit.Type==3 && !hit.Damage);
    row.BaseValue=1000;row.AttackRate=100;row.CriticalDamage=200;row.CriticalRate=30;
    assert(RTMercenaryRollDamage(&row,99,29,&hit) && hit.Damage==3000);
    assert(!RTMercenaryRollDamage(&row,100,0,&hit));
    row.BaseValue=-1;assert(!RTMercenaryRollDamage(&row,0,0,&hit));

    const UInt8 captured[]={0xe2,0xb7,0x28,0,0x6a,8,0xf1,0x69,0x1d,2,14,0,0,0,14,0,0,0,0,1,0,0,0,
        7,0,0xb5,2,2,0xe8,3,0,0,0xc7,0x69,1,0,0,0,0,0};
    struct _RTMercenaryTargetHit target={.Entity=0x02b50007,.Type=2,.Damage=1000,.HP=92615};
    UInt8 bytes[80]={0};
    assert(MercenaryBuildAttack(bytes,sizeof bytes,0x021d69f1,14,14,0,&target,1)==40);
    assert(!memcmp(bytes,captured,sizeof captured));
    UInt8 saved[80];memcpy(saved,bytes,sizeof bytes);
    assert(!MercenaryBuildAttack(bytes,39,1,14,14,0,&target,1));
    assert(!memcmp(saved,bytes,sizeof bytes));
    assert(!MercenaryBuildAttack(bytes,sizeof bytes,1,14,14,0,&target,0));

    const UInt8 move[]={0xe2,0xb7,22,0,0x68,8,0xf1,0x69,0x1d,2,7,0,0,0,83,0,204,0,81,0,205,0};
    assert(MercenaryBuildMove(bytes,sizeof bytes,0x021d69f1,7,83,204,81,205)==22 && !memcmp(bytes,move,22));
    const UInt8 stop[]={0xe2,0xb7,18,0,0x69,8,0xf1,0x69,0x1d,2,7,0,0,0,76,0,213,0};
    assert(MercenaryBuildStop(bytes,sizeof bytes,0x021d69f1,7,76,213)==18 && !memcmp(bytes,stop,18));
    const UInt8 buff[]={0xe2,0xb7,29,0,0x65,8,0xf1,0x69,0x1d,2,7,0,0,0,1,1,37,0,0,0,1,0xf1,0x69,0x1d,2,1,0,0,0};
    assert(MercenaryBuildBuff(bytes,sizeof bytes,0x021d69f1,7,1,1,37,0x021d69f1,1)==29 && !memcmp(bytes,buff,29));
    puts("mercenary fixed damage and captured battle/movement/buff wire: OK");
    return 0;
}
