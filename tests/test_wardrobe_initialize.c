#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "WorldSvr/WardrobeInitialize.h"
static uint32_t get32(const uint8_t *p){uint32_t v;memcpy(&v,p,4);return v;}
int main(void) {
 uint8_t b[0x3600]={0}, before[sizeof b];
 const uint32_t original=0x34c8; uint16_t n=(uint16_t)original;
 memcpy(b+2,&n,2); memcpy(b+0x34c3,"abcXY",5);
 WardrobeInitOwned owned[]={{123,456},{987,0}};
 WardrobeInitPreset presets[]={{2,{123,987,0,0,0,0,0}}};
 uint32_t size=WardrobeInitializeAppend(b,original,sizeof b,0x34c6,owned,2,presets,1,42);
 assert(size==original+48 && b[2]==(uint8_t)size && b[3]==(uint8_t)(size>>8));
 assert(get32(b+0x301a)==2 && get32(b+0x301e)==42 && get32(b+0x3022)==1);
 assert(get32(b+0x34c6)==123 && get32(b+0x34ca)==456 && get32(b+0x34ce)==987);
 assert(get32(b+0x34d6)==2 && get32(b+0x34da)==123 && get32(b+0x34de)==987);
 assert(!memcmp(b+0x34c6+48,"XY",2));
 memcpy(before,b,sizeof b);
 assert(!WardrobeInitializeAppend(b,size,sizeof b,0x34c6,owned,2,presets,1,42));
 assert(!memcmp(before,b,sizeof b));
 memset(b,0,sizeof b); memcpy(b+2,&n,2); memcpy(before,b,sizeof b);
 assert(!WardrobeInitializeAppend(b,original,original+47,original,owned,2,presets,1,42));
 assert(!memcmp(before,b,sizeof b));
 assert(!WardrobeInitializeAppend(b,original,sizeof b,original,owned,2,presets,6,42));
 assert(!memcmp(before,b,sizeof b));
 presets[0].index=5;
 assert(!WardrobeInitializeAppend(b,original,sizeof b,original,owned,2,presets,1,42));
 assert(!memcmp(before,b,sizeof b));
 presets[0].index=0;
 assert(!WardrobeInitializeAppend(b,original,sizeof b,0x34c2,owned,2,presets,1,42));
 assert(!memcmp(before,b,sizeof b));
 assert(!WardrobeInitializeAppend(b,original-1,sizeof b,original-1,owned,2,presets,1,42));
 assert(!memcmp(before,b,sizeof b));
 /* Name length counts a terminator absent on the wire. Quest bytes and their
    variable counters must remain byte-identical when inserted after the tail. */
 memset(b,0,sizeof b); const uint32_t qend=0x34c3+4+7+3; n=(uint16_t)qend;
 memcpy(b+2,&n,2); b[0x34c2]=5; b[0x3d0]=1;
 memcpy(b+0x34c3,"Test",4);
 const uint8_t quest[]={0x34,0x12,0x03,0,1,1,0,8,9,10};
 memcpy(b+0x34c7,quest,sizeof quest);
 size=WardrobeInitializeAppend(b,qend,sizeof b,qend,owned,2,presets,1,42);
 assert(size==qend+48 && b[0x34c2]==5 && b[0x3d0]==1);
 assert(!memcmp(b+0x34c3,"Test",4) && !memcmp(b+0x34c7,quest,sizeof quest));
 return 0;
}
