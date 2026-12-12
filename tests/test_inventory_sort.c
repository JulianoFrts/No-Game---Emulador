#include "WorldSvr/ClientProcedures.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
Void WarehouseTouch(Int32 AccountID) { (void)AccountID; }
#include <stddef.h>
#include <stdlib.h>

static struct _RTItemData data;
static UInt16 command;
static UInt8 result;
static unsigned sends;
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef r,Int32 id) {(void)r;return id==123||id==456?&data:NULL;}
Void __wrap_RTCharacterRefreshEquipmentAttributes(RTRuntimeRef r,RTCharacterRef c){(void)r;(void)c;assert(0);}
Void __wrap_RTCharacterNotifyData(RTRuntimeRef r,RTCharacterRef c,Int32 t){(void)r;(void)c;(void)t;assert(0);}
Void SocketSend(SocketRef s,SocketConnectionRef c,Void*p){(void)s;(void)c;assert(((PacketRef)p)->Length==7);command=((S2C_DATA_SORT_INVENTORY*)p)->Command;result=((S2C_DATA_SORT_INVENTORY*)p)->Success;sends++;}
Void SocketDisconnect(SocketRef s,SocketConnectionRef c){(void)s;(void)c;assert(0);}
Void SocketSendAll(SocketRef s,Void*p){(void)s;(void)p;}
static struct _RTItemSlot item(UInt64 id,UInt16 slot,UInt64 opts){struct _RTItemSlot v={0};v.Item.Serial=id;v.SlotIndex=slot;v.ItemOptions=opts;v.Unknown1=123456;v.ItemDuration.Serial=789;return v;}
static void sort(RTRuntimeRef r,RTCharacterRef c,C2S_DATA_SORT_INVENTORY_EP42*p,UInt8 expected){unsigned before=sends;PROC_SORT_INVENTORY(NULL,NULL,NULL,NULL,r,c,(C2S_DATA_SORT_INVENTORY*)p);assert(sends==before+1&&command==2800&&result==expected);}
static void split_multi(RTRuntimeRef r,RTCharacterRef c,UInt8 storage,UInt16 src,UInt32 count,UInt16* dst,unsigned nd,UInt8 expected){
 UInt8 bytes[128]={0};C2S_DATA_SPLIT_INVENTORY_STACK*p=(void*)bytes;p->Signature.Length=sizeof(C2S_DATA_SPLIT_INVENTORY_STACK)+nd*2;
 p->StorageType=storage;p->SourceIndex=src;p->DestinationCount=nd;p->SplitCount=count;p->DataLength=nd*2;memcpy(p->Data,dst,nd*2);
 unsigned before=sends;PROC_SPLIT_INVENTORY_STACK(NULL,NULL,NULL,NULL,r,c,p);assert(sends==before+1&&command==2500&&result==expected);
}
static void split(RTRuntimeRef r,RTCharacterRef c,UInt8 storage,UInt16 src,UInt32 count,UInt16 dst,UInt8 expected){
 split_multi(r,c,storage,src,count,&dst,1,expected);
}
static void combine(RTRuntimeRef r,RTCharacterRef c,UInt16 *src,unsigned ns,UInt16 *dst,UInt32 *counts,unsigned nd,UInt8 expected){
 UInt8 bytes[64]={0};C2S_DATA_COMBINE_INVENTORY_STACKS*p=(void*)bytes;p->Signature.Length=16+ns*2+nd*6;p->SourceCount=ns;p->DestinationCount=nd;p->DataLength=ns*2+nd*6;
 memcpy(p->Data,src,ns*2);for(unsigned i=0;i<nd;i++){memcpy(p->Data+ns*2+i*6,&dst[i],2);memcpy(p->Data+ns*2+i*6+2,&counts[i],4);}
 unsigned before=sends;PROC_COMBINE_INVENTORY_STACKS(NULL,NULL,NULL,NULL,r,c,p);assert(sends==before+1&&command==2501&&result==expected);
}
int main(void){
 _Static_assert(sizeof(C2S_DATA_SORT_INVENTORY_EP42)==2572,"native fixed sort length");
 _Static_assert(offsetof(C2S_DATA_SORT_INVENTORY_EP42,DestinationIndices)==1292,"native destination offset");
 _Static_assert(sizeof(C2S_DATA_COMBINE_INVENTORY_STACKS)==16,"native combine header");
 RTRuntimeRef r=calloc(1,sizeof(*r));RTCharacterRef c=calloc(1,sizeof(*c));assert(r&&c);c->ClientVersion=681;data.MaxStackSize=100;
 c->InventoryInfo.Count=3;c->InventoryInfo.Slots[0]=item(123,0,45);c->InventoryInfo.Slots[1]=item(123,1,20);c->InventoryInfo.Slots[2]=item(456,8,0x30003f8e);
 C2S_DATA_SORT_INVENTORY_EP42 p={0};p.Signature.Length=sizeof(p);p.Count=3;
 p.SourceIndices[0]=0;p.SourceIndices[1]=1;p.SourceIndices[2]=8;
 p.DestinationIndices[0]=1;p.DestinationIndices[1]=8;p.DestinationIndices[2]=0;
 sort(r,c,&p,1);assert(RTInventoryGetSlot(r,&c->InventoryInfo,0)->ItemOptions==0x30003f8e);assert(RTInventoryGetSlot(r,&c->InventoryInfo,1)->ItemOptions==45);assert(RTInventoryGetSlot(r,&c->InventoryInfo,8)->ItemOptions==20);
 struct _RTCharacterInventoryInfo before=c->InventoryInfo;
 p.DestinationIndices[2]=8;sort(r,c,&p,0);assert(!memcmp(&before,&c->InventoryInfo,sizeof(before)));
 p.DestinationIndices[2]=0;p.SourceIndices[1]=0;sort(r,c,&p,0);p.SourceIndices[1]=1;
 p.DestinationIndices[0]=512;sort(r,c,&p,0);p.DestinationIndices[0]=1;
 p.Signature.Length=12;sort(r,c,&p,0);p.Signature.Length=sizeof(p);
 p.Count=641;sort(r,c,&p,0);assert(!memcmp(&before,&c->InventoryInfo,sizeof(before)));
 UInt16 src[]={1,8},dst[]={1,8};UInt32 counts[]={40,25};
 RTInventoryGetSlot(r,&c->InventoryInfo,8)->Unknown1=987654;
 combine(r,c,src,2,dst,counts,2,0);
 assert(RTInventoryGetSlot(r,&c->InventoryInfo,1)->Unknown1==123456&&RTInventoryGetSlot(r,&c->InventoryInfo,8)->Unknown1==987654);
 counts[0]=65;combine(r,c,src,2,dst,counts,1,0);
 assert(c->InventoryInfo.Count==2&&!RTInventoryGetSlot(r,&c->InventoryInfo,8));assert(RTInventoryGetSlot(r,&c->InventoryInfo,1)->ItemOptions==65);
 before=c->InventoryInfo;
 counts[0]=66;combine(r,c,src,1,dst,counts,1,1);counts[0]=101;combine(r,c,src,1,dst,counts,1,1);
 counts[0]=65;dst[0]=0;combine(r,c,src,1,dst,counts,1,1);dst[0]=1;
 src[1]=1;combine(r,c,src,2,dst,counts,1,1);src[1]=0;combine(r,c,src,2,dst,counts,1,1);
 assert(!memcmp(&before,&c->InventoryInfo,sizeof(before)));
 // This organize command consolidates records; it cannot duplicate an identity.
 counts[0]=40;counts[1]=25;combine(r,c,src,1,dst,counts,2,1);
 assert(!memcmp(&before,&c->InventoryInfo,sizeof(before)));
 // Test SPLIT_INVENTORY_STACK (2500)
 // Slot 1 has 65 stackable potions. Split 20 to empty slot 8:
 split(r,c,0,1,20,8,0);
 assert(RTInventoryGetSlot(r,&c->InventoryInfo,1)->ItemOptions==45);
 assert(RTInventoryGetSlot(r,&c->InventoryInfo,8)->ItemOptions==20);
 assert(c->InventoryInfo.Count==3);
 // Fail if destination slot 8 is already occupied:
 split(r,c,0,1,10,8,1);
 assert(RTInventoryGetSlot(r,&c->InventoryInfo,1)->ItemOptions==45);
 // Fail if destination is same as source:
 split(r,c,0,1,10,1,1);
 // Fail if split count is 0:
 split(r,c,0,1,0,5,1);
 // Fail if total split exceeds available:
 split(r,c,0,1,50,5,1);
 // Multi-destination split (Nº de Itens: 2, Nº da Pilha: 3 -> 3 slots with 2 items each, total 6):
 UInt16 dst3[]={10,11,12};
 split_multi(r,c,0,1,2,dst3,3,0);
 assert(RTInventoryGetSlot(r,&c->InventoryInfo,1)->ItemOptions==39);
 assert(RTInventoryGetSlot(r,&c->InventoryInfo,10)->ItemOptions==2);
 assert(RTInventoryGetSlot(r,&c->InventoryInfo,11)->ItemOptions==2);
 assert(RTInventoryGetSlot(r,&c->InventoryInfo,12)->ItemOptions==2);
 // Fail multi-split if any destination is occupied:
 UInt16 dst_occ[]={20,11,22};
 split_multi(r,c,0,1,2,dst_occ,3,1);
 assert(RTInventoryGetSlot(r,&c->InventoryInfo,1)->ItemOptions==39);
 // Fail multi-split if duplicate destination indices:
 UInt16 dst_dup[]={30,30,31};
 split_multi(r,c,0,1,2,dst_dup,3,1);
 assert(RTInventoryGetSlot(r,&c->InventoryInfo,1)->ItemOptions==39);
 // Fail if source slot does not exist:
 split(r,c,0,99,10,5,1);
 // Fail if storage type != 0:
 split(r,c,1,1,10,5,1);
 assert(c->SyncMask&RUNTIME_CHARACTER_SYNC_INVENTORY);
  // Test EVENT_INVENTORY_WITHDRAW (2495)
 {
  UInt8 b[32]={0};C2S_DATA_EVENT_INVENTORY_WITHDRAW*p=(void*)b;
  p->Signature.Length=16+2+6;p->SourceCount=1;p->DestinationCount=1;p->DataLength=8;
  unsigned before=sends;PROC_EVENT_INVENTORY_WITHDRAW(NULL,NULL,NULL,NULL,r,c,p);
  assert(sends==before+1&&command==2495&&result==1);
 }
 // Test DROP_INVENTORY_ITEM (2168)
 {
  C2S_DATA_DROP_INVENTORY_ITEM p={0};p.Signature.Length=sizeof(p);
  p.StorageType=0;p.InventorySlotIndex=0;
  unsigned before=sends;PROC_DROP_INVENTORY_ITEM(NULL,NULL,NULL,NULL,r,c,&p);
  assert(sends==before+1&&command==2168);
 }
 // Test SPECIAL_INVENTORY_ACTION (2170)
 {
  C2S_DATA_SPECIAL_INVENTORY_ACTION p={0};p.Signature.Length=sizeof(p);
  unsigned before=sends;PROC_SPECIAL_INVENTORY_ACTION(NULL,NULL,NULL,NULL,r,c,&p);
  assert(sends==before+1&&command==2170&&result==1);
 }
 // Test INVENTORY_TAB_ACTION (2820)
 {
  C2S_DATA_INVENTORY_TAB_ACTION p={0};p.Signature.Length=sizeof(p);p.TabIndex=2;
  unsigned before=sends;PROC_INVENTORY_TAB_ACTION(NULL,NULL,NULL,NULL,r,c,&p);
  assert(sends==before+1&&command==2820&&result==0);
 }
 // Test INVENTORY_TAB_SECONDARY (2840)
 {
  C2S_DATA_INVENTORY_TAB_SECONDARY p={0};p.Signature.Length=sizeof(p);
  unsigned before=sends;PROC_INVENTORY_TAB_SECONDARY(NULL,NULL,NULL,NULL,r,c,&p);
  assert(sends==before+1&&command==2840&&result==0);
 }
 free(c);free(r);return 0;
}
