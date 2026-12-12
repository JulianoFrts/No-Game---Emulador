#include "WorldSvr/ClientProcedures.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdlib.h>
static S2C_DATA_BUY_SKILLBOOK reply;static unsigned sends,disconnects;static struct _RTItemData book;
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef r,UInt32 id){(void)r;return id==1847?&book:NULL;}
Void SocketSend(SocketRef s,SocketConnectionRef c,Void *p){(void)s;(void)c;assert(((PacketRef)p)->Length==sizeof(reply));memcpy(&reply,p,sizeof(reply));sends++;}
Void SocketDisconnect(SocketRef s,SocketConnectionRef c){(void)s;(void)c;disconnects++;}
int main(void){
 RTRuntimeRef r=calloc(1,sizeof(*r));RTCharacterRef c=calloc(1,sizeof(*c));assert(r&&c);book.BuyPrice=1000;
 r->TrainerDataCount=1;r->TrainerData[0].WorldID=1;r->TrainerData[0].NpcID=2;r->TrainerData[0].SkillCount=1;
 r->TrainerData[0].Skills[0]=(struct _RTTrainerSkillData){.ID=1,.SlotID=0,.Level=1,.SkillBookID=1847};c->Info.Position.WorldID=1;c->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ]=2000;
 C2S_DATA_BUY_SKILLBOOK p={0};p.Signature.Length=sizeof(p);p.NpcID=2;p.SkillID=1;p.InventorySlotIndex=0;
 PROC_BUY_SKILLBOOK(NULL,NULL,NULL,NULL,r,c,&p);assert(sends==1&&disconnects==0);
 /* EP42 0x1408c7eac reads a 32-bit result at +6; zero is success. */
 assert(reply.Result==0);assert(reply.ItemID==1847&&reply.ItemOptions==1);assert(c->InventoryInfo.Count==1&&c->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ]==1000);
 PROC_BUY_SKILLBOOK(NULL,NULL,NULL,NULL,r,c,&p);assert(reply.Result!=0&&c->InventoryInfo.Count==1&&c->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ]==1000);
 c->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ]=999;p.InventorySlotIndex=1;PROC_BUY_SKILLBOOK(NULL,NULL,NULL,NULL,r,c,&p);assert(reply.Result==5&&c->InventoryInfo.Count==1&&c->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ]==999);
 p.NpcID=99;PROC_BUY_SKILLBOOK(NULL,NULL,NULL,NULL,r,c,&p);assert(reply.Result!=0&&disconnects==0);free(r);free(c);return 0;
}
