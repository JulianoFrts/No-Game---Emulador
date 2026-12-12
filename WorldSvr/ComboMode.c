#include "ComboMode.h"

Int32 ComboModeStart(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SPCost, Int32 MPCost, Timestamp Now) {
    if (ComboModeActive(Character)) return COMBO_MODE_ALREADY_ACTIVE;
    Int64 SP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT];
    if (SP < SPCost || Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] < MPCost) return COMBO_MODE_NO_RESOURCE;

    if (MPCost > 0) RTCharacterAddMP(Runtime, Character, -MPCost, false);
    if (SPCost > 0) {
        Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = SP - SPCost;
        Character->Info.Resource.DiffSP = (Int32)(SP - SPCost);
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
        RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_SP_COMBO);
    }
    Character->ComboLastActionTimestamp = Now > 0 ? Now : 1;
    return COMBO_MODE_OK;
}

Void ComboModeHit(RTCharacterRef Character, Timestamp Now) {
    if (ComboModeActive(Character)) Character->ComboLastActionTimestamp = Now > 0 ? Now : 1;
}

Bool ComboModeExpired(RTCharacterRef Character, Timestamp Now) {
    return ComboModeActive(Character) && Now > Character->ComboLastActionTimestamp + COMBO_MODE_IDLE_TIMEOUT_MS;
}

Bool ComboModeEnd(RTCharacterRef Character) {
    if (!ComboModeActive(Character)) return false;
    Character->ComboLastActionTimestamp = 0;
    return true;
}

Int32 ComboModeRequest(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SPCost, Int32 MPCost, Timestamp Now) {
    if (ComboModeEnd(Character)) return COMBO_MODE_ENDED;
    return ComboModeStart(Runtime, Character, SPCost, MPCost, Now);
}
