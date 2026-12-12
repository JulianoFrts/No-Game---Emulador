#include "RuntimeLib/Character.h"
#include <assert.h>
#include <string.h>

int main(void) {
    struct _RTCharacterEquipmentInfo equipment = {0};
    struct _RTItemSlot item = {0};
    item.SlotIndex = RUNTIME_EQUIPMENT_SLOT_INDEX_WEAPON_RIGHT;
    item.Item.Serial = 123;
    item.ItemOptions = 456;
    assert(RTEquipmentSetSlot(NULL, &equipment, &item));
    assert(equipment.Count == 1);
    assert(memcmp(RTEquipmentGetSlot(NULL, &equipment, item.SlotIndex), &item, sizeof(item)) == 0);
    struct _RTCharacterEquipmentInfo before = equipment;
    assert(!RTEquipmentSetSlot(NULL, &equipment, &item));
    assert(memcmp(&before, &equipment, sizeof(equipment)) == 0);
    item.SlotIndex = 51;
    assert(!RTEquipmentSetSlot(NULL, &equipment, &item));
    assert(!RTEquipmentGetSlot(NULL, &equipment, item.SlotIndex));
    assert(!RTEquipmentClearSlot(NULL, &equipment, item.SlotIndex));
    assert(memcmp(&before, &equipment, sizeof(equipment)) == 0);
    assert(!RTEquipmentGetSlot(NULL, &equipment, -1));
    assert(!RTEquipmentClearSlot(NULL, &equipment, -1));
    assert(RTEquipmentClearSlot(NULL, &equipment, RUNTIME_EQUIPMENT_SLOT_INDEX_WEAPON_RIGHT));
    assert(equipment.Count == 0);
    assert(!RTEquipmentGetSlot(NULL, &equipment, RUNTIME_EQUIPMENT_SLOT_INDEX_WEAPON_RIGHT));
    /* EP42 slot addresses extend beyond the persisted record capacity (47). */
    assert(sizeof(equipment) == 1414);
    for (UInt32 index = 47; index <= 50; ++index) {
        item.SlotIndex = index;
        assert(RTEquipmentSetSlot(NULL, &equipment, &item));
        assert(RTEquipmentGetSlot(NULL, &equipment, index));
    }
    for (UInt32 index = 47; index <= 50; ++index)
        assert(RTEquipmentClearSlot(NULL, &equipment, index));
    assert(equipment.Count == 0);
    for (UInt32 index = 0; index < RUNTIME_CHARACTER_MAX_EQUIPMENT_COUNT; ++index) {
        item.SlotIndex = index;
        assert(RTEquipmentSetSlot(NULL, &equipment, &item));
    }
    before = equipment;
    assert(!RTEquipmentSetSlot(NULL, &equipment, &item));
    assert(memcmp(&before, &equipment, sizeof(equipment)) == 0);
    assert(RTEquipmentClearSlot(NULL, &equipment, 1));
    assert(equipment.Count == RUNTIME_CHARACTER_MAX_EQUIPMENT_COUNT - 1);
    assert(RTEquipmentGetSlot(NULL, &equipment, RUNTIME_CHARACTER_MAX_EQUIPMENT_COUNT - 1));
    return 0;
}
