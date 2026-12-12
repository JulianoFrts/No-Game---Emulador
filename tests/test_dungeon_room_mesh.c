#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

/* Old dungeons (cont.enc pp mesh="x:y", world_28/29.mcl are atlases of 32x32 rooms): the instance plays the room
   at (0..31, 0..31), copied from the atlas at the mesh origin (pp 330 mesh 160:96 = EP36 MapIdx 29). */
static void TestRoomCopiedFromAtlas(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTWorldRef Template = &Runtime->Worlds[Runtime->WorldCount++];
    Template->WorldIndex = 28;
    Template->Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    for (Int32 Index = 0; Index < RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE; Index++) Template->Tiles[Index] = RUNTIME_WORLD_TILE_WALL;
    for (Int32 Y = 96; Y < 128; Y++) for (Int32 X = 160; X < 192; X++) Template->Tiles[X + Y * RUNTIME_WORLD_SIZE] = 0;
    Template->Tiles[170 + 100 * RUNTIME_WORLD_SIZE] = RUNTIME_WORLD_TILE_WALL;

    RTWorldRef Instance = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    Instance->WorldIndex = 28;
    Instance->Tiles = malloc(sizeof(UInt32) * RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE);
    memcpy(Instance->Tiles, Template->Tiles, sizeof(UInt32) * RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE);

    struct _RTMissionDungeonPatternPartData Part = { .ID = 330, .HasMesh = true, .MeshX = 160, .MeshY = 96 };
    RTDungeonApplyPatternPartMesh(Runtime, Instance, &Part);

    assert(Instance->Tiles[13 + 16 * RUNTIME_WORLD_SIZE] == 0);
    assert(Instance->Tiles[31 + 31 * RUNTIME_WORLD_SIZE] == 0);
    assert(Instance->Tiles[10 + 4 * RUNTIME_WORLD_SIZE] == RUNTIME_WORLD_TILE_WALL);
    assert(Instance->Tiles[32 + 16 * RUNTIME_WORLD_SIZE] == RUNTIME_WORLD_TILE_WALL);
    assert(Instance->Tiles[170 + 100 * RUNTIME_WORLD_SIZE] == RUNTIME_WORLD_TILE_WALL);
    assert(Instance->Tiles[175 + 110 * RUNTIME_WORLD_SIZE] == RUNTIME_WORLD_TILE_WALL);
    assert(Template->Tiles[175 + 110 * RUNTIME_WORLD_SIZE] == 0);
}

static void TestPartWithoutMeshKeepsMap(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTWorldRef Instance = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    Instance->WorldIndex = 43;
    Instance->Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    struct _RTMissionDungeonPatternPartData Part = { .ID = 4104 };
    RTDungeonApplyPatternPartMesh(Runtime, Instance, &Part);
    assert(Instance->Tiles[100 + 100 * RUNTIME_WORLD_SIZE] == 0);
}

int main(void) {
    TestRoomCopiedFromAtlas();
    TestPartWithoutMeshKeepsMap();
    return 0;
}
