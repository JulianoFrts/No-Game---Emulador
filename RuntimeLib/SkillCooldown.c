#include "SkillCooldown.h"

Void RTSkillCooldownSet(RTSkillCooldownListRef List, Int32 SkillID, Timestamp Now, Timestamp DurationMs) {
    if (!List || SkillID <= 0 || DurationMs == 0) return;
    Int32 Slot = -1;
    for (Int32 Index = 0; Index < List->Count; Index++) if (List->Entries[Index].SkillID == SkillID) { Slot = Index; break; }
    if (Slot < 0 && List->Count < RUNTIME_SKILL_COOLDOWN_MAX_COUNT) Slot = List->Count++;
    if (Slot < 0) {
        Slot = 0;
        for (Int32 Index = 1; Index < List->Count; Index++) if (List->Entries[Index].ReadyAt < List->Entries[Slot].ReadyAt) Slot = Index;
    }
    List->Entries[Slot].SkillID = SkillID;
    List->Entries[Slot].ReadyAt = Now + DurationMs;
}

Timestamp RTSkillCooldownRemaining(RTSkillCooldownListRef List, Int32 SkillID, Timestamp Now) {
    if (!List) return 0;
    for (Int32 Index = 0; Index < List->Count; Index++) {
        if (List->Entries[Index].SkillID == SkillID) return List->Entries[Index].ReadyAt > Now ? List->Entries[Index].ReadyAt - Now : 0;
    }
    return 0;
}

Void RTSkillCooldownExpire(RTSkillCooldownListRef List, Timestamp Now) {
    if (!List) return;
    Int32 Kept = 0;
    for (Int32 Index = 0; Index < List->Count; Index++) {
        if (List->Entries[Index].ReadyAt > Now) List->Entries[Kept++] = List->Entries[Index];
    }
    List->Count = Kept;
}

Void RTSkillCooldownShift(RTSkillCooldownListRef List, Timestamp Delta) {
    if (!List || !Delta) return;
    for (Int32 Index = 0; Index < List->Count; Index++) List->Entries[Index].ReadyAt += Delta;
}
