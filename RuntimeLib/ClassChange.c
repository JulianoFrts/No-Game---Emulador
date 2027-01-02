#include "Character.h"
#include "ClassChange.h"
#include "Runtime.h"
#include "SpecialSkill.h"
#include <RuntimeDataLib/RuntimeDataLoader.h>

#define CLASS_CHANGE_KIT 33555416
#define CLASS_CHANGE_KIT_EXTREME 33557329
#define CLASS_CHANGE_DARK_MAGE 9
#define CLASS_CHANGE_MAX_SKILL_INDEX 256

/* battlestyle_list: tipo (1 fisico, 2 magico) e Modos de Batalha 1 a 3. Items = entrega da troca: pacote de livros, Caixa de Armadura
 * e Caixa de Arma de SIGMetal da classe (pecas +15 ligadas a conta, 20 dias; server_lottery_item_pool 662 a 703, 1003 a 1008 e
 * 1610 a 1615) */
static const struct { Int32 Type; UInt16 BattleModes[3]; Int32 Items[RUNTIME_CLASS_CHANGE_ITEM_COUNT]; }
kClassChangeStyles[RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX] = {
    { 1, { 340, 341, 475 }, { 33555431, 33555380, 33555381 } }, /* GU */
    { 1, { 342, 343, 476 }, { 33555432, 33555382, 33555383 } }, /* DU */
    { 2, { 344, 345, 477 }, { 33555433, 33555384, 33555385 } }, /* MA */
    { 2, { 346, 347, 478 }, { 33555434, 33555386, 33555387 } }, /* AA */
    { 1, { 348, 349, 479 }, { 33555435, 33555388, 33555389 } }, /* GA */
    { 1, { 350, 351, 480 }, { 33555436, 33555390, 33555391 } }, /* EA */
    { 1, { 352, 353, 171 }, { 33555437, 33555392, 33555393 } }, /* GL */
    { 2, { 512, 513, 519 }, { 33556086, 33555874, 33555875 } }, /* AT */
    { 2, { 663, 664, 668 }, { 33557529, 33557920, 33557921 } }, /* MN */
};

/* Primeira das cinco tecnicas do BM3 de cada classe, em ids seguidos: Ataque A, Ataque B, Fatal 1, Fatal 2 e Fatal 3 (skill.enc) */
#define CLASS_CHANGE_BM3_SKILL_COUNT 5
static const UInt16 kClassChangeBm3First[RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX] = { 481, 486, 491, 496, 501, 506, 172, 520, 669 };

/* passive_ability e rate_ability: { runa fisica, runa magica }. As de nivel II (33556106/107 e 33556109/110) ficam como estao: a janela
 * do cliente avisa "Runa de Ataque II nao e alterada" */
static const UInt32 kClassChangeEssences[][2] = { { 1697, 1698 }, { 1704, 1705 } };
static const UInt32 kClassChangeKarmas[][2] = { { 33557388, 33557389 } };
static const UInt32 kClassChangeBlendeds[][2] = {
    { 1788, 1794 }, { 1789, 1795 }, { 1790, 1796 }, { 1791, 1797 }, { 1792, 1798 }, { 1793, 1799 },
    { 1800, 1806 }, { 1801, 1807 }, { 1802, 1808 }, { 1803, 1809 }, { 1804, 1810 }, { 1805, 1811 },
};

/* Q_group: a mesma etapa em cada familia de classe */
static const struct { UInt16 QuestID; UInt16 Group; } kClassChangeQuests[] = {
    { 591, 1 }, { 592, 1 }, { 593, 1 }, { 594, 2 }, { 595, 2 }, { 596, 2 }, { 597, 3 }, { 598, 3 }, { 599, 3 },
    { 600, 4 }, { 601, 4 }, { 602, 4 }, { 603, 5 }, { 604, 5 }, { 605, 5 }, { 606, 6 }, { 607, 6 }, { 608, 6 },
    { 609, 7 }, { 610, 7 }, { 611, 7 }, { 707, 8 }, { 708, 8 }, { 709, 8 }, { 749, 9 }, { 750, 9 }, { 751, 9 },
    { 3001, 10 }, { 3017, 10 }, { 3033, 10 }, { 3002, 11 }, { 3018, 11 }, { 3034, 11 },
    { 3003, 12 }, { 3004, 12 }, { 3019, 12 }, { 3020, 12 }, { 3035, 12 }, { 3036, 12 }, { 3367, 12 },
    { 3005, 13 }, { 3021, 13 }, { 3037, 13 }, { 3006, 14 }, { 3022, 14 }, { 3038, 14 },
    { 3007, 15 }, { 3008, 15 }, { 3023, 15 }, { 3024, 15 }, { 3039, 15 }, { 3040, 15 },
    { 3009, 16 }, { 3025, 16 }, { 3041, 16 }, { 3010, 17 }, { 3026, 17 }, { 3042, 17 },
    { 3011, 18 }, { 3027, 18 }, { 3043, 18 }, { 3012, 19 }, { 3028, 19 }, { 3044, 19 },
    { 3013, 20 }, { 3029, 20 }, { 3045, 20 }, { 3014, 21 }, { 3030, 21 }, { 3046, 21 },
    { 3015, 22 }, { 3031, 22 }, { 3047, 22 }, { 3016, 23 }, { 3032, 23 }, { 3048, 23 },
    { 3153, 24 }, { 3155, 24 }, { 3157, 24 }, { 3159, 25 }, { 3161, 25 }, { 3163, 25 },
    { 3165, 26 }, { 3167, 26 }, { 3169, 26 }, { 3171, 27 }, { 3173, 27 }, { 3175, 27 },
    { 3177, 28 }, { 3179, 28 }, { 3181, 28 }, { 3183, 29 }, { 3185, 29 }, { 3187, 29 },
    { 3189, 30 }, { 3191, 30 }, { 3193, 30 }, { 3195, 31 }, { 3196, 31 }, { 3197, 31 },
    { 3198, 32 }, { 3199, 32 }, { 3200, 32 }, { 3201, 33 }, { 3203, 33 }, { 3205, 33 },
    { 3363, 34 }, { 3364, 34 }, { 3365, 34 }, { 3410, 35 }, { 3411, 35 }, { 3412, 35 },
};
#define CLASS_CHANGE_QUEST_COUNT ((Int32)(sizeof(kClassChangeQuests) / sizeof(kClassChangeQuests[0])))
#define CLASS_CHANGE_QUEST_GROUPS 35

static Int32 ClassChangeCurrentStyle(RTCharacterRef Character) {
    return Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
}

static Bool ClassChangeStyleIsValid(Int32 BattleStyleIndex) {
    return BattleStyleIndex >= RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MIN && BattleStyleIndex <= RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX;
}

const Char* RTClassChangeRefusal(RTCharacterRef Character, Int32 ItemID, Int32 BattleStyleIndex) {
    if (!ClassChangeStyleIsValid(BattleStyleIndex) || !ClassChangeStyleIsValid(ClassChangeCurrentStyle(Character))) return "Estilo de luta invalido";
    if (BattleStyleIndex == ClassChangeCurrentStyle(Character)) return "O personagem ja tem esse estilo de luta";
    const Int32 Level = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
    if (ItemID == CLASS_CHANGE_KIT) {
        if (Level < 100 || Level > 199) return "Este kit vale do nivel 100 ao 199";
        if (BattleStyleIndex == CLASS_CHANGE_DARK_MAGE) return "Este kit nao muda para Mago Negro: use o Kit Extremo";
    } else if (ItemID == CLASS_CHANGE_KIT_EXTREME) {
        if (Level < 200) return "Este kit vale a partir do nivel 200";
    } else {
        return "Este item nao muda o estilo de luta";
    }
    if (Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] <= 0) return "O personagem precisa estar vivo";
    for (UInt32 Index = 0; Index < Character->EquipmentInfo.Count; Index++) {
        /* Armadura e armas sao de cada classe */
        if (Character->EquipmentInfo.Slots[Index].SlotIndex <= RUNTIME_EQUIPMENT_SLOT_INDEX_WEAPON_LEFT) {
            return "Tire as armas e a armadura antes de mudar o estilo de luta";
        }
    }
    return NULL;
}

/* Troca so quando o personagem nao tem as duas, como a janela do cliente mostra (0x140087594) */
#define CLASS_CHANGE_CONVERT(LIST, COUNT, PAIRS)                                                    \
    for (UInt32 Pair = 0; Pair < sizeof(PAIRS) / sizeof(PAIRS[0]); Pair++) {                        \
        Int32 From = -1, To = -1;                                                                   \
        for (Int32 Index = 0; Index < (Int32)(COUNT); Index++) {                                    \
            if ((LIST)[Index].AbilityID == PAIRS[Pair][1 - Kind]) From = Index;                     \
            if ((LIST)[Index].AbilityID == PAIRS[Pair][Kind]) To = Index;                           \
        }                                                                                           \
        if (From < 0 || To >= 0) continue;                                                          \
        (LIST)[From].AbilityID = PAIRS[Pair][Kind];                                                 \
        Changed++;                                                                                  \
    }

Int32 RTClassChangeAbilities(const struct _RTCharacterSoulAbilityInfo* Current, Int32 BattleStyleIndex, struct _RTCharacterSoulAbilityInfo* Next) {
    *Next = *Current;
    if (!ClassChangeStyleIsValid(BattleStyleIndex)) return 0;
    const Int32 Kind = kClassChangeStyles[BattleStyleIndex - 1].Type - 1;
    Int32 Changed = 0;
    CLASS_CHANGE_CONVERT(Next->Essence, Next->EssenceCount, kClassChangeEssences)
    CLASS_CHANGE_CONVERT(Next->Karma, Next->KarmaCount, kClassChangeKarmas)
    CLASS_CHANGE_CONVERT(Next->Blended, Next->BlendedCount, kClassChangeBlendeds)
    return Changed;
}

Int32 RTClassChangeItems(Int32 BattleStyleIndex, Int32 Items[RUNTIME_CLASS_CHANGE_ITEM_COUNT]) {
    Int32 Count = 0;
    if (!ClassChangeStyleIsValid(BattleStyleIndex)) return 0;
    for (Int32 Index = 0; Index < RUNTIME_CLASS_CHANGE_ITEM_COUNT; Index++) {
        const Int32 ItemID = kClassChangeStyles[BattleStyleIndex - 1].Items[Index];
        if (ItemID) Items[Count++] = ItemID;
    }
    return Count;
}

static Bool ClassChangeTemplateHas(const struct _RTCharacterSkillSlotInfo* Template, Int32 SkillID) {
    for (UInt32 Index = 0; Index < Template->Count; Index++) if (Template->Skills[Index].ID == SkillID) return true;
    return false;
}

static Void ClassChangeSkills(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 OldStyle, Int32 NewStyle,
    const struct _RTCharacterSkillSlotInfo* OldTemplate, const struct _RTCharacterSkillSlotInfo* NewTemplate) {
    struct _RTCharacterSkillSlotInfo* Skills = &Character->SkillSlotInfo;
    Bool Removed[CLASS_CHANGE_MAX_SKILL_INDEX] = { false };
    Int32 Returned = 0;

    /* Os Modos de Batalha e as tecnicas do BM3 viram os da classe nova, no mesmo espaco e nivel. Os Fatais 2 e 3 vem de livro: sem
     * isto quem ja os tinha perdia os dois (31/12) */
    const Int32 OldBm3 = kClassChangeBm3First[OldStyle - 1], NewBm3 = kClassChangeBm3First[NewStyle - 1];
    for (UInt32 Index = 0; Index < Skills->Count; Index++) {
        const Int32 Bm3Skill = (Int32)Skills->Skills[Index].ID - OldBm3;
        if (Bm3Skill >= 0 && Bm3Skill < CLASS_CHANGE_BM3_SKILL_COUNT) {
            Skills->Skills[Index].ID = (UInt16)(NewBm3 + Bm3Skill);
            continue;
        }
        for (Int32 Mode = 0; Mode < 3; Mode++) {
            if (Skills->Skills[Index].ID != kClassChangeStyles[OldStyle - 1].BattleModes[Mode]) continue;
            Skills->Skills[Index].ID = kClassChangeStyles[NewStyle - 1].BattleModes[Mode];
            break;
        }
    }

    for (Int32 Index = (Int32)Skills->Count - 1; Index >= 0; Index--) {
        const struct _RTSkillSlot Skill = Skills->Skills[Index];
        if (RTSpecialSkillSlot(Skill.ID) || ClassChangeTemplateHas(NewTemplate, Skill.ID)) continue;
        const Bool Initial = ClassChangeTemplateHas(OldTemplate, Skill.ID);
        RTSkillLevelDataRef Data = RTRuntimeGetSkillLevelDataByID(Runtime, Skill.ID, 1);
        if (!Initial && (!Data || Data->BattleStyles[NewStyle - 1] > 0)) continue; /* serve para a classe nova */

        /* Os mesmos pontos que o destreino devolve; o nivel 1 das tecnicas iniciais foi de graca */
        for (Int32 Level = Initial ? 2 : 1; Level <= Skill.Level; Level++) {
            RTSkillLevelDataRef LevelData = RTRuntimeGetSkillLevelDataByID(Runtime, Skill.ID, Level);
            if (LevelData) Returned += LevelData->SkillPoint;
        }
        if (Skill.Index < CLASS_CHANGE_MAX_SKILL_INDEX) Removed[Skill.Index] = true;
        RTCharacterRemoveSkillSlot(Runtime, Character, Skill.ID, Skill.Index);
    }
    Character->Info.Skill.Point = (UInt16)MIN(UINT16_MAX, (Int32)Character->Info.Skill.Point + MAX(0, Returned));

    for (Int32 Index = (Int32)Character->QuickSlotInfo.Count - 1; Index >= 0; Index--) {
        const struct _RTQuickSlot Quick = Character->QuickSlotInfo.QuickSlots[Index];
        if (Quick.SkillIndex < CLASS_CHANGE_MAX_SKILL_INDEX && Removed[Quick.SkillIndex]) {
            RTCharacterRemoveQuickSlot(Runtime, Character, Quick.SlotIndex);
        }
    }

    for (UInt32 Index = 0; Index < NewTemplate->Count; Index++) {
        const struct _RTSkillSlot* Skill = &NewTemplate->Skills[Index];
        if (RTSpecialSkillIsOwned(Skills, Skill->ID)) continue;
        Int32 Slot = Skill->Index;
        if (RTCharacterGetSkillSlotByIndex(Runtime, Character, Slot)) {
            Slot = RTSpecialSkillSlot(Skill->ID) ? -1 : RTCharacterFindNextFreeSkillSlotIndex(Runtime, Character);
        }
        if (Slot >= 0) RTCharacterAddSkillSlot(Runtime, Character, Skill->ID, MAX(1, Skill->Level), Slot);
    }
    for (Int32 Rank = 1; Rank < (Int32)Character->Info.Style.BattleRank; Rank++) {
        RTBattleStyleRankDataRef Data = RTRuntimeGetBattleStyleRankData(Runtime, NewStyle, Rank);
        if (Data) RTCharacterGrantRankSkills(Runtime, Character, Data);
    }
}

static Bool ClassChangeQuestIsFor(RTQuestDataRef Quest, Int32 BattleStyleIndex) {
    return Quest->Condition.Class[0] <= 0 || (Quest->Condition.Class[0] & (1 << (BattleStyleIndex - 1))) != 0;
}

static Void ClassChangeQuests(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 OldStyle, Int32 NewStyle) {
    for (Int32 Group = 1; Group <= CLASS_CHANGE_QUEST_GROUPS; Group++) {
        /* A etapa so passa para a classe nova quando todas as missoes dela na antiga estavam feitas */
        Int32 OldCount = 0, OldDone = 0;
        for (Int32 Pass = 0; Pass < 2; Pass++) {
            for (Int32 Index = 0; Index < CLASS_CHANGE_QUEST_COUNT; Index++) {
                if (kClassChangeQuests[Index].Group != Group) continue;
                const Int32 QuestID = kClassChangeQuests[Index].QuestID;
                RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, QuestID);
                if (!Quest) continue;
                const Bool ForOld = ClassChangeQuestIsFor(Quest, OldStyle), ForNew = ClassChangeQuestIsFor(Quest, NewStyle);
                if (ForOld == ForNew) continue;
                if (Pass == 0 && ForOld) {
                    OldCount++;
                    if (RTCharacterQuestFlagIsSet(Character, QuestID)) OldDone++;
                } else if (Pass == 1) {
                    if (ForNew) RTCharacterQuestFlagSet(Character, QuestID);
                    else RTCharacterQuestFlagClear(Character, QuestID);
                }
            }
            if (OldCount == 0 || OldDone < OldCount) break;
        }
    }

    /* Missoes em andamento que so a classe antiga pode fazer saem da lista */
    struct _RTCharacterQuestSlotInfo* Slots = &Character->QuestSlotInfo;
    UInt32 Kept = 0;
    for (UInt32 Index = 0; Index < Slots->Count; Index++) {
        RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, Slots->QuestSlot[Index].QuestIndex);
        if (Quest && !ClassChangeQuestIsFor(Quest, NewStyle)) continue;
        if (Kept != Index) Slots->QuestSlot[Kept] = Slots->QuestSlot[Index];
        Kept++;
    }
    for (UInt32 Index = Kept; Index < Slots->Count; Index++) memset(&Slots->QuestSlot[Index], 0, sizeof(Slots->QuestSlot[Index]));
    Slots->Count = Kept;
}

Bool RTClassChangeApply(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 BattleStyleIndex,
    const struct _RTCharacterSkillSlotInfo* OldTemplate,
    const struct _RTCharacterSkillSlotInfo* NewTemplate
) {
    const Int32 OldStyle = ClassChangeCurrentStyle(Character);
    if (!ClassChangeStyleIsValid(OldStyle) || !ClassChangeStyleIsValid(BattleStyleIndex) || OldStyle == BattleStyleIndex) return false;
    RTDataCharacterInitStatRef OldStat = RTRuntimeDataCharacterInitStatGet(Runtime->Context, OldStyle);
    RTDataCharacterInitStatRef NewStat = RTRuntimeDataCharacterInitStatGet(Runtime->Context, BattleStyleIndex);
    if (!OldStat || !NewStat || !OldTemplate || !NewTemplate || NewTemplate->Count < 1) return false;

    UInt16* Stat = Character->Info.Stat;
    const Int32 Extra = (Int32)Stat[RUNTIME_CHARACTER_STAT_STR] + Stat[RUNTIME_CHARACTER_STAT_DEX] + Stat[RUNTIME_CHARACTER_STAT_INT] -
        (OldStat->Str + OldStat->Dex + OldStat->Int);
    Stat[RUNTIME_CHARACTER_STAT_STR] = (UInt16)NewStat->Str;
    Stat[RUNTIME_CHARACTER_STAT_DEX] = (UInt16)NewStat->Dex;
    Stat[RUNTIME_CHARACTER_STAT_INT] = (UInt16)NewStat->Int;
    Stat[RUNTIME_CHARACTER_STAT_PNT] = (UInt16)MIN(UINT16_MAX, (Int32)Stat[RUNTIME_CHARACTER_STAT_PNT] + MAX(0, Extra));

    Character->Info.Style.BattleStyle = (UInt32)BattleStyleIndex & 7;
    Character->Info.Style.ExtendedBattleStyle = (UInt32)BattleStyleIndex >> 3;

    ClassChangeSkills(Runtime, Character, OldStyle, BattleStyleIndex, OldTemplate, NewTemplate);
    ClassChangeQuests(Runtime, Character, OldStyle, BattleStyleIndex);
    RTCharacterInitializeAttributes(Runtime, Character);

    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_SKILLSLOT | RUNTIME_CHARACTER_SYNC_QUICKSLOT |
        RUNTIME_CHARACTER_SYNC_QUESTSLOT | RUNTIME_CHARACTER_SYNC_QUESTFLAG;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    return true;
}
