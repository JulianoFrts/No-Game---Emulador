#include <RuntimeLib/Runtime.h>
#include "WorldSvr/GPSWarpRequest.h"
#include <assert.h>
#include <stdlib.h>
static struct _RTCharacter character;
static struct _RTWorld source,destination;
static unsigned leaves,enters;
Timestamp __wrap_GetTimestamp(void){return 100;}
RTCharacterRef __wrap_RTRuntimeGetCharacter(RTRuntimeRef r,RTEntity e){(void)r;(void)e;return &character;}
RTWorldRef __wrap_RTRuntimeGetWorldByCharacter(RTRuntimeRef r,RTCharacterRef c){(void)r;(void)c;return &source;}
RTWorldRef __wrap_RTRuntimeGetWorldByID(RTRuntimeRef r,Int32 id){(void)r;return id==5?&destination:NULL;}
Bool __wrap_RTCharacterIsAlive(RTRuntimeRef r,RTCharacterRef c){(void)r;(void)c;return true;}
Bool __wrap_RTCharacterIsUnmovable(RTRuntimeRef r,RTCharacterRef c){(void)r;(void)c;return false;}
Void __wrap_RTWorldDespawnCharacter(RTRuntimeRef r,RTWorldRef w,RTEntity e){(void)r;(void)e;assert(w==&source);leaves++;}
Void __wrap_RTWorldSpawnCharacter(RTRuntimeRef r,RTWorldRef w,RTEntity e){(void)e;assert(w==&destination || w==&r->Dungeons[0]);enters++;}

static void test_failed_dungeon_warp_keeps_character_spawned(RTRuntimeRef runtime) {
    const unsigned previousLeaves = leaves;
    const unsigned previousEnters = enters;
    character.Info.Position.WorldID = 30;
    character.Info.Position.X = 36;
    character.Info.Position.Y = 98;
    character.ClientVersion = 0;
    source.Type = RUNTIME_WORLD_TYPE_DUNGEON;
    source.WorldIndex = 30;
    destination.Type = RUNTIME_WORLD_TYPE_GLOBAL; /* cannot open as a quest instance */
    runtime->NpcCount = 1;
    runtime->Npcs[0].WorldID = 30;
    runtime->Npcs[0].ID = 4;
    runtime->WarpCount = 1;
    runtime->Warps[0] = (struct _RTWarp){ .Index = 40, .WorldID = 30, .NpcID = 4,
        .Type = RUNTIME_WARP_TYPE_DUNGEON, .TargetID = 4156 };
    runtime->DungeonDataCount = 1;
    runtime->DungeonData[0].DungeonID = 4156;
    runtime->DungeonData[0].WorldID = 5;
    runtime->DungeonData[0].EntryWarpID = 1;

    assert(!RTRuntimeWarpCharacter(runtime, character.ID, 4, 40, 0));
    assert(leaves == previousLeaves && enters == previousEnters);
    assert(character.Info.Position.WorldID == 30 && character.Info.Position.X == 36 && character.Info.Position.Y == 98);
}

static void test_ep42_teleport_center_uses_quest_dungeon_entry(RTRuntimeRef runtime) {
    character.ClientVersion = 681;
    runtime->WorldCount = 1;
    runtime->Worlds[0].WorldIndex = 30;
    runtime->Worlds[0].Type = RUNTIME_WORLD_TYPE_DUNGEON;
    runtime->WarpCount = 2;
    runtime->Warps[0].Type = RUNTIME_WARP_TYPE_QUEST_DUNGEON;
    runtime->Warps[0].ClientIndexKnown = true;
    runtime->Warps[0].ClientIndex = 37;
    runtime->Warps[1] = (struct _RTWarp){ .Index = 43, .ClientIndex = 40, .ClientIndexKnown = true, .WorldID = 30, .NpcID = 4,
        .Type = RUNTIME_WARP_TYPE_QUEST_DUNGEON, .TargetID = 4162, .Level = 95 };
    runtime->DungeonData[0].DungeonID = 4162;
    runtime->DungeonData[0].WorldID = 5;
    destination.Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    destination.WorldIndex = 5;
    runtime->QuestDataCount = 1;
    runtime->QuestData[0].ID = 3368;
    runtime->QuestData[0].DungeonEntryCount = 1;
    runtime->QuestData[0].DungeonEntries[0] = 4162;

    RTWarpRef selected = RTRuntimeGetWarpByClientIndex(runtime, 30, 4, 40);
    assert(selected == &runtime->Warps[1] && selected->Index == 43);
    assert(!RTRuntimeWarpCharacter(runtime, character.ID, 4, selected->Index, 0));
    character.QuestSlotInfo.Count = 1;
    character.QuestSlotInfo.QuestSlot[0].QuestIndex = 3368;
    assert(RTRuntimeWarpCharacter(runtime, character.ID, 4, selected->Index, 0));
    assert(runtime->DungeonInstanceCount == 1 && runtime->Dungeons[0].DungeonID == 4162);
    assert(character.Info.Position.WorldID == 5);
    runtime->Warps[0] = (struct _RTWarp){ .Index = 3, .ClientIndex = 2, .ClientIndexKnown = true,
        .WorldID = 3, .NpcID = 18, .Type = RUNTIME_WARP_TYPE_DUNGEON, .TargetID = 4370 };
    selected = RTRuntimeGetWarpByClientIndex(runtime, 3, 18, 2);
    assert(selected == &runtime->Warps[0] && selected->TargetID == 4370);
    runtime->DungeonDataCount = 2;
    runtime->DungeonData[0] = (struct _RTDungeonData){ .DungeonID = 194, .EntryConditionLevel = 55,
        .FailWarpNpcID = 39, .SuccessWarpNpcID = 39, .DungeonType = 2 };
    runtime->DungeonData[0].EntryItem.ID = 67108941;
    runtime->DungeonData[1] = runtime->DungeonData[0];
    runtime->DungeonData[1].DungeonID = 4370;
    assert(RTRuntimeFindDungeonEntrance(runtime, 194) == selected);
    runtime->DungeonData[1].SuccessWarpNpcID = 40;
    assert(!RTRuntimeFindDungeonEntrance(runtime, 194));
}

int main(void){
 UInt8 wire[42]={0xe2,0xb7,42,0,0,0,0,0,0xf4,0,61};
 UInt16 selected=1;memcpy(wire+17,&selected,2);
 Int32 decoded=0;
 assert(GPSWarpRequestIndex((const void*)wire,&decoded)&&decoded==1);
 ((C2S_DATA_WARP*)wire)->Signature.Length=40;
 assert(!GPSWarpRequestIndex((const void*)wire,&decoded));
 ((C2S_DATA_WARP*)wire)->Signature.Length=42;wire[17]=0;
 assert(!GPSWarpRequestIndex((const void*)wire,&decoded));
 wire[17]=1;wire[10]=60;
 assert(!GPSWarpRequestIndex((const void*)wire,&decoded));
 RTRuntimeRef r=calloc(1,sizeof(*r));assert(r);
 r->Context=calloc(1,sizeof(*r->Context));assert(r->Context);
 r->Context->MapCodeCount=1;r->Context->MapCodeList[0].WorldID=5;
 r->Context->MapCodeList[0].EntryLevel=100;r->Context->MapCodeList[0].WarpIndex=221;
 character.ID.Serial=1;character.ID.EntityType=RUNTIME_ENTITY_TYPE_CHARACTER;
 character.Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level=200;
 character.Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ]=1000;
 character.Info.Position.WorldID=1;character.Info.Position.X=10;character.Info.Position.Y=20;
 source.Type=RUNTIME_WORLD_TYPE_GLOBAL;destination.Type=RUNTIME_WORLD_TYPE_GLOBAL;
 r->WarpIndexCount=1;r->WarpIndices[0].WorldID=5;r->WarpIndices[0].Level=100;r->WarpIndices[0].Fee=100;
 r->WarpIndices[0].GPSMode=1;
 r->WarpIndices[0].Position.X=40;r->WarpIndices[0].Position.Y=175;
 r->WarpIndices[0].Target[0].X=21;r->WarpIndices[0].Target[0].Y=239;
 assert(!RTRuntimeWarpCharacter(r,character.ID,RUNTIME_NPC_ID_NAVIGATION,1,0));
 character.PremiumGPS=true;character.PremiumExpiredAt=99;
 assert(!RTRuntimeWarpCharacter(r,character.ID,RUNTIME_NPC_ID_NAVIGATION,1,0));
 character.PremiumExpiredAt=100;
 r->WarpIndices[0].GPSMode=0;
 assert(!RTRuntimeWarpCharacter(r,character.ID,RUNTIME_NPC_ID_NAVIGATION,1,0));r->WarpIndices[0].GPSMode=1;
 r->Context->MapCodeList[0].EntryLevel=201;
 assert(!RTRuntimeWarpCharacter(r,character.ID,RUNTIME_NPC_ID_NAVIGATION,1,0));r->Context->MapCodeList[0].EntryLevel=100;
 r->Context->MapCodeList[0].WorldID=7;
 assert(!RTRuntimeWarpCharacter(r,character.ID,RUNTIME_NPC_ID_NAVIGATION,1,0));r->Context->MapCodeList[0].WorldID=5;
 assert(!RTRuntimeWarpCharacter(r,character.ID,RUNTIME_NPC_ID_NAVIGATION,0,0));
 assert(!RTRuntimeWarpCharacter(r,character.ID,RUNTIME_NPC_ID_NAVIGATION,2,0));
 destination.Type=RUNTIME_WORLD_TYPE_DUNGEON;
 assert(!RTRuntimeWarpCharacter(r,character.ID,RUNTIME_NPC_ID_NAVIGATION,1,0));destination.Type=RUNTIME_WORLD_TYPE_GLOBAL;
 source.Type=RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
 assert(!RTRuntimeWarpCharacter(r,character.ID,RUNTIME_NPC_ID_NAVIGATION,1,0));source.Type=RUNTIME_WORLD_TYPE_GLOBAL;
 r->WarpIndices[0].Level=201;assert(!RTRuntimeWarpCharacter(r,character.ID,RUNTIME_NPC_ID_NAVIGATION,1,0));r->WarpIndices[0].Level=100;
 r->WarpIndices[0].Fee=-1;assert(!RTRuntimeWarpCharacter(r,character.ID,RUNTIME_NPC_ID_NAVIGATION,1,0));r->WarpIndices[0].Fee=100;
 character.Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ]=99;
 assert(!RTRuntimeWarpCharacter(r,character.ID,RUNTIME_NPC_ID_NAVIGATION,1,0));character.Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ]=1000;
 r->WarpIndices[0].Position.X=256;assert(!RTRuntimeWarpCharacter(r,character.ID,RUNTIME_NPC_ID_NAVIGATION,1,0));r->WarpIndices[0].Position.X=40;
 assert(!leaves&&!enters&&character.Info.Position.WorldID==1&&character.Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ]==1000);
 assert(RTRuntimeWarpCharacter(r,character.ID,RUNTIME_NPC_ID_NAVIGATION,1,0));
 assert(leaves==1&&enters==1&&character.Info.Position.WorldID==5&&character.Info.Position.X==40&&character.Info.Position.Y==175&&character.Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ]==900);
 assert(character.SyncMask&RUNTIME_CHARACTER_SYNC_INFO);
 character.ClientVersion=681;
 r->ClientGPSPointCount=879;
 r->ClientGPSPoints[847]=r->WarpIndices[0];
 r->ClientGPSPoints[847].Position.X=239;
 r->ClientGPSPoints[847].Position.Y=127;
 assert(RTRuntimeWarpCharacter(r,character.ID,RUNTIME_NPC_ID_NAVIGATION,848,0));
 assert(character.Info.Position.X==239&&character.Info.Position.Y==127);
 assert(!RTRuntimeWarpCharacter(r,character.ID,RUNTIME_NPC_ID_NAVIGATION,880,0));
 test_failed_dungeon_warp_keeps_character_spawned(r);
 test_ep42_teleport_center_uses_quest_dungeon_entry(r);
 free(r->Context);free(r);return 0;
}
