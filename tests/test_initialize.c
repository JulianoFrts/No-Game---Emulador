#include "WorldSvr/Initialize.h"
#include "WorldSvr/InitializeProgression.h"
#include "WorldSvr/InitializeMapAccess.h"
#include <assert.h>
#include <stdlib.h>

static UInt16 word(const UInt8 *p) {UInt16 v;memcpy(&v,p,2);return v;}
static UInt64 qword(const UInt8 *p) {UInt64 v;memcpy(&v,p,8);return v;}
int main(void) {
    UInt32 size=sizeof(S2C_DATA_INITIALIZE)+4+30+30+5+4;
    UInt8 *input=calloc(1,size),*before=malloc(size),*output=malloc(65535);
    assert(input&&before&&output);
    S2C_DATA_INITIALIZE *s=(void*)input;
    s->Signature.Magic=0xc8f3;s->Signature.Length=size;s->Command=142;
    s->NameLength=5;s->EquipmentSlotCount=1;s->InventorySlotCount=1;
    s->SkillSlotCount=1;s->QuickSlotCount=1;
    s->MapID=2;s->Level=37;s->BaseHP=12345;s->CurrentHP=9000;
    struct _RTDataMapCode mapCodes[]={
        {.WorldID=1,.EntryLevel=1,.WarpIndex=12},
        {.WorldID=2,.EntryLevel=1,.WarpIndex=11},
        {.WorldID=3,.EntryLevel=1,.WarpIndex=11},
        {.WorldID=4,.EntryLevel=50,.WarpIndex=222},
        {.WorldID=22,.EntryLevel=190,.WarpIndex=4},
    };
    assert(InitializeCharacterMapAccess(s,mapCodes,5,37));
    assert(s->MapsMask==7 && s->WarpMask==7);
    assert(InitializeCharacterMapAccess(s,mapCodes,5,50));
    assert(s->MapsMask==15 && s->WarpMask==15);
    assert(InitializeCharacterMapAccess(s,mapCodes,5,190));
    assert(s->MapsMask==0x20001f && s->WarpMask==0x20000f);
    mapCodes[4].WarpIndex=0;
    assert(InitializeCharacterMapAccess(s,mapCodes,5,190));
    assert(s->MapsMask==0x20001f && s->WarpMask==15);
    mapCodes[4].WarpIndex=4;
    assert(!InitializeCharacterMapAccess(s,mapCodes,17,200));
    assert(!s->MapsMask&&!s->WarpMask);
    assert(!InitializeCharacterMapAccess(s,NULL,5,200));
    assert(InitializeCharacterMapAccess(s,mapCodes,5,190));
    s->CharacterIndex=34;s->QuestFlagInfo.Flags[0]=2;s->QuestFlagInfo.Flags[512]=4;
    s->DungeonFlagInfo.Flags[0]=8;s->DungeonFlagInfo.Flags[512]=16;
    s->OverlordLevel=100;s->OverlordExp=123456789012345ULL;s->OverlordPoint=321;
    s->ForceWingInfo.Grade=1;s->ForceWingInfo.Level=100;s->ForceWingInfo.Exp=987654321012345ULL;
    s->AP=700;s->Axp=9999999;
    memcpy(s->Name,"Test",4);
    struct _RTItemSlot *equipment=(void*)(s->Name+4);equipment->Item.ID=7;equipment->SlotIndex=2;
    struct _RTItemSlot *inventory=equipment+1;inventory->Item.ID=9;inventory->SlotIndex=1;
    struct _RTSkillSlot *skill=(void*)(inventory+1);skill->ID=12;skill->Level=1;skill->Index=3;
    struct _RTQuickSlot *quick=(void*)(skill+1);quick->SkillIndex=3;quick->SlotIndex=4;
    memcpy(before,input,size);
    UInt32 n=Ep42TranslateInitialize(s,size,output,65535);
    assert(n==0x34c3+4+30+30+5+4);
    assert(memcmp(input,before,size)==0);
    assert(word(output)==0xc8f3 && word(output+2)==n && word(output+6)==142);
    assert(output[0x356]==1 && output[0x357]==0 && output[0x358]==0);
    assert(word(output+0x35f)==1 && word(output+0x363)==1 && word(output+0x365)==1);
    /* AP/AXP: receptor 0x14088D5A8 -> sub_140610A28(+0x3bd, +0x3bf); oficial S2C 142: 700 e 9.999.999. +0x3bb e outro campo */
    assert(word(output+0x3bd)==700 && qword(output+0x3bf)==9999999ULL && word(output+0x3bb)==0);
    assert(output[0x34c2]==5 && memcmp(output+0x34c3,"Test",4)==0);
    assert(memcmp(output+0x34c3+4,equipment,69)==0);
    assert(output[0x3d2]==2 && output[0x5d2]==8 && output[0x7d2]==4 && output[0x852]==16);
    for(unsigned i=0;i<5;i++)assert(output[0x319c+i*22]==i+1);
    for(unsigned i=0;i<4;i++)assert(output[0x320a+i*13]==i+1);
    assert(memcmp(output+8,input+8,0x356-8)==0);
    /* Native 681 INITIALIZE stores +0x22c in character+0xaa60 (GPS points)
     * and +0x230 in character+0xaa5c (visible maps). Both map gates are used. */
    UInt32 gpsMask=0,mapMask=0;
    memcpy(&gpsMask,output+0x22c,4);memcpy(&mapMask,output+0x230,4);
    assert(gpsMask==0x20000f && mapMask==0x20001f);
    assert(word(output+0x21ba)==100 && qword(output+0x21bc)==123456789012345ULL);
    assert(word(output+0x21c4)==321 && output[0x21c6]==0);
    assert(output[0x21d0]==1 && output[0x21d1]==100 && qword(output+0x21d2)==987654321012345ULL);
    for(unsigned i=0x21da;i<0x2258;i++) assert(output[i]==0); /* no fabricated training */
    assert(!Ep42TranslateInitialize(s,size,output,n-1));
    assert(!Ep42TranslateInitialize(s,size-1,output,65535));
    equipment->SlotIndex=999;assert(!Ep42TranslateInitialize(s,size,output,65535));equipment->SlotIndex=2;
    s->NameLength=0;assert(!Ep42TranslateInitialize(s,size,output,65535));s->NameLength=5;
    /* Test the same persisted-info mapping used by OnWorldGetCharacter, then
     * translate it. Basic level must not be mistaken for either progression. */
    struct _RTCharacterInfo info={0},unchanged;
    info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level=200;
    info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level=100;
    info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp=123456789012345ULL;
    info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level=99;
    info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Exp=987654321012345ULL;
    memcpy(&unchanged,&info,sizeof(info));
    assert(InitializeCharacterProgression(s,&info));
    assert(memcmp(&unchanged,&info,sizeof(info))==0);
    n=Ep42TranslateInitialize(s,size,output,65535);assert(n);
    assert(word(output+0x21ba)==100 && qword(output+0x21bc)==123456789012345ULL);
    assert(word(output+0x21c4)==0);
    assert(output[0x21d0]==1 && output[0x21d1]==99 && qword(output+0x21d2)==987654321012345ULL);
    info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level=0;
    assert(InitializeCharacterProgression(s,&info));assert(s->ForceWingInfo.Grade==0 && s->ForceWingInfo.Level==0 && s->ForceWingInfo.Exp==0);
    info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level=255;
    assert(!InitializeCharacterProgression(s,&info));assert(s->ForceWingInfo.Grade==0 && s->ForceWingInfo.Level==0);
    assert(s->OverlordLevel==100); /* one invalid feature must not erase another */
    info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level=100;
    assert(InitializeCharacterProgression(s,&info));assert(s->ForceWingInfo.Grade==1 && s->ForceWingInfo.Level==100);
    info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level=0;info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp=0;
    assert(InitializeCharacterProgression(s,&info));assert(s->OverlordLevel==0 && s->OverlordExp==0);
    free(input);free(before);free(output);return 0;
}
