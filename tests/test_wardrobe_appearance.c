#include "WorldSvr/WardrobeAppearance.h"
#include <assert.h>
#include <string.h>
int main(void) {
    struct WardrobeAppearanceEntry entries[7]={{0}};
    unsigned char bytes[7*21], before[sizeof(bytes)];
    entries[0].serial=0x1122334455667788ULL; entries[0].options=0x8877665544332211ULL; entries[0].duration=0xaabbccdd;
    entries[6].serial=42;
    memset(bytes,0xaa,sizeof(bytes));
    assert(!WardrobeAppearanceWrite(bytes,sizeof(bytes)-1,entries));
    for (unsigned i=0;i<sizeof(bytes);i++) assert(bytes[i]==0xaa);
    assert(WardrobeAppearanceWrite(bytes,sizeof(bytes),entries));
    for(unsigned i=0;i<7;i++) assert(bytes[21*i]==i);
    assert(!memcmp(bytes+1,&entries[0].serial,8));
    assert(!memcmp(bytes+9,&entries[0].options,8));
    assert(!memcmp(bytes+17,&entries[0].duration,4));
    assert(!memcmp(bytes+6*21+1,&entries[6].serial,8));
    const unsigned slots[7]={31,27,26,25,38,36,39};
    for(unsigned i=0;i<7;i++) assert(WardrobeAppearanceEquipmentSlot(i)==(int)slots[i]);
    assert(WardrobeAppearanceEquipmentSlot(7)==-1);
    memcpy(before,bytes,sizeof(bytes));
    assert(!WardrobeAppearanceWrite(bytes,sizeof(bytes),NULL));
    assert(!memcmp(before,bytes,sizeof(bytes)));
    return 0;
}
