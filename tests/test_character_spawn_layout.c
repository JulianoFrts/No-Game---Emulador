#include "WorldSvr/ClientProtocol.h"
#include <assert.h>
#include <stddef.h>

int main(void) {
    // Offsets read by the EP35 receiver 0x1406866d0 relative to the entry start
    assert(sizeof(S2C_DATA_CHARACTERS_SPAWN_INDEX) == 0x7e);
    assert(offsetof(S2C_DATA_CHARACTERS_SPAWN_INDEX, Entity) == 0x04);
    assert(offsetof(S2C_DATA_CHARACTERS_SPAWN_INDEX, MaxHP) == 0x1c);
    assert(offsetof(S2C_DATA_CHARACTERS_SPAWN_INDEX, MaxMP) == 0x34);
    assert(offsetof(S2C_DATA_CHARACTERS_SPAWN_INDEX, MovementSpeed) == 0x3c);
    assert(offsetof(S2C_DATA_CHARACTERS_SPAWN_INDEX, PositionBegin) == 0x40);
    assert(offsetof(S2C_DATA_CHARACTERS_SPAWN_INDEX, PositionEnd) == 0x44);
    assert(offsetof(S2C_DATA_CHARACTERS_SPAWN_INDEX, Level) == 0x48);
    assert(offsetof(S2C_DATA_CHARACTERS_SPAWN_INDEX, Nation) == 0x4a);
    assert(offsetof(S2C_DATA_CHARACTERS_SPAWN_INDEX, Style) == 0x4f);
    assert(offsetof(S2C_DATA_CHARACTERS_SPAWN_INDEX, EquipmentCount) == 0x5d);
    assert(offsetof(S2C_DATA_CHARACTERS_SPAWN_INDEX, PersonalShopFlag) == 0x5f);
    assert(offsetof(S2C_DATA_CHARACTERS_SPAWN_INDEX, SectionFlags) == 0x68);
    assert(offsetof(S2C_DATA_CHARACTERS_SPAWN_INDEX, EffectCount) == 0x69);
    assert(offsetof(S2C_DATA_CHARACTERS_SPAWN_INDEX, BuffCount) == 0x6d);
    assert(offsetof(S2C_DATA_CHARACTERS_SPAWN_INDEX, Unknown15) == 0x76);
    assert(sizeof(S2C_DATA_CHARACTERS_SPAWN_EQUIPMENT) == 0x15);
    assert(offsetof(S2C_DATA_CHARACTERS_SPAWN, Count) == 6 && sizeof(S2C_DATA_CHARACTERS_SPAWN) == 8);
    assert(offsetof(S2C_DATA_CHARACTERS_DESPAWN, CharacterIndex) == 6);

    // Keyboard movement seen by other players: receivers 0x140685e48 (403), 0x1406860c4 (406), 0x140686298 (404)
    assert(offsetof(S2C_DATA_KEY_MOVEMENT_BEGIN, PositionEndX) == 0x16);
    assert(offsetof(S2C_DATA_KEY_MOVEMENT_BEGIN, PositionEndY) == 0x1a);
    assert(offsetof(S2C_DATA_KEY_MOVEMENT_BEGIN, Direction) == 0x1e);
    assert(offsetof(S2C_DATA_KEY_MOVEMENT_CHANGE, PositionEndX) == 0x16);
    assert(offsetof(S2C_DATA_KEY_MOVEMENT_CHANGE, Direction) == 0x1e);
    assert(offsetof(S2C_DATA_KEY_MOVEMENT_END, PositionCurrentX) == 0x0a);
    assert(offsetof(S2C_DATA_KEY_MOVEMENT_END, PositionCurrentY) == 0x0e);
    return 0;
}
