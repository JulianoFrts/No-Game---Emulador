#include "WorldSvr/Notification.h"
#include "WorldSvr/ClientProtocol.h"
#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/CharacterSpawn.h"
#include "WorldSvr/BattleMode.h"
#include "WorldSvr/Server.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include "OptionsFixture.h"
#include <stdlib.h>
static struct _ClientContext clients[2];
static UInt8 frames[2][4096];
static UInt32 lengths[2],sends,infos;
static Bool captureModeEnds;
static UInt8 modeEndFrames[6][64];
static unsigned modeEndCount;
static UInt16 read16(const UInt8*p){UInt16 n;memcpy(&n,p,2);return n;}
static struct _Socket clientSocket;
static struct _SocketConnection testConnections[2];
/* S2C 323 is a raw 27-byte auxiliary frame; keep the spawn frame for layout assertions. */
Void SocketSend(SocketRef s,SocketConnectionRef c,Void *p){
 (void)s;
 UInt32 n=((PacketRef)p)->Length;
 if(n==27 && read16((const UInt8*)p+4)==323){infos++;return;}
 unsigned i=c==clients[0].Connection?0:1;
 if (captureModeEnds && i==0) {
  assert(modeEndCount < sizeof(modeEndFrames)/sizeof(modeEndFrames[0]));
  assert(n <= sizeof(modeEndFrames[0]));
  memcpy(modeEndFrames[modeEndCount++],p,n);
 }
 assert(n<=sizeof(frames[i]));memcpy(frames[i],p,n);lengths[i]=n;sends++;
}
Void SocketSendAll(SocketRef s,Void*p){(void)s;(void)p;}
Void SocketDisconnect(SocketRef s,SocketConnectionRef c){(void)s;(void)c;assert(!"Unexpected disconnect");}
Void ServerUpdateParties(ServerContextRef s){(void)s;}
UInt32 GuildCreditMonsterAPContribution(Int32 characterID, UInt32 apCount) {
 (void)characterID;
 return apCount;
}
Void AwakenedAuraUpdateProgress(ServerContextRef s, ClientContextRef c, RTCharacterRef ch, Timestamp n, Bool f){(void)s;(void)c;(void)ch;(void)n;(void)f;}
ClientContextRef ServerGetClientByEntity(ServerContextRef s,RTEntity e){(void)s;for(unsigned i=0;i<2;i++)if(clients[i].CharacterEntity.Serial==e.Serial)return &clients[i];return NULL;}
static Void event(RTRuntimeRef r,RTEventRef e,Void*u){(void)r;(void)e;(void)u;}
static UInt64 read64(const UInt8*p){UInt64 n;memcpy(&n,p,8);return n;}
static UInt32 read32(const UInt8*p){UInt32 n;memcpy(&n,p,4);return n;}

static void TestModeEndNotifications(ServerContextRef Server, RTCharacterRef Character, Int32 BattleSkill) {
 const Timestamp end = 91000;
 struct _RTCharacterSkillData aura = { .SkillID=333, .SkillGroup=31, .ValueCount=1 };
 struct _RTCharacterSkillData battle = { .SkillID=BattleSkill, .SkillGroup=32, .ValueCount=1 };
 Server->Runtime->BattleStyleLevelFormulaData[0].BaseHP = 1000;
 Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 1000;
 Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 10000;
 Character->IsAstralWeaponActive=true;
 assert(BattleModeActivate(Server->Runtime,Character,&battle,1,1000)==BATTLE_MODE_OK);
 assert(AuraModeActivate(Server->Runtime,Character,&aura,1,71000)==AURA_MODE_OK);
 modeEndCount=0;
 captureModeEnds=true;
 ServerExpireCharacterModes(Server,&clients[0],Character,end-1);
 assert(modeEndCount==0);
 ServerExpireCharacterModes(Server,&clients[0],Character,end);
 captureModeEnds=false;
 assert(modeEndCount==4);
 assert(Character->BuffList.Count==0);
 const S2C_DATA_NFY_SKILL_TO_CHARACTER* auraOff=(const Void*)modeEndFrames[0];
 const S2C_DATA_NFY_SKILL_GROUP_ASTRAL_WEAPON* auraData=(const Void*)auraOff->Data;
 const S2C_DATA_SKILL_TO_CHARACTER* auraAck=(const Void*)modeEndFrames[1];
 const S2C_DATA_NFY_SKILL_TO_CHARACTER* battleOff=(const Void*)modeEndFrames[2];
 const S2C_DATA_NFY_SKILL_GROUP_BATTLE_MODE* battleData=(const Void*)battleOff->Data;
 const S2C_DATA_SKILL_TO_CHARACTER* battleAck=(const Void*)modeEndFrames[3];
 const UInt8 astral=RUNTIME_CHARACTER_EXTENDED_STYLE_ASTRAL_WEAPON;
 assert(auraOff->Command==221 && auraOff->SkillIndex==333 && !auraData->IsActivation);
 assert(auraData->CharacterExtendedStyle==(astral | BattleModeExtendedStyleBit(BattleModeLevel(BattleSkill))));
 assert(auraAck->Command==175 && auraAck->SkillIndex==333);
 assert(battleOff->Command==221 && battleOff->SkillIndex==BattleSkill && !battleData->IsActivation);
 assert(battleData->CharacterExtendedStyle==astral);
 assert(battleAck->Command==175 && battleAck->SkillIndex==BattleSkill);
}
int main(void){
 LoadOptionsFixture("[Features]\nCharacterSpawn=1\n");
 RTRuntimeRef r=RTRuntimeCreate(event,NULL);RTWorldRef w=&r->Worlds[RTRuntimeCreateWorld(r)];w->WorldIndex=2;
 w->Tiles=calloc(RUNTIME_WORLD_SIZE*RUNTIME_WORLD_SIZE,sizeof(UInt32));assert(w->Tiles);
 struct _ServerContext *s=calloc(1,sizeof(*s));assert(s);s->Runtime=r;
 RTCharacterRef characters[2];
 for(unsigned i=0;i<2;i++){
  RTCharacterRef c=characters[i]=RTRuntimeCreateCharacter(r);c->Info.Position.WorldID=2;c->ClientVersion=681;c->CharacterIndex=101+i;
  c->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level=200;c->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level=100;c->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level=70;
  c->Info.Style.BattleStyle=1;c->Info.Style.BattleRank=20;
  c->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX]=1000000000;c->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=999999999;
  c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX]=500;c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]=499;
  RTMovementInitialize(r,&c->Movement,40+i,50,RUNTIME_MOVEMENT_SPEED_BASE,0);
  clients[i].ClientVersion=681;clients[i].CharacterIndex=c->CharacterIndex;clients[i].CharacterEntity=c->ID;strcpy(clients[i].CharacterName,i?"Fred":"Juliano");clients[i].Connection=&testConnections[i];
  w->Characters[w->CharacterCount++]=c->ID;
 }
 characters[1]->Nation=2;
 characters[1]->EquipmentInfo.Count=2;
 for(unsigned i=0;i<2;i++){RTItemSlotRef item=&characters[1]->EquipmentInfo.Slots[i];item->SlotIndex=i;item->Item.Serial=33555423+i;item->ItemOptions=0x123456789abcdef0ULL+i;item->ItemDuration.Serial=123+i;}
  ServerUpdateCharacterView(s,&clients[0]);assert(sends==2);
 /* Native 681 receiver 0x140905678: fixed record 0x9e, then names, 21-byte equipment. */
 const UInt8*p=frames[0]+8;assert(lengths[0]==8 + 0x9e + 1 + 4 + 1 + 42 + 21*10);
 assert(read32(p+8)==200&&read16(p+0xc)==100);assert(p[0x23]==1&&p[0x24]==70);
 assert(read64(p+0x25)==1000000000ULL&&read64(p+0x2d)==999999999ULL);
 assert(read32(p+0x45)==450&&read16(p+0x49)==41&&read16(p+0x4b)==50);
 assert(read16(p+0x4d)==41&&read16(p+0x4f)==50);assert(read16(p+0x51)==0&&p[0x53]==2);
 assert(read32(p+0x58)==SwapUInt32(characters[1]->Info.Style.RawValue));assert(p[0x66]==2);
 assert(p[0x9e]==5&&!memcmp(p+0x9f,"Fred",4));assert(p[0xa3]==0);
 const UInt8*eq=p+0xa4;assert(eq[0]==0&&read64(eq+1)==33555423&&read64(eq+9)==0x123456789abcdef0ULL&&read32(eq+17)==123);
 assert(eq[21]==1&&read64(eq+22)==33555424);
 /* Refused malformed records must not write a partial packet. */
 UInt8 guarded[2048];memset(guarded,0xa5,sizeof(guarded));
 assert(!Ep42BuildCharacterSpawn(102,"Fred",characters[1],guarded,8));assert(guarded[0]==0xa5);
 assert(!Ep42BuildCharacterSpawn(102,"",characters[1],guarded,sizeof(guarded)));assert(guarded[0]==0xa5);
 characters[1]->EquipmentInfo.Slots[1].SlotIndex=0;
 assert(!Ep42BuildCharacterSpawn(102,"Fred",characters[1],guarded,sizeof(guarded)));assert(guarded[0]==0xa5);
 characters[1]->EquipmentInfo.Slots[1].SlotIndex=1;
 characters[1]->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level=255;
 assert(Ep42BuildCharacterSpawn(102,"Fred",characters[1],guarded,sizeof(guarded)));assert(guarded[8+0x23]==0&&guarded[8+0x24]==0);
 characters[1]->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level=70;
 /* New EP42 equipment addresses preserve the same 21-byte wire record. */
 for (UInt32 slot=47;slot<=50;slot++) {
  characters[1]->EquipmentInfo.Slots[1].SlotIndex=slot;
  assert(Ep42BuildCharacterSpawn(102,"Fred",characters[1],guarded,sizeof(guarded)));
  assert(guarded[8+0xa4+21]==slot);
 }
 characters[1]->EquipmentInfo.Slots[1].SlotIndex=51;
 assert(!Ep42BuildCharacterSpawn(102,"Fred",characters[1],guarded,sizeof(guarded)));
 characters[1]->EquipmentInfo.Slots[1].SlotIndex=1;
 /* The receiving client's version selects the format, including mixed-version worlds. */
 clients[0].ViewChunkValid=false;clients[0].ClientVersion=596;ServerUpdateCharacterView(s,&clients[0]);
 assert(lengths[0]==8 + 0x7e + 1 + 4 + 1 + 42);
 clients[0].ClientVersion=681;clients[0].ViewChunkValid=false;characters[1]->Movement.IsMoving=true;characters[1]->Movement.PositionEnd.X=47;
 ServerUpdateCharacterView(s,&clients[0]);assert(read16(frames[0]+8+0x4d)==47);
 /* A player entering and then leaving view disappears in both directions. */
 characters[0]->Movement.PositionCurrent.X=250;characters[0]->Movement.PositionCurrent.Y=250;
 ServerUpdateCharacterView(s,&clients[0]);assert(((S2C_DATA_CHARACTERS_DESPAWN*)frames[0])->Command==201);
 assert(((S2C_DATA_CHARACTERS_DESPAWN*)frames[0])->CharacterIndex==102);
 /* Official sequence (capture 20261101-145124): a player coming into view (0x32) has no S2C 323. */
 characters[0]->Movement.PositionCurrent.X=40;characters[0]->Movement.PositionCurrent.Y=50;
 sends=0;infos=0;ServerUpdateCharacterView(s,&clients[0]);
 assert(sends==2&&frames[0][7]==0x32&&frames[1][7]==0x32&&infos==0);
 /* World entry: the list (0) for the one entering and the entry (0x30) for the ones around, both with S2C 323. */
 clients[0].ViewChunkValid=false;sends=0;infos=0;ServerUpdateCharacterView(s,&clients[0]);
 assert(sends==2&&frames[0][7]==0&&frames[1][7]==0x30&&infos==2);
 /* The players around are sent once more to the client that entered, and nobody else gets a new spawn. */
 ArrayInitializeEmpty(&clientSocket.Connections,sizeof(struct _SocketConnection),2);
 for(unsigned i=0;i<2;i++){SocketConnectionRef connection=ArrayAppendUninitializedElement(&clientSocket.Connections);memset(connection,0,sizeof(*connection));connection->Userdata=&clients[i];}
 s->ClientSocket=&clientSocket;
 /* 21/11: o reenvio leva tambem a lista de mobs (202) antes dos jogadores; o 202 do warp se perdia com o mapa carregando */
 clients[0].ViewRefreshTimestamp=1;sends=0;lengths[1]=0;ServerRefreshCharacterViews(s);
 assert(sends==2&&frames[0][7]==0&&lengths[1]==0&&clients[0].ViewRefreshTimestamp==0);
 sends=0;ServerRefreshCharacterViews(s);assert(sends==0);
 /* A wardrobe update goes only to the nearby viewer, preserving its equipment. */
 clients[0].ViewChunkValid=true; clients[0].ViewChunkX=40 >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
 clients[0].ViewChunkY=50 >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
 characters[1]->WardrobeVisualIDs[3]=777; sends=infos=0; lengths[1]=0;
 ServerBroadcastWardrobeAppearance(s,&clients[1]);
 assert(sends==1 && lengths[1]==0 && infos==0);
 const UInt8 *appearance=frames[0]+8+0xa4+42;
 assert(appearance[3*21]==3 && read64(appearance+3*21+1)==777);
 assert(read64(frames[0]+8+0xa4+1)==33555423);
 clients[0].ViewChunkX=250 >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
 sends=infos=0; ServerBroadcastWardrobeAppearance(s,&clients[1]); assert(sends==0 && infos==0);
 clients[0].ViewChunkValid=false; sends=0;
 ServerBroadcastWardrobeAppearance(s,&clients[1]); assert(sends==0);
 ArrayDeinitialize(&clientSocket.Connections);
 /* Real movement handlers preserve the EP42 receiver's float coordinates and direction, with the same index as the spawn. */
 RTMovementInitialize(r,&characters[0]->Movement,40,50,RUNTIME_MOVEMENT_SPEED_BASE,0);
 C2S_DATA_KEY_MOVEMENT_BEGIN move={0};move.Signature.Length=sizeof(move);
 move.PositionStartX=40;move.PositionStartY=50;move.PositionCurrentX=41;move.PositionCurrentY=50;
 move.PositionEndX=45.25f;move.PositionEndY=50.75f;move.Direction=3;
 PROC_KEY_MOVEMENT_BEGIN(s,NULL,&clients[0],NULL,r,characters[0],&move);
 assert(lengths[1]==31);S2C_DATA_KEY_MOVEMENT_BEGIN *walk=(Void*)frames[1];
 assert(walk->Command==403&&walk->CharacterIndex==101&&walk->PositionEndX==45.25f&&walk->PositionEndY==50.75f&&walk->Direction==3);
 C2S_DATA_CHANGE_DIRECTION turn={0};turn.Direction=1.25f;
 PROC_CHANGE_DIRECTION(s,NULL,&clients[0],NULL,r,characters[0],&turn);
 assert(lengths[1]==14&&((S2C_DATA_CHANGE_DIRECTION*)frames[1])->Command==392);
 assert(((S2C_DATA_CHANGE_DIRECTION*)frames[1])->CharacterIndex==101);
 assert(((S2C_DATA_CHANGE_DIRECTION*)frames[1])->Direction==1.25f);
 C2S_DATA_KEY_MOVEMENT_END stop={0};stop.PositionCurrentX=40;stop.PositionCurrentY=50;
 PROC_KEY_MOVEMENT_END(s,NULL,&clients[0],NULL,r,characters[0],&stop);
 assert(lengths[1]==18&&((S2C_DATA_KEY_MOVEMENT_END*)frames[1])->Command==404);
 assert(((S2C_DATA_KEY_MOVEMENT_END*)frames[1])->CharacterIndex==101);
 assert(((S2C_DATA_KEY_MOVEMENT_END*)frames[1])->PositionCurrentX==40);
 RTMovementInitialize(r,&characters[0]->Movement,40,50,RUNTIME_MOVEMENT_SPEED_BASE,0);
 C2S_DATA_MOVEMENT_BEGIN legacyBegin={0};legacyBegin.Signature.Length=sizeof(legacyBegin);legacyBegin.WorldID=2;
 legacyBegin.PositionBegin.X=40;legacyBegin.PositionBegin.Y=50;legacyBegin.PositionCurrent.X=41;legacyBegin.PositionCurrent.Y=50;legacyBegin.PositionEnd.X=45;legacyBegin.PositionEnd.Y=50;
 PROC_MOVEMENT_BEGIN(s,NULL,&clients[0],NULL,r,characters[0],&legacyBegin);
 assert(((S2C_DATA_MOVEMENT_BEGIN*)frames[1])->Command==210&&((S2C_DATA_MOVEMENT_BEGIN*)frames[1])->CharacterIndex==101);
 C2S_DATA_MOVEMENT_END legacyEnd={0};legacyEnd.Signature.Length=sizeof(legacyEnd);legacyEnd.Position.X=40;legacyEnd.Position.Y=50;
 PROC_MOVEMENT_END(s,NULL,&clients[0],NULL,r,characters[0],&legacyEnd);
 assert(((S2C_DATA_MOVEMENT_END*)frames[1])->Command==211&&((S2C_DATA_MOVEMENT_END*)frames[1])->CharacterIndex==101);
 RTMovementInitialize(r,&characters[0]->Movement,40,50,RUNTIME_MOVEMENT_SPEED_BASE,0);
 PROC_MOVEMENT_BEGIN(s,NULL,&clients[0],NULL,r,characters[0],&legacyBegin);
 C2S_DATA_MOVEMENT_CHANGE legacyChange={0};legacyChange.Signature.Length=sizeof(legacyChange);legacyChange.WorldID=2;
 legacyChange.PositionBegin.X=40;legacyChange.PositionBegin.Y=50;legacyChange.PositionCurrent.X=40;legacyChange.PositionCurrent.Y=50;
 legacyChange.PositionEnd.X=45;legacyChange.PositionEnd.Y=50;
 PROC_MOVEMENT_CHANGE(s,NULL,&clients[0],NULL,r,characters[0],&legacyChange);
 assert(((S2C_DATA_MOVEMENT_CHANGE*)frames[1])->Command==212&&((S2C_DATA_MOVEMENT_CHANGE*)frames[1])->CharacterIndex==101);
 RTMovementInitialize(r,&characters[0]->Movement,40,50,RUNTIME_MOVEMENT_SPEED_BASE,0);
 C2S_DATA_KEY_MOVEMENT_BEGIN keyBegin={0};keyBegin.Signature.Length=sizeof(keyBegin);keyBegin.PositionStartX=40;keyBegin.PositionStartY=50;
 keyBegin.PositionCurrentX=41;keyBegin.PositionCurrentY=50;keyBegin.PositionEndX=45;keyBegin.PositionEndY=50;
 PROC_KEY_MOVEMENT_BEGIN(s,NULL,&clients[0],NULL,r,characters[0],&keyBegin);
 C2S_DATA_KEY_MOVEMENT_CHANGE keyChange={0};keyChange.Signature.Length=sizeof(keyChange);
 keyChange.PositionStartX=40;keyChange.PositionStartY=50;keyChange.PositionCurrentX=40;keyChange.PositionCurrentY=50;
 keyChange.PositionEndX=45;keyChange.PositionEndY=50;keyChange.Direction=2;
 PROC_KEY_MOVEMENT_CHANGE(s,NULL,&clients[0],NULL,r,characters[0],&keyChange);
 assert(((S2C_DATA_KEY_MOVEMENT_CHANGE*)frames[1])->Command==406&&((S2C_DATA_KEY_MOVEMENT_CHANGE*)frames[1])->CharacterIndex==101);
 /* Delayed stops keep the position. A validated movement change may start a new path. */
 RTMovementInitialize(r,&characters[0]->Movement,40,50,RUNTIME_MOVEMENT_SPEED_BASE,0);
 sends=0;
 legacyEnd.Position.X=45;
 stop.PositionCurrentX=45;
 PROC_MOVEMENT_END(s,NULL,&clients[0],NULL,r,characters[0],&legacyEnd);
 PROC_KEY_MOVEMENT_END(s,NULL,&clients[0],NULL,r,characters[0],&stop);
 assert(sends==0 && characters[0]->Movement.PositionCurrent.X==40);
 PROC_MOVEMENT_CHANGE(s,NULL,&clients[0],NULL,r,characters[0],&legacyChange);
 PROC_KEY_MOVEMENT_CHANGE(s,NULL,&clients[0],NULL,r,characters[0],&keyChange);
 assert(sends==2 && characters[0]->Movement.IsMoving && characters[0]->Movement.PositionCurrent.X==40);
 sends=0;
 legacyBegin.WorldID=1;
 legacyBegin.PositionBegin.X=legacyBegin.PositionCurrent.X=legacyBegin.PositionEnd.X=40;
 legacyBegin.PositionBegin.Y=legacyBegin.PositionCurrent.Y=legacyBegin.PositionEnd.Y=50;
 PROC_MOVEMENT_BEGIN(s,NULL,&clients[0],NULL,r,characters[0],&legacyBegin);
 assert(sends==0 && characters[0]->Movement.PositionCurrent.X==40);
 /* Test item spawn: solo drop sets Unknown1 to killer index, party drop sets Unknown2 to PartyID. */
 struct _RTEvent itemEvent = {0};
 itemEvent.Type = RUNTIME_EVENT_ITEM_SPAWN;
 itemEvent.World = w;
 itemEvent.SourceID = characters[0]->ID;
 itemEvent.TargetID = (RTEntity){.Serial = 10, .EntityType = RUNTIME_ENTITY_TYPE_ITEM};
 itemEvent.X = 40; itemEvent.Y = 50;
 itemEvent.Data.ItemSpawn.Entity = itemEvent.TargetID;
 itemEvent.Data.ItemSpawn.ItemID = 123;
 itemEvent.Data.ItemSpawn.ItemOptions = 456;
 itemEvent.Data.ItemSpawn.X = 40; itemEvent.Data.ItemSpawn.Y = 50;
 itemEvent.Data.ItemSpawn.UniqueKey = 789;
 clients[0].PartyID = 0;
 ServerRuntimeOnEvent(r, &itemEvent, s);
 S2C_DATA_NFY_SPAWN_ITEM* spawn_nfy = (Void*)frames[0];
 assert(spawn_nfy->Command == S2C_NFY_SPAWN_ITEM && spawn_nfy->Count == 1);
 S2C_DATA_NFY_SPAWN_ITEM_INDEX* spawn_idx = (Void*)spawn_nfy->Data;
 assert(spawn_idx->CharacterIndex == 101 && spawn_idx->PartyID == 0);
 assert(spawn_idx->SourceIndex == 0 && spawn_idx->Context == 4);
 clients[0].PartyID = 0x1234;
 ServerRuntimeOnEvent(r, &itemEvent, s);
 spawn_nfy = (Void*)frames[0];
 spawn_idx = (Void*)spawn_nfy->Data;
 assert(spawn_idx->CharacterIndex == 0 && spawn_idx->PartyID == 0x1234);
 assert(spawn_idx->SourceIndex == 0 && spawn_idx->Context == 4);
 struct _RTEvent attack = {0};
 attack.Type = RUNTIME_EVENT_MOB_ATTACK;
 attack.World = w;
 attack.X = 40; attack.Y = 50;
 attack.SourceID = (RTEntity){.EntityType=RUNTIME_ENTITY_TYPE_MOB,.WorldIndex=2,.EntityIndex=7};
 attack.Data.MobAttack.PatternAttackID = 1151;
 attack.Data.MobAttack.ResultCount = 1;
 attack.Data.MobAttack.Results[0].Entity = characters[0]->ID;
 clients[1].ClientVersion = 596;
 sends = 0;
 ServerRuntimeOnEvent(r, &attack, s);
 assert(sends == 2);
 assert(lengths[0] == 141 && read16(frames[0] + 4) == S2C_NFY_MOB_PATTERN_ATTACK);
 assert(read32(frames[0] + 10) == 1151);
 assert(lengths[1] == 77 && read16(frames[1] + 4) == S2C_NFY_MOB_ATTACK_AOE);
 w->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
 w->Mandarat.Enabled = true;
 w->Mandarat.PortalEntityIndex = 115;
 RTMobRef marker = RTMobTableAppend(&w->MobTable);
 marker->ID = (RTEntity){ .WorldIndex = w->WorldIndex, .EntityType = RUNTIME_ENTITY_TYPE_MOB, .EntityIndex = 115 };
 marker->Spawn.MobSpeciesID = 646;
 marker->IsKilled = true;
 marker->IsDead = true;
 struct _RTEvent portal = { .Type = RUNTIME_EVENT_MOB_DESPAWN, .World = w, .TargetID = marker->ID };
 sends = 0;
 ServerRuntimeOnEvent(r, &portal, s);
 assert(sends == 2 && read16(frames[0] + 4) == S2C_MOBS_DESPAWN);
 w->Mandarat.RoomCleared = true;
 sends = 0;
 ServerRuntimeOnEvent(r, &portal, s);
 assert(sends == 3);
 assert(lengths[0] == 11 && read16(frames[0] + 4) == S2C_DUNGEON_MOB_DEATHS);
 assert(frames[0][6] == 1 && read32(frames[0] + 7) == marker->ID.Serial);
 assert(read16(frames[1] + 4) == S2C_MOBS_DESPAWN);
 w->DungeonID = 4280;
 marker->ID.EntityIndex = 9;
 marker->Spawn.MobSpeciesID = 2639;
 marker->SuppressKillTrigger = true;
 portal.TargetID = marker->ID;
 portal.X = 175;
 portal.Y = 147;
 sends = 0;
 ServerRuntimeOnEvent(r, &portal, s);
 assert(sends == 2);
 assert(read16(frames[0] + 4) == S2C_MOBS_DESPAWN && frames[0][10] == S2C_DATA_ENTITY_DESPAWN_TYPE_DISAPPEAR);
 w->DungeonID = 0;
 w->Type = RUNTIME_WORLD_TYPE_GLOBAL;
 w->Mandarat.Enabled = false;
 TestModeEndNotifications(s, characters[0], 340);
 TestModeEndNotifications(s, characters[0], 341);
 TestModeEndNotifications(s, characters[0], 475);
 free(w->Tiles);w->Tiles=NULL;free(s);RTRuntimeDestroy(r);return 0;
}

