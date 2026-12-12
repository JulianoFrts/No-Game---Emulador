#include "WorldSvr/WardrobeProtocol.h"
#include <assert.h>
#include <string.h>
int main(void) {
 unsigned char list[50]; WardrobePrice prices[2]={{101,10},{102,20}};
 assert(WardrobeBuildList(list,sizeof(list),50,prices,2)==50);
 uint32_t v; memcpy(&v,list+14,4); assert(v==2);
 memcpy(&v,list+22,4); assert(v==350);
 memcpy(&v,list+26,4); assert(v==10);
 memcpy(&v,list+38,4); assert(v==700);
 assert(!WardrobeBuildList(list,sizeof(list)-1,50,prices,2));
 prices[1].Diamonds=61356676; assert(!WardrobeBuildList(list,sizeof(list),50,prices,2));
 unsigned char b[33]={0xe2,0xb7,33,0,0,0,0,0,0xcd,0x0b};
 b[11]=2; b[15]=101; b[20]=102; b[24]=1;
 WardrobeCart cart;
 assert(WardrobeParseCart(b,sizeof(b),&cart));
 assert(cart.Count==2 && cart.Items[0]==101 && cart.Items[1]==102 && cart.Payment[1]==1);
 assert(!WardrobeParseCart(b,sizeof(b)-1,&cart));
 b[11]=255; assert(!WardrobeParseCart(b,sizeof(b),&cart)); b[11]=2;
 b[20]=101; assert(!WardrobeParseCart(b,sizeof(b),&cart)); b[20]=102;
 b[8]=0; assert(!WardrobeParseCart(b,sizeof(b),&cart)); b[8]=0xcd;
 b[2]=32; assert(!WardrobeParseCart(b,sizeof(b),&cart)); b[2]=33;
 b[15]=0; assert(!WardrobeParseCart(b,sizeof(b),&cart));
 unsigned char full[78]={0xe2,0xb7,73,0,0,0,0,0,0xcd,0x0b};
 full[11]=10;
 for(unsigned i=0;i<10;i++) { uint32_t id=101+i; memcpy(full+15+5*i,&id,4); full[19+5*i]=i%2; }
 assert(WardrobeParseCart(full,73,&cart) && cart.Count==10 && cart.Items[9]==110);
 full[2]=78; full[11]=11;
 assert(!WardrobeParseCart(full,sizeof(full),&cart));
 return 0;
}
