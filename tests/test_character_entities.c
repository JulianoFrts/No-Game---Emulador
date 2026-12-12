#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    assert(runtime);
    Int32 otherCount = argc > 1 && strcmp(argv[1], "high") == 0
        ? RUNTIME_MEMORY_MAX_CHARACTER_COUNT + 5 : 2;
    for (Int32 i = 0; i < otherCount; ++i) {
        RTEntity other = RTRuntimeCreateEntity(runtime, 1, RUNTIME_ENTITY_TYPE_ITEM);
        assert(other.EntityIndex == i + 1);
    }
    RTCharacterRef first = RTRuntimeCreateCharacter(runtime);
    first->CharacterIndex = 42;
    assert(first->ID.EntityIndex > runtime->CharacterCount);
    assert(RTRuntimeGetCharacter(runtime, first->ID) == first);
    RTCharacterRef second = RTRuntimeCreateCharacter(runtime);
    second->CharacterIndex = 73;
    assert(RTRuntimeGetCharacter(runtime, second->ID) == second);
    assert(RTRuntimeGetCharacterIndex(runtime, first->ID) == 42);
    assert(RTRuntimeGetCharacterIndex(runtime, second->ID) == 73);
    runtime->WorldCount = 2;
    runtime->Worlds[0].WorldIndex = 3;
    runtime->Worlds[1].WorldIndex = 60;
    runtime->Worlds[1].CharacterCount = 1;
    runtime->Worlds[1].Characters[0] = first->ID;
    RTWorldDespawnCharacter(runtime, &runtime->Worlds[0], first->ID);
    assert(runtime->Worlds[0].CharacterCount == 0 && runtime->Worlds[1].CharacterCount == 0);
    RTWorldDespawnCharacter(runtime, NULL, first->ID);
    free(runtime);
    return 0;
}
