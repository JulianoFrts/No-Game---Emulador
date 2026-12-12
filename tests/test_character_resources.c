#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>

static Int32 event_count;
static UInt8 last_type;
static Int64 last_value;

static Void on_event(RTRuntimeRef runtime, RTEventRef event, Void* userdata) {
    (void)runtime; (void)userdata;
    if (event->Type != RUNTIME_EVENT_CHARACTER_DATA) return;
    event_count += 1;
    last_type = event->Data.CharacterData.Type;
    last_value = event->Data.CharacterData.Value;
}

int main(void) {
    RTRuntimeRef runtime = RTRuntimeCreate(on_event, NULL);
    RTWorldIndex world_index = RTRuntimeCreateWorld(runtime);
    runtime->Worlds[world_index].WorldIndex = 2;

    RTCharacterRef character = RTRuntimeCreateCharacter(runtime);
    character->Info.Position.WorldID = 2;
    character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 60;
    character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 19;
    character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] = 50;
    character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = 50;

    /* A skill spends MP: DiffMP (saved) follows and the client gets the MP update (287 type 4). */
    RTCharacterAddMP(runtime, character, -50, false);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] == 0);
    assert(character->Info.Resource.DiffMP == 50);
    assert(event_count == 1 && last_type == RUNTIME_CHARACTER_DATA_TYPE_MP && last_value == 0);

    /* HP potion: clamped to the maximum, DiffHP updated, 287 type 1. */
    RTCharacterAddHP(runtime, character, 100, true);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 60 && character->Info.Resource.DiffHP == 0);
    assert(event_count == 2 && last_type == RUNTIME_CHARACTER_DATA_TYPE_HP_POTION && last_value == 60);

    /* Regeneration: MP below the maximum recovers 2% (minimum 1) per step, nothing before the interval. */
    character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 19;
    character->Info.Resource.DiffHP = 41;
    event_count = 0;
    RTCharacterUpdateRegeneration(runtime, character, 10000);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 20);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] == 1 && character->Info.Resource.DiffMP == 49);
    assert(event_count == 2 && last_type == RUNTIME_CHARACTER_DATA_TYPE_MP);
    RTCharacterUpdateRegeneration(runtime, character, 10000 + RUNTIME_CHARACTER_REGENERATION_INTERVAL - 1);
    assert(event_count == 2);
    RTCharacterUpdateRegeneration(runtime, character, 10000 + RUNTIME_CHARACTER_REGENERATION_INTERVAL);
    assert(event_count == 4 && character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] == 2);

    /* Full resources send nothing; a dead character does not recover. */
    character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 60;
    character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = 50;
    RTCharacterUpdateRegeneration(runtime, character, 100000);
    assert(event_count == 4);
    character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 0;
    character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = 0;
    RTCharacterUpdateRegeneration(runtime, character, 200000);
    assert(event_count == 4 && character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 0);

    /* SP: limit by battle rank (rank 1 has none), starts empty, potions fill it up to the limit (287 type 5). */
    assert(RTCharacterSPLimitForRank(1) == 0 && RTCharacterSPLimitForRank(2) == 5000);
    assert(RTCharacterSPLimitForRank(19) == 30000 && RTCharacterSPLimitForRank(20) == 35000 && RTCharacterSPLimitForRank(99) == 35000);
    character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_MAX] = 35000;
    character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 0;
    character->Info.Resource.DiffSP = 0;
    event_count = 0;
    RTCharacterAddSP(runtime, character, 1200);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] == 1200 && character->Info.Resource.DiffSP == 1200);
    assert(event_count == 1 && last_type == RUNTIME_CHARACTER_DATA_TYPE_SP_INCREASE && last_value == 1200);
    RTCharacterAddSP(runtime, character, 99999);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] == 35000 && event_count == 2);
    RTCharacterAddSP(runtime, character, 10);
    assert(event_count == 2); /* already full: nothing to send */
    RTCharacterAddSP(runtime, character, -40000);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] == 0 && character->Info.Resource.DiffSP == 0);

    /* Dancing/sitting: +150 SP every 3 s below 5000 SP, one notification (287 type 6) per step, stops on movement. */
    character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_MAX] = 5000;
    character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 0;
    character->Info.Resource.DiffSP = 0;
    character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 60;
    character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = 50;
    character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 60;
    character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] = 50;
    event_count = 0;
    RTCharacterStartSocialAction(runtime, character, 1000000);
    RTCharacterUpdateRegeneration(runtime, character, 1000000 + RUNTIME_CHARACTER_SOCIAL_SP_INTERVAL - 1);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] == 0 && event_count == 0);
    RTCharacterUpdateRegeneration(runtime, character, 1000000 + RUNTIME_CHARACTER_SOCIAL_SP_INTERVAL);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] == 150 && event_count == 1);
    assert(last_type == RUNTIME_CHARACTER_DATA_TYPE_SP_INCREASE && last_value == 150);
    RTCharacterUpdateRegeneration(runtime, character, 1000000 + 2 * RUNTIME_CHARACTER_SOCIAL_SP_INTERVAL);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] == 300);
    character->Movement.IsMoving = true;
    RTCharacterUpdateRegeneration(runtime, character, 1000000 + 3 * RUNTIME_CHARACTER_SOCIAL_SP_INTERVAL);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] == 300 && !character->IsSocialActionActive);
    character->Movement.IsMoving = false;

    RTRuntimeDestroy(runtime);
    return 0;
}
