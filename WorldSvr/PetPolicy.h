#pragma once

/* Slot 11 accepts a type-51 pet only if its item data is known and the
 * character meets the item's minimum level. Does not infer pet training,
 * ownership, option encoding, or visual-pet rules. */
static inline Bool PetAppliedSlotAccepts(RTItemDataRef Data, UInt32 CharacterLevel) {
    return Data && Data->ItemType == RUNTIME_ITEM_TYPE_SUMMONING_PET &&
        Data->MinLevel <= CharacterLevel;
}
