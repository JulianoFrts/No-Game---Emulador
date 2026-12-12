#include "BattleMode.h"

Bool BattleModeEnd(RTRuntimeRef Runtime, RTCharacterRef Character, Timestamp Now, Bool NotifyEnd) {
    (void)Now;
    if (!Character) return false;
    Bool Removed = false;
    Int32 Skill = BattleModeActiveSkill(Character);
    if (Skill) Removed = RTBuffListRemove(&Character->BuffList, Skill);
    if (!Removed && !Character->BattleModeTimestamp) return false;

    Character->BattleModeTimestamp = 0;
    memset(&Character->Bm3Combo, 0, sizeof(Character->Bm3Combo));
    if (NotifyEnd) RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_SP_CONSUMED);
    if (Removed) RTCharacterRefreshEquipmentAttributes(Runtime, Character);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    return true;
}

Int32 BattleModeActivate(RTRuntimeRef Runtime, RTCharacterRef Character, RTCharacterSkillDataRef Skill, Int32 SkillLevel, Timestamp Now) {
    if (!Character || !Skill) return BATTLE_MODE_NOT_BATTLE_MODE;
    Int32 BattleLevel = BattleModeLevel(Skill->SkillID);
    if (!BattleLevel) return BATTLE_MODE_NOT_BATTLE_MODE;
    Int32 Previous = BattleModeActiveSkill(Character);
    struct _RTBuff* PreviousBuff = Previous ? RTBuffListFind(&Character->BuffList, Previous) : NULL;
    Bool ReplacingActive = PreviousBuff && PreviousBuff->ExpireTimestamp > Now;
    if (ReplacingActive && Previous == Skill->SkillID) return BATTLE_MODE_ALREADY_ACTIVE;
    Int32 AuraSkill = AuraModeActiveSkill(Character);
    struct _RTBuff* AuraBuff = RTBuffListFind(&Character->BuffList, AuraSkill);
    Bool WithAura = AuraBuff && AuraBuff->ExpireTimestamp > Now;
    if (Character->Info.Style.BattleRank < ModeRequiredClassRank(BattleLevel, WithAura)) return BATTLE_MODE_CLASS_RANK_TOO_LOW;
    if (!ModeCombinationWindowOpen(Character, AuraBuff, Now)) return BATTLE_MODE_COMBINATION_ENDED;
    if (Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] < BATTLE_MODE_SP_COST) return BATTLE_MODE_NO_SP;
    if (Skill->ValueCount < 1) return BATTLE_MODE_FAILED;

    if (Previous) RTBuffListRemove(&Character->BuffList, Previous);
    if (!RTBuffListAdd(&Character->BuffList, Skill, SkillLevel, Now)) return BATTLE_MODE_FAILED;
    struct _RTBuff* Buff = RTBuffListFind(&Character->BuffList, Skill->SkillID);
    Character->BattleModeTimestamp = Now;
    memset(&Character->Bm3Combo, 0, sizeof(Character->Bm3Combo));

    AuraBuff = RTBuffListFind(&Character->BuffList, AuraSkill);
    Int64 ExtraSeconds = MAX(0, Character->Attributes.Values[RUNTIME_ATTRIBUTE_INCREASE_BATTLE_MODE_DURATION]);
    Buff->ExpireTimestamp = ModeSetDeadline(Character, AuraBuff, ReplacingActive, Now,
        BATTLE_MODE_DURATION_MS + (Timestamp)(ExtraSeconds / 2) * AURA_MODE_TICK_MS);

    ModeChargeSP(Runtime, Character, BATTLE_MODE_SP_COST);
    RTCharacterRefreshEquipmentAttributes(Runtime, Character);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    return BATTLE_MODE_OK;
}

Bool BattleModeCancelAll(RTRuntimeRef Runtime, RTCharacterRef Character, Timestamp Now) {
    Bool Aura = AuraModeDeactivate(Runtime, Character, Now);
    Bool Battle = BattleModeEnd(Runtime, Character, Now, false);
    if (Character) Character->CombinedModeLimit = 0;
    return Aura || Battle;
}

CharacterModeEnds BattleModeExpire(RTRuntimeRef Runtime, RTCharacterRef Character, Timestamp Now) {
    Int32 Aura = AuraModeActiveSkill(Character);
    Int32 Battle = BattleModeActiveSkill(Character);
    struct _RTBuff* BattleBuff = Battle ? RTBuffListFind(&Character->BuffList, Battle) : NULL;
    if (!Aura && !Battle) {
        if (Character && Character->BattleModeTimestamp) BattleModeEnd(Runtime, Character, Now, false);
        return (CharacterModeEnds){0};
    }
    if (RTCharacterIsAlive(Runtime, Character) &&
        (!Aura || AuraModeActiveExpire(Character) > Now) &&
        (!BattleBuff || BattleBuff->ExpireTimestamp > Now)) return (CharacterModeEnds){0};

    BattleModeCancelAll(Runtime, Character, Now);
    return (CharacterModeEnds){ .AuraSkill = Aura, .BattleSkill = Battle };
}
