#include "AuraMode.h"
#include "BattleMode.h"

Timestamp AuraModeActiveExpire(RTCharacterRef Character) {
    if (!Character) return 0;
    for (Int32 Index = 0; Index < Character->BuffList.Count; Index++) {
        if (AuraModeIsAuraSkill(Character->BuffList.Buffs[Index].SkillID)) return Character->BuffList.Buffs[Index].ExpireTimestamp;
    }
    return 0;
}

Timestamp ModeSetDeadline(RTCharacterRef Character, struct _RTBuff* Companion, Bool ReplacingActive, Timestamp Now, Timestamp Duration) {
    if (!Companion || Companion->ExpireTimestamp <= Now) {
        if (!ReplacingActive) Character->CombinedModeLimit = Now + COMBINED_MODE_MAX_MS;
        return Now + Duration;
    }
    if (ReplacingActive) return Companion->ExpireTimestamp;

    // Both modes use 111 SP per 2 s. The client adds their SP reserves and their drain rates.
    Timestamp Remaining = Companion->ExpireTimestamp - Now;
    Timestamp RemainingTicks = (Remaining + AURA_MODE_TICK_MS - 1) / AURA_MODE_TICK_MS;
    Timestamp CombinedTicks = (RemainingTicks + Duration / AURA_MODE_TICK_MS) / 2;
    Companion->ExpireTimestamp = MIN(Character->CombinedModeLimit, Now + CombinedTicks * AURA_MODE_TICK_MS);
    return Companion->ExpireTimestamp;
}

Int32 ModeChargeSP(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SP) {
    Int64 Current = Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT];
    Int64 NewValue = Current - SP;
    if (NewValue < 0) NewValue = 0;
    if (NewValue == Current) return 0;

    Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = NewValue;
    Character->Info.Resource.DiffSP = (Int32)NewValue;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_SP);
    return (Int32)(Current - NewValue);
}

Void AuraModeFinish(RTRuntimeRef Runtime, RTCharacterRef Character) {
    if (!Character) return;
    RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_SP_CONSUMED);
}

/* Remove a Aura ativa (sem cobrar: a barra ja saiu na ativacao) */
static Bool EndActive(RTCharacterRef Character) {
    Bool Removed = false;
    for (Int32 Skill = AURA_MODE_FIRST_SKILL; Skill <= AURA_MODE_LAST_SKILL; Skill++) {
        if (RTBuffListRemove(&Character->BuffList, Skill)) Removed = true;
    }
    return Removed;
}

Int32 AuraModeActivate(RTRuntimeRef Runtime, RTCharacterRef Character, RTCharacterSkillDataRef Skill, Int32 SkillLevel, Timestamp Now) {
    if (!Character || !Skill || !AuraModeIsAuraSkill(Skill->SkillID)) return AURA_MODE_NOT_AURA;
    Bool ReplacingActive = AuraModeActiveExpire(Character) > Now;
    if (ReplacingActive && AuraModeActiveSkill(Character) == Skill->SkillID) return AURA_MODE_ALREADY_ACTIVE;
    Int32 BattleModeSkill = BattleModeActiveSkill(Character);
    struct _RTBuff* BattleModeBuff = RTBuffListFind(&Character->BuffList, BattleModeSkill);
    Int32 BattleLevel = BattleModeBuff && BattleModeBuff->ExpireTimestamp > Now ? BattleModeLevel(BattleModeSkill) : 0;
    if (Character->Info.Style.BattleRank < ModeRequiredClassRank(BattleLevel, true)) return AURA_MODE_CLASS_RANK_TOO_LOW;
    if (!ModeCombinationWindowOpen(Character, BattleModeBuff, Now)) return AURA_MODE_COMBINATION_ENDED;
    if (Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] < AURA_MODE_SP_COST) return AURA_MODE_NO_SP;
    if (Skill->ValueCount < 1) return AURA_MODE_FAILED;

    EndActive(Character);
    if (!RTBuffListAdd(&Character->BuffList, Skill, SkillLevel, Now)) return AURA_MODE_FAILED;
    struct _RTBuff* Buff = RTBuffListFind(&Character->BuffList, Skill->SkillID);
    Int64 ExtraSeconds = MAX(0, Character->Attributes.Values[RUNTIME_ATTRIBUTE_INCREASE_AURA_MODE_DURATION]);
    BattleModeBuff = RTBuffListFind(&Character->BuffList, BattleModeSkill);
    Buff->ExpireTimestamp = ModeSetDeadline(Character, BattleModeBuff, ReplacingActive, Now,
        AURA_MODE_DURATION_MS + (Timestamp)(ExtraSeconds / 2) * AURA_MODE_TICK_MS);
    if (Character->AwakenedAuraModeTimestamp == 0) {
        Character->AwakenedAuraModeTimestamp = Now;
        Character->AwakenedAuraLastNotifyTimestamp = Now;
        Character->AwakenedAuraLastSaveTimestamp = Now;
    }

    ModeChargeSP(Runtime, Character, AURA_MODE_SP_COST);
    RTCharacterRefreshEquipmentAttributes(Runtime, Character);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    return AURA_MODE_OK;
}

Bool AuraModeDeactivate(RTRuntimeRef Runtime, RTCharacterRef Character, Timestamp Now) {
    (void)Now;
    if (!Character || !EndActive(Character)) return false;
    RTCharacterRefreshEquipmentAttributes(Runtime, Character);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    return true;
}
