#include "Bm3Synergy.h"
#include "BattleMode.h"

struct _Bm3Set {
    Int32 ClassID;
    Int32 SetID;
    Int32 SynergyID;
    Int32 Combo[BM3_COMBO_LENGTH];
};

struct _Bm3Synergy {
    Int32 ID;
    Int32 Count;
    struct _Bm3SynergyValue Values[BM3_SYNERGY_MAX_VALUES];
};

static struct _Bm3Set kSets[BM3_MAX_SETS];
static Int32 kSetCount;
static struct _Bm3Synergy kSynergies[BM3_MAX_SYNERGIES];
static Int32 kSynergyCount;

Void Bm3SynergyReset(Void) {
    memset(kSets, 0, sizeof(kSets));
    memset(kSynergies, 0, sizeof(kSynergies));
    kSetCount = 0;
    kSynergyCount = 0;
}

Int32 Bm3SynergySetCount(Void) {
    return kSetCount;
}

Bool Bm3SynergyAddSet(Int32 ClassID, Int32 SetID, Int32 SynergyID, const Int32* Combo) {
    if (!Combo || kSetCount >= BM3_MAX_SETS) return false;
    struct _Bm3Set* Set = &kSets[kSetCount++];
    Set->ClassID = ClassID;
    Set->SetID = SetID;
    Set->SynergyID = SynergyID;
    memcpy(Set->Combo, Combo, sizeof(Set->Combo));
    return true;
}

static struct _Bm3Synergy* FindSynergy(Int32 SynergyID, Bool Create) {
    for (Int32 Index = 0; Index < kSynergyCount; Index++) if (kSynergies[Index].ID == SynergyID) return &kSynergies[Index];
    if (!Create || kSynergyCount >= BM3_MAX_SYNERGIES) return NULL;
    struct _Bm3Synergy* Synergy = &kSynergies[kSynergyCount++];
    Synergy->ID = SynergyID;
    return Synergy;
}

Bool Bm3SynergyAddValue(Int32 SynergyID, struct _Bm3SynergyValue Value) {
    struct _Bm3Synergy* Synergy = FindSynergy(SynergyID, true);
    if (!Synergy || Synergy->Count >= BM3_SYNERGY_MAX_VALUES) return false;
    Synergy->Values[Synergy->Count++] = Value;
    return true;
}

/* Golpe B da classe do golpe (maior id dos combos que o contem) */
static Int32 ComboSkillB(Int32 SkillID) {
    Int32 Highest = 0;
    for (Int32 Index = 0; Index < kSetCount; Index++) {
        Bool Contains = false;
        for (Int32 Hit = 0; Hit < BM3_COMBO_LENGTH; Hit++) if (kSets[Index].Combo[Hit] == SkillID) Contains = true;
        if (!Contains) continue;
        for (Int32 Hit = 0; Hit < BM3_COMBO_LENGTH; Hit++) if (kSets[Index].Combo[Hit] > Highest) Highest = kSets[Index].Combo[Hit];
    }
    return Highest;
}

Int32 Bm3SkillRole(Int32 SkillID) {
    if (SkillID <= 0) return BM3_SKILL_NONE;
    if (ComboSkillB(SkillID)) return BM3_SKILL_COMBO;
    /* Fatais: os tres ids seguintes ao golpe B (skill.enc: 483..485, 488..490, 174..176, 522..524, 671..673) */
    for (Int32 Offset = 1; Offset <= 3; Offset++) {
        Int32 B = SkillID - Offset;
        if (B > 0 && ComboSkillB(B) == B) return BM3_SKILL_FATAL;
    }
    return BM3_SKILL_NONE;
}

static Void ResetState(RTCharacterRef Character) {
    memset(&Character->Bm3Combo, 0, sizeof(Character->Bm3Combo));
}

static Void QueueCompletedCombo(RTCharacterRef Character) {
    struct _RTBm3ComboState* State = &Character->Bm3Combo;
    if (State->HitCount < BM3_COMBO_LENGTH) return;
    for (Int32 Index = 0; Index < kSetCount; Index++) {
        if (memcmp(kSets[Index].Combo, State->Hits, sizeof(State->Hits)) != 0) continue;
        if (State->QueuedCount < BM3_MAX_QUEUED) State->Queued[State->QueuedCount++] = kSets[Index].SynergyID;
        State->HitCount = 0;
        memset(State->Hits, 0, sizeof(State->Hits));
        return;
    }
}

/* Buff do personagem: os efeitos de "voce" da sinergia, com a 2a e 3a repeticao valendo 50% */
static Void ApplySelf(RTCharacterRef Character, const struct _Bm3Synergy* Synergy, Int32 Stacks, Timestamp Now) {
    struct _RTCharacterSkillData Data = { 0 };
    Data.SkillID = BM3_SYNERGY_BUFF_BASE + Synergy->ID;
    for (Int32 Index = 0; Index < Synergy->Count && Data.ValueCount < RUNTIME_SKILL_MAX_VALUE_COUNT; Index++) {
        const struct _Bm3SynergyValue* Value = &Synergy->Values[Index];
        if (Value->TargetType != BM3_TARGET_SELF) continue;
        struct _RTSkillValueData* Out = &Data.Values[Data.ValueCount++];
        Out->ForceID = Value->ForceCode;
        Out->Value[1] = Value->ForceValue * (Stacks + 1) * 5; /* (a * nivel + b) / 10 com nivel 1: valor * (1 + 0.5 * (n - 1)) */
        Out->Duration[1] = Value->Duration;
        Out->ValueType = Value->ValueType;
    }
    if (Data.ValueCount > 0) RTBuffListAdd(&Character->BuffList, &Data, 1, Now);
}

Int32 Bm3SynergyOnSkill(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SkillID, Timestamp Now, struct _Bm3Release* Release) {
    if (Release) memset(Release, 0, sizeof(*Release));
    if (!Character) return BM3_SKILL_NONE;
    Int32 Role = Bm3SkillRole(SkillID);
    if (Role == BM3_SKILL_NONE) return BM3_SKILL_NONE;
    if (BattleModeLevel(BattleModeActiveSkill(Character)) != 3) {
        ResetState(Character);
        return BM3_SKILL_NONE;
    }

    struct _RTBm3ComboState* State = &Character->Bm3Combo;
    if (State->LastHitTimestamp && Now - State->LastHitTimestamp > BM3_COMBO_TIMEOUT_MS) ResetState(Character);
    State->LastHitTimestamp = Now;

    if (Role == BM3_SKILL_COMBO) {
        if (State->HitCount == BM3_COMBO_LENGTH) {
            memmove(State->Hits, State->Hits + 1, sizeof(Int32) * (BM3_COMBO_LENGTH - 1));
            State->HitCount -= 1;
        }
        State->Hits[State->HitCount++] = SkillID;
        QueueCompletedCombo(Character);
        return BM3_SKILL_COMBO;
    }

    /* EP42 (17/11): com a Configuracao de Combo (C2S 3155) o cliente manda o Fatal direto, sem os golpes A/B (log "BM3 fatal:
       synergies=0"). Combo Extremo automatico (sem acumular os 4 golpes A/B) vale somente dentro de Dungeon e DX. */
    RTWorldRef World = Runtime ? RTRuntimeGetWorldByCharacter(Runtime, Character) : NULL;
    if (State->QueuedCount == 0 && Character->Bm3Config.Loaded && Bm3IsExtremeComboAllowed(World)) {
        Int32 SkillB = 0, SkillA = 0;
        for (Int32 Offset = 1; Offset <= 3 && !SkillB; Offset++) {
            Int32 B = SkillID - Offset;
            if (B > 0 && ComboSkillB(B) == B) SkillB = B;
        }
        for (Int32 Index = 0; Index < kSetCount && SkillB; Index++) {
            Bool Contains = false;
            for (Int32 Hit = 0; Hit < BM3_COMBO_LENGTH; Hit++) if (kSets[Index].Combo[Hit] == SkillB) Contains = true;
            if (!Contains) continue;
            for (Int32 Hit = 0; Hit < BM3_COMBO_LENGTH; Hit++) if (kSets[Index].Combo[Hit] != SkillB) SkillA = kSets[Index].Combo[Hit];
        }
        for (Int32 Row = 0; Row < 3 && SkillA && SkillB && State->QueuedCount < BM3_MAX_QUEUED; Row++) {
            if (!Character->Bm3Config.RowOn[Row]) continue;
            Int32 Combo[BM3_COMBO_LENGTH] = { 0 };
            Bool Valid = true;
            for (Int32 Hit = 0; Hit < BM3_COMBO_LENGTH; Hit++) {
                UInt8 Code = Character->Bm3Config.Rows[Row][Hit];
                if (Code == 1) Combo[Hit] = SkillA; else if (Code == 2) Combo[Hit] = SkillB; else Valid = false;
            }
            for (Int32 Index = 0; Index < kSetCount && Valid; Index++) {
                if (memcmp(kSets[Index].Combo, Combo, sizeof(Combo)) == 0) { State->Queued[State->QueuedCount++] = kSets[Index].SynergyID; break; }
            }
        }
    }

    /* Fatal: solta as acumuladas (ids distintos, contando repeticoes) */
    struct _Bm3Release Local = { 0 };
    for (Int32 Index = 0; Index < State->QueuedCount; Index++) {
        Int32 Slot = -1;
        for (Int32 Known = 0; Known < Local.Count; Known++) if (Local.SynergyID[Known] == State->Queued[Index]) Slot = Known;
        if (Slot < 0) { Slot = Local.Count++; Local.SynergyID[Slot] = State->Queued[Index]; }
        Local.Stacks[Slot] += 1;
    }
    ResetState(Character);
    State->LastHitTimestamp = Now;

    for (Int32 Index = 0; Index < Local.Count; Index++) {
        const struct _Bm3Synergy* Synergy = FindSynergy(Local.SynergyID[Index], false);
        if (Synergy) ApplySelf(Character, Synergy, Local.Stacks[Index], Now);
    }
    if (Local.Count > 0) {
        RTCharacterRefreshEquipmentAttributes(Runtime, Character);
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    }
    if (Release) *Release = Local;
    return BM3_SKILL_FATAL;
}

Void Bm3SynergyApplyToMob(const struct _Bm3Release* Release, RTMobRef Mob, Timestamp Now) {
    if (!Release || !Mob) return;
    for (Int32 Index = 0; Index < Release->Count; Index++) {
        const struct _Bm3Synergy* Synergy = FindSynergy(Release->SynergyID[Index], false);
        if (!Synergy) continue;
        struct _RTCharacterSkillData Data = { 0 };
        Data.SkillID = BM3_SYNERGY_BUFF_BASE + Synergy->ID;
        for (Int32 Value = 0; Value < Synergy->Count && Data.ValueCount < RUNTIME_SKILL_MAX_VALUE_COUNT; Value++) {
            const struct _Bm3SynergyValue* Source = &Synergy->Values[Value];
            if (Source->TargetType != BM3_TARGET_OPPONENT) continue;
            struct _RTSkillValueData* Out = &Data.Values[Data.ValueCount++];
            Out->ForceID = Source->ForceCode;
            Out->Value[1] = Source->ForceValue * (Release->Stacks[Index] + 1) * 5;
            Out->Duration[1] = Source->Duration;
            Out->ValueType = Source->ValueType;
        }
        if (Data.ValueCount > 0) RTMobDebuffApply(Mob, &Data, 1, Now);
    }
}
