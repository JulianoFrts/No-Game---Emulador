#include "RuntimeLib/Runtime.h"
#include <assert.h>

static Void ignore_event(RTRuntimeRef runtime, RTEventRef event, Void* context) {}
int main(void) {
    struct _RTMobTable source = {0}, copy = {0};
    assert(source.Mobs == NULL && source.Capacity == 0);
    for (Int32 i = 0; i < 25; i++) {
        RTMobRef mob = RTMobTableAppend(&source);
        assert(mob->Spawn.MobSpeciesID == 0);
        mob->Spawn.MobSpeciesID = i + 10;
        assert(source.Capacity >= source.Count && source.Capacity < 2 * source.Count + 8);
    }
    RTMobTableCopy(&copy, &source);
    assert(copy.Count == 25 && copy.Mobs != source.Mobs);
    copy.Mobs[0].Spawn.MobSpeciesID = 999;
    assert(source.Mobs[0].Spawn.MobSpeciesID == 10);
    RTMobTableDestroy(&copy);
    assert(copy.Mobs == NULL && copy.Count == 0 && copy.Capacity == 0);
    // World/dungeon copies must own their monsters independently of templates.
    RTRuntimeRef runtime = RTRuntimeCreate(ignore_event, NULL);
    RTWorldIndex fieldIndex = RTRuntimeCreateWorld(runtime);
    RTWorldRef field = &runtime->Worlds[fieldIndex]; field->WorldIndex = 1;
    RTWorldIndex templateIndex = RTRuntimeCreateWorld(runtime);
    RTWorldRef template = &runtime->Worlds[templateIndex];
    template->WorldIndex = 2; template->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    RTMobTableCopy(&template->MobTable, &source);
    RTCharacterRef character = RTRuntimeCreateCharacter(runtime);
    character->Info.Position.WorldID = 1;
    RTWorldRef dungeon = RTRuntimeOpenDungeon(runtime, character, template, 1);
    assert(dungeon && dungeon->MobTable.Mobs != template->MobTable.Mobs);
    dungeon->MobTable.Mobs[0].Spawn.MobSpeciesID = 333;
    assert(template->MobTable.Mobs[0].Spawn.MobSpeciesID == 10);
    for (int i = 0; i < dungeon->MobTable.Count; i++) dungeon->MobTable.Mobs[i].IsDead = true;
    RTWorldSetMobTable(runtime, dungeon, &source);
    assert(dungeon->MobTable.Mobs[0].Spawn.MobSpeciesID == 10);
    assert(dungeon->MobTable.Mobs != source.Mobs);
    struct _RTMobTable empty = {0};
    RTMobTableCopy(&copy, &empty);
    assert(copy.Mobs == NULL && copy.Count == 0);
    RTMobTableDestroy(&source); RTMobTableDestroy(&copy);
    RTRuntimeDestroy(runtime);
    return 0;
}
