#include "WorldSvr/MercenaryProtocol.h"
#include "fixtures/mercenary_login_slots.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    /* C2S2143 and first S2C2150 from the BR 125236 capture. */
    UInt8 summon[]={0xe2,0xb7,16,0,0,0,0,0,0x5f,8,7,0,0,0,0xbc,0};
    const UInt8 spawn[]={0xe2,0xb7,20,0,0x66,8,0xf1,0x69,0x1d,2,7,0,0,0,1,1,0x53,0,0xcc,0};
    UInt32 id=0;UInt16 slot=0;
    assert(MercenaryParseSummon(summon,sizeof summon,&id,&slot) && id==7 && slot==188);
    assert(!MercenaryParseSummon(summon,sizeof summon-1,&id,&slot));
    UInt8 bytes[20];struct _RTMercenaryActiveSlot active={.ID=7,.Grade=1,.Level=1,.X=83,.Y=204};
    assert(MercenaryBuildSpawn(bytes,sizeof bytes,0x021d69f1,&active)==20 && !memcmp(bytes,spawn,20));
    struct _RTMercenaryInfo state={.Loaded=true,.Count=17};
    for (unsigned i=0;i<17;i++) MercenaryDecodeOwned(MercenaryOfficialSlots+6*i,&state.Slots[i]);
    UInt8 frame[0x34c3+102+7]={0};MercenaryWrite16(frame+2,0x34c3+7);memset(frame+0x34c3,0xa5,7);
    state.Familiarity[3].Grade=0;state.Familiarity[3].Exp=556;
    assert(MercenaryWriteInitialize(frame,0x34c3+7,sizeof frame,0x34c3,&state)==sizeof frame);
    assert(MercenaryRead32(frame+871)==17 && !memcmp(frame+0x34c3,MercenaryOfficialSlots,102));
    assert(frame[875+3*5]==0 && MercenaryRead32(frame+876+3*5)==556);
    for (unsigned i=0;i<7;i++) assert(frame[0x34c3+102+i]==0xa5);
    UInt8 saved[sizeof frame];memcpy(saved,frame,sizeof frame);
    assert(!MercenaryWriteInitialize(frame,sizeof frame,sizeof frame,sizeof frame,&state));
    assert(!memcmp(saved,frame,sizeof frame));
    /* Captura oficial 20261120-203229: 2146 = {tipo, mercenario}; 2028 registro +55/+139 com Yuan 7, Arionell 8 e o 14 */
    static const UInt8 cancel[14]={0xe2,0xb7,14,0,0x62,0x08,1,0,0,0,7,0,0,0};
    UInt8 notice[14];
    assert(MercenaryBuildCancelNotice(notice,sizeof notice,RUNTIME_MERCENARY_CANCEL_DEAD,7)==14 && !memcmp(notice+2,cancel+2,12));
    assert(!MercenaryBuildCancelNotice(notice,10,RUNTIME_MERCENARY_CANCEL_DEAD,7));
    static const UInt8 entries[18]={7,0,0,0,1,1, 8,0,0,0,1,1, 14,0,0,0,1,1};
    static const UInt8 times[12]={0x53,2,0,0, 0x55,2,0,0, 0x57,2,0,0};
    struct _RTMercenaryActiveInfo party={.Count=3};
    Timestamp now=100000;
    party.Slots[0]=(struct _RTMercenaryActiveSlot){.ID=7,.Grade=1,.Level=1,.PartySlot=0,.ExpiresAt=now+595500};
    party.Slots[1]=(struct _RTMercenaryActiveSlot){.ID=8,.Grade=1,.Level=1,.PartySlot=1,.ExpiresAt=now+597900};
    party.Slots[2]=(struct _RTMercenaryActiveSlot){.ID=14,.Grade=1,.Level=1,.PartySlot=2,.ExpiresAt=now+599100};
    UInt8 record[163];memset(record,0xcc,sizeof record);
    MercenaryWritePartyStatus(record,sizeof record,&party,now);
    assert(!memcmp(record+55,entries,18) && !memcmp(record+139,times,12));
    for (unsigned i=18;i<36;i++) assert(record[55+i]==0);
    for (unsigned i=12;i<24;i++) assert(record[139+i]==0);
    assert(record[54]==0xcc && record[138]==0xcc);
    /* dispensado o do slot 0: fica zerado e os outros nao andam (oficial 20:35:54) */
    party.Count=2;party.Slots[0]=party.Slots[1];party.Slots[1]=party.Slots[2];
    MercenaryWritePartyStatus(record,sizeof record,&party,now);
    assert(MercenaryRead32(record+55)==0 && MercenaryRead32(record+61)==8 && MercenaryRead32(record+67)==14);
    assert(MercenaryRead32(record+139)==0 && MercenaryRead32(record+143)==597);
    party.Slots[0].ExpiresAt=now-1;MercenaryWritePartyStatus(record,sizeof record,&party,now);
    assert(MercenaryRead32(record+143)==0);
    puts("mercenary wire/login: OK");return 0;
}
