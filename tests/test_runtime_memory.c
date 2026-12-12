#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>
#include <unistd.h>

static long resident_bytes(void) {
    long virtual_pages, resident_pages;
    FILE* file = fopen("/proc/self/statm", "r"); assert(file);
    assert(fscanf(file, "%ld %ld", &virtual_pages, &resident_pages) == 2);
    fclose(file);
    return resident_pages * sysconf(_SC_PAGESIZE);
}

int main(void) {
    long before = resident_bytes();
    RTRuntimeRef runtime = RTRuntimeCreate(NULL, NULL);
    long increase = resident_bytes() - before;
    printf("Empty runtime: reserved=%zu bytes, additional resident=%ld bytes\n", sizeof(*runtime), increase);
    fflush(stdout);
    // Empty capacity must not become physical RAM before it is used.
    assert(increase < 64L * 1024 * 1024);
    assert(runtime->WorldCount == 0 && runtime->CharacterCount == 0);
    assert(runtime->DungeonInstanceCount == 0 && runtime->DungeonDataCount == 0);
    assert(runtime->MissionDungeonPatternPartData[RUNTIME_MEMORY_MAX_DUNGEON_PATTERN_PART_COUNT - 1].ID == 0);
    assert(runtime->MovementDistanceCache[3 + 4 * RUNTIME_MOVEMENT_MAX_DISTANCE_LENGTH] == 5.0f);
    RTCharacterRef character = RTRuntimeCreateCharacter(runtime);
    assert(RTRuntimeGetCharacter(runtime, character->ID) == character);
    RTRuntimeDestroy(runtime);
    return 0;
}
