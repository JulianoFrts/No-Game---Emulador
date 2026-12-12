#include "WorldSvr/StellarProtocol.h"
#include "fixtures/stellar_login_slots.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    /* BR 20261117-140926, C2S at 444.322s and S2C at 444.484s. */
    unsigned char request[] = {0xe2,0xb7,0x17,0,0,0,0,0,0x78,0x0b,1,1,0,4,0,0,0,1,0,0,0,0xe6,0};
    const unsigned char reply[] = {0xe2,0xb7,0x1a,0,0x78,0x0b,1,1,0,3,0x9c,0,0,0,3,0,0,0,1,0,0,0,0,0,0,0};
    struct _RTStellarLinkRequest parsed;
    assert(StellarParseRequest(request, sizeof request, &parsed));
    assert(!parsed.Transform && parsed.MaterialCount == 4 && parsed.MaterialSlotCount == 1);
    assert(parsed.MaterialSlots[0] == 230 && parsed.Line == 1 && parsed.Slot == 0);
    assert(!StellarParseRequest(request, sizeof request-1, &parsed));
    request[19] = 1; /* Sender writes a u32 count, not two independent u16 lists. */
    assert(!StellarParseRequest(request, sizeof request, &parsed));
    request[19] = 0;
    unsigned char repeated[25]; memcpy(repeated,request,sizeof request);
    repeated[2]=25; repeated[17]=2; repeated[23]=0xe6; repeated[24]=0;
    assert(!StellarParseRequest(repeated,sizeof repeated,&parsed));
    unsigned char output[26];
    struct _RTStellarLinkSlot slot = {1,1,0,3,156,3,1};
    assert(StellarBuildResponse(output,sizeof output,2936,&slot,0)==sizeof reply);
    assert(!memcmp(output,reply,sizeof reply));
    assert(!StellarBuildResponse(output,25,2936,&slot,0));

    unsigned char frame[0x34c3+32]={0};
    frame[0]=0xe2;frame[1]=0xb7;frame[4]=142;
    uint16_t length=0x34c3;memcpy(frame+2,&length,2);
    assert(StellarWriteInitialize(frame,length,sizeof frame,length,&slot,1)==length+16);
    assert(frame[11934]==1 && !memcmp(frame+length,reply+6,16));
    unsigned char before[sizeof frame];memcpy(before,frame,sizeof frame);
    assert(!StellarWriteInitialize(frame,length+16,sizeof frame,length+16,&slot,1));
    assert(!memcmp(frame,before,sizeof frame));

    /* A complete 40-slot snapshot from the same official login must survive
     * serialization byte-for-byte, with a later variable block preserved. */
    struct _RTStellarLinkSlot captured[40];
    for (unsigned i=0;i<40;i++) StellarDecodeSlot(StellarOfficialLoginSlots+16*i,&captured[i]);
    unsigned char login[0x34c3+640+9]={0};
    StellarWrite16(login,0xb7e2);StellarWrite16(login+2,0x34c3+9);StellarWrite16(login+4,142);
    memset(login+0x34c3,0xa5,9);
    assert(StellarWriteInitialize(login,0x34c3+9,sizeof login,0x34c3,captured,40)==sizeof login);
    assert(login[11934]==40 && !memcmp(login+0x34c3,StellarOfficialLoginSlots,640));
    for (unsigned i=0;i<9;i++) assert(login[0x34c3+640+i]==0xa5);

    /* Stellar Force login +11935..12223 and packets 3064..3068, 3103 */
    struct _RTStellarForceInfo sfInfo = { .Loaded = true, .ActivePreset = 1 };
    for (unsigned b = 0; b < RUNTIME_STELLAR_FORCE_BUFF_SLOTS; b++) sfInfo.BuffSlots[b].Slot = (UInt8)b;
    sfInfo.Presets[1][2].ItemID = 33558489ULL;
    sfInfo.Presets[1][2].ItemOptions = 1ULL | (5ULL << 6);
    sfInfo.BuffSlots[0].OptionID = 3;
    sfInfo.BuffSlots[0].OptionGrade = 7;
    assert(StellarForceWriteInitialize(login, sizeof login, &sfInfo));
    assert(StellarRead32(login + 11935) == 1);
    assert(StellarRead64(login + 11939 + (1 * 5 + 2) * 24 + 0) == 33558489ULL);
    assert(StellarRead64(login + 11939 + (1 * 5 + 2) * 24 + 16) == (1ULL | (5ULL << 6)));
    assert(login[12179] == 0 && login[12180] == 3 && login[12181] == 7);

    uint8_t craftResp[15];
    assert(StellarForceBuildCraftResponse(craftResp, sizeof craftResp, 1, 0x123456789ABCDEF0ULL) == 15);
    assert(craftResp[6] == 1 && StellarRead64(craftResp + 7) == 0x123456789ABCDEF0ULL);

    uint8_t buffResp[10];
    assert(StellarForceBuildBuffRollResponse(buffResp, sizeof buffResp, 1, &sfInfo.BuffSlots[0]) == 10);
    assert(buffResp[6] == 1 && buffResp[7] == 0 && buffResp[8] == 3 && buffResp[9] == 7);

    uint8_t eqResp[7];
    assert(StellarForceBuildResultResponse(eqResp, sizeof eqResp, 3066, 1) == 7);
    assert(eqResp[6] == 1);

    puts("stellar protocol: OK");
    return 0;
}
