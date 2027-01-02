#include "Character.h"
#include "Runtime.h"
#include "SpecialSkill.h"

#define SPECIAL_SKILL_AURA_FIRST 333
#define SPECIAL_SKILL_AURA_LAST 338

static Bool SpecialSkillIsAura(Int32 SkillID) {
    return SkillID >= SPECIAL_SKILL_AURA_FIRST && SkillID <= SPECIAL_SKILL_AURA_LAST;
}

Int32 RTSpecialSkillSlot(Int32 SkillID) {
    switch (SkillID) {
    case 420: return 68; /* Moto Astral */
    case 452: return 69; /* Prancha Astral */
    case 333: case 335: return 70; /* Auras (0x140981ED0) */
    case 336: return 111;
    case 338: return 112;
    case 334: return 113;
    case 337: return 114;
    case 419: return 71; /* Combo */
    case 340: case 342: case 344: case 346: case 348: case 350: case 352: case 512: case 663: return 72; /* BM1 */
    case 341: case 343: case 345: case 347: case 349: case 351: case 353: case 513: case 664: return 73; /* BM2 */
    case 171: case 475: case 476: case 477: case 478: case 479: case 480: case 519: case 668: return 74; /* BM3 */
    case 698: return 115; /* Asa: Chegada, Ataque e Protecao */
    case 589: return 116;
    case 590: return 117;
    default: return 0;
    }
}

Int32 RTSpecialSkillRankSkill(Int32 BattleStyleIndex, Int32 SkillID) {
    if (BattleStyleIndex == 9 && SkillID == 647) return 663;
    if (BattleStyleIndex == 9 && SkillID == 648) return 664;
    return SkillID;
}

Bool RTSpecialSkillIsOwned(const struct _RTCharacterSkillSlotInfo* Skills, Int32 SkillID) {
    for (UInt32 Index = 0; Index < Skills->Count; Index++) {
        if (Skills->Skills[Index].ID == SkillID) return true;
        if (SpecialSkillIsAura(SkillID) && SpecialSkillIsAura(Skills->Skills[Index].ID)) return true;
    }
    return false;
}

static struct _RTSkillSlot* SpecialSkillAt(struct _RTCharacterSkillSlotInfo* Skills, Int32 SlotIndex) {
    for (UInt32 Index = 0; Index < Skills->Count; Index++) {
        if (Skills->Skills[Index].Index == SlotIndex) return &Skills->Skills[Index];
    }
    return NULL;
}

static Int32 SpecialSkillGrant(RTRuntimeRef Runtime, struct _RTCharacterSkillSlotInfo* Skills, Int32 SkillID) {
    const Int32 SlotIndex = RTSpecialSkillSlot(SkillID);
    if (!SlotIndex || Skills->Count >= RUNTIME_CHARACTER_MAX_SKILL_SLOT_COUNT || RTSpecialSkillIsOwned(Skills, SkillID) ||
        SpecialSkillAt(Skills, SlotIndex) || !RTRuntimeGetCharacterSkillDataByID(Runtime, SkillID)) return 0;
    struct _RTSkillSlot* Slot = &Skills->Skills[Skills->Count++];
    Slot->ID = (UInt16)SkillID;
    Slot->Level = 1;
    Slot->Index = (UInt16)SlotIndex;
    return 1;
}

Int32 RTSpecialSkillRepair(
    RTRuntimeRef Runtime,
    Int32 BattleStyleIndex,
    Int32 BattleRank,
    Bool HasForceWing,
    struct _RTCharacterSkillSlotInfo* Skills,
    struct _RTCharacterQuickSlotInfo* QuickSlots,
    Bool* QuickSlotsChanged
) {
    Int32 Changed = 0;
    *QuickSlotsChanged = false;
    if (BattleStyleIndex < RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MIN || BattleStyleIndex > RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX ||
        Skills->Count > RUNTIME_CHARACTER_MAX_SKILL_SLOT_COUNT || QuickSlots->Count > RUNTIME_CHARACTER_MAX_QUICK_SLOT_COUNT) return 0;

    /* Quem ocupa o espaco troca de lugar com a tecnica. Se tambem for especial e estiver fora do seu, e movido na vez dele */
    for (UInt32 Pass = 0, Moved = 1; Moved && Pass < Skills->Count; Pass++) {
        Moved = 0;
        for (UInt32 Index = 0; Index < Skills->Count; Index++) {
            struct _RTSkillSlot* Skill = &Skills->Skills[Index];
            const UInt16 From = Skill->Index, To = (UInt16)RTSpecialSkillSlot(Skill->ID);
            if (!To || From == To) continue;
            struct _RTSkillSlot* Occupant = SpecialSkillAt(Skills, To);
            if (Occupant && RTSpecialSkillSlot(Occupant->ID) == To) continue; /* o espaco ja e de outra que pertence a ele */
            if (Occupant) Occupant->Index = From;
            Skill->Index = To;
            for (UInt32 Quick = 0; Quick < QuickSlots->Count; Quick++) {
                UInt16* SkillIndex = &QuickSlots->QuickSlots[Quick].SkillIndex;
                if (*SkillIndex == From) *SkillIndex = To;
                else if (Occupant && *SkillIndex == To) *SkillIndex = From;
                else continue;
                *QuickSlotsChanged = true;
            }
            Moved = 1;
            Changed++;
        }
    }

    for (Int32 Rank = 1; Rank < BattleRank; Rank++) {
        RTBattleStyleRankDataRef Data = RTRuntimeGetBattleStyleRankData(Runtime, BattleStyleIndex, Rank);
        for (Int32 Index = 0; Data && Index < 2; Index++) {
            Changed += SpecialSkillGrant(Runtime, Skills, RTSpecialSkillRankSkill(BattleStyleIndex, Data->SkillIndex[Index]));
        }
    }
    for (Int32 Index = 0; Index < Runtime->QuestDataCount; Index++) {
        const struct _RTQuestData* Quest = &Runtime->QuestData[Index];
        if (Quest->Type != RUNTIME_QUEST_TYPE_BATTLE_RANK_UP || Quest->Reward[2] <= 0 || Quest->Condition.Class[1] >= BattleRank ||
            !(Quest->Condition.Class[0] & (1 << (BattleStyleIndex - 1)))) continue;
        Changed += SpecialSkillGrant(Runtime, Skills, Quest->Reward[2]);
    }
    if (HasForceWing) {
        Changed += SpecialSkillGrant(Runtime, Skills, 698);
        Changed += SpecialSkillGrant(Runtime, Skills, 589);
        Changed += SpecialSkillGrant(Runtime, Skills, 590);
    }
    return Changed;
}
