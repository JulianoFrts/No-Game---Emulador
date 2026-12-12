/* Movement skills (group 5): the official server answers S2C 175 to the caster and sends S2C 221 to everyone around, caster included. */
#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/Notification.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdlib.h>
static unsigned sends,disconnects,broadcasts,chunkUpdates;
static Int32 cancelledMode;
static UInt8 response[256],notification[256];
static RTEntity broadcastSkip;
static Int32 broadcastX,broadcastY;
Void SocketSend(SocketRef s,SocketConnectionRef c,Void *p){(void)s;(void)c;memcpy(response,p,((PacketRef)p)->Length);sends++;}
Void SocketDisconnect(SocketRef s,SocketConnectionRef c){(void)s;(void)c;disconnects++;}
Void BroadcastToWorld(ServerContextRef s,RTWorldRef w,RTEntity e,Int32 x,Int32 y,Void *p){(void)s;(void)w;assert(sends==1);memcpy(notification,p,((PacketRef)p)->Length);broadcastSkip=e;broadcastX=x;broadcastY=y;broadcasts++;}
Void ServerSendAuraModeEnd(ServerContextRef s,ClientContextRef cl,RTCharacterRef c,Int32 id){(void)s;(void)cl;(void)c;(void)id;assert(0);}
Void ServerSendBattleModeEnd(ServerContextRef s,ClientContextRef cl,RTCharacterRef c,Int32 id){(void)s;(void)cl;(void)c;(void)id;assert(0);}
Void ServerExpireCharacterModes(ServerContextRef s,ClientContextRef cl,RTCharacterRef c,Timestamp now){(void)s;(void)cl;(void)c;(void)now;}
Void ServerCancelCharacterMode(ServerContextRef s,ClientContextRef cl,RTCharacterRef c,Int32 id,Timestamp now){(void)s;(void)cl;(void)c;(void)now;cancelledMode=id;}
static Void event(RTRuntimeRef r,RTEventRef e,Void *u){(void)r;(void)u;if(e->Type==RUNTIME_EVENT_CHARACTER_CHUNK_UPDATE)chunkUpdates++;}
int main(void){
 RTRuntimeRef r=RTRuntimeCreate(event,NULL);RTWorldRef w=&r->Worlds[RTRuntimeCreateWorld(r)];w->WorldIndex=2;w->Tiles=calloc(RUNTIME_WORLD_SIZE*RUNTIME_WORLD_SIZE,sizeof(UInt32));assert(w->Tiles);
 RTCharacterRef c=RTRuntimeCreateCharacter(r);c->Info.Position.WorldID=2;c->ClientVersion=681;c->CharacterIndex=16;c->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=100;c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]=100;c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX]=100;
 r->CharacterSkillDataCount=200;RTCharacterSkillDataRef skill=&r->CharacterSkillData[0];skill->SkillID=150;skill->SkillGroup=RUNTIME_SKILL_GROUP_MOVEMENT;skill->Reach=20;skill->Range=20;
 c->SkillSlotInfo.Count=1;c->SkillSlotInfo.Skills[0].ID=150;c->SkillSlotInfo.Skills[0].Index=32;c->SkillSlotInfo.Skills[0].Level=1;
 struct _ServerContext *s=calloc(1,sizeof(*s));assert(s);s->Runtime=r;struct _ClientContext client={0};client.ClientVersion=681;client.CharacterIndex=16;client.CharacterEntity=c->ID;
 UInt8 bytes[sizeof(C2S_DATA_SKILL_TO_CHARACTER)+sizeof(C2S_DATA_SKILL_GROUP_MOVEMENT)]={0};
 C2S_DATA_SKILL_TO_CHARACTER *p=(Void*)bytes;C2S_DATA_SKILL_GROUP_MOVEMENT *d=(Void*)p->Data;
 p->Signature.Length=sizeof(bytes);p->SkillIndex=150;p->SlotIndex=32;
 /* Inside a chunk: the observers get the skill and the final position, the same index and entity as the spawn. */
 RTMovementInitialize(r,&c->Movement,100,100,RUNTIME_MOVEMENT_SPEED_BASE,RUNTIME_WORLD_TILE_WALL);
 d->PositionBegin.X=100;d->PositionBegin.Y=100;d->PositionEnd.X=104;d->PositionEnd.Y=101;
 PROC_SKILL_TO_CHARACTER(s,NULL,&client,NULL,r,c,p);
 assert(disconnects==0&&sends==1&&broadcasts==1&&chunkUpdates==0);
 assert(((PacketRef)response)->Length==16&&((S2C_DATA_SKILL_TO_CHARACTER*)response)->Command==175);
 S2C_DATA_NFY_SKILL_TO_CHARACTER *n=(Void*)notification;
 assert(((PacketRef)notification)->Length==20&&n->Command==221&&n->SkillIndex==150);
 S2C_DATA_NFY_SKILL_GROUP_MOVEMENT *m=(Void*)n->Data;
 assert(m->CharacterIndex==16&&m->Entity.Serial==c->ID.Serial&&m->PositionEnd.X==104&&m->PositionEnd.Y==101);
 assert(broadcastSkip.Serial==kEntityNull.Serial&&broadcastX==104&&broadcastY==101);
 assert(c->Movement.PositionCurrent.X==104&&c->Movement.PositionEnd.Y==101&&!c->Movement.IsMoving);
 /* Crossing a chunk updates the view like any other movement. */
 Int32 border=(1<<RUNTIME_WORLD_CHUNK_SIZE_EXPONENT)*8;
 RTMovementInitialize(r,&c->Movement,border-2,100,RUNTIME_MOVEMENT_SPEED_BASE,RUNTIME_WORLD_TILE_WALL);
 sends=0;d->PositionBegin.X=border-2;d->PositionBegin.Y=100;d->PositionEnd.X=border+2;d->PositionEnd.Y=100;
 PROC_SKILL_TO_CHARACTER(s,NULL,&client,NULL,r,c,p);
 assert(disconnects==0&&broadcasts==2&&chunkUpdates==1);
 /* Rejected preparations must never debit mana or activate a mode. */
 RTMovementInitialize(r,&c->Movement,100,100,RUNTIME_MOVEMENT_SPEED_BASE,RUNTIME_WORLD_TILE_WALL);
 skill->Mp[1]=100;c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]=100;
 skill->SkillGroup=RUNTIME_SKILL_GROUP_COMBO;
 unsigned previousSends=sends,previousBroadcasts=broadcasts;
 PROC_SKILL_TO_CHARACTER(s,NULL,&client,NULL,r,c,p);
 assert(disconnects==1&&sends==previousSends&&broadcasts==previousBroadcasts);
 assert(c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]==100);
 /* A different requested skill must not borrow the learned slot's cost/effect. */
 skill->SkillGroup=RUNTIME_SKILL_GROUP_MOVEMENT;p->SkillIndex=151;
 PROC_SKILL_TO_CHARACTER(s,NULL,&client,NULL,r,c,p);
 assert(disconnects==2&&c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]==100);
 p->SkillIndex=150;p->Signature.Length=sizeof(C2S_DATA_SKILL_TO_CHARACTER)-1;
 PROC_SKILL_TO_CHARACTER(s,NULL,&client,NULL,r,c,p);
 assert(disconnects==3&&c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]==100);
 p->Signature.Length=sizeof(bytes);d->PositionBegin.X=120;d->PositionBegin.Y=100;
 PROC_SKILL_TO_CHARACTER(s,NULL,&client,NULL,r,c,p);
 assert(disconnects==3&&c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]==100);
 assert(sends==previousSends+1&&broadcasts==previousBroadcasts);
 assert(((S2C_DATA_MOVEMENT_END*)response)->Command==S2C_MOVEMENT_END);
 assert(((S2C_DATA_MOVEMENT_END*)response)->Position.X==100);
 assert(c->Movement.PositionCurrent.X==100);
 /* The client's neighbouring diagonal start is allowed, but the server still traces its own path. */
 d->PositionBegin.X=101;d->PositionBegin.Y=101;d->PositionEnd.X=104;d->PositionEnd.Y=100;
 w->Tiles[102+100*RUNTIME_WORLD_SIZE]=RUNTIME_WORLD_TILE_WALL;
 PROC_SKILL_TO_CHARACTER(s,NULL,&client,NULL,r,c,p);
 assert(disconnects==3&&sends==previousSends+2&&broadcasts==previousBroadcasts);
 assert(((S2C_DATA_MOVEMENT_END*)response)->Command==S2C_MOVEMENT_END);
 assert(c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]==100&&c->Movement.PositionCurrent.X==100);
 w->Tiles[102+100*RUNTIME_WORLD_SIZE]=0;
 sends=0;
 PROC_SKILL_TO_CHARACTER(s,NULL,&client,NULL,r,c,p);
 assert(disconnects==3&&sends==1&&broadcasts==previousBroadcasts+1);
 assert(c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]==90);
 assert(((S2C_DATA_SKILL_GROUP_MOVEMENT*)((S2C_DATA_SKILL_TO_CHARACTER*)response)->Data)->CharacterMP==90);
 /* A movement skill can interrupt a walk with WASD held. */
 c->Movement.IsMoving=true;
 c->Movement.PositionEnd.X=112;
 d->PositionBegin.X=108;d->PositionBegin.Y=100;d->PositionEnd.X=114;
 sends=0;
 PROC_SKILL_TO_CHARACTER(s,NULL,&client,NULL,r,c,p);
 assert(disconnects==3&&sends==1&&broadcasts==previousBroadcasts+2);
 assert(c->Movement.PositionCurrent.X==114&&!c->Movement.IsMoving);
 assert(c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]==80);
 /* A valid skill request queued before resurrection cannot disconnect a dead character. */
 c->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=0;
 PROC_SKILL_TO_CHARACTER(s,NULL,&client,NULL,r,c,p);
 assert(disconnects==3&&sends==1&&broadcasts==previousBroadcasts+2);
 assert(c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]==80);
 /* Mode shutdown is allowed while moving even if the character cannot pay the activation's MP cost. */
 c->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=100;
 c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]=0;
 c->Movement.IsMoving=true;
 r->CharacterSkillDataCount=400;
 r->CharacterSkillData[1]=(struct _RTCharacterSkillData){.SkillID=333,.SkillGroup=RUNTIME_SKILL_GROUP_ASTRAL,.Mp={0,100}};
 c->SkillSlotInfo.Skills[0].ID=333;
 UInt8 auraBytes[sizeof(C2S_DATA_SKILL_TO_CHARACTER)+sizeof(C2S_DATA_SKILL_GROUP_ASTRAL)]={0};
 C2S_DATA_SKILL_TO_CHARACTER* aura=(Void*)auraBytes;
 aura->Signature.Length=sizeof(auraBytes);aura->SkillIndex=333;aura->SlotIndex=32;
 PROC_SKILL_TO_CHARACTER(s,NULL,&client,NULL,r,c,aura);
 assert(cancelledMode==333&&disconnects==3&&c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]==0);
 free(w->Tiles);w->Tiles=NULL;RTRuntimeDestroy(r);free(s);return 0;
}
