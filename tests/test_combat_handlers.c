#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/Notification.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdlib.h>
static unsigned sends,disconnects;static UInt8 response[1024];
UInt32 __wrap_GuildCreditMonsterAPContribution(Int32 characterID, UInt32 apCount) {
 (void)characterID; return apCount;
}
Void SocketSend(SocketRef s,SocketConnectionRef c,Void *p){(void)s;(void)c;assert(((PacketRef)p)->Length<=sizeof(response));memcpy(response,p,((PacketRef)p)->Length);sends++;}
Void SocketDisconnect(SocketRef s,SocketConnectionRef c){(void)s;(void)c;disconnects++;}
static Int32 broadcastX,broadcastY;static UInt16 notifiedCommand;static S2C_POSITION notifiedPosition;
Void BroadcastToWorld(ServerContextRef s,RTWorldRef w,RTEntity e,Int32 x,Int32 y,Void *p){(void)s;(void)w;(void)e;broadcastX=x;broadcastY=y;S2C_DATA_NFY_SKILL_TO_MOB *n=p;notifiedCommand=n->Command;if(n->Command==S2C_NFY_SKILL_TO_MOB)notifiedPosition=n->PositionSet;}
static Void event(RTRuntimeRef r,RTEventRef e,Void *u){(void)r;(void)e;(void)u;}
static Void walking(RTRuntimeRef r,RTCharacterRef c){RTMovementInitialize(r,&c->Movement,100,100,RUNTIME_MOVEMENT_SPEED_BASE,RUNTIME_WORLD_TILE_WALL);c->Movement.IsMoving=true;c->Movement.PositionEnd.X=120;c->Movement.Waypoints[0].X=100;c->Movement.Waypoints[0].Y=100;c->Movement.Waypoints[1].X=120;c->Movement.Waypoints[1].Y=100;c->Movement.WaypointCount=2;}
static void check_skill_ap(UInt16 expectedAP, UInt64 expectedAXP) {
 UInt16 ap;
 UInt64 axp;
 memcpy(&ap,response+50,sizeof(ap));
 memcpy(&axp,response+52,sizeof(axp));
 assert(ap==expectedAP&&axp==expectedAXP);
}
int main(void){
 RTRuntimeRef r=RTRuntimeCreate(event,NULL);RTWorldRef w=&r->Worlds[RTRuntimeCreateWorld(r)];w->WorldIndex=2;w->Tiles=calloc(RUNTIME_WORLD_SIZE*RUNTIME_WORLD_SIZE,sizeof(UInt32));assert(w->Tiles);
 RTCharacterRef c=RTRuntimeCreateCharacter(r);c->Info.Position.WorldID=2;c->ClientVersion=681;c->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=100;c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]=100;c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX]=100;
 c->Info.Ability.Point=700;c->Info.Ability.Exp=9999999;
 r->CharacterSkillDataCount=200;r->CharacterSkillData[0].SkillID=168;r->CharacterSkillData[0].Mp[1]=50;r->CharacterSkillData[0].Multi=1;
 c->SkillSlotInfo.Count=1;c->SkillSlotInfo.Skills[0].ID=168;c->SkillSlotInfo.Skills[0].Index=32;c->SkillSlotInfo.Skills[0].Level=1;
 struct _ServerContext *s=calloc(1,sizeof(*s));struct _ClientContext client={0};client.ClientVersion=681;s->Runtime=r;
 UInt8 bytes[45]={0};C2S_DATA_SKILL_TO_MOB *p=(Void*)bytes;p->Signature.Length=sizeof(bytes);p->SkillIndex=168;p->SlotIndex=32;p->TargetCount=1;p->PositionCharacter.X=103;p->PositionCharacter.Y=100;
 C2S_DATA_SKILL_TO_MOB_TARGET *t=(Void*)(bytes+38);t->Entity.EntityIndex=1;t->Entity.WorldIndex=2;t->Entity.EntityType=RUNTIME_ENTITY_TYPE_MOB;t->EntityIDType=RUNTIME_ENTITY_TYPE_MOB;
 walking(r,c);PROC_SKILL_TO_MOB(s,NULL,&client,NULL,r,c,p);
 assert(disconnects==0&&sends==1);assert(response[102]==1);assert(c->Movement.PositionCurrent.X==103&&!c->Movement.IsMoving);assert(RTCharacterMovementEnd(r,c,103,100));
 assert(response[103+5]==RUNTIME_ATTACK_TYPE_MISS);
 check_skill_ap(700,9999999);
 /* S2C 220 reaches the players around the real position, Info.Position only follows the database sync. */
 assert(notifiedCommand==S2C_NFY_SKILL_TO_MOB&&broadcastX==103&&broadcastY==100&&notifiedPosition.X==103&&notifiedPosition.Y==100);
 /* Invalid displacement and no mana must each answer, not hang the auto loop. */
 walking(r,c);p->PositionCharacter.X=100+RUNTIME_MOVEMENT_RESYNC_MAX_DISTANCE+7;Int32 mp=c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];PROC_SKILL_TO_MOB(s,NULL,&client,NULL,r,c,p);assert(disconnects==0&&sends==3);assert(c->Movement.PositionCurrent.X==100&&c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]==mp);
 check_skill_ap(700,9999999);
 c->Info.Ability.Point=460;c->Info.Ability.Exp=7131223;
 walking(r,c);p->PositionCharacter.X=103;c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]=0;PROC_SKILL_TO_MOB(s,NULL,&client,NULL,r,c,p);assert(disconnects==0&&sends==4);
 check_skill_ap(460,7131223);
 C2S_DATA_ATTACK_TO_MOB attack={0};attack.Signature.Length=sizeof(attack);attack.Entity=t->Entity;attack.EntityIDType=RUNTIME_ENTITY_TYPE_MOB;PROC_ATTACK_TO_MOB(s,NULL,&client,NULL,r,c,&attack);assert(disconnects==0&&sends==5);assert(((S2C_DATA_ATTACK_TO_MOB*)response)->AttackType==RUNTIME_ATTACK_TYPE_MISS);
 assert(((S2C_DATA_ATTACK_TO_MOB*)response)->AP==460&&((S2C_DATA_ATTACK_TO_MOB*)response)->AXP==7131223);
 /* A live mob outside the skill and basic attack reach retains its HP. */
 struct _RTMobData mobData={0};

 RTMobRef mob=RTMobTableAppend(&w->MobTable);
 mob->ID=t->Entity;mob->Data=&mobData;mob->IsSpawned=true;
 mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=100;
 RTMovementInitialize(r,&mob->Movement,120,100,RUNTIME_MOVEMENT_SPEED_BASE,RUNTIME_WORLD_TILE_WALL);
 RTMovementInitialize(r,&c->Movement,103,100,RUNTIME_MOVEMENT_SPEED_BASE,RUNTIME_WORLD_TILE_WALL);
 c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]=100;
 r->CharacterSkillData[0].Reach=3;
 PROC_SKILL_TO_MOB(s,NULL,&client,NULL,r,c,p);
 assert(disconnects==0&&sends==6&&response[103+5]==RUNTIME_ATTACK_TYPE_MISS);
 check_skill_ap(460,7131223);
 assert(mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]==100);
 PROC_ATTACK_TO_MOB(s,NULL,&client,NULL,r,c,&attack);
 assert(disconnects==0&&sends==7&&((S2C_DATA_ATTACK_TO_MOB*)response)->AttackType==RUNTIME_ATTACK_TYPE_MISS);
 assert(mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]==100);
 free(w->Tiles);w->Tiles=NULL;RTRuntimeDestroy(r);free(s);return 0;
}
