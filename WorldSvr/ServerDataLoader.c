#include "ServerDataLoader.h"
#include "CoreLib/ServerDataArchive.h"
#include "ItemStackRule.h"
#include "Bm3Synergy.h"
#include "ItemLotto.h"
#include "MobServerArchive.h"
#include "UpgradeLoader.h"
#include "RuntimeLib/OptionPool.h"
#include <stddef.h>

#pragma pack(push, 1)

struct _ArchiveItemData {
    Int32 ItemID;
    Char VisualID[60];
    Char ItemName[60];
    Char ItemDescription[60];
    UInt8 Padding1[20];
    UInt32 ItemType;
    UInt32 DisplayCore1;
    Int32 DisplayCore2;
    Float32 TranslationFemale[3];
    Float32 TranslationMale[3];
    Float32 RotationFemale[3];
    Float32 RotationMale[3];
    Float32 ScaleMale;
    Float32 ScaleFemale;
    UInt32 MinLevel;
    UInt32 LimitClass;
    Int32 MinHonorRank;
    UInt32 Unknown1;
    UInt8 Padding2[21];
    Int32 Unknown2;
    UInt32 SellPrice;
    UInt32 BuyPrice;

    // The unnamed field keeps 4 bytes like MSVC, GCC packs a 4 bit struct into 1 byte under pack(1)
    struct {
        UInt32 Height : 2;
        UInt32 Width : 2;
        UInt32 : 28;
    } SlotSize;

    Int32 Level;
    Int32 Options[22];
    UInt32 Property;
    UInt8 EnchantCodeLink;
    UInt8 Unknown3;
    UInt8 Grade;
    UInt8 Unknown4;
    UInt8 BattleStyleIndices[3];
    UInt8 DurationType;
    UInt8 DurationUse;
    UInt8 UniqueGrade;
    Int32 MaxHonorRank;
    UInt8 Unknown5[3];
    Int16 MaxStackSize;
    Int32 Unknown6[6];
    Int32 LimitMythLevel; /* Item2.scp LimitMLv (CabalOVA EP36): Amplificador Mitico 11..91, -1 sem limite; Elixir Mitico 1 */
};

// Record size of item*.enc, a mismatch shifts every item after the first one
typedef Char ArchiveItemDataSizeCheck[(sizeof(struct _ArchiveItemData) == 468) ? 1 : -1];

struct _ArchiveMobData {
    Int32 Level;
    Int32 A;
    Float32 UnknownF;
    Int32 HPRecharge;
    Int32 H[3];
    Int32 DefaultSkillPhysicalAttackMin;
    Int32 DefaultSkillPhysicalAttackMax;
    Int32 DefaultSkillReach;
    Int32 DefaultSkillRange;
    Float32 DefaultSkillInterval;
    Int32 SpecialSkillPhysicalAttackMin;
    Int32 SpecialSkillPhysicalAttackMax;
    Int32 SpecialSkillReach;
    Int32 SpecialSkillRange;
    Float32 SpecialSkillInterval;
    Int32 AlertRange;
    Int32 LimitRangeA;
    Int32 FindCount;
    Float32 UnknownB;
    Int32 AttackPattern;
    Int32 Not_DefaultSkillDefenseSkill;
    Int32 Not_SpecialSkillDefenseSkill;
    UInt64 Exp;
    Int32 DefaultSkillStance;
    Int32 SpecialSkillStance;
    Float32 MovementSpeed;
    Float32 ChaseSpeed;
    Int32 Scale;
    Int32 DefaultSkillGroup;
    Int32 SpecialSkillGroup;
    UInt32 Property;
    Int32 D[5];
    Int32 MoveInterval;
    Int32 E[2];
    Int32 ResistCriticalRate;
    Int32 N[2];
    Int32 LimitRangeB;
    Int32 IgnoreAccuracy;
    Int32 IgnoreDamageReduction;
    Int32 IgnorePenetration;
    Int32 M[2];
    Int32 ResistSkillAmp;
    Int32 ResistCriticalDamage;
    Int32 ResistSuppression;
    Int32 O[4];
    UInt8 K[3];
    Int32 L[5];
};

#pragma pack(pop)

// EP35 mobserver.dat record; EP42 appends 4 bytes, see MobServerArchive.h
_Static_assert(sizeof(struct _ArchiveMobData) == MOB_SERVER_ARCHIVE_RECORD_SIZE_EP35, "mobserver.dat record");
_Static_assert(offsetof(struct _ArchiveMobData, DefaultSkillGroup) == MOB_SERVER_ARCHIVE_OFFSET_DEFAULT_SKILL_GROUP, "mobserver.dat group");
_Static_assert(offsetof(struct _ArchiveMobData, SpecialSkillGroup) == MOB_SERVER_ARCHIVE_OFFSET_SPECIAL_SKILL_GROUP, "mobserver.dat group");

static const CString kBattleStyleIndexKeyWA = "2hand";
static const CString kBattleStyleIndexKeyBL = "dual";
static const CString kBattleStyleIndexKeyWI = "magic";
static const CString kBattleStyleIndexKeyFA = "magic_arrow";
static const CString kBattleStyleIndexKeyFS = "sword_shield";
static const CString kBattleStyleIndexKeyFB = "magic_sword";
static const CString kBattleStyleIndexKeyGL = "chakram";
static const CString kBattleStyleIndexKeyFG = "magic_gun";
static const CString kBattleStyleIndexKeyDM = "magic_skull";

static const CString kBattleStyleIndexKeyAltWA = "twohand";
static const CString kBattleStyleIndexKeyAltBL = "dual";
static const CString kBattleStyleIndexKeyAltWI = "magic";
static const CString kBattleStyleIndexKeyAltFA = "magic_arrow";
static const CString kBattleStyleIndexKeyAltFS = "sword_shield";
static const CString kBattleStyleIndexKeyAltFB = "magic_sword";
static const CString kBattleStyleIndexKeyAltGL = "chakram";
static const CString kBattleStyleIndexKeyAltFG = "magic_gun";
static const CString kBattleStyleIndexKeyAltDM = "magic_skull";

CString GetBattleStyleIndexKey(Int32 BattleStyleIndex) {
    switch (BattleStyleIndex) {
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_WA: return kBattleStyleIndexKeyWA;
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_BL: return kBattleStyleIndexKeyBL;
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_WI: return kBattleStyleIndexKeyWI;
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FA: return kBattleStyleIndexKeyFA;
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FS: return kBattleStyleIndexKeyFS;
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FB: return kBattleStyleIndexKeyFB;
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_GL: return kBattleStyleIndexKeyGL;
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FG: return kBattleStyleIndexKeyFG;
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_DM: return kBattleStyleIndexKeyDM;
    default: return NULL;
    }
}

CString GetBattleStyleIndexKeyAlt(Int32 BattleStyleIndex) {
    switch (BattleStyleIndex) {
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_WA: return kBattleStyleIndexKeyAltWA;
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_BL: return kBattleStyleIndexKeyAltBL;
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_WI: return kBattleStyleIndexKeyAltWI;
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FA: return kBattleStyleIndexKeyAltFA;
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FS: return kBattleStyleIndexKeyAltFS;
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FB: return kBattleStyleIndexKeyAltFB;
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_GL: return kBattleStyleIndexKeyAltGL;
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FG: return kBattleStyleIndexKeyAltFG;
    case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_DM: return kBattleStyleIndexKeyAltDM;
    default: return NULL;
    }
}

Bool ParseBattleStyleString(
    Archive* Object,
    Int32 NodeIndex,
    CString Name,
    Int32* Result
) {
    Char Buffer[20];

    if (!ParseAttributeString(Object, NodeIndex, Name, Buffer, 20)) return false;

    if (strcmp(Buffer, kBattleStyleIndexKeyWA) == 0) {
        *Result = RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_WA;
    }
    else if (strcmp(Buffer, kBattleStyleIndexKeyBL) == 0) {
        *Result = RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_BL;
    }
    else if (strcmp(Buffer, kBattleStyleIndexKeyWI) == 0) {
        *Result = RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_WI;
    }
    else if (strcmp(Buffer, kBattleStyleIndexKeyFA) == 0) {
        *Result = RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FA;
    }
    else if (strcmp(Buffer, kBattleStyleIndexKeyFS) == 0) {
        *Result = RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FS;
    }
    else if (strcmp(Buffer, kBattleStyleIndexKeyFB) == 0) {
        *Result = RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FB;
    }
    else if (strcmp(Buffer, kBattleStyleIndexKeyGL) == 0) {
        *Result = RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_GL;
    }
    else if (strcmp(Buffer, kBattleStyleIndexKeyFG) == 0) {
        *Result = RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FG;
    }
    else if (strcmp(Buffer, kBattleStyleIndexKeyDM) == 0) {
        *Result = RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_DM;
    }
    else {
        return false;
    }

    return true;
}

Bool ServerLoadCharacterTemplateData(
    ServerContextRef Server
) {
    Archive* Archive = &Server->RuntimeData->Rank;
    Int32 ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "cabal.char_init");
    if (ParentIndex < 0) goto error;

    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "init");
    while (Iterator) {
        Int32 BattleStyleIndex = 0;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "style", &BattleStyleIndex)) goto error;

        assert(RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MIN <= BattleStyleIndex && BattleStyleIndex <= RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX);

        RTBattleStyleLevelFormulaDataRef FormulaData = &Server->Runtime->BattleStyleLevelFormulaData[BattleStyleIndex - 1];
        FormulaData->BattleStyleIndex = BattleStyleIndex;
        
        if (!ParseAttributeUInt32(Archive, Iterator->Index, "hp", &FormulaData->BaseHP)) goto error;
        if (!ParseAttributeUInt32(Archive, Iterator->Index, "mp", &FormulaData->BaseMP)) goto error;
        if (!ParseAttributeUInt32(Archive, Iterator->Index, "delta_hp", &FormulaData->DeltaHP)) goto error;
        if (!ParseAttributeUInt32(Archive, Iterator->Index, "delta_mp", &FormulaData->DeltaMP)) goto error;

        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    Archive = &Server->RuntimeData->ServerCharacterInit;
    ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "server_character_init");
    if (ParentIndex < 0) goto error;

    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "character_init");
    while (Iterator) {
        Int32 BattleStyleIndex = 0;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "style", &BattleStyleIndex)) goto error;

        assert(RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MIN <= BattleStyleIndex && BattleStyleIndex <= RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX);

        struct _RuntimeDataCharacterTemplate* CharacterTemplate = &Server->RuntimeData->CharacterTemplate[BattleStyleIndex - 1];
        CharacterTemplate->BattleStyleIndex = BattleStyleIndex;
        CharacterTemplate->SkillSlots.Count = 0;

        ArchiveIterator* ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "skill");
        while (ChildIterator) {
            RTSkillSlotRef SkillSlot = &CharacterTemplate->SkillSlots.Skills[CharacterTemplate->SkillSlots.Count];

            if (!ParseAttributeUInt16(Archive, ChildIterator->Index, "id", &SkillSlot->ID)) goto error;
            if (!ParseAttributeUInt8(Archive, ChildIterator->Index, "level", &SkillSlot->Level)) goto error;
            if (!ParseAttributeUInt16(Archive, ChildIterator->Index, "slot", &SkillSlot->Index)) goto error;

            CharacterTemplate->SkillSlots.Count += 1;

            ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
        }

        CharacterTemplate->QuickSlots.Count = 0;

        ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "quickslot");
        while (ChildIterator) {
            RTQuickSlotRef QuickSlot = &CharacterTemplate->QuickSlots.QuickSlots[CharacterTemplate->QuickSlots.Count];

            if (!ParseAttributeUInt16(Archive, ChildIterator->Index, "skill", &QuickSlot->SkillIndex)) goto error;
            if (!ParseAttributeUInt16(Archive, ChildIterator->Index, "slot", &QuickSlot->SlotIndex)) goto error;

            CharacterTemplate->QuickSlots.Count += 1;

            ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
        }

        ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "inventory");
        while (ChildIterator) {
            struct _RTItemSlot Slot = { 0 };

            if (!ParseAttributeUInt16(Archive, ChildIterator->Index, "slot", &Slot.SlotIndex)) goto error;
            if (!ParseAttributeUInt32(Archive, ChildIterator->Index, "item_id", &Slot.Item.ID)) goto error;
            if (!ParseAttributeUInt64(Archive, ChildIterator->Index, "item_option", &Slot.ItemOptions)) goto error;
            
            if (!RTInventorySetSlot(Server->Runtime, &CharacterTemplate->Inventory, &Slot)) goto error;

            ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
        }

        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    return true;

error:
    return false;
}

Bool ServerLoadBattleStyleFormulaData(
    ServerContextRef Server
) {
    Archive* Archive = &Server->RuntimeData->Rank;
    Int32 ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "cabal.rankup");
    if (ParentIndex < 0) goto error;

    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "class_formula");
    while (Iterator) {
        Int32 BattleStyleIndex = 0;
        if (!ParseBattleStyleString(Archive, Iterator->Index, "class", &BattleStyleIndex)) goto error;
        
        assert(RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MIN <= BattleStyleIndex && BattleStyleIndex <= RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX);

        RTBattleStyleClassFormulaDataRef FormulaData = &Server->Runtime->BattleStyleClassFormulaData[BattleStyleIndex - 1];
        FormulaData->BattleStyleIndex = BattleStyleIndex;

        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "class_atk", FormulaData->Attack, 2, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "class_matk", FormulaData->MagicAttack, 2, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "class_def", FormulaData->Defense, 2, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "class_ar", FormulaData->AttackRate, 2, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "class_dr", FormulaData->DefenseRate, 2, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "class_dmgdsc", FormulaData->DamageReduction, 2, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "class_hit", FormulaData->Accuracy, 2, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "class_penet", FormulaData->Penetration, 2, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "class_hitpenel", FormulaData->AccuracyPenalty, 2, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "class_penetpenel", FormulaData->PenetrationPenalty, 2, ',')) goto error;

        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    for (Int32 BattleStyleIndex = RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MIN; BattleStyleIndex <= RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX; BattleStyleIndex += 1) {
        assert(RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MIN <= BattleStyleIndex && BattleStyleIndex <= RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX);

        RTBattleStyleSkillFormulaDataRef FormulaData = &Server->Runtime->BattleStyleSkillFormulaData[BattleStyleIndex - 1];
        FormulaData->BattleStyleIndex = BattleStyleIndex;
        FormulaData->SkillRankCount = 0;
    }

    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "exp_for_point");
    while (Iterator) {
        Int32 SkillRank = 0;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "rank", &SkillRank)) goto error;

        ArchiveIterator* ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "condition");
        while (ChildIterator) {
            Int32 BattleStyleIndex = 0;
            if (!ParseBattleStyleString(Archive, ChildIterator->Index, "class", &BattleStyleIndex)) goto error;

            assert(RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MIN <= BattleStyleIndex && BattleStyleIndex <= RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX);

            RTBattleStyleSkillFormulaDataRef FormulaData = &Server->Runtime->BattleStyleSkillFormulaData[BattleStyleIndex - 1];
            assert(FormulaData->BattleStyleIndex == BattleStyleIndex);
            assert(FormulaData->SkillRankCount < RUNTIME_MEMORY_MAX_SKILL_RANK_DATA_COUNT);

            RTBattleStyleSkillRankDataRef RankData = &FormulaData->SkillRanks[FormulaData->SkillRankCount];
            RankData->SkillRank = SkillRank;

            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "exp", &RankData->SkillLevelExp)) goto error;

            FormulaData->SkillRankCount += 1;
            ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
        }

        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "mastery_levelup");
    while (Iterator) {
        Int32 Level = 0;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "level", &Level)) goto error;

        ArchiveIterator* ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "condition");
        while (ChildIterator) {
            Int32 BattleStyleIndex;
            if (!ParseBattleStyleString(Archive, ChildIterator->Index, "class", &BattleStyleIndex)) goto error;
            
            assert(RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MIN <= BattleStyleIndex && BattleStyleIndex <= RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX);

            RTBattleStyleRankFormulaDataRef FormulaData = &Server->Runtime->BattleStyleRankFormulaData[BattleStyleIndex - 1];
            FormulaData->BattleStyleIndex = BattleStyleIndex;
            assert(FormulaData->RankCount < RUNTIME_MEMORY_MAX_BATTLE_RANK_DATA_COUNT);

            RTBattleStyleRankDataRef RankData = &FormulaData->Ranks[FormulaData->RankCount];
            RankData->Level = Level;

            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "str", &RankData->ConditionSTR)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "dex", &RankData->ConditionDEX)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "int", &RankData->ConditionINT)) goto error;

            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "skill1idx", &RankData->SkillIndex[0]) ||
                !ParseAttributeInt32(Archive, ChildIterator->Index, "skill1slotidx", &RankData->SkillSlot[0])) {
                RankData->SkillIndex[0] = 0;
                RankData->SkillSlot[0] = 0;
            }

            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "skill2idx", &RankData->SkillIndex[1]) ||
                !ParseAttributeInt32(Archive, ChildIterator->Index, "skill2slotidx", &RankData->SkillSlot[1])) {
                RankData->SkillIndex[1] = 0;
                RankData->SkillSlot[1] = 0;
            }

            FormulaData->RankCount += 1;
            ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
        }

        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "cabal.rankup.stat_formula");
    if (ParentIndex < 0) goto error;

    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "flag");
    while (Iterator) {
        Int32 BattleStyleIndex = 0;
        if (!ParseBattleStyleString(Archive, Iterator->Index, "class", &BattleStyleIndex)) goto error;

        assert(RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MIN <= BattleStyleIndex && BattleStyleIndex <= RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX);

        RTBattleStyleStatsFormulaDataRef FormulaData = &Server->Runtime->BattleStyleStatsFormulaData[BattleStyleIndex - 1];
        FormulaData->BattleStyleIndex = BattleStyleIndex;

        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "atk_flag", FormulaData->Attack, 3, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "matk_flag", FormulaData->MagicAttack, 3, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "dmgdcs_flag", FormulaData->DamageReduction, 3, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "flee_flag", FormulaData->Evasion, 3, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "ar_flag", FormulaData->AttackRate, 3, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "dr_flag", FormulaData->DefenseRate, 3, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "crpreg_flag", FormulaData->ResistCriticalRate, 3, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "samreg_flag", FormulaData->ResistSkillAmp, 3, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "crdreg_flag", FormulaData->ResistCriticalDamage, 3, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "movreg_flag", FormulaData->ResistUnmovable, 3, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "stnreg_flag", FormulaData->ResistStun, 3, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "dwnreg_flag", FormulaData->ResistDown, 3, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "nubreg_flag", FormulaData->ResistKnockback, 3, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "hp_flag", FormulaData->HP, 3, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "mp_flag", FormulaData->MP, 3, ',')) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "ignorepenet_flag", FormulaData->IgnorePenetration, 3, ',')) goto error;

        if (!ParseAttributeInt32(Archive, Iterator->Index, "atk_code", &FormulaData->AttackSlopeID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "matk_code", &FormulaData->MagicAttackSlopeID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "dmgdcs_code", &FormulaData->DamageReductionSlopeID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "flee_code", &FormulaData->EvasionSlopeID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "ar_code", &FormulaData->AttackRateSlopeID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "dr_code", &FormulaData->DefenseRateSlopeID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "crpreg_code", &FormulaData->ResistCriticalRateSlopeID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "samreg_code", &FormulaData->ResistSkillAmpSlopeID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "crdreg_code", &FormulaData->ResistCriticalDamageSlopeID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "movreg_code", &FormulaData->ResistUnmovableSlopeID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "stnreg_code", &FormulaData->ResistStunSlopeID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "dwnreg_code", &FormulaData->ResistDownSlopeID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "nubreg_code", &FormulaData->ResistKnockbackSlopeID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "hp_code", &FormulaData->HPSlopeID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "mp_code", &FormulaData->MPSlopeID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "ignorepenet_code", &FormulaData->IgnorePenetrationSlopeID)) goto error;

        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "parameter");
    while (Iterator) {
        assert(Server->Runtime->SlopeFormulaDataCount < RUNTIME_MEMORY_MAX_SLOPE_FORMULA_COUNT);

        RTBattleStyleSlopeFormulaDataRef FormulaData = &Server->Runtime->BattleStyleSlopeFormulaData[Server->Runtime->SlopeFormulaDataCount];
        FormulaData->SlopeCount = 0;

        if (!ParseAttributeInt32(Archive, Iterator->Index, "code", &FormulaData->SlopeID)) goto error;

        ArchiveIterator* ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "condition");
        while (ChildIterator) {
            assert(FormulaData->SlopeCount < RUNTIME_MEMORY_MAX_SLOPE_DATA_COUNT);

            RTBattleStyleSlopeDataRef SlopeData = &FormulaData->Slopes[FormulaData->SlopeCount];

            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "penalty_stat", &SlopeData->Penalty)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "slope", &SlopeData->Slope)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "intercept", &SlopeData->Intercept)) goto error;

            FormulaData->SlopeCount += 1;
            ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
        }

        Server->Runtime->SlopeFormulaDataCount += 1;
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    return true;

error:
    return false;
}

Bool ServerLoadQuestData(
    ServerContextRef Server
) {
    Archive* Archive = &Server->RuntimeData->Quest;
    RTRuntimeRef Runtime = Server->Runtime;

    Int32 ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "quest.cabal_quest");
    if (ParentIndex < 0) goto error;

    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "quest");
    while (Iterator) {
        assert(Runtime->QuestDataCount < RUNTIME_MEMORY_MAX_QUEST_DATA_COUNT);

        RTQuestDataRef Quest = &Runtime->QuestData[Runtime->QuestDataCount];
        Quest->Index = Runtime->QuestDataCount;
        Quest->QuestBeginNpcIndex = -1;

        if (!ParseAttributeInt32(Archive, Iterator->Index, "quest_id", &Quest->ID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "type", &Quest->Type)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "party", &Quest->Party)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "mission_order", &Quest->MissionOrder)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "mission_set", &Quest->MissionSet)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "delete_type", &Quest->DeleteType)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "dailycount", &Quest->DailyCount)) goto error;

        ArchiveIterator* ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "condition");
        while (ChildIterator) {
            RTQuestConditionDataRef Condition = &Quest->Condition;

            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "level", &Condition->Level)) goto error;
            if (!ParseAttributeInt32Array(Archive, ChildIterator->Index, "class", Condition->Class, 2, ':')) goto error;
            if (!ParseAttributeInt32Array(Archive, ChildIterator->Index, "item", Condition->Item, 3, ':')) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "maxlv", &Condition->MaxLevel)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "rank", &Condition->Rank)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "rank_type", &Condition->RankType)) goto error;
            if (!ParseAttributeInt32Array(Archive, ChildIterator->Index, "skill", Condition->Skill, 2, ':')) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "min_reputation_class", &Condition->MinHonorRank)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "max_reputation_class", &Condition->MaxHonorRank)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "related_qid", &Condition->RelatedQuestID)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "nation_type", &Condition->NationType)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "MinOLv", &Condition->MinOverlordLevel)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "MaxOLv", &Condition->MaxOverlordLevel)) goto error;

            ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
            assert(!ChildIterator);
        }

        ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "dungeon");
        while (ChildIterator) {
            if (Quest->DungeonEntryCount >= RUNTIME_QUEST_MAX_DUNGEON_ENTRIES) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "id",
                &Quest->DungeonEntries[Quest->DungeonEntryCount])) goto error;
            Quest->DungeonEntryCount++;
            ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
        }

        ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "mission");
        while (ChildIterator) {
            Int32 Type;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "type", &Type)) goto error;

            if (Type == 0) {
                assert(Quest->MissionMobCount < RUNTIME_MAX_QUEST_COUNTER_COUNT);

                RTQuestMissionDataRef Mission = &Quest->MissionMobs[Quest->MissionMobCount];
                memset(Mission, 0, sizeof(struct _RTQuestMissionData));

                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "order", &Mission->Order)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "notify_order", &Mission->NotifyOrder)) goto error;
                if (!ParseAttributeInt32Array(Archive, ChildIterator->Index, "value", Mission->Value, 2, ':')) goto error;
                if (!ParseAttributeInt32Array(Archive, ChildIterator->Index, "where1", Mission->Location1, 3, ':')) goto error;
                if (!ParseAttributeInt32Array(Archive, ChildIterator->Index, "where2", Mission->Location2, 3, ':')) goto error;
                if (!ParseAttributeInt32Array(Archive, ChildIterator->Index, "where3", Mission->Location3, 3, ':')) goto error;

                Quest->MissionMobCount += 1;
            }
            else if (Type == 1) {
                assert(Quest->MissionItemCount < RUNTIME_MAX_QUEST_COUNTER_COUNT);

                RTQuestMissionDataRef Mission = &Quest->MissionItems[Quest->MissionItemCount];

                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "order", &Mission->Order)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "notify_order", &Mission->NotifyOrder)) goto error;
                if (!ParseAttributeInt32Array(Archive, ChildIterator->Index, "value", Mission->Value, 3, ':')) goto error;
                if (!ParseAttributeInt32Array(Archive, ChildIterator->Index, "where1", Mission->Location1, 3, ':')) goto error;
                if (!ParseAttributeInt32Array(Archive, ChildIterator->Index, "where2", Mission->Location2, 3, ':')) goto error;
                if (!ParseAttributeInt32Array(Archive, ChildIterator->Index, "where3", Mission->Location3, 3, ':')) goto error;

                Quest->MissionItemCount += 1;
            }
            else if (Type == 2) {
                assert(Quest->MissionDungeonCount < RUNTIME_MAX_QUEST_COUNTER_COUNT);

                RTQuestMissionDataRef Mission = &Quest->MissionDungeons[Quest->MissionDungeonCount];

                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "order", &Mission->Order)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "notify_order", &Mission->NotifyOrder)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "value", &Mission->Value[0])) goto error;
                if (!ParseAttributeInt32Array(Archive, ChildIterator->Index, "where1", Mission->Location1, 0, ':')) goto error;
                if (!ParseAttributeInt32Array(Archive, ChildIterator->Index, "where2", Mission->Location2, 0, ':')) goto error;
                if (!ParseAttributeInt32Array(Archive, ChildIterator->Index, "where3", Mission->Location3, 0, ':')) goto error;

                Quest->MissionDungeonCount += 1;
            }
            else {
                assert(0);
            }
            
            ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
        }

        ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "param");
        while (ChildIterator) {
            if (!ParseAttributeInt32Array(Archive, ChildIterator->Index, "reward", Quest->Reward, 9, ',')) goto error;
            
            ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
            assert(!ChildIterator);
        }

        ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "npcs");
        while (ChildIterator) {
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "npcset_id", &Quest->NpcSet.ID)) goto error;

            ArchiveIterator* NpcIterator = ArchiveQueryNodeIteratorFirst(Archive, ChildIterator->Index, "quest_npc");
            while (NpcIterator) {
                assert(Quest->NpcSet.Count < RUNTIME_MEMORY_MAX_QUEST_NPC_COUNT);

                RTQuestNpcDataRef Npc = &Quest->NpcSet.Npcs[Quest->NpcSet.Count];
                Int32 NpcID[2];

                if (!ParseAttributeInt32(Archive, NpcIterator->Index, "unique_order", &Npc->Index)) goto error;
                if (!ParseAttributeInt32Array(Archive, NpcIterator->Index, "npc_id", NpcID, 2, ',')) goto error;
                
                Npc->WorldID = NpcID[0];
                Npc->NpcID = NpcID[1];

                if (!ParseAttributeInt32(Archive, NpcIterator->Index, "npc_action_order", &Npc->NpcActionOrder)) goto error;
                if (!ParseAttributeInt32(Archive, NpcIterator->Index, "action_type", &Npc->ActionType)) goto error;
                Int32 NpcValues[3] = { 0 };
                Int32 NpcValueCount = ParseAttributeInt32ArrayCounted(Archive, NpcIterator->Index, "value", NpcValues, 3, ',');
                if (NpcValueCount < 0) goto error;
                Npc->Value = NpcValues[0];
                Npc->ValueOption = NpcValues[1];
                Npc->ValueCount = NpcValues[2];

                ParseAttributeInt32Array(Archive, NpcIterator->Index, "notify", Npc->Notification, 2, ':');

                if (Npc->ActionType == RUNTIME_QUEST_ACTION_TYPE_BEGIN) {
                    Quest->QuestBeginNpcIndex = Quest->NpcSet.Count;
                }

                Quest->NpcSet.Count += 1;
                NpcIterator = ArchiveQueryNodeIteratorNext(Archive, NpcIterator);
            }

            ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
            assert(!ChildIterator);
        }

        // TODO: Add dungeon

        Runtime->QuestDataCount += 1;
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "quest.cabal_reward");
    if (ParentIndex < 0) goto error;

    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "reward_item_set");
    while (Iterator) {
        assert(Runtime->QuestRewardItemSetDataCount < RUNTIME_MEMORY_MAX_QUEST_REWARD_ITEM_SET_DATA_COUNT);

        RTQuestRewardItemSetDataRef ItemSet = &Runtime->QuestRewardItemSetData[Runtime->QuestRewardItemSetDataCount];
        ItemSet->Count = 0;

        if (!ParseAttributeInt32(Archive, Iterator->Index, "id", &ItemSet->ID)) goto error;
        
        ArchiveIterator* ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "reward_item");
        while (ChildIterator) {
            assert(ItemSet->Count < RUNTIME_MEMORY_MAX_QUEST_REWARD_ITEM_DATA_COUNT);

            RTQuestRewardItemDataRef Item = &ItemSet->Items[ItemSet->Count];
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "class", &Item->BattleStyleIndex)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "order", &Item->Index)) goto error;
            if (!ParseAttributeUInt32Array(Archive, ChildIterator->Index, "item_id", Item->ItemID, 2)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "duration", &Item->ItemDuration)) goto error;

            ItemSet->Count += 1;
            ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
        }

        Runtime->QuestRewardItemSetDataCount += 1;
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    return true;

error:
    return false;
}

static Bool LoadWarpPoints(Archive *Archive, CString Query, RTWarpIndexRef Points, Int32 *Count) {
    *Count = 0;
    Int32 ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, Query);
    if (ParentIndex < 0) goto error;

    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "warp_index");
    while (Iterator) {
        if (*Count >= RUNTIME_MEMORY_MAX_WARP_INDEX_COUNT) goto error;

        RTWarpIndexRef WarpIndex = &Points[*Count];
        WarpIndex->Index = (*Count);

        if (!ParseAttributeInt32(Archive, Iterator->Index, "WorldIdx", &WarpIndex->WorldID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "x", &WarpIndex->Position.X)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "y", &WarpIndex->Position.Y)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "nation1x", &WarpIndex->Target[0].X)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "nation1y", &WarpIndex->Target[0].Y)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "nation2x", &WarpIndex->Target[1].X)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "nation2y", &WarpIndex->Target[1].Y)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "nation3x", &WarpIndex->Target[2].X)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "nation3y", &WarpIndex->Target[2].Y)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Fee", &WarpIndex->Fee)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "level", &WarpIndex->Level)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "w_code", &WarpIndex->GPSMode)) goto error;

        (*Count) += 1;
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    return *Count > 0;
error:
    *Count = 0;
    return false;
}

static Void LoadClientGPSPoints(ServerContextRef Server) {
    Char FilePath[MAX_PATH];
    PathCombine(Server->Config->WorldSvr.RuntimeDataPath, "Warp.enc", FilePath);
    Archive Data;
    RTRuntimeRef Runtime = Server->Runtime;
    Runtime->ClientGPSPointCount = 0;
    if (ArchiveLoadFromFileEncrypted(&Data, FilePath, false)) {
        LoadWarpPoints(&Data, "Warp.warp_point", Runtime->ClientGPSPoints, &Runtime->ClientGPSPointCount);
    }
    ArchiveUnload(&Data);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "GPS 681: loaded %d points from Warp.enc", Runtime->ClientGPSPointCount);
}

static Int32 NextFreeWarpIndexForNpc(RTRuntimeRef Runtime, Int32 WorldID, Int32 NpcID, Int32 PreferredOrder) {
    Bool Used = false;
    Int32 MaxIndex = -1;
    for (Int32 Index = 0; Index < Runtime->WarpCount; Index++) {
        RTWarpRef Warp = &Runtime->Warps[Index];
        if (Warp->WorldID != WorldID || Warp->NpcID != NpcID) continue;
        if (Warp->Index == PreferredOrder) Used = true;
        if (Warp->Index > MaxIndex) MaxIndex = Warp->Index;
    }
    return Used ? (MaxIndex + 1) : PreferredOrder;
}

static Void LoadClientPortalOrders(RTRuntimeRef Runtime, CString Directory, Int32 WorldID) {
    Char Name[64], Path[MAX_PATH];
    snprintf(Name, sizeof(Name), "World/world%d.enc", WorldID);
    PathCombine(Directory, Name, Path);
    if (!FileExists(Path)) return;

    Archive Map;
    if (!ArchiveLoadFromFileEncrypted(&Map, Path, true)) {
        ArchiveUnload(&Map);
        return;
    }

    Int32 InitialWarpCount = Runtime->WarpCount;
    Int32 Parent = ArchiveNodeGetChildByPath(&Map, -1, "World.warp_npc");
    Int32 Mapped = 0;
    Int32 Added = 0;
    if (Parent >= 0) {
        for (ArchiveIterator* World = ArchiveQueryNodeIteratorFirst(&Map, Parent, "world");
            World; World = ArchiveQueryNodeIteratorNext(&Map, World)) {
            Int32 ClientWorld;
            if (!ParseAttributeInt32(&Map, World->Index, "id", &ClientWorld) || ClientWorld != WorldID) continue;
            for (ArchiveIterator* Npc = ArchiveQueryNodeIteratorFirst(&Map, World->Index, "npc");
                Npc; Npc = ArchiveQueryNodeIteratorNext(&Map, Npc)) {
                Int32 NpcID;
                if (!ParseAttributeInt32(&Map, Npc->Index, "id", &NpcID)) continue;
                for (Int32 Index = 0; Index < InitialWarpCount; Index++) {
                    RTWarpRef Warp = &Runtime->Warps[Index];
                    if (Warp->WorldID != WorldID || Warp->NpcID != NpcID || Warp->ClientIndexKnown) continue;
                    Warp->ClientIndexKnown = true;
                    Warp->ClientIndex = -1;
                }
                for (ArchiveIterator* Row = ArchiveQueryNodeIteratorFirst(&Map, Npc->Index, "warp_list");
                    Row; Row = ArchiveQueryNodeIteratorNext(&Map, Row)) {
                    Int32 Order, Type, Target;
                    if (!ParseAttributeInt32(&Map, Row->Index, "order", &Order) || Order < 0 ||
                        !ParseAttributeInt32(&Map, Row->Index, "type", &Type) ||
                        !ParseAttributeInt32(&Map, Row->Index, "target_id", &Target)) continue;

                    RTWarpRef Match = NULL;
                    Bool Ambiguous = false;
                    for (Int32 Index = 0; Index < InitialWarpCount; Index++) {
                        RTWarpRef Warp = &Runtime->Warps[Index];
                        if (Warp->WorldID != WorldID || Warp->NpcID != NpcID || Warp->Type != Type || Warp->TargetID != Target) continue;
                        if (Warp->Index == Order) { Match = Warp; Ambiguous = false; break; }
                        Ambiguous |= Match != NULL;
                        Match = Warp;
                    }
                    // Tundra Infame's EP42 NPC menu replaces the legacy Eternal Arena at order 1.
                    if (!Match && WorldID == 1 && NpcID == 36 && Order == 1 &&
                        Type == RUNTIME_WARP_TYPE_DUNGEON && Target == 4389) {
                        for (Int32 Index = 0; Index < InitialWarpCount; Index++) {
                            RTWarpRef Legacy = &Runtime->Warps[Index];
                            if (Legacy->WorldID == WorldID && Legacy->NpcID == NpcID && Legacy->Index == Order &&
                                Legacy->Type == Type && Legacy->TargetID == 4276) {
                                Match = Legacy;
                                Match->Ep42TargetDungeonID = Target;
                                break;
                            }
                        }
                    }
                    if (Ambiguous) continue;
                    if (Match) {
                        Match->ClientIndexKnown = true;
                        Match->ClientIndex = Order;
                        Mapped++;
                        continue;
                    }

                    if (Runtime->WarpCount >= RUNTIME_MEMORY_MAX_WARP_COUNT) {
                        LogMessageFormat(LOG_LEVEL_ERROR, "Warp capacity reached (%d): skipping EP42 warp world=%d npc=%d order=%d target=%d",
                            RUNTIME_MEMORY_MAX_WARP_COUNT, WorldID, NpcID, Order, Target);
                        continue;
                    }

                    RTWarpRef Warp = &Runtime->Warps[Runtime->WarpCount];
                    memset(Warp, 0, sizeof(*Warp));
                    Warp->WorldID = WorldID;
                    Warp->NpcID = NpcID;
                    Warp->Index = NextFreeWarpIndexForNpc(Runtime, WorldID, NpcID, Order);
                    Warp->Type = Type;
                    Warp->TargetID = Target;
                    Warp->QuestID = -1;
                    ParseAttributeInt32(&Map, Row->Index, "level", &Warp->Level);
                    ParseAttributeInt32(&Map, Row->Index, "Fee", &Warp->Fee);
                    ParseAttributeInt32(&Map, Row->Index, "quest_id", &Warp->QuestID);
                    ParseAttributeUInt32Array(&Map, Row->Index, "warp_item", &Warp->WarpItemID, 2);
                    Warp->ClientIndexKnown = true;
                    Warp->ClientIndex = Order;
                    Runtime->WarpCount += 1;
                    Added += 1;
                }
            }
        }
    }
    if (Mapped || Added) LogMessageFormat(LOG_LEVEL_INFO, "EP42 portal orders loaded: world=%d mapped=%d added=%d", WorldID, Mapped, Added);
    ArchiveUnload(&Map);
}

/* Livros do treinador no EP42: o cliente lista em World/worldN.enc (World.cabal_world.world -> skill slot_id/id/level/skill_book, a mesma
   lista de 409 livros em todos os mundos) e o pedido de compra traz o slot_id dessa lista. Fica num treinador geral (mundo 0, NPC -1)
   consultado quando o treinador do ServerData nao tem o livro (15/11: comprado como Nv.1 chegava Nv.3). */
static Void LoadClientTrainerSkills(RTRuntimeRef Runtime, CString Directory) {
    if (Runtime->TrainerDataCount >= RUNTIME_MEMORY_MAX_TRAINER_DATA_COUNT) return;
    Char Path[MAX_PATH];
    PathCombine(Directory, "World/world1.enc", Path);
    if (!FileExists(Path)) return;
    Archive Map;
    if (!ArchiveLoadFromFileEncrypted(&Map, Path, true)) {
        ArchiveUnload(&Map);
        return;
    }
    RTTrainerDataRef Trainer = &Runtime->TrainerData[Runtime->TrainerDataCount];
    memset(Trainer, 0, sizeof(*Trainer));
    Trainer->Index = Runtime->TrainerDataCount;
    Trainer->WorldID = 0;
    Trainer->NpcID = -1;
    Int32 Parent = ArchiveNodeGetChildByPath(&Map, -1, "World.cabal_world");
    for (ArchiveIterator* World = Parent >= 0 ? ArchiveQueryNodeIteratorFirst(&Map, Parent, "world") : NULL;
        World && Trainer->SkillCount == 0; World = ArchiveQueryNodeIteratorNext(&Map, World)) {
        for (ArchiveIterator* Row = ArchiveQueryNodeIteratorFirst(&Map, World->Index, "skill");
            Row && Trainer->SkillCount < RUNTIME_TRAINER_MAX_SKILL_COUNT; Row = ArchiveQueryNodeIteratorNext(&Map, Row)) {
            RTTrainerSkillDataRef Skill = &Trainer->Skills[Trainer->SkillCount];
            if (!ParseAttributeInt32(&Map, Row->Index, "slot_id", &Skill->SlotID) ||
                !ParseAttributeInt32(&Map, Row->Index, "id", &Skill->ID) ||
                !ParseAttributeInt32(&Map, Row->Index, "level", &Skill->Level) ||
                !ParseAttributeInt32(&Map, Row->Index, "skill_book", &Skill->SkillBookID)) continue;
            Trainer->SkillCount += 1;
        }
    }
    if (Trainer->SkillCount > 0) Runtime->TrainerDataCount += 1;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EP42 trainer skill books loaded: %d", Trainer->SkillCount);
    ArchiveUnload(&Map);
}

Bool ServerLoadWarpData(
    ServerContextRef Server
) {
    Archive* Archive = &Server->RuntimeData->Main;
    RTRuntimeRef Runtime = Server->Runtime;

    if (!LoadWarpPoints(Archive, "cabal.warp_point", Runtime->WarpIndices, &Runtime->WarpIndexCount)) goto error;
    LoadClientGPSPoints(Server);
    /* O cliente EP42 (Warp.enc) e quem desenha o destino: onde o ponto do cabal.enc diverge, vale o do cliente (auditoria 21/11:
       so o 652, servidor (16,65) x cliente (75,28) no mesmo mundo) */
    for (Int32 Index = 0; Index < Runtime->WarpIndexCount && Index < Runtime->ClientGPSPointCount; Index++) {
        RTWarpIndexRef Server = &Runtime->WarpIndices[Index];
        RTWarpIndexRef Client = &Runtime->ClientGPSPoints[Index];
        if (Server->WorldID == Client->WorldID && Server->Position.X == Client->Position.X && Server->Position.Y == Client->Position.Y &&
            memcmp(Server->Target, Client->Target, sizeof(Server->Target)) == 0) continue;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Warp point from client: id=%d world %d->%d position (%d,%d)->(%d,%d)",
            Index + 1, Server->WorldID, Client->WorldID, Server->Position.X, Server->Position.Y, Client->Position.X, Client->Position.Y);
        Server->WorldID = Client->WorldID;
        Server->Position = Client->Position;
        memcpy(Server->Target, Client->Target, sizeof(Server->Target));
    }

    Int32 ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "cabal.warp_npc");
    if (ParentIndex < 0) goto error;

    ArchiveIterator* WorldIterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "world");
    while (WorldIterator) {
        Int32 WorldID;
        if (!ParseAttributeInt32(Archive, WorldIterator->Index, "id", &WorldID)) goto error;

        ArchiveIterator* NpcIterator = ArchiveQueryNodeIteratorFirst(Archive, WorldIterator->Index, "npc");
        while (NpcIterator) {
            Int32 NpcID;
            if (!ParseAttributeInt32(Archive, NpcIterator->Index, "id", &NpcID)) goto error;

            ArchiveIterator* WarpIterator = ArchiveQueryNodeIteratorFirst(Archive, NpcIterator->Index, "warp_list");
            while (WarpIterator) {
                assert(Runtime->WarpCount < RUNTIME_MEMORY_MAX_WARP_COUNT);

                RTWarpRef Warp = &Runtime->Warps[Runtime->WarpCount];
                Warp->WorldID = WorldID;
                Warp->NpcID = NpcID;

                if (!ParseAttributeInt32(Archive, WarpIterator->Index, "order", &Warp->Index)) goto error;
                if (!ParseAttributeInt32(Archive, WarpIterator->Index, "type", &Warp->Type)) goto error;
                if (!ParseAttributeInt32(Archive, WarpIterator->Index, "target_id", &Warp->TargetID)) goto error;
                if (!ParseAttributeInt32(Archive, WarpIterator->Index, "level", &Warp->Level)) goto error;
                if (!ParseAttributeInt32(Archive, WarpIterator->Index, "Fee", &Warp->Fee)) goto error;
                if (!ParseAttributeInt32(Archive, WarpIterator->Index, "quest_id", &Warp->QuestID)) goto error;
                if (!ParseAttributeUInt32Array(Archive, WarpIterator->Index, "warp_item", &Warp->WarpItemID, 2)) goto error;
    
                Runtime->WarpCount += 1;
                WarpIterator = ArchiveQueryNodeIteratorNext(Archive, WarpIterator);
            }

            NpcIterator = ArchiveQueryNodeIteratorNext(Archive, NpcIterator);
        }

        WorldIterator = ArchiveQueryNodeIteratorNext(Archive, WorldIterator);
    }

    for (Int32 WorldID = 1; WorldID < RUNTIME_MEMORY_MAX_WORLD_COUNT; WorldID++) {
        LoadClientPortalOrders(Runtime, Server->Config->WorldSvr.RuntimeDataPath, WorldID);
    }

    LoadClientTrainerSkills(Runtime, Server->Config->WorldSvr.RuntimeDataPath);
    return true;

error:
    return false;
}

Bool ServerLoadLevelData(
    ServerContextRef Server
) {
    Archive* Archive = &Server->RuntimeData->Main;
    RTRuntimeRef Runtime = Server->Runtime;

    Int32 ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "cabal.level_up");
    if (ParentIndex < 0) {
        // EP42: level.enc
        Archive = &Server->RuntimeData->Level;
        ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "Level.level_up");
    }
    if (ParentIndex < 0) goto error;

    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "con");
    while (Iterator) {
        assert(Runtime->LevelCount < RUNTIME_MEMORY_MAX_LEVEL_COUNT);

        RTLevelRef Level = &Runtime->Levels[Runtime->LevelCount];

        if (!ParseAttributeUInt8(Archive, Iterator->Index, "level", &Level->Level)) goto error;
        if (!ParseAttributeUInt64(Archive, Iterator->Index, "exp", &Level->Exp)) goto error;

        Runtime->LevelCount += 1;
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    return true;

error:
    return false;
}

Bool ServerLoadItemData(
    ServerContextRef Server,
    CString RuntimeDirectory,
    CString ServerDirectory
) {
    RTRuntimeRef Runtime = Server->Runtime;

    CString FileNames[] = {
        "item.enc",
        "item2.enc",
        "item3.enc",
        "item4.enc"
    };
    
    for (Int32 FileIndex = 0; FileIndex < 4; FileIndex++) {
        Char FilePath[MAX_PATH];
        PathCombine(RuntimeDirectory, FileNames[FileIndex], FilePath);

        UInt8* Buffer = NULL;
        Int32 BufferLength = 0;

        if (!EncryptionDecryptFile(FilePath, &Buffer, &BufferLength)) {
            goto error;
        }

        struct _ArchiveItemData* ItemData = (struct _ArchiveItemData*)Buffer;
        Int32 ItemCount = BufferLength / sizeof(struct _ArchiveItemData);

        for (Int32 Index = 0; Index < ItemCount; Index++) {
            assert(Runtime->ItemDataCount < RUNTIME_MEMORY_MAX_ITEM_DATA_COUNT);

            struct _ArchiveItemData* ArchiveItemData = (struct _ArchiveItemData*)(Buffer + sizeof(struct _ArchiveItemData) * Index);
            RTItemDataRef ItemData = &Runtime->ItemData[Runtime->ItemDataCount];
            ItemData->ItemID = ArchiveItemData->ItemID;
            ItemData->ItemType = ArchiveItemData->ItemType;
            ItemData->SellPrice = ArchiveItemData->SellPrice;
            ItemData->BuyPrice = ArchiveItemData->BuyPrice;
            ItemData->MinLevel = ArchiveItemData->MinLevel;
            memcpy(ItemData->Options, ArchiveItemData->Options, sizeof(ArchiveItemData->Options));
            ItemData->Grade = ArchiveItemData->Grade;
            ItemData->EnchantCodeLink = ArchiveItemData->EnchantCodeLink;
            ItemData->Property = ArchiveItemData->Property;
            ItemData->LimitMythLevel = ArchiveItemData->LimitMythLevel;
            ItemData->UniqueGrade = ArchiveItemData->UniqueGrade;
            ItemData->CraftGrade = ArchiveItemData->Unknown5[0];
            ItemData->Width = ArchiveItemData->SlotSize.Width;
            ItemData->Height = ArchiveItemData->SlotSize.Height;
            ItemData->ClientMaxStackSize = ArchiveItemData->MaxStackSize > 0 ? ArchiveItemData->MaxStackSize : 1;
            // Stack limit = the client maximum of each item (ItemStackRule.h)
            ItemData->MaxStackSize = ItemStackRuleMaxStackFor(ArchiveItemData->ItemID, ArchiveItemData->ItemType, ArchiveItemData->MaxStackSize);

            Runtime->ItemDataCount += 1;
        }

        free(Buffer);
    }

    // Conferencia das medalhas de Merito (tipo 134): opcao[0] nacao, [4] tipo do trofeu, [6] avaliacoes maximas (breaklee)
    for (Int32 Index = 0, Logged = 0; Index < Runtime->ItemDataCount && Logged < 6; Index++) {
        RTItemDataRef Item = &Runtime->ItemData[Index];
        if (Item->ItemType != 134) continue;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Merit medal item: id=%d grade=%d options=%d,%d,%d,%d,%d,%d,%d", Item->ItemID, Item->Grade,
            Item->Options[0], Item->Options[1], Item->Options[2], Item->Options[3], Item->Options[4], Item->Options[5], Item->Options[6]);
        Logged++;
    }

    return true;

error:
    return false;
}

// Skill distances and movement derived from scale, reach and find count, for mob.xml and mobserver.dat species
static Void ServerMobDataUpdateDerived(
    RTMobDataRef MobData
) {
    MobData->DefaultSkill.IsDefenseSkill = true;

    Int32 Radius = (MobData->Scale + 1) >> 1;
    MobData->DefaultSkill.Distance = (MobData->Scale >> 1) + MobData->DefaultSkill.Reach;
    MobData->DefaultSkill.Offset = Radius + ((MobData->DefaultSkill.Reach - Radius) >> 1);
    if (MobData->DefaultSkill.Offset < Radius) {
        MobData->DefaultSkill.Offset = Radius;
    }

    MobData->SpecialSkill.IsDefenseSkill = false;
    MobData->SpecialSkill.Distance = (MobData->Scale >> 1) + MobData->SpecialSkill.Reach;
    MobData->SpecialSkill.Offset = Radius + ((MobData->SpecialSkill.Reach - Radius) >> 1);
    if (MobData->SpecialSkill.Offset < Radius) {
        MobData->SpecialSkill.Offset = Radius;
    }

    MobData->CanMove = (MobData->FindCount >= RUNTIME_MOB_FIND_COUNT_UNMOVABLE) ? 0 : 1;
    if (MobData->Property == 3) {
        MobData->IsObstacle = true;
    }
}

static Void LoadClientLootChests(RTRuntimeRef Runtime, CString Directory) {
    Char Path[MAX_PATH];
    PathCombine(Directory, "mob.enc", Path);
    Archive Data;
    if (!ArchiveLoadFromFileEncrypted(&Data, Path, false)) {
        ArchiveUnload(&Data);
        return;
    }
    Int32 Parent = ArchiveNodeGetChildByPath(&Data, -1, "cabal_mob.mob_list");
    Int32 Count = 0;
    Int32 ObstacleCount = 0;
    if (Parent >= 0) {
        for (ArchiveIterator* Row = ArchiveQueryNodeIteratorFirst(&Data, Parent, "mob");
             Row; Row = ArchiveQueryNodeIteratorNext(&Data, Row)) {
            Int32 Species;
            Char Model[MAX_PATH];
            if (!ParseAttributeInt32(&Data, Row->Index, "code", &Species) ||
                Species <= 0 || Species >= RUNTIME_MEMORY_MAX_MOB_DATA_COUNT ||
                Runtime->MobData[Species].Index != Species) continue;

            Int32 AttrNode = ArchiveNodeGetChildByPath(&Data, Row->Index, "attribute");
            if (AttrNode >= 0) {
                Int32 MobKind = -1;
                if (ParseAttributeInt32(&Data, AttrNode, "mobkind", &MobKind)) {
                    Runtime->MobData[Species].MobKind = MobKind;
                    if (MobKind == 0) {
                        Runtime->MobData[Species].IsObstacle = true;
                        ObstacleCount++;
                    }
                }
            }

            if (!ParseAttributeString(&Data, Row->Index, "Filename", Model, sizeof(Model))) continue;
            Char* Name = Model;
            for (Char* Cursor = Model; *Cursor; Cursor++) {
                if (*Cursor == '\\' || *Cursor == '/') Name = Cursor + 1;
                else if (*Cursor >= 'A' && *Cursor <= 'Z') *Cursor += 'a' - 'A';
            }
            if (strcmp(Name, "itembox.ebm") && strcmp(Name, "itemboxa.ebm") &&
                strcmp(Name, "itemboxm.ebm") && strcmp(Name, "item_boxr.ebm") &&
                strcmp(Name, "big_treasure_box.ebm") && strcmp(Name, "item_boxn.ebm") &&
                strcmp(Name, "itemboxk.ebm")) continue;
            Runtime->MobData[Species].IsLootChest = true;
            Runtime->MobData[Species].IsObstacle = true;
            Count++;
        }
    }
    ArchiveUnload(&Data);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon mob models loaded: chests=%d obstacles=%d", Count, ObstacleCount);
}

Bool ServerLoadMobData(
    ServerContextRef Server,
    CString RuntimeDirectory,
    CString ServerDirectory
) {
    RTRuntimeRef Runtime = Server->Runtime;
    Bool MobDataFromXml[RUNTIME_MEMORY_MAX_MOB_DATA_COUNT] = { 0 };

    Char MobFilePath[MAX_PATH];
    PathCombine(ServerDirectory, "mob.xml", MobFilePath);

    Archive ArchiveData;
    Archive* Archive = &ArchiveData;
    if (!ServerDataLoadArchive(Archive, MobFilePath, false)) goto error;

    Int32 ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "mobs");
    if (ParentIndex < 0) goto error;

    Int32 SkillGroupUsage[50] = { 0 };

    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "mob");
    while (Iterator) {
        Int32 Index;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "order", &Index)) goto error;

        if (Index < 0 || Index >= RUNTIME_MEMORY_MAX_MOB_DATA_COUNT) goto error;

        RTMobDataRef MobData = &Runtime->MobData[Index];
        MobData->Index = Index;
        MobDataFromXml[Index] = true;
        Runtime->MobDataCount += 1;

        if (!ParseAttributeFloat32(Archive, Iterator->Index, "MoveSpeed", &MobData->MoveSpeed)) goto error;
        if (!ParseAttributeFloat32(Archive, Iterator->Index, "ChasSpeed", &MobData->ChaseSpeed)) goto error;
        if (!ParseAttributeFloat32(Archive, Iterator->Index, "Radius", &MobData->Radius)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Property", &MobData->Property)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "AttkPattern", &MobData->AttackPattern)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Aggressive", &MobData->AggressiveType)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Cooperate", &MobData->Cooperate)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Escape", &MobData->Escape)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Attack", &MobData->AttackType)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Scale", &MobData->Scale)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "FindCount", &MobData->FindCount)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "FindInterval", &MobData->FindInterval)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "MoveInterval", &MobData->MoveInterval)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "ChasInterval", &MobData->ChaseInterval)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "AlertRange", &MobData->AlertRange)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Limt0Range", &MobData->LimitRangeA)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Limt1Range", &MobData->LimitRangeB)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "LEV", &MobData->Level)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "HP", &MobData->HP)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Defense", &MobData->Defense)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "AttacksR", &MobData->AttackRate)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "DefenseR", &MobData->DefenseRate)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "HPRechagR", &MobData->HpRecharge)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "AtkSignal", &MobData->AttackSignal)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Boss", &MobData->Boss)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "canatk", &MobData->CanAttack)) goto error;
        if (!ParseAttributeUInt64(Archive, Iterator->Index, "EXP", &MobData->Exp)) goto error;
        
        if (!ParseAttributeInt32(Archive, Iterator->Index, "PhyAttMin1", &MobData->DefaultSkill.PhysicalAttackMin)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "PhyAttMax1", &MobData->DefaultSkill.PhysicalAttackMax)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Reach1", &MobData->DefaultSkill.Reach)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Range1", &MobData->DefaultSkill.Range)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Group1", &MobData->DefaultSkill.SkillGroup)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Stance1", &MobData->DefaultSkill.Stance)) goto error;
        if (!ParseAttributeUInt64(Archive, Iterator->Index, "Interval1", &MobData->DefaultSkill.Interval)) goto error;

        if (!ParseAttributeInt32(Archive, Iterator->Index, "PhyAttMin2", &MobData->SpecialSkill.PhysicalAttackMin)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "PhyAttMax2", &MobData->SpecialSkill.PhysicalAttackMax)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Reach2", &MobData->SpecialSkill.Reach)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Range2", &MobData->SpecialSkill.Range)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Group2", &MobData->SpecialSkill.SkillGroup)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Stance2", &MobData->SpecialSkill.Stance)) goto error;
        if (!ParseAttributeUInt64(Archive, Iterator->Index, "Interval2", &MobData->SpecialSkill.Interval)) goto error;

        ServerMobDataUpdateDerived(MobData);

        assert(MobData->DefaultSkill.SkillGroup < 50);
        SkillGroupUsage[MobData->DefaultSkill.SkillGroup] += 1;
        SkillGroupUsage[MobData->SpecialSkill.SkillGroup] += 1;

        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    for (Int32 Index = 0; Index < 50; Index += 1) {
        if (SkillGroupUsage[Index] > 0)
            LogMessageFormat(LOG_LEVEL_WARNING, "Mob Skill Group: %d", Index);
    }

    CString FilePath = PathCombineNoAlloc(RuntimeDirectory, "mobserver.dat");
    UInt8* Memory = NULL;
    Int32 MemoryLength = 0;
    Int32 RecordSize = 0;
    Int32 RecordCount = 0;
    FileRef File = FileOpen(FilePath);
    if (!File || !FileRead(File, &Memory, &MemoryLength) ||
        !MobServerArchiveLayout(Memory, MemoryLength, &RecordSize, &RecordCount)) {
        // Skip it instead of indexing with misaligned data; mob.xml stays the only source
        LogMessageFormat(LOG_LEVEL_ERROR, "Unrecognized mobserver.dat layout (%d bytes): %s", MemoryLength, FilePath);
    }
    else {
        memset(SkillGroupUsage, 0, sizeof(SkillGroupUsage));

        for (Int32 Index = 0; Index < RecordCount; Index += 1) {
            struct _ArchiveMobData* MobData = (struct _ArchiveMobData*)(Memory + (size_t)Index * RecordSize);
            SkillGroupUsage[MobData->DefaultSkillGroup] += 1;
            SkillGroupUsage[MobData->SpecialSkillGroup] += 1;
        }

        for (Int32 Index = 0; Index < 50; Index += 1) {
            if (SkillGroupUsage[Index] > 0)
                LogMessageFormat(LOG_LEVEL_WARNING, "Mob Skill Group: %d", Index);
        }

        // EP42: the client's server data carries the official stats (HP matches the official
        // S2C 202 values) and every EP42 species; EP35 keeps mob.xml unchanged
        if (RecordSize == MOB_SERVER_ARCHIVE_RECORD_SIZE_EP42) {
            Int32 AppliedCount = 0;
            Int32 AddedCount = 0;
            Int32 ClampedCount = 0;
            for (Int32 Index = 0; Index < RecordCount && Index < RUNTIME_MEMORY_MAX_MOB_DATA_COUNT; Index += 1) {
                const UInt8* Record = Memory + (size_t)Index * RecordSize;
                if (MobServerArchiveRecordIsEmpty(Record) ||
                    (MobDataFromXml[Index] && MobServerArchiveRecordIsPlaceholder(Record))) continue;

                RTMobDataRef MobData = &Runtime->MobData[Index];
                MobServerArchiveApplyStats(Record, MobData, MobDataFromXml[Index]);
                ServerMobDataUpdateDerived(MobData);
                MobData->Index = Index;

                if (MobData->HP == INT32_MAX) ClampedCount += 1;
                if (!MobDataFromXml[Index]) {
                    AddedCount += 1;
                    Runtime->MobDataCount += 1;
                }
                AppliedCount += 1;
            }

            LogMessageFormat(
                LOG_LEVEL_INFO,
                "Mob stats from mobserver.dat: %d species (%d not in mob.xml, %d with HP clamped to Int32)",
                AppliedCount,
                AddedCount,
                ClampedCount
            );
        }
    }

    if (File) FileClose(File);
    free(Memory);
    LoadClientLootChests(Runtime, RuntimeDirectory);

    return true;

error:
    return false;
}

Bool ServerLoadShopData(
    ServerContextRef Server,
    CString RuntimeDirectory,
    CString ServerDirectory
) {
    RTRuntimeRef Runtime = Server->Runtime;

    Char ArchiveFilePath[MAX_PATH];
    PathCombine(ServerDirectory, "shop.xml", ArchiveFilePath);

    Archive ArchiveData;
    Archive* Archive = &ArchiveData;
    if (!ServerDataLoadArchive(Archive, ArchiveFilePath, false)) goto error;

    Int32 ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "shops");
    if (ParentIndex < 0) goto error;

    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "shop");
    while (Iterator) {
        assert(Runtime->ShopDataCount < RUNTIME_MEMORY_MAX_SHOP_DATA_COUNT);

        RTShopDataRef ShopData = &Runtime->ShopData[Runtime->ShopDataCount];
        memset(ShopData, 0, sizeof(struct _RTShopData));
        if (!ParseAttributeInt32(Archive, Iterator->Index, "pool_id", &ShopData->Index)) {
            ShopData->Index = Runtime->ShopDataCount;
        }

        if (!ParseAttributeInt32(Archive, Iterator->Index, "world_id", &ShopData->WorldID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "npc_id", &ShopData->NpcID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "coupon_shop", &ShopData->IsCouponShop)) {
            ShopData->IsCouponShop = 0;
        }

        ArchiveIterator* ItemIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "item");
        while (ItemIterator) {
            assert(ShopData->ItemCount < RUNTIME_SHOP_MAX_ITEM_COUNT);

            RTShopItemDataRef ItemData = &ShopData->Items[ShopData->ItemCount];
            memset(ItemData, 0, sizeof(struct _RTShopItemData));

            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "tab_id", &ItemData->TabID)) ItemData->TabID = 0;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "slot_id", &ItemData->SlotID)) goto error;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "item_id", &ItemData->ItemID)) goto error;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "item_property", &ItemData->ItemProperty)) ItemData->ItemProperty = 0;
            if (ItemData->ItemID & RUNTIME_ITEM_MASK_ACCOUNT_BINDING) {
                ItemData->ItemProperty |= 16384;
            }
            ItemData->ItemID &= RUNTIME_ITEM_MASK_INDEX;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "option", &ItemData->ItemOption)) goto error;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "option_high", &ItemData->ItemOptionHigh)) ItemData->ItemOptionHigh = 0;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "reputation_class", &ItemData->MinHonorRank)) goto error;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "max_reputation_class", &ItemData->MaxHonorRank)) ItemData->MaxHonorRank = 30;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "duration_id", &ItemData->DurationID)) goto error;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "min_level", &ItemData->MinLevel)) ItemData->MinLevel = 0;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "max_level", &ItemData->MaxLevel)) ItemData->MaxLevel = 0;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "guild_level", &ItemData->MinGuildLevel)) ItemData->MinGuildLevel = 0;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "price", &ItemData->Price)) goto error;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "onlypremium", &ItemData->OnlyPremium)) goto error;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "wexpprice", &ItemData->WexpPrice)) goto error;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "ap", &ItemData->ApPrice)) ItemData->ApPrice = 0;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "dp", &ItemData->DpPrice)) goto error;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "limit", &ItemData->Limit)) ItemData->Limit = 0;
            if (!ParseAttributeInt32(Archive, ItemIterator->Index, "price_id", &ItemData->PriceID)) ItemData->PriceID = 0;

            ShopData->ItemCount += 1;
            ItemIterator = ArchiveQueryNodeIteratorNext(Archive, ItemIterator);
        }

        Runtime->ShopDataCount += 1;
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    return true;

error:
    return false;
}

Bool ServerLoadUpgradeData(
    ServerContextRef Server,
    CString RuntimeDirectory,
    CString ServerDirectory
) {
    RTRuntimeRef Runtime = Server->Runtime;

    Char FilePath[MAX_PATH];
    PathCombine(ServerDirectory, "upgrade.xml", FilePath);

    Archive ArchiveData;
    Archive* UpgradeArchive = &ArchiveData;
    if (!ServerDataLoadArchive(UpgradeArchive, FilePath, false)) goto error;

    Int32 ParentIndex = ArchiveNodeGetChildByPath(UpgradeArchive, -1, "upgrade.normal_upgrade");
    if (ParentIndex < 0) goto error;

    RTUpgradeDataRef UpgradeData = &Runtime->UpgradeData[RUNTIME_UPGRADE_TYPE_LEVEL_NORMAL];

    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorFirst(UpgradeArchive, ParentIndex, "level");
    while (Iterator) {
        assert(UpgradeData->Count < RUNTIME_UPGRADE_MAX_LEVEL_COUNT);

        RTUpgradeLevelDataRef LevelData = &UpgradeData->Levels[UpgradeData->Count];
        UpgradeData->Count += 1;

        if (!ParseAttributeInt32(UpgradeArchive, Iterator->Index, "level", &LevelData->Level)) goto error;
        if (!ParseAttributeInt32Array(UpgradeArchive, Iterator->Index, "rates", LevelData->Rates, 6, ',')) goto error;
        if (!ParseAttributeInt32(UpgradeArchive, Iterator->Index, "core_count", &LevelData->CoreCount)) goto error;
        if (!ParseAttributeInt32(UpgradeArchive, Iterator->Index, "safe_count", &LevelData->SafeCount)) goto error;

        Iterator = ArchiveQueryNodeIteratorNext(UpgradeArchive, Iterator);
    }

    ArchiveUnload(UpgradeArchive);

    if (RuntimeDirectory && RuntimeDirectory[0]) {
        Char EncPath[MAX_PATH];

        PathCombine(RuntimeDirectory, "Enchant.enc", EncPath);
        if (FileExists(EncPath)) {
            Archive EncArch = { 0 };
            if (ArchiveLoadFromFileEncrypted(&EncArch, EncPath, true)) {
                UpgradeLoadEnchantArchive(&EncArch, &Runtime->UpgradeEnchantTable);
                ArchiveUnload(&EncArch);
                LogMessageFormat(LOG_LEVEL_INFO, "Loaded EP42 Enchant.enc (loaded=%d)", Runtime->UpgradeEnchantTable.Loaded);
            }
        }

        PathCombine(RuntimeDirectory, "chaos_upgrade.enc", EncPath);
        if (FileExists(EncPath)) {
            Archive ChaosArch = { 0 };
            if (ArchiveLoadFromFileEncrypted(&ChaosArch, EncPath, true)) {
                UpgradeLoadChaosArchive(&ChaosArch, &Runtime->UpgradeChaosTable);
                ArchiveUnload(&ChaosArch);
                LogMessageFormat(LOG_LEVEL_INFO, "Loaded EP42 chaos_upgrade.enc (items=%d groups=%d)",
                    Runtime->UpgradeChaosTable.ItemCount, Runtime->UpgradeChaosTable.GroupCount);
            }
        }

        PathCombine(RuntimeDirectory, "divineupgrade.enc", EncPath);
        if (FileExists(EncPath)) {
            Archive DivineArch = { 0 };
            if (ArchiveLoadFromFileEncrypted(&DivineArch, EncPath, true)) {
                UpgradeLoadDivineArchive(&DivineArch, &Runtime->UpgradeDivineTable);
                ArchiveUnload(&DivineArch);
                LogMessageFormat(LOG_LEVEL_INFO, "Loaded EP42 divineupgrade.enc (maps=%d groups=%d)",
                    Runtime->UpgradeDivineTable.MapCount, Runtime->UpgradeDivineTable.GroupCount);
            }
        }
    }

    return true;

error:
    return false;
}

Bool ServerLoadLotteryData(
    ServerContextRef Server,
    CString ServerDirectory
) {
    (void)Server;
    ItemLottoReset();

    Char FilePath[MAX_PATH];
    PathCombine(ServerDirectory, "server_lottery_item_pool.xml", FilePath);

    Archive ArchiveData;
    Archive* Archive = &ArchiveData;
    // Sem o arquivo os cubos so ficam sem abrir (USE_ITEM responde falha); o resto do servidor sobe
    if (!ServerDataLoadArchive(Archive, FilePath, false)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Lottery data missing: %s (cubes will not open)", FilePath);
        return true;
    }

    Int32 ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "lottery_item_pool");
    if (ParentIndex < 0) goto error;

    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "pool");
    while (Iterator) {
        Int32 PoolID = 0;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "id", &PoolID)) goto error;

        ArchiveIterator* ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "item");
        while (ChildIterator) {
            UInt64 ItemID = 0, ItemOptions = 0;
            Int32 Duration = 0, OptionPool = 0, Rate = 0;
            if (!ParseAttributeUInt64(Archive, ChildIterator->Index, "item_id", &ItemID)) goto error;
            if (!ParseAttributeUInt64(Archive, ChildIterator->Index, "item_option", &ItemOptions)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "duration", &Duration)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "option_pool", &OptionPool)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "rate", &Rate)) goto error;
            if (!ItemLottoAddItem(PoolID, ItemID, ItemOptions, Duration, OptionPool, Rate)) goto error;
            ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
        }
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    LogMessageFormat(LOG_LEVEL_INFO, "Lottery data loaded: %d pools, %d items", ItemLottoPoolCount(), ItemLottoItemCount());
    ArchiveUnload(Archive);
    return true;

error:
    LogMessageFormat(LOG_LEVEL_ERROR, "Lottery data invalid: %s", FilePath);
    ArchiveUnload(Archive);
    return false;
}

// Presentes de evento (tipo 69, Presente Nv1..Nv4 da Yul): <event_lottery_pool><pool id="ItemOptions do presente"><item .../>. Mesmos
// atributos do server_lottery_item_pool.xml; vai para o ItemLotto com o id somado a ITEM_LOTTO_EVENT_POOL_BASE. Sem o arquivo, os
// presentes so ficam sem abrir. Depois de ServerLoadLotteryData (que zera as tabelas).
Bool ServerLoadEventLotteryData(
    ServerContextRef Server,
    CString ServerDirectory
) {
    (void)Server;
    Char FilePath[MAX_PATH];
    PathCombine(ServerDirectory, "event_lottery_pool.xml", FilePath);

    Archive ArchiveData;
    Archive* Archive = &ArchiveData;
    if (!ServerDataLoadArchive(Archive, FilePath, false)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Event lottery data missing: %s (event gifts will not open)", FilePath);
        return true;
    }

    Int32 ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "event_lottery_pool");
    if (ParentIndex < 0) goto error;

    Int32 ItemTotal = 0;
    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "pool");
    while (Iterator) {
        Int32 PoolID = 0;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "id", &PoolID)) goto error;

        ArchiveIterator* ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "item");
        while (ChildIterator) {
            UInt64 ItemID = 0, ItemOptions = 0;
            Int32 Duration = 0, OptionPool = 0, Rate = 0;
            if (!ParseAttributeUInt64(Archive, ChildIterator->Index, "item_id", &ItemID)) goto error;
            if (!ParseAttributeUInt64(Archive, ChildIterator->Index, "item_option", &ItemOptions)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "duration", &Duration)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "option_pool", &OptionPool)) goto error;
            if (!ParseAttributeInt32(Archive, ChildIterator->Index, "rate", &Rate)) goto error;
            if (!ItemLottoAddItem(ITEM_LOTTO_EVENT_POOL_BASE + PoolID, ItemID, ItemOptions, Duration, OptionPool, Rate)) goto error;
            ItemTotal += 1;
            ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
        }
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    LogMessageFormat(LOG_LEVEL_INFO, "Event lottery data loaded: %d items", ItemTotal);
    ArchiveUnload(Archive);
    return true;

error:
    LogMessageFormat(LOG_LEVEL_ERROR, "Event lottery data invalid: %s", FilePath);
    ArchiveUnload(Archive);
    return false;
}

static Bool ServerLoadWorldMapTiles(RTWorldRef World, CString RuntimeDirectory, CString MapFileName) {
    if (!MapFileName || !MapFileName[0] || strchr(MapFileName, '/') || strchr(MapFileName, '\\') || strstr(MapFileName, "..")) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Invalid map file name for world %d", World->WorldIndex);
        return false;
    }
    Char MapFilePath[MAX_PATH];
    PathCombine(RuntimeDirectory, "Map", MapFilePath);
    PathCombine(MapFilePath, MapFileName, MapFilePath);

    FileRef MapFile = FileOpen(MapFilePath);
    if (!MapFile) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Map file not found for world %d: %s", World->WorldIndex, MapFilePath);
        return false;
    }

    UInt8* MapData = NULL;
    Int32 MapDataLength = 0;
    if (!FileRead(MapFile, &MapData, &MapDataLength)) {
        FileClose(MapFile);
        return false;
    }
    FileClose(MapFile);

    UInt64 MapDataOffset = 0;
#define MAP_DATA_REQUIRE(__LENGTH__) \
    do { \
        if ((UInt64)(__LENGTH__) > (UInt64)MapDataLength || \
            MapDataOffset > (UInt64)MapDataLength - (UInt64)(__LENGTH__)) { \
            LogMessageFormat(LOG_LEVEL_ERROR, "Unexpected map file layout (%d bytes): %s", MapDataLength, MapFileName); \
            goto error; \
        } \
    } while (0)

    MAP_DATA_REQUIRE(136);
    UInt32 MapFileMagic = *((UInt32*)&MapData[MapDataOffset]);
    if (MapFileMagic < 1005 || MapFileMagic > 1007) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Unsupported map file version %u: %s", MapFileMagic, MapFileName);
        goto error;
    }

    MapDataOffset += 132;
    if (MapFileMagic == 1006 || MapFileMagic == 1007) MapDataOffset += 4;

    MAP_DATA_REQUIRE(4);
    UInt32 EffectCount = *((UInt32*)&MapData[MapDataOffset]);
    MapDataOffset += 4;
    for (UInt32 Index = 0; Index < EffectCount; Index++) {
        MAP_DATA_REQUIRE(18);
        UInt16 TextLength = *((UInt16*)&MapData[MapDataOffset]);
        MapDataOffset += 18;
        MAP_DATA_REQUIRE(TextLength);
        MapDataOffset += TextLength;
    }

    MAP_DATA_REQUIRE(4);
    UInt32 TextureCount = *((UInt32*)&MapData[MapDataOffset]);
    MapDataOffset += 4;
    for (UInt32 Index = 0; Index < TextureCount; Index++) {
        MAP_DATA_REQUIRE(4);
        UInt32 Size = *((UInt32*)&MapData[MapDataOffset]);
        MapDataOffset += 4;
        MAP_DATA_REQUIRE(Size);
        MapDataOffset += Size;
    }

    MapDataOffset += 12 + (UInt64)257 * 257 * sizeof(UInt32);
    UInt64 TileBytes = (UInt64)RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE * sizeof(UInt32);
    MAP_DATA_REQUIRE(TileBytes);
    if (World->WorldIndex == 30 && strcmp(MapFileName, "world_30.mcl") == 0) {
        // World 30 (Warp Center) uses terrain_mesh="128:224,224:0".
        // Chunk 1 is modeled at (0..31, 224..255) and mapped to (128..159, 224..255).
        // Chunk 2 is modeled at (224..255, 128..159) and mapped to (224..255, 0..31).
        for (Int32 Y = 0; Y < RUNTIME_WORLD_SIZE; Y++) {
            for (Int32 X = 0; X < RUNTIME_WORLD_SIZE; X++) {
                World->Tiles[X + Y * RUNTIME_WORLD_SIZE] = RUNTIME_WORLD_TILE_WALL;
            }
        }
        for (Int32 CY = 0; CY < 32; CY++) {
            for (Int32 CX = 0; CX < 32; CX++) {
                Int32 SrcX = CX;
                Int32 SrcY = 224 + CY;
                Int32 DstX = 128 + CX;
                Int32 DstY = 224 + CY;
                UInt64 Source = MapDataOffset + (SrcX + SrcY * RUNTIME_WORLD_SIZE) * sizeof(UInt32);
                memcpy(&World->Tiles[DstX + DstY * RUNTIME_WORLD_SIZE], &MapData[Source], sizeof(UInt32));
            }
        }
        for (Int32 CY = 0; CY < 32; CY++) {
            for (Int32 CX = 0; CX < 32; CX++) {
                Int32 SrcX = 224 + CX;
                Int32 SrcY = 128 + CY;
                Int32 DstX = 224 + CX;
                Int32 DstY = CY;
                UInt64 Source = MapDataOffset + (SrcX + SrcY * RUNTIME_WORLD_SIZE) * sizeof(UInt32);
                memcpy(&World->Tiles[DstX + DstY * RUNTIME_WORLD_SIZE], &MapData[Source], sizeof(UInt32));
            }
        }
    } else {
        // MCL attributes are stored as Attribute[X][Z]. Runtime tiles use X-contiguous rows.
        for (Int32 Y = 0; Y < RUNTIME_WORLD_SIZE; Y++) {
            for (Int32 X = 0; X < RUNTIME_WORLD_SIZE; X++) {
                UInt64 Source = MapDataOffset + (Y + X * RUNTIME_WORLD_SIZE) * sizeof(UInt32);
                memcpy(&World->Tiles[X + Y * RUNTIME_WORLD_SIZE], &MapData[Source], sizeof(UInt32));
            }
        }
    }
    memcpy(World->TownTiles, World->Tiles, (size_t)TileBytes);
#undef MAP_DATA_REQUIRE
    free(MapData);
    return true;

error:
#undef MAP_DATA_REQUIRE
    free(MapData);
    return false;
}

static Void LoadClientWorldNpcs(RTRuntimeRef Runtime, CString Directory, Int32 WorldID) {
    Char Name[64], Path[MAX_PATH];
    snprintf(Name, sizeof(Name), "World/world%d.enc", WorldID);
    PathCombine(Directory, Name, Path);
    if (!FileExists(Path)) return;

    Archive Map;
    if (!ArchiveLoadFromFileEncrypted(&Map, Path, true)) {
        ArchiveUnload(&Map);
        return;
    }

    Int32 Parent = ArchiveNodeGetChildByPath(&Map, -1, "World.cabal_world");
    if (Parent >= 0) {
        for (ArchiveIterator* World = ArchiveQueryNodeIteratorFirst(&Map, Parent, "world");
            World; World = ArchiveQueryNodeIteratorNext(&Map, World)) {
            Int32 ClientWorld = 0;
            if (!ParseAttributeInt32(&Map, World->Index, "id", &ClientWorld) || ClientWorld != WorldID) continue;
            for (ArchiveIterator* Row = ArchiveQueryNodeIteratorFirst(&Map, World->Index, "world_npc");
                Row; Row = ArchiveQueryNodeIteratorNext(&Map, Row)) {
                Int32 NpcID = 0, X = 0, Y = 0;
                if (!ParseAttributeInt32(&Map, Row->Index, "id", &NpcID) ||
                    !ParseAttributeInt32(&Map, Row->Index, "x", &X) ||
                    !ParseAttributeInt32(&Map, Row->Index, "y", &Y)) continue;

                RTNpcRef Existing = RTRuntimeGetNpcByWorldNpcID(Runtime, WorldID, NpcID);
                if (Existing) {
                    Existing->X = X;
                    Existing->Y = Y;
                    continue;
                }
                if (Runtime->NpcCount >= RUNTIME_MEMORY_MAX_NPC_COUNT) break;
                RTNpcRef Npc = &Runtime->Npcs[Runtime->NpcCount];
                Npc->WorldID = WorldID;
                Npc->ID = NpcID;
                Npc->X = X;
                Npc->Y = Y;
                Runtime->NpcCount += 1;
            }
        }
    }
    ArchiveUnload(&Map);
}

static Void LoadWorldMissionImmunityFromNode(RTWorldRef World, Archive* Archive, Int32 NodeIndex) {
    World->ImmuneLinkCount = 0;
    for (ArchiveIterator* MissionIterator = ArchiveQueryNodeIteratorFirst(Archive, NodeIndex, "mission");
        MissionIterator; MissionIterator = ArchiveQueryNodeIteratorNext(Archive, MissionIterator)) {
        for (ArchiveIterator* ImmuneIterator = ArchiveQueryNodeIteratorFirst(Archive, MissionIterator->Index, "mission_immune");
            ImmuneIterator && World->ImmuneLinkCount < RUNTIME_WORLD_MAX_IMMUNE_LINK_COUNT;
            ImmuneIterator = ArchiveQueryNodeIteratorNext(Archive, ImmuneIterator)) {
            Int32 Guard = 0, Target = 0;
            if (!ParseAttributeInt32(Archive, ImmuneIterator->Index, "id", &Guard) ||
                !ParseAttributeInt32(Archive, ImmuneIterator->Index, "target", &Target)) continue;
            World->ImmuneLinks[World->ImmuneLinkCount].GuardIndex = Guard;
            World->ImmuneLinks[World->ImmuneLinkCount].TargetIndex = Target;
            World->ImmuneLinkCount += 1;
        }
    }
    if (World->ImmuneLinkCount > 0) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "World mission immunity: world=%d links=%d", World->WorldIndex, World->ImmuneLinkCount);
    }
}

static Void LoadClientWorldMissionImmunity(RTWorldRef World, CString Directory) {
    Char Name[64], Path[MAX_PATH];
    snprintf(Name, sizeof(Name), "World/world%d.enc", World->WorldIndex);
    PathCombine(Directory, Name, Path);
    if (!FileExists(Path)) return;

    Archive Map;
    if (!ArchiveLoadFromFileEncrypted(&Map, Path, true)) {
        ArchiveUnload(&Map);
        return;
    }

    Int32 Parent = ArchiveNodeGetChildByPath(&Map, -1, "World.cabal_world");
    if (Parent >= 0) {
        for (ArchiveIterator* WorldIterator = ArchiveQueryNodeIteratorFirst(&Map, Parent, "world");
            WorldIterator; WorldIterator = ArchiveQueryNodeIteratorNext(&Map, WorldIterator)) {
            Int32 ClientWorld = 0;
            if (!ParseAttributeInt32(&Map, WorldIterator->Index, "id", &ClientWorld) ||
                ClientWorld != World->WorldIndex) continue;
            LoadWorldMissionImmunityFromNode(World, &Map, WorldIterator->Index);
            break;
        }
    }
    ArchiveUnload(&Map);
}

Bool ServerLoadWorldData(
    ServerContextRef Server,
    CString RuntimeDirectory,
    CString ServerDirectory,
    Bool LoadShops
) {
    Archive ClientWorld = { 0 };
    Bool HasClientWorld = false;
    Archive* Archive = &Server->RuntimeData->Main;
    RTRuntimeRef Runtime = Server->Runtime;

    Int32 ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "cabal.map");
    if (ParentIndex < 0) goto error;

    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "map_index");
    while (Iterator) {
        RTWorldIndex WorldIndex = RTRuntimeCreateWorld(Runtime);
        RTWorldRef World = &Runtime->Worlds[WorldIndex];

        if (!ParseAttributeInt32(Archive, Iterator->Index, "world_id", &World->WorldIndex)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "dead_warp", &World->DeadWarpIndex)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "return_warp", &World->ReturnWarpIndex)) goto error;

        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    // Register EP42 field/corridor worlds (177..180, type=0) absent from legacy cabal.map;
    // EP42 dungeon worlds (166..176, 181, type=2) are registered by ServerLoadDungeonWorldTemplates.
    for (Int32 Ep42WorldID = 177; Ep42WorldID <= 180; Ep42WorldID++) {
        if (RTRuntimeGetWorldByID(Runtime, Ep42WorldID)) continue;
        if (Runtime->WorldCount >= RUNTIME_MEMORY_MAX_WORLD_COUNT) break;

        Char ClientWorldName[64], ClientWorldPath[MAX_PATH];
        snprintf(ClientWorldName, sizeof(ClientWorldName), "World/world%d.enc", Ep42WorldID);
        PathCombine(RuntimeDirectory, ClientWorldName, ClientWorldPath);
        if (!FileExists(ClientWorldPath)) continue;

        RTWorldIndex WorldIndex = RTRuntimeCreateWorld(Runtime);
        RTWorldRef World = &Runtime->Worlds[WorldIndex];
        World->WorldIndex = Ep42WorldID;
        // Warp 876 returns from Turner Corridor (177) to Bloody Ice (179,61); others fall back to Bloody Ice town (10).
        Int32 FallbackWarp = (Ep42WorldID == 177) ? 876 : 10;
        World->DeadWarpIndex = FallbackWarp;
        World->ReturnWarpIndex = FallbackWarp;
    }

    /* TODO: Parse Quest Dungeon Data
    */

    Int32 HasMapCode = 0;
    Int32 GpsOrder = 0;
    Int32 WarAllowed = 0;
    Int32 WarControl = 0;
    Char MapFileName[MAX_PATH];

    for (Int32 Index = 0; Index < Runtime->WorldCount; Index++) {
        RTWorldRef World = &Runtime->Worlds[Index];

        Archive = &Server->RuntimeData->Main;
        Int32 NodeIndex = ArchiveQueryNodeWithAttribute(
            Archive,
            -1,
            "cabal.cabal_world.world",
            "id",
            Int32ToStringNoAlloc(World->WorldIndex)
        );

        if (NodeIndex < 0) {
            Char ClientWorldName[64], ClientWorldPath[MAX_PATH];
            snprintf(ClientWorldName, sizeof(ClientWorldName), "World/world%d.enc", World->WorldIndex);
            PathCombine(RuntimeDirectory, ClientWorldName, ClientWorldPath);
            if (FileExists(ClientWorldPath)) {
                if (!ArchiveLoadFromFileEncrypted(&ClientWorld, ClientWorldPath, true)) {
                    ArchiveUnload(&ClientWorld);
                    goto error;
                }
                HasClientWorld = true;
                Archive = &ClientWorld;
                NodeIndex = ArchiveQueryNodeWithAttribute(
                    Archive,
                    -1,
                    "World.cabal_world.world",
                    "id",
                    Int32ToStringNoAlloc(World->WorldIndex)
                );
            }
        }

        if (NodeIndex < 0) {
            LogMessageFormat(LOG_LEVEL_ERROR, "World %d has no cabal.cabal_world.world entry", World->WorldIndex);
            goto error;
        }

        if (!ParseAttributeUInt32(Archive, NodeIndex, "type", &World->Type)) goto error;
        if (World->WorldIndex == 30) {
            World->Type = RUNTIME_WORLD_TYPE_GLOBAL;
        }
        if (!ParseAttributeString(Archive, NodeIndex, "map_file", MapFileName, MAX_PATH)) goto error;
        if (!ParseAttributeInt32(Archive, NodeIndex, "m_code", &HasMapCode)) goto error;
        if (!ParseAttributeInt32(Archive, NodeIndex, "gpsorder", &World->MapCodeIndex)) goto error;
        if (!ParseAttributeInt32(Archive, NodeIndex, "allowedwar", &WarAllowed)) goto error;
        if (!ParseAttributeInt32(Archive, NodeIndex, "warcontrol", &WarControl)) goto error;

        if (HasMapCode) World->Flags |= RUNTIME_WORLD_FLAGS_HAS_MAPCODE;
        if (WarAllowed) World->Flags |= RUNTIME_WORLD_FLAGS_WAR_ALLOWED;
        if (WarControl) World->Flags |= RUNTIME_WORLD_FLAGS_WAR_CONTROL;

        if (strlen(MapFileName) > 0) {
            LogMessageFormat(LOG_LEVEL_INFO, "Loading map file: %s", MapFileName);
            if (!ServerLoadWorldMapTiles(World, RuntimeDirectory, MapFileName)) goto error;
        }

        if (!HasClientWorld) {
            ArchiveIterator* ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, NodeIndex, "world_npc");
            while (ChildIterator) {
                assert(Runtime->NpcCount < RUNTIME_MEMORY_MAX_NPC_COUNT);

                RTNpcRef Npc = &Runtime->Npcs[Runtime->NpcCount];

                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "id", &Npc->ID)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "x", &Npc->X)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "y", &Npc->Y)) goto error;

                Npc->WorldID = World->WorldIndex;

                Runtime->NpcCount += 1;
                ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
            }
        }
        LoadClientWorldNpcs(Runtime, RuntimeDirectory, World->WorldIndex);
        LoadWorldMissionImmunityFromNode(World, Archive, NodeIndex);

        if (LoadShops) {
            ArchiveIterator* ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, NodeIndex, "shop");
            while (ChildIterator) {
                Int32 NpcID = 0;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "id", &NpcID)) goto error;

                RTShopDataRef ShopData = RTRuntimeGetShopByWorldNpcID(Runtime, World->WorldIndex, NpcID);
                Bool IsNewShop = false;
                if (ShopData) {
                    if (ShopData->ItemCount > 0) {
                        ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
                        continue;
                    }
                } else {
                    if (Runtime->ShopDataCount >= 10) {
                        ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
                        continue;
                    }
                    assert(Runtime->ShopDataCount < RUNTIME_MEMORY_MAX_SHOP_DATA_COUNT);
                    ShopData = &Runtime->ShopData[Runtime->ShopDataCount];
                    ShopData->Index = Runtime->ShopDataCount;
                    ShopData->WorldID = World->WorldIndex;
                    ShopData->NpcID = NpcID;
                    IsNewShop = true;
                }

                ArchiveIterator* ItemIterator = ArchiveQueryNodeIteratorFirst(Archive, ChildIterator->Index, "item");
                while (ItemIterator) {
                    assert(ShopData->ItemCount < RUNTIME_SHOP_MAX_ITEM_COUNT);

                    RTShopItemDataRef ItemData = &ShopData->Items[ShopData->ItemCount];

                    if (!ParseAttributeInt32(Archive, ItemIterator->Index, "slot_id", &ItemData->SlotID)) goto error;
                    if (!ParseAttributeInt32(Archive, ItemIterator->Index, "item_id", &ItemData->ItemID)) goto error;
                    if (!ParseAttributeInt32(Archive, ItemIterator->Index, "option", &ItemData->ItemOption)) goto error;
                    if (!ParseAttributeInt32(Archive, ItemIterator->Index, "reputation_class", &ItemData->MinHonorRank)) goto error;
                    ItemData->MaxHonorRank = 30;
                    if (!ParseAttributeInt32(Archive, ItemIterator->Index, "duration_id", &ItemData->DurationID)) goto error;
                    if (!ParseAttributeInt32(Archive, ItemIterator->Index, "price", &ItemData->Price)) goto error;
                    if (!ParseAttributeInt32(Archive, ItemIterator->Index, "onlypremium", &ItemData->OnlyPremium)) goto error;
                    if (!ParseAttributeInt32(Archive, ItemIterator->Index, "wexpprice", &ItemData->WexpPrice)) goto error;
                    // Preco em Pontos de PC (so a Peticia de Porto Lux usa); antes era ignorado e a loja mostrava 0 PC
                    if (!ParseAttributeInt32(Archive, ItemIterator->Index, "dp", &ItemData->DpPrice)) ItemData->DpPrice = 0;

                    ShopData->ItemCount += 1;
                    ItemIterator = ArchiveQueryNodeIteratorNext(Archive, ItemIterator);
                }

                if (IsNewShop) {
                    Runtime->ShopDataCount += 1;
                }
                ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
            }
        }

        // Load Trainer Data
        {
            ArchiveIterator* ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, NodeIndex, "trainer");
            while (ChildIterator) {
                assert(Runtime->TrainerDataCount < RUNTIME_MEMORY_MAX_TRAINER_DATA_COUNT);

                RTTrainerDataRef TrainerData = &Runtime->TrainerData[Runtime->TrainerDataCount];
                TrainerData->Index = Runtime->TrainerDataCount;
                TrainerData->WorldID = World->WorldIndex;

                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "id", &TrainerData->NpcID)) goto error;

                for (Int32 Index = 0; Index < Runtime->TrainerDataCount; Index++) {
                    if (Runtime->TrainerData[Index].NpcID == TrainerData->NpcID) {
                        continue;
                    }
                }

                ArchiveIterator* SkillIterator = ArchiveQueryNodeIteratorFirst(Archive, ChildIterator->Index, "skill");
                while (SkillIterator) {
                    assert(TrainerData->SkillCount < RUNTIME_TRAINER_MAX_SKILL_COUNT);

                    RTTrainerSkillDataRef SkillData = &TrainerData->Skills[TrainerData->SkillCount];

                    if (!ParseAttributeInt32(Archive, SkillIterator->Index, "id", &SkillData->ID)) goto error;
                    if (!ParseAttributeInt32(Archive, SkillIterator->Index, "slot_id", &SkillData->SlotID)) goto error;
                    if (!ParseAttributeInt32(Archive, SkillIterator->Index, "level", &SkillData->Level)) goto error;
                    if (!ParseAttributeInt32(Archive, SkillIterator->Index, "skill_book", &SkillData->SkillBookID)) goto error;
                    
                    TrainerData->SkillCount += 1;
                    SkillIterator = ArchiveQueryNodeIteratorNext(Archive, SkillIterator);
                }

                Runtime->TrainerDataCount += 1;
                ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
            }
        }
        if (HasClientWorld) {
            ArchiveUnload(&ClientWorld);
            HasClientWorld = false;
            Archive = &Server->RuntimeData->Main;
        }

        Char MobFilePath[MAX_PATH];
        Char MobFileName[MAX_PATH];
        sprintf(MobFileName, "world%d-mmap.xml", World->WorldIndex);
        PathCombine(ServerDirectory, MobFileName, MobFilePath);
        if (ServerDataArchiveExists(MobFilePath)) {
            Archive = &Server->RuntimeData->Temporary;
            if (!ServerDataLoadArchive(Archive, MobFilePath, false)) goto error;

            Int32 MobParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "world");
            if (MobParentIndex < 0) goto error;

            ArchiveIterator* ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, MobParentIndex, "spawn");
            while (ChildIterator) {
                assert(World->MobTable.Count < RUNTIME_MEMORY_MAX_MOB_COUNT);

                RTMobRef Mob = RTMobTableAppend(&World->MobTable);
                Mob->ID.EntityIndex = World->MobTable.Count;
                Mob->ID.WorldIndex = World->WorldIndex;
                Mob->ID.EntityType = RUNTIME_ENTITY_TYPE_MOB;

                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "SpeciesIdx", &Mob->Spawn.MobSpeciesID)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "PosX", &Mob->Spawn.AreaX)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "PosY", &Mob->Spawn.AreaY)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "Width", &Mob->Spawn.AreaWidth)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "Height", &Mob->Spawn.AreaHeight)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "SpwnInterval", &Mob->Spawn.SpawnInterval)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "SpawnDefault", &Mob->Spawn.SpawnDefault)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "MissionGate", &Mob->Spawn.MissionGate)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "PerfectDrop", &Mob->Spawn.PerfectDrop)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "Type", &Mob->Spawn.Type)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "Min", &Mob->Spawn.Min)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "Max", &Mob->Spawn.Max)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "Authority", &Mob->Spawn.Authority)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "Server_Mob", &Mob->Spawn.ServerMobID)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "Loot_Delay", &Mob->Spawn.LootDelay)) goto error;

                Mob->Data = &Runtime->MobData[Mob->Spawn.MobSpeciesID];
                Mob->IsInfiniteSpawn = true;
                Mob->IsPermanentDeath = false;
                Mob->RemainingSpawnCount = 0;


                ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
            }

            ArchiveUnload(Archive);

            Archive = &Server->RuntimeData->Main;
        }

        /* Drops of items missing from the EP42 item*.enc (or with no rate) would send unknown items to the client. */
        Int32 DropSkippedCount = 0;
        Char DropWorldFilePath[MAX_PATH];
        Char DropWorldFileName[MAX_PATH];
        Float32 DropWorldRates[RUNTIME_MEMORY_MAX_WORLD_DROP_ITEM_COUNT] = { 0 };
        Float32 DropWorldMinRate = 100;

        sprintf(DropWorldFileName, "world%d-terrain-world.xml", World->WorldIndex);
        PathCombine(ServerDirectory, DropWorldFileName, DropWorldFilePath);
        if (ServerDataArchiveExists(DropWorldFilePath)) {
            Archive = &Server->RuntimeData->Temporary;
            if (!ServerDataLoadArchive(Archive, DropWorldFilePath, false)) goto error;

            Int32 ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "drops");
            if (ParentIndex < 0) goto error;

            ArchiveIterator* ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "item");
            while (ChildIterator) {
                assert(World->DropTable.WorldItemCount < RUNTIME_MEMORY_MAX_WORLD_DROP_ITEM_COUNT);

                RTWorldDropItemRef DropItem = &World->DropTable.WorldItems[World->DropTable.WorldItemCount];

                if (!ParseAttributeUInt32(Archive, ChildIterator->Index, "ItemKind", &DropItem->Item.ItemID.ID)) goto error;
                if (!ParseAttributeUInt64(Archive, ChildIterator->Index, "ItemOpt", &DropItem->Item.ItemOptions)) goto error;
                if (!ParseAttributeFloat32(Archive, ChildIterator->Index, "DropRate", &DropWorldRates[World->DropTable.WorldItemCount])) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "MinLv", &DropItem->MinMobLevel)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "MaxLv", &DropItem->MaxMobLevel)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "OptPoolIdx", &DropItem->Item.OptionPoolIndex)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "DurationIdx", &DropItem->Item.DurationIndex)) goto error;

                if (!RTRuntimeGetItemDataByIndex(Runtime, DropItem->Item.ItemID.ID & RUNTIME_ITEM_MASK_INDEX) || DropWorldRates[World->DropTable.WorldItemCount] <= 0) {
                    DropSkippedCount += 1;
                    ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
                    continue;
                }
                DropWorldMinRate = MIN(DropWorldMinRate, DropWorldRates[World->DropTable.WorldItemCount]);
                World->DropTable.WorldItemCount += 1;
                ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
            }

            ArchiveUnload(Archive);

            Archive = &Server->RuntimeData->Main;
        }

        for (Int32 Index = 0; Index < World->DropTable.WorldItemCount; Index++) {
            World->DropTable.WorldItems[Index].Item.DropRate = (Int64)(1000.0f * DropWorldRates[Index] / DropWorldMinRate);
            World->DropTable.WorldItems[Index].Item.AbsoluteRate = (Int32)(DropWorldRates[Index] * 10000.0f);
            assert(World->DropTable.WorldItems[Index].Item.DropRate > 0);
        }

        Char DropMobFilePath[MAX_PATH];
        Char DropMobFileName[MAX_PATH]; 
        Float32 DropMobRates[RUNTIME_MEMORY_MAX_MOB_DROP_ITEM_COUNT] = { 0 };
        Float32 DropMobMinRate = 100;

        sprintf(DropMobFileName, "world%d-terrain-mob.xml", World->WorldIndex);
        PathCombine(ServerDirectory, DropMobFileName, DropMobFilePath);
        if (ServerDataArchiveExists(DropMobFilePath)) {
            Archive = &Server->RuntimeData->Temporary;
            if (!ServerDataLoadArchive(Archive, DropMobFilePath, false)) goto error;

            Int32 ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "drops");
            if (ParentIndex < 0) goto error;

            ArchiveIterator* ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "item");
            while (ChildIterator) {
                assert(World->DropTable.MobItemCount < RUNTIME_MEMORY_MAX_MOB_DROP_ITEM_COUNT);

                RTMobDropItemRef DropItem = &World->DropTable.MobItems[World->DropTable.MobItemCount];

                if (!ParseAttributeUInt32(Archive, ChildIterator->Index, "SpeciesIdx", &DropItem->MobSpeciesID)) goto error;
                if (!ParseAttributeUInt32(Archive, ChildIterator->Index, "ItemKind", &DropItem->Item.ItemID.ID)) goto error;
                if (!ParseAttributeUInt64(Archive, ChildIterator->Index, "ItemOpt", &DropItem->Item.ItemOptions)) goto error;
                if (!ParseAttributeFloat32(Archive, ChildIterator->Index, "DropRate", &DropMobRates[World->DropTable.MobItemCount])) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "OptPoolIdx", &DropItem->Item.OptionPoolIndex)) goto error;
                if (!ParseAttributeInt32(Archive, ChildIterator->Index, "DurationIdx", &DropItem->Item.DurationIndex)) goto error;

                if (!RTRuntimeGetItemDataByIndex(Runtime, DropItem->Item.ItemID.ID & RUNTIME_ITEM_MASK_INDEX) || DropMobRates[World->DropTable.MobItemCount] <= 0) {
                    DropSkippedCount += 1;
                    ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
                    continue;
                }
                DropMobMinRate = MIN(DropMobMinRate, DropMobRates[World->DropTable.MobItemCount]);
                World->DropTable.MobItemCount += 1;
                ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
            }

            ArchiveUnload(Archive);

            Archive = &Server->RuntimeData->Main;
        }

        for (Int32 Index = 0; Index < World->DropTable.MobItemCount; Index++) {
            World->DropTable.MobItems[Index].Item.DropRate = (Int32)(1000.0f * DropMobRates[Index] / DropMobMinRate);
            World->DropTable.MobItems[Index].Item.AbsoluteRate = (Int32)(DropMobRates[Index] * 10000.0f);
            assert(World->DropTable.MobItems[Index].Item.DropRate);
        }

        Char DropQuestFilePath[MAX_PATH];
        Char DropQuestFileName[MAX_PATH];
        Float32 DropQuestRates[RUNTIME_MEMORY_MAX_QUEST_DROP_ITEM_COUNT] = { 0 };
        Float32 DropQuestMinRate = 100;

        sprintf(DropQuestFileName, "world%d-terrain-quest.xml", World->WorldIndex);
        PathCombine(ServerDirectory, DropQuestFileName, DropQuestFilePath);
        if (ServerDataArchiveExists(DropQuestFilePath)) {
            Archive = &Server->RuntimeData->Temporary;
            if (!ServerDataLoadArchive(Archive, DropQuestFilePath, false)) goto error;

            Int32 ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "drops");
            if (ParentIndex < 0) goto error;

            ArchiveIterator* ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "item");
            while (ChildIterator) {
                assert(World->DropTable.QuestItemCount < RUNTIME_MEMORY_MAX_QUEST_DROP_ITEM_COUNT);

                RTQuestDropItemRef DropItem = &World->DropTable.QuestItems[World->DropTable.QuestItemCount];

                if (!ParseAttributeUInt32(Archive, ChildIterator->Index, "SpeciesIdx", &DropItem->MobSpeciesID)) goto error;
                if (!ParseAttributeUInt32(Archive, ChildIterator->Index, "ItemKind", &DropItem->Item.ItemID.ID)) goto error;
                if (!ParseAttributeUInt64(Archive, ChildIterator->Index, "ItemOpt", &DropItem->Item.ItemOptions)) goto error;
                if (!ParseAttributeFloat32(Archive, ChildIterator->Index, "DropRate", &DropQuestRates[World->DropTable.QuestItemCount])) goto error;

                if (!RTRuntimeGetItemDataByIndex(Runtime, DropItem->Item.ItemID.ID & RUNTIME_ITEM_MASK_INDEX) || DropQuestRates[World->DropTable.QuestItemCount] <= 0) {
                    DropSkippedCount += 1;
                    ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
                    continue;
                }
                DropQuestMinRate = MIN(DropQuestMinRate, DropQuestRates[World->DropTable.QuestItemCount]);
                World->DropTable.QuestItemCount += 1;
                ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator);
            }

            ArchiveUnload(Archive);

            Archive = &Server->RuntimeData->Main;
        }

        for (Int32 Index = 0; Index < World->DropTable.QuestItemCount; Index++) {
            World->DropTable.QuestItems[Index].Item.DropRate = (Int32)(1000.0f * DropQuestRates[Index] / DropQuestMinRate);
            assert(World->DropTable.QuestItems[Index].Item.DropRate > 0);
        }
        if (DropSkippedCount > 0) {
            LogMessageFormat(LOG_LEVEL_CONNECTION, "World drops skipped: world=%d count=%d reason=unknown_item_or_zero_rate",
                World->WorldIndex, DropSkippedCount);
        }
    }

    return true;

error:
    if (HasClientWorld) ArchiveUnload(&ClientWorld);
    return false;
}


Bool ServerLoadSkillData(
    ServerContextRef Server,
    CString RuntimeDirectory,
    CString ServerDirectory
) {
    RTRuntimeRef Runtime = Server->Runtime;
    Archive* Archive = &Server->RuntimeData->Skill;
    Int32 ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "cabal_skill.new_skill_list");
    if (ParentIndex < 0) goto error;

    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "skill_main");
    while (Iterator) {
        assert(Runtime->CharacterSkillDataCount < RUNTIME_MEMORY_MAX_CHARACTER_SKILL_DATA_COUNT);
        RTCharacterSkillDataRef SkillData = &Runtime->CharacterSkillData[Runtime->CharacterSkillDataCount];
        memset(SkillData, 0, sizeof(struct _RTCharacterSkillData));

        if (!ParseAttributeInt32(Archive, Iterator->Index, "id", &SkillData->SkillID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "type", &SkillData->SkillType)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "group", &SkillData->SkillGroup)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "multi", &SkillData->Multi)) goto error;

        ArchiveIterator* AttributeIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "attribute");
        if (AttributeIterator) {
            if (!ParseAttributeInt32(Archive, AttributeIterator->Index, "target", &SkillData->Target)) goto error;
            if (!ParseAttributeInt32(Archive, AttributeIterator->Index, "max_target", &SkillData->MaxTarget)) goto error;
            if (!ParseAttributeInt32(Archive, AttributeIterator->Index, "reach", &SkillData->Reach)) goto error;
            if (!ParseAttributeInt32(Archive, AttributeIterator->Index, "mreach", &SkillData->MReach)) goto error;
            if (!ParseAttributeInt32(Archive, AttributeIterator->Index, "range", &SkillData->Range)) goto error;
            if (!ParseAttributeInt32(Archive, AttributeIterator->Index, "range_type", &SkillData->RangeType)) goto error;

            ArchiveIterator* CodeIterator = ArchiveQueryNodeIteratorFirst(Archive, AttributeIterator->Index, "attribute");
            if (CodeIterator) {
                if (!ParseAttributeInt32(Archive, CodeIterator->Index, "grip_calc", &SkillData->GripCalc)) goto error;
                if (!ParseAttributeInt32(Archive, CodeIterator->Index, "anicode", &SkillData->AniCode)) goto error;
                if (!ParseAttributeInt32(Archive, CodeIterator->Index, "fxcode_on", &SkillData->FxCodeOn)) goto error;
                if (!ParseAttributeInt32(Archive, CodeIterator->Index, "fxcode_keep", &SkillData->FxCodeKeep)) goto error;
            }

            ArchiveIterator* FrameIterator = ArchiveQueryNodeIteratorFirst(Archive, AttributeIterator->Index, "frame");
            if (FrameIterator) {
                if (!ParseAttributeInt32(Archive, FrameIterator->Index, "term", &SkillData->FrameTerm)) goto error;
                if (!ParseAttributeInt32(Archive, FrameIterator->Index, "blendlimit", &SkillData->BlendLimit)) goto error;
                if (!ParseAttributeInt32(Archive, FrameIterator->Index, "hit_frame", &SkillData->HitFrame)) goto error;
                if (!ParseAttributeInt32(Archive, FrameIterator->Index, "firing_frame", &SkillData->FiringFrame)) goto error;
                if (!ParseAttributeInt32(Archive, FrameIterator->Index, "ani_f", &SkillData->AniFrame)) goto error;
            }

            ArchiveIterator* EffectIterator = ArchiveQueryNodeIteratorFirst(Archive, AttributeIterator->Index, "effect");
            if (EffectIterator) {
                if (!ParseAttributeInt32(Archive, EffectIterator->Index, "visual_type", &SkillData->VisualType)) goto error;
                ParseAttributeInt32(Archive, EffectIterator->Index, "movemethod", &SkillData->MoveMethod);
            }

            ArchiveIterator* ConditionIterator = ArchiveQueryNodeIteratorFirst(Archive, AttributeIterator->Index, "condition");
            if (ConditionIterator) {
                if (!ParseAttributeInt32(Archive, ConditionIterator->Index, "twohand", &SkillData->ConditionTwoHand)) goto error;
                if (!ParseAttributeInt32(Archive, ConditionIterator->Index, "dual", &SkillData->ConditionDual)) goto error;
                if (!ParseAttributeInt32(Archive, ConditionIterator->Index, "onehand", &SkillData->ConditionOneHand)) goto error;
                if (!ParseAttributeInt32(Archive, ConditionIterator->Index, "bracer", &SkillData->ConditionBracer)) goto error;
                if (!ParseAttributeInt32(Archive, ConditionIterator->Index, "onechakram", &SkillData->ConditionOneChakram)) goto error;
                if (!ParseAttributeInt32(Archive, ConditionIterator->Index, "twochakram", &SkillData->ConditionTwoChakram)) goto error;
                if (!ParseAttributeInt32(Archive, ConditionIterator->Index, "exclusive", &SkillData->ConditionExclusive)) goto error;
            }
        }

        ArchiveIterator* ParamIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "skill_param");
        if (ParamIterator) {
            if (!ParseAttributeInt32(Archive, ParamIterator->Index, "exp1", &SkillData->SkillExp1)) goto error;
            if (!ParseAttributeInt32(Archive, ParamIterator->Index, "exp2", &SkillData->SkillExp2)) goto error;

            ArchiveIterator* PowerIterator = ArchiveQueryNodeIteratorFirst(Archive, ParamIterator->Index, "power");
            if (PowerIterator) {
                if (!ParseAttributeInt32Array(Archive, PowerIterator->Index, "samp", SkillData->SAmp, 2, ',')) goto error;
                if (!ParseAttributeInt32Array(Archive, PowerIterator->Index, "atk", SkillData->Atk, 3, ',')) goto error;
                if (!ParseAttributeInt32Array(Archive, PowerIterator->Index, "shit", SkillData->SHit, 2, ',')) goto error;
                if (!ParseAttributeInt32Array(Archive, PowerIterator->Index, "spenet", SkillData->SPenet, 2, ',')) goto error;
                if (!ParseAttributeInt32Array(Archive, PowerIterator->Index, "critdmg", SkillData->CritDmg, 2, ',')) goto error;
                ParseAttributeInt32(Archive, PowerIterator->Index, "damagetype", &SkillData->DamageType);
            }

            ArchiveIterator* CostIterator = ArchiveQueryNodeIteratorFirst(Archive, ParamIterator->Index, "cost");
            if (CostIterator) {
                if (!ParseAttributeInt32(Archive, CostIterator->Index, "cooltime_id", &SkillData->CooltimeID)) goto error;
                if (!ParseAttributeInt32Array(Archive, CostIterator->Index, "mp", SkillData->Mp, 2, ',')) goto error;
                if (!ParseAttributeInt32(Archive, CostIterator->Index, "sp", &SkillData->Sp)) goto error;
            }
        }

        Runtime->CharacterSkillDataCount += 1;
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    // Force effects of buff, debuff and heal skills (several groups of the same skill are appended, up to the limit)
    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "skill_value");
    while (Iterator) {
        Int32 ValueSkillID = 0;
        if (ParseAttributeInt32(Archive, Iterator->Index, "id", &ValueSkillID)) {
            RTCharacterSkillDataRef ValueSkill = RTRuntimeGetCharacterSkillDataByID(Runtime, ValueSkillID);
            ArchiveIterator* ValueIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "value");
            while (ValueIterator) {
                if (ValueSkill && ValueSkill->ValueCount < RUNTIME_SKILL_MAX_VALUE_COUNT) {
                    struct _RTSkillValueData* Value = &ValueSkill->Values[ValueSkill->ValueCount];
                    memset(Value, 0, sizeof(*Value));
                    ParseAttributeInt32(Archive, ValueIterator->Index, "bforce_id", &Value->ForceID);
                    ParseAttributeInt32Array(Archive, ValueIterator->Index, "bforce_value", Value->Value, 3, ',');
                    ParseAttributeInt32Array(Archive, ValueIterator->Index, "dur", Value->Duration, 2, ',');
                    ParseAttributeInt32(Archive, ValueIterator->Index, "type", &Value->Type);
                    ParseAttributeInt32(Archive, ValueIterator->Index, "value_type", &Value->ValueType);
                    if (Value->ForceID > 0) ValueSkill->ValueCount += 1;
                }
                ValueIterator = ArchiveQueryNodeIteratorNext(Archive, ValueIterator);
            }
        }
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    // Control effects of attack skills (bfx_value: stun, down, knock back, immobility): first value of each skill
    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "bfx_value");
    Int32 BfxCount = 0;
    while (Iterator) {
        Int32 BfxSkillID = 0;
        if (ParseAttributeInt32(Archive, Iterator->Index, "id", &BfxSkillID)) {
            RTCharacterSkillDataRef BfxSkill = RTRuntimeGetCharacterSkillDataByID(Runtime, BfxSkillID);
            ArchiveIterator* ValueIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, "value");
            if (BfxSkill && ValueIterator) {
                ParseAttributeInt32(Archive, ValueIterator->Index, "bforce_id", &BfxSkill->BfxForceID);
                ParseAttributeInt32Array(Archive, ValueIterator->Index, "power", BfxSkill->BfxPower, 2, ',');
                ParseAttributeInt32Array(Archive, ValueIterator->Index, "dur", BfxSkill->BfxDuration, 2, ',');
                if (BfxSkill->BfxForceID > 0) BfxCount += 1;
            }
        }
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }
    LogMessageFormat(LOG_LEVEL_INFO, "Skill control effects (bfx): %d skills", BfxCount);

    /* BM3: combos (bm3_set) e sinergias (bm3_synergy) do skill.enc - WorldSvr/Bm3Synergy.h, docs/BM3_SINERGIAS.md */
    Bm3SynergyReset();
    Int32 Bm3Index = ArchiveNodeGetChildByPath(Archive, -1, "cabal_skill.battlemode3");
    if (Bm3Index >= 0) {
        ArchiveIterator* SetIterator = ArchiveQueryNodeIteratorFirst(Archive, Bm3Index, "bm3_set");
        while (SetIterator) {
            Int32 ClassID = 0;
            ParseAttributeInt32(Archive, SetIterator->Index, "class_id", &ClassID);
            ArchiveIterator* SetValueIterator = ArchiveQueryNodeIteratorFirst(Archive, SetIterator->Index, "bm3_set_value");
            while (SetValueIterator) {
                Int32 SetID = 0, SynergyID = 0, Combo[BM3_COMBO_LENGTH] = { 0 };
                ParseAttributeInt32(Archive, SetValueIterator->Index, "set_id", &SetID);
                ParseAttributeInt32(Archive, SetValueIterator->Index, "synergy_id", &SynergyID);
                ParseAttributeInt32Array(Archive, SetValueIterator->Index, "combo", Combo, BM3_COMBO_LENGTH, ':');
                if (SynergyID > 0 && Combo[BM3_COMBO_LENGTH - 1] > 0) Bm3SynergyAddSet(ClassID, SetID, SynergyID, Combo);
                SetValueIterator = ArchiveQueryNodeIteratorNext(Archive, SetValueIterator);
            }
            SetIterator = ArchiveQueryNodeIteratorNext(Archive, SetIterator);
        }
        ArchiveIterator* SynergyIterator = ArchiveQueryNodeIteratorFirst(Archive, Bm3Index, "bm3_synergy");
        while (SynergyIterator) {
            Int32 SynergyID = 0;
            ParseAttributeInt32(Archive, SynergyIterator->Index, "synergy_id", &SynergyID);
            ArchiveIterator* ValueIterator = ArchiveQueryNodeIteratorFirst(Archive, SynergyIterator->Index, "bm3_synergy_value");
            while (ValueIterator) {
                struct _Bm3SynergyValue Value = { 0 };
                ParseAttributeInt32(Archive, ValueIterator->Index, "force_code", &Value.ForceCode);
                ParseAttributeInt32(Archive, ValueIterator->Index, "force_value", &Value.ForceValue);
                ParseAttributeInt32(Archive, ValueIterator->Index, "value_type", &Value.ValueType);
                ParseAttributeInt32(Archive, ValueIterator->Index, "duration", &Value.Duration);
                ParseAttributeInt32(Archive, ValueIterator->Index, "target_type", &Value.TargetType);
                if (SynergyID > 0 && Value.ForceCode > 0) Bm3SynergyAddValue(SynergyID, Value);
                ValueIterator = ArchiveQueryNodeIteratorNext(Archive, ValueIterator);
            }
            SynergyIterator = ArchiveQueryNodeIteratorNext(Archive, SynergyIterator);
        }
    }
    LogMessageFormat(LOG_LEVEL_INFO, "BM3 synergy data: %d combos", Bm3SynergySetCount());

    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "skill_order");
    while (Iterator) {
        Int32 SkillID;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "id", &SkillID)) goto error;

        RTCharacterSkillDataRef SkillData = RTRuntimeGetCharacterSkillDataByID(Runtime, SkillID);
        assert(SkillData);

        assert(SkillData->SkillLevelCount < RUNTIME_MEMORY_MAX_SKILL_LEVEL_DATA_COUNT);

        RTSkillLevelDataRef SkillLevelData = &SkillData->SkillLevels[SkillData->SkillLevelCount];
        SkillLevelData->SkillID = SkillID;

        if (!ParseAttributeInt32(Archive, Iterator->Index, "order_level", &SkillLevelData->Index)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "rank", &SkillLevelData->SkillRank)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "rankpoint", &SkillLevelData->SkillRankPoint)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "start_level", &SkillLevelData->StartLevel)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "end_level", &SkillLevelData->EndLevel)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "skill_point", &SkillLevelData->SkillPoint)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "train_price", &SkillLevelData->TrainPrice)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "untrain_price", &SkillLevelData->UntrainPrice)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "stylemastery", &SkillLevelData->StyleMastery)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "twohand", &SkillLevelData->BattleStyles[RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_WA - 1])) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "dual", &SkillLevelData->BattleStyles[RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_BL - 1])) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "magic", &SkillLevelData->BattleStyles[RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_WI - 1])) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "magic_arrow", &SkillLevelData->BattleStyles[RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FA - 1])) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "sword_shield", &SkillLevelData->BattleStyles[RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FS - 1])) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "magic_sword", &SkillLevelData->BattleStyles[RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FB - 1])) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "chakram", &SkillLevelData->BattleStyles[RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_GL - 1])) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "magic_gun", &SkillLevelData->BattleStyles[RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FG - 1])) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "magic_spirit", &SkillLevelData->BattleStyles[RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_DM - 1])) goto error;
    
        SkillData->SkillLevelCount += 1;
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    return true;

error:
    return false;
}

static Bool ServerLoadDungeonWorldTemplates(RTRuntimeRef Runtime, CString RuntimeDirectory) {
    Int32 AttemptedWorlds[RUNTIME_MEMORY_MAX_DUNGEON_COUNT];
    Int32 AttemptedWorldCount = 0;
    Int32 LoadedWorldCount = 0;
    Int32 UnavailableWorldCount = 0;
    for (Int32 Index = 0; Index < Runtime->DungeonDataCount; Index++) {
        RTDungeonDataRef DungeonData = &Runtime->DungeonData[Index];
        if (DungeonData->WorldID <= 0 || RTRuntimeGetWorldByID(Runtime, DungeonData->WorldID)) continue;

        Bool Attempted = false;
        for (Int32 Previous = 0; Previous < AttemptedWorldCount; Previous++) {
            if (AttemptedWorlds[Previous] == DungeonData->WorldID) {
                Attempted = true;
                break;
            }
        }
        if (Attempted) continue;
        AttemptedWorlds[AttemptedWorldCount++] = DungeonData->WorldID;

        if (!DungeonData->MapFile[0]) {
            UnavailableWorldCount++;
            LogMessageFormat(LOG_LEVEL_ERROR,
                "Dungeon world template unavailable: dungeon=%d world=%d reason=map_file_missing",
                DungeonData->DungeonID, DungeonData->WorldID);
            continue;
        }
        if (Runtime->WorldCount >= RUNTIME_MEMORY_MAX_WORLD_COUNT) {
            UnavailableWorldCount++;
            LogMessageFormat(LOG_LEVEL_ERROR,
                "Dungeon world template unavailable: dungeon=%d world=%d reason=world_capacity",
                DungeonData->DungeonID, DungeonData->WorldID);
            continue;
        }

        RTWorldIndex WorldIndex = RTRuntimeCreateWorld(Runtime);
        RTWorldRef World = &Runtime->Worlds[WorldIndex];
        World->WorldIndex = DungeonData->WorldID;
        World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
        World->DeadWarpIndex = DungeonData->DeadWarpID;
        World->ReturnWarpIndex = DungeonData->SuccessWarpNpcID;
        if (!ServerLoadWorldMapTiles(World, RuntimeDirectory, DungeonData->MapFile)) {
            UnavailableWorldCount++;
            free(World->Tiles);
            free(World->TownTiles);
            memset(World, 0, sizeof(*World));
            Runtime->WorldCount--;
            LogMessageFormat(LOG_LEVEL_ERROR,
                "Dungeon world template unavailable: dungeon=%d world=%d map=%s reason=map_load_failed",
                DungeonData->DungeonID, DungeonData->WorldID, DungeonData->MapFile);
            continue;
        }
        LoadClientWorldNpcs(Runtime, RuntimeDirectory, World->WorldIndex);
        LoadClientWorldMissionImmunity(World, RuntimeDirectory);
        LogMessageFormat(LOG_LEVEL_INFO,
            "Dungeon world template loaded: dungeon=%d world=%d map=%s",
            DungeonData->DungeonID, DungeonData->WorldID, DungeonData->MapFile);
        LoadedWorldCount++;
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Dungeon world templates ready: loaded=%d unavailable=%d",
        LoadedWorldCount, UnavailableWorldCount);
    return true;
}

static Void ServerLogDungeonDataReady(RTRuntimeRef Runtime) {
    Int32 TriggerCount = 0;
    Int32 ActionCount = 0;
    Int32 SpawnCount = 0;
    Int32 MobEventCount = 0;
    Int32 DropItemCount = 0;
    Int32 TimeControlCount = 0;
    Int32 GateControlCount = 0;
    Int32 LoadedWorldCount = 0;
    Int32 LoadedWorldIDs[RUNTIME_MEMORY_MAX_DUNGEON_COUNT];

    for (Int32 Index = 0; Index < Runtime->DungeonDataCount; Index++) {
        RTDungeonDataRef DungeonData = &Runtime->DungeonData[Index];
        TriggerCount += DungeonData->TriggerCount;
        ActionCount += DungeonData->TriggerActionCount;
        DropItemCount += DungeonData->DropItemCount;
        TimeControlCount += DungeonData->TimeControlCount;
        GateControlCount += DungeonData->GateControlCount;
        for (Int32 WorldIndex = 0; WorldIndex < LoadedWorldCount; WorldIndex++) {
            if (LoadedWorldIDs[WorldIndex] == DungeonData->WorldID) goto world_checked;
        }
        if (RTRuntimeGetWorldByID(Runtime, DungeonData->WorldID)) {
            LoadedWorldIDs[LoadedWorldCount++] = DungeonData->WorldID;
        }
world_checked:
        ;
    }

    for (Int32 Index = 0; Index < Runtime->MissionDungeonPatternPartDataCount; Index++) {
        RTMobTableRef MobTable = &Runtime->MissionDungeonPatternPartData[Index].MobTable;
        SpawnCount += MobTable->Count;
        for (Int32 MobIndex = 0; MobIndex < MobTable->Count; MobIndex++) {
            RTMobRef Mob = &MobTable->Mobs[MobIndex];
            for (Int32 EventIndex = 0; EventIndex < RUNTIME_MOB_MAX_EVENT_COUNT; EventIndex++) {
                if (Mob->Spawn.EventProperty[EventIndex] != RUNTIME_MOB_EVENT_NONE) MobEventCount++;
            }
        }
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Dungeon data ready: definitions=%d patterns=%d spawns=%d mob_events=%d triggers=%d actions=%d loot_items=%d option_pools=%d time_controls=%d gates=%d worlds=%d",
        Runtime->DungeonDataCount, Runtime->MissionDungeonPatternPartDataCount,
        SpawnCount, MobEventCount, TriggerCount, ActionCount, DropItemCount,
        RTOptionPoolManagerGetPoolCount(Runtime->OptionPoolManager), TimeControlCount, GateControlCount, LoadedWorldCount);
}

static Bool ServerReserveDungeonTrigger(RTDungeonDataRef DungeonData) {
    if (DungeonData->TriggerCount < DungeonData->TriggerCapacity) return true;
    if (DungeonData->TriggerCount >= RUNTIME_MEMORY_MAX_DUNGEON_TRIGGER_DATA_COUNT) return false;
    Int32 Capacity = DungeonData->TriggerCapacity ? DungeonData->TriggerCapacity * 2 : 16;
    Capacity = MIN(Capacity, RUNTIME_MEMORY_MAX_DUNGEON_TRIGGER_DATA_COUNT);
    RTDungeonTriggerDataRef Rows = realloc(DungeonData->TriggerData, sizeof(*Rows) * Capacity);
    if (!Rows) return false;
    DungeonData->TriggerData = Rows;
    DungeonData->TriggerCapacity = Capacity;
    return true;
}

static Bool ServerReserveDungeonTriggerAction(RTDungeonDataRef DungeonData) {
    if (DungeonData->TriggerActionCount < DungeonData->TriggerActionCapacity) return true;
    if (DungeonData->TriggerActionCount >= RUNTIME_MEMORY_MAX_DUNGEON_TRIGGER_ACTION_DATA_COUNT) return false;
    Int32 Capacity = DungeonData->TriggerActionCapacity ? DungeonData->TriggerActionCapacity * 2 : 32;
    Capacity = MIN(Capacity, RUNTIME_MEMORY_MAX_DUNGEON_TRIGGER_ACTION_DATA_COUNT);
    RTDungeonTriggerActionDataRef Rows = realloc(DungeonData->TriggerActionData, sizeof(*Rows) * Capacity);
    if (!Rows) return false;
    DungeonData->TriggerActionData = Rows;
    DungeonData->TriggerActionCapacity = Capacity;
    return true;
}

#define RUNTIME_MEMORY_MAX_DUNGEON_DROP_ITEM_COUNT 4096

static Bool ServerReserveDungeonDropItem(RTDungeonDataRef DungeonData) {
    if (DungeonData->DropItemCount < DungeonData->DropItemCapacity) return true;
    if (DungeonData->DropItemCount >= RUNTIME_MEMORY_MAX_DUNGEON_DROP_ITEM_COUNT) return false;
    Int32 Capacity = DungeonData->DropItemCapacity ? DungeonData->DropItemCapacity * 2 : 64;
    Capacity = MIN(Capacity, RUNTIME_MEMORY_MAX_DUNGEON_DROP_ITEM_COUNT);
    struct _RTDungeonDropItem* Rows = realloc(DungeonData->DropItems, sizeof(*Rows) * Capacity);
    if (!Rows) return false;
    DungeonData->DropItems = Rows;
    DungeonData->DropItemCapacity = Capacity;
    return true;
}


static Bool ServerReserveDungeonTimeControl(RTDungeonDataRef DungeonData) {
    if (DungeonData->TimeControlCount < DungeonData->TimeControlCapacity) return true;
    if (DungeonData->TimeControlCount >= RUNTIME_MEMORY_MAX_DUNGEON_TIME_CONTROL_COUNT) return false;
    Int32 Capacity = DungeonData->TimeControlCapacity ? DungeonData->TimeControlCapacity * 2 : 16;
    Capacity = MIN(Capacity, RUNTIME_MEMORY_MAX_DUNGEON_TIME_CONTROL_COUNT);
    struct _RTDungeonTimeControl* Rows = realloc(DungeonData->TimeControls, sizeof(*Rows) * Capacity);
    if (!Rows) return false;
    DungeonData->TimeControls = Rows;
    DungeonData->TimeControlCapacity = Capacity;
    return true;
}

static Bool ServerLoadDungeonTimeControlData(RTRuntimeRef Runtime, CString ServerDirectory) {
    Char FilePath[MAX_PATH];
    PathCombine(ServerDirectory, "quest_dungeon_time_controls.xml", FilePath);
    if (!ServerDataArchiveExists(FilePath)) {
        LogMessageFormat(LOG_LEVEL_INFO, "Dungeon time controls unavailable: path=%s reason=file_missing", FilePath);
        return true;
    }

    Archive ArchiveData = { 0 };
    if (!ServerDataLoadArchive(&ArchiveData, FilePath, false)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon time controls unavailable: path=%s reason=archive_open_failed", FilePath);
        return true;
    }

    Int32 ParentIndex = ArchiveNodeGetChildByPath(&ArchiveData, -1, "quest_dungeon_time_controls");
    if (ParentIndex < 0) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon time controls unavailable: path=%s reason=root_missing", FilePath);
        ArchiveUnload(&ArchiveData);
        return true;
    }

    for (ArchiveIterator* Row = ArchiveQueryNodeIteratorFirst(&ArchiveData, ParentIndex, "duration"); Row;
        Row = ArchiveQueryNodeIteratorNext(&ArchiveData, Row)) {
        Int32 DungeonID = 0;
        Int32 Seconds = 0;
        if (!ParseAttributeInt32(&ArchiveData, Row->Index, "Dungeon_Index", &DungeonID) ||
            !ParseAttributeInt32(&ArchiveData, Row->Index, "Seconds", &Seconds) ||
            DungeonID <= 0 || Seconds <= 0) {
            LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon duration override skipped: dungeon=%d seconds=%d", DungeonID, Seconds);
            continue;
        }
        RTDungeonDataRef Dungeon = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
        if (!Dungeon) {
            LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon duration override skipped: unknown dungeon=%d", DungeonID);
            continue;
        }
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon duration override: dungeon=%d seconds=%d->%d",
            DungeonID, Dungeon->MissionTimeout, Seconds);
        Dungeon->MissionTimeout = Seconds;
    }

    Int32 LoadedCount = 0;
    Int32 SkippedCount = 0;
    Int32 DuplicateCount = 0;
    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, ParentIndex, "time_controls");
    while (Iterator) {
        Int32 DungeonID = 0;
        Int32 MobIndex = 0;
        Int32 Event = 0;
        Int32 TimeValue = 0;
        Bool Parsed = ParseAttributeInt32(&ArchiveData, Iterator->Index, "Dungeon_Index", &DungeonID) &&
            ParseAttributeInt32(&ArchiveData, Iterator->Index, "MMAP_Index", &MobIndex) &&
            ParseAttributeInt32(&ArchiveData, Iterator->Index, "Event", &Event) &&
            ParseAttributeInt32(&ArchiveData, Iterator->Index, "Time_Value", &TimeValue);
        RTDungeonDataRef DungeonData = Parsed ? RTRuntimeGetDungeonDataByID(Runtime, DungeonID) : NULL;
        if (!Parsed || DungeonID <= 0 || MobIndex < 0 ||
            (Event != RUNTIME_DUNGEON_TIME_CONTROL_EVENT_SPAWN && Event != RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN) ||
            !DungeonData) {
            SkippedCount += 1;
            LogMessageFormat(LOG_LEVEL_ERROR,
                "Dungeon time control skipped: dungeon=%d mob=%d event=%d reason=%s",
                DungeonID, MobIndex, Event, !Parsed ? "invalid_row" : (!DungeonData ? "unknown_dungeon" : "invalid_value"));
            Iterator = ArchiveQueryNodeIteratorNext(&ArchiveData, Iterator);
            continue;
        }

        Bool Duplicate = false;
        for (Int32 Index = 0; Index < DungeonData->TimeControlCount; Index++) {
            struct _RTDungeonTimeControl* Existing = &DungeonData->TimeControls[Index];
            if (Existing->MobIndex == MobIndex) {
                Duplicate = true;
                break;
            }
        }
        if (Duplicate || !ServerReserveDungeonTimeControl(DungeonData)) {
            if (Duplicate) DuplicateCount += 1;
            else SkippedCount += 1;
            LogMessageFormat(LOG_LEVEL_ERROR,
                "Dungeon time control skipped: dungeon=%d mob=%d reason=%s",
                DungeonID, MobIndex, Duplicate ? "duplicate_mob" : "capacity_or_allocation");
            Iterator = ArchiveQueryNodeIteratorNext(&ArchiveData, Iterator);
            continue;
        }

        struct _RTDungeonTimeControl* Control = &DungeonData->TimeControls[DungeonData->TimeControlCount++];
        Control->MobIndex = MobIndex;
        Control->Event = Event;
        Control->TimeValue = TimeValue;
        Int32 Once = 0;
        ParseAttributeInt32(&ArchiveData, Iterator->Index, "Once", &Once);
        Control->Once = Once == 1;
        LoadedCount += 1;
        Iterator = ArchiveQueryNodeIteratorNext(&ArchiveData, Iterator);
    }

    ArchiveUnload(&ArchiveData);
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Dungeon time controls ready: loaded=%d skipped=%d duplicates=%d",
        LoadedCount, SkippedCount, DuplicateCount);
    return true;
}

/* Painel de ondas (dungeon_timer.xml, convertido do TimerControl do breaklee; ver dungeon_timer.NOTICE.txt): RuntimeLib/Dungeon.c */
static Bool ServerLoadDungeonTimerData(RTRuntimeRef Runtime, CString ServerDirectory) {
    Char FilePath[MAX_PATH];
    PathCombine(ServerDirectory, "dungeon_timer.xml", FilePath);
    if (!ServerDataArchiveExists(FilePath)) {
        LogMessageFormat(LOG_LEVEL_INFO, "Dungeon timers unavailable: path=%s reason=file_missing", FilePath);
        return true;
    }

    Archive ArchiveData = { 0 };
    if (!ServerDataLoadArchive(&ArchiveData, FilePath, false)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon timers unavailable: path=%s reason=archive_open_failed", FilePath);
        return true;
    }

    Int32 ParentIndex = ArchiveNodeGetChildByPath(&ArchiveData, -1, "dungeon_timer");
    if (ParentIndex < 0) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon timers unavailable: path=%s reason=root_missing", FilePath);
        ArchiveUnload(&ArchiveData);
        return true;
    }

    Int32 DungeonCount = 0, StepCount = 0, SkippedCount = 0;
    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, ParentIndex, "dungeon");
    while (Iterator) {
        Int32 DungeonID = 0;
        UInt32 ItemID = 0;
        RTDungeonDataRef DungeonData = NULL;
        if (ParseAttributeInt32(&ArchiveData, Iterator->Index, "id", &DungeonID)) {
            DungeonData = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
        }
        if (!DungeonData) {
            SkippedCount += 1;
            LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon timer skipped: dungeon=%d reason=unknown_dungeon", DungeonID);
            Iterator = ArchiveQueryNodeIteratorNext(&ArchiveData, Iterator);
            continue;
        }
        ParseAttributeUInt32(&ArchiveData, Iterator->Index, "item_id", &ItemID);
        DungeonData->TimerItemID = ItemID;
        DungeonData->TimerCount = 0;
        ArchiveIterator* TimerIterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, Iterator->Index, "timer");
        while (TimerIterator) {
            struct _RTDungeonTimer Timer = { 0 };
            Bool Parsed = ParseAttributeInt32(&ArchiveData, TimerIterator->Index, "type", &Timer.Type) &&
                ParseAttributeInt32(&ArchiveData, TimerIterator->Index, "mob", &Timer.MobIndex) &&
                ParseAttributeInt32(&ArchiveData, TimerIterator->Index, "event", &Timer.Event) &&
                ParseAttributeInt32(&ArchiveData, TimerIterator->Index, "interval", &Timer.Interval);
            if (!Parsed || Timer.Type < 1 || Timer.Type > 3 || Timer.MobIndex < 0 || Timer.Interval < 0 ||
                (Timer.Event != 0 && Timer.Event != RUNTIME_DUNGEON_TIME_CONTROL_EVENT_SPAWN &&
                 Timer.Event != RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN) ||
                DungeonData->TimerCount >= RUNTIME_DUNGEON_MAX_TIMER_COUNT) {
                SkippedCount += 1;
                LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon timer step skipped: dungeon=%d mob=%d type=%d", DungeonID, Timer.MobIndex, Timer.Type);
            } else {
                DungeonData->Timers[DungeonData->TimerCount++] = Timer;
                StepCount += 1;
            }
            TimerIterator = ArchiveQueryNodeIteratorNext(&ArchiveData, TimerIterator);
        }
        DungeonCount += 1;
        Iterator = ArchiveQueryNodeIteratorNext(&ArchiveData, Iterator);
    }

    ArchiveUnload(&ArchiveData);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon timers ready: dungeons=%d steps=%d skipped=%d", DungeonCount, StepCount, SkippedCount);
    return true;
}

#define RUNTIME_MEMORY_MAX_DUNGEON_GATE_CONTROL_COUNT 1024

static Bool ServerReserveDungeonGateControl(RTDungeonDataRef DungeonData) {
    if (DungeonData->GateControlCount < DungeonData->GateControlCapacity) return true;
    if (DungeonData->GateControlCount >= RUNTIME_MEMORY_MAX_DUNGEON_GATE_CONTROL_COUNT) return false;
    Int32 Capacity = DungeonData->GateControlCapacity ? DungeonData->GateControlCapacity * 2 : 16;
    Capacity = MIN(Capacity, RUNTIME_MEMORY_MAX_DUNGEON_GATE_CONTROL_COUNT);
    struct _RTDungeonGateControl* Rows = realloc(DungeonData->GateControls, sizeof(*Rows) * Capacity);
    if (!Rows) return false;
    DungeonData->GateControls = Rows;
    DungeonData->GateControlCapacity = Capacity;
    return true;
}

static Bool ServerLoadDungeonMissionGateData(RTRuntimeRef Runtime, CString ServerDirectory) {
    Char FilePath[MAX_PATH];
    PathCombine(ServerDirectory, "quest_dungeon_mission_mobs.xml", FilePath);
    if (!ServerDataArchiveExists(FilePath)) {
        LogMessageFormat(LOG_LEVEL_INFO, "Dungeon mission gates unavailable: path=%s reason=file_missing", FilePath);
        return true;
    }

    Archive ArchiveData = { 0 };
    if (!ServerDataLoadArchive(&ArchiveData, FilePath, false)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon mission gates unavailable: path=%s reason=archive_open_failed", FilePath);
        return true;
    }

    Int32 ParentIndex = ArchiveNodeGetChildByPath(&ArchiveData, -1, "quest_dungeon_mission_mobs");
    if (ParentIndex < 0) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon mission gates unavailable: path=%s reason=root_missing", FilePath);
        ArchiveUnload(&ArchiveData);
        return true;
    }

    Int32 LoadedCount = 0;
    Int32 SkippedCount = 0;
    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, ParentIndex, "mob");
    while (Iterator) {
        Int32 DungeonID = 0;
        Int32 MobIndex = 0;
        Char CellsString[2048] = { 0 };
        Bool Parsed = ParseAttributeInt32(&ArchiveData, Iterator->Index, "QDungeonIdx", &DungeonID) &&
            ParseAttributeInt32(&ArchiveData, Iterator->Index, "MMapidx", &MobIndex) &&
            ParseAttributeString(&ArchiveData, Iterator->Index, "Cells", CellsString, sizeof(CellsString));

        RTDungeonDataRef DungeonData = Parsed ? RTRuntimeGetDungeonDataByID(Runtime, DungeonID) : NULL;
        if (!Parsed || DungeonID <= 0 || MobIndex < 0 || !DungeonData) {
            SkippedCount += 1;
            Iterator = ArchiveQueryNodeIteratorNext(&ArchiveData, Iterator);
            continue;
        }

        if (!ServerReserveDungeonGateControl(DungeonData)) {
            SkippedCount += 1;
            Iterator = ArchiveQueryNodeIteratorNext(&ArchiveData, Iterator);
            continue;
        }

        struct _RTDungeonGateControl* Gate = &DungeonData->GateControls[DungeonData->GateControlCount++];
        memset(Gate, 0, sizeof(*Gate));
        Gate->DungeonID = DungeonID;
        Gate->MobIndex = MobIndex;
        Int32 GuardIdx = -1;
        if (ParseAttributeInt32(&ArchiveData, Iterator->Index, "GuardIdx", &GuardIdx) &&
            GuardIdx >= 0 && GuardIdx <= UINT16_MAX) Gate->GuardMobIndexPlusOne = GuardIdx + 1;

        Char* Context = NULL;
        Char* Token = strtok_r(CellsString, ",", &Context);
        while (Token && Gate->CellCount < RUNTIME_DUNGEON_MAX_GATE_CELL_COUNT) {
            Int32 X = 0, Y = 0;
            if (sscanf(Token, "%d:%d", &X, &Y) == 2) {
                if (X >= 0 && X < RUNTIME_WORLD_SIZE && Y >= 0 && Y < RUNTIME_WORLD_SIZE && !(X == 255 && Y == 255)) {
                    Gate->Cells[Gate->CellCount].X = X;
                    Gate->Cells[Gate->CellCount].Y = Y;
                    Gate->CellCount++;
                }
            }
            Token = strtok_r(NULL, ",", &Context);
        }

        /* Keep gate collision flags synchronized with quest_dungeon_mission_mobs so broken gates stay dead. */
        if (Gate->CellCount > 0) {
            for (Int32 PartIdx = 0; PartIdx < DungeonData->PatternPartCount; PartIdx++) {
                RTMissionDungeonPatternPartDataRef Part = RTRuntimeGetPatternPartByID(Runtime, DungeonData->PatternPartIndices[PartIdx]);
                if (!Part) continue;
                for (Int32 MobIdx = 0; MobIdx < Part->MobTable.Count; MobIdx++) {
                    RTMobRef PatternMob = &Part->MobTable.Mobs[MobIdx];
                    if (PatternMob->ID.EntityIndex == Gate->MobIndex && PatternMob->Spawn.MissionGate == 0) {
                        PatternMob->Spawn.MissionGate = 1;
                    }
                }
            }
        }

        LoadedCount += 1;
        Iterator = ArchiveQueryNodeIteratorNext(&ArchiveData, Iterator);
    }

    ArchiveUnload(&ArchiveData);
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Dungeon mission gates ready: loaded=%d skipped=%d",
        LoadedCount, SkippedCount);
    return true;
}

static Bool ServerParseDungeonDropItem(
    Archive* Archive,
    Int32 NodeIndex,
    RTDungeonDataRef DungeonData,
    Int32 MobSpeciesID,
    Bool IsWorldPool,
    Int32* OptionPoolCount
) {
    /* 64 bits: o bit 46 e "Transferencia de Conta Nao Permitida" (cliente EP42 0x140A14ED8 -> item+0xB8, texto msg 2584) */
    UInt64 ItemID = 0;
    UInt64 ItemOptions = 0;
    Int32 MaxItemOptions = 0;
    Int32 DurationIndex = 0;
    Int32 OptionPoolIndex = 0;
    Int32 MinMobLevel = 0;
    Int32 MaxMobLevel = 0;
    Float32 Rate = 0;

    Bool Parsed = ParseAttributeUInt64(Archive, NodeIndex, "ItemKind", &ItemID) &&
        ParseAttributeUInt64(Archive, NodeIndex, "ItemOpt", &ItemOptions) &&
        ParseAttributeInt32(Archive, NodeIndex, "DurationIdx", &DurationIndex) &&
        ParseAttributeInt32(Archive, NodeIndex, "OptPoolIdx", &OptionPoolIndex) &&
        ParseAttributeFloat32(Archive, NodeIndex, "Rate", &Rate);
    if (IsWorldPool) {
        Parsed = Parsed &&
            ParseAttributeInt32(Archive, NodeIndex, "MinMobLevel", &MinMobLevel) &&
            ParseAttributeInt32(Archive, NodeIndex, "MaxMobLevel", &MaxMobLevel);
    }

    if (ArchiveNodeGetAttributeByName(Archive, NodeIndex, "ItemOptMax") >= 0) {
        Parsed = Parsed && ParseAttributeInt32(Archive, NodeIndex, "ItemOptMax", &MaxItemOptions) &&
            ItemOptions > 0 && MaxItemOptions > 0 && ItemOptions <= (UInt64)MaxItemOptions && OptionPoolIndex == 0;
    }
    /* DropCount/DropCountMax: o sorteio cai como varios itens separados no chao (chefe da Arena: 15 a 30 Fragmentos x1) */
    Int32 MinDropCount = 0, MaxDropCount = 0;
    if (ArchiveNodeGetAttributeByName(Archive, NodeIndex, "DropCount") >= 0) {
        Parsed = Parsed && ParseAttributeInt32(Archive, NodeIndex, "DropCount", &MinDropCount) && MinDropCount >= 1 && MinDropCount <= 64;
        MaxDropCount = MinDropCount;
        if (ArchiveNodeGetAttributeByName(Archive, NodeIndex, "DropCountMax") >= 0) {
            Parsed = Parsed && ParseAttributeInt32(Archive, NodeIndex, "DropCountMax", &MaxDropCount) &&
                MaxDropCount >= MinDropCount && MaxDropCount <= 64;
        }
    }
    if (!Parsed || !ItemID || Rate <= 0 || Rate > 100 ||
        (IsWorldPool && (MinMobLevel < 0 || MaxMobLevel < MinMobLevel))) return false;
    if (!ServerReserveDungeonDropItem(DungeonData)) return false;

    struct _RTDungeonDropItem* DropItem = &DungeonData->DropItems[DungeonData->DropItemCount++];
    memset(DropItem, 0, sizeof(*DropItem));
    DropItem->MobSpeciesID = IsWorldPool ? 0 : MobSpeciesID;
    DropItem->MinMobLevel = MinMobLevel;
    DropItem->MaxMobLevel = IsWorldPool ? MaxMobLevel : INT32_MAX;
    DropItem->MaxItemOptions = MaxItemOptions;
    DropItem->MinDropCount = MinDropCount;
    DropItem->MaxDropCount = MaxDropCount;
    DropItem->Item.ItemID.Serial = ItemID;
    DropItem->Item.ItemOptions = ItemOptions;
    DropItem->Item.DurationIndex = DurationIndex;
    DropItem->Item.OptionPoolIndex = OptionPoolIndex;
    Float64 ScaledRate = (Float64)Rate * (Float64)INT32_MAX / 100.0;
    DropItem->Item.DropRate = (Int32)MAX(1, (Int64)(ScaledRate + 0.5));
    if (OptionPoolIndex > 0) *OptionPoolCount += 1;
    return true;
}

static Bool ServerLoadDungeonDropData(RTRuntimeRef Runtime, CString ServerDirectory) {
    Char FilePath[MAX_PATH];
    PathCombine(ServerDirectory, "quest_dungeon_drops.xml", FilePath);
    if (!ServerDataArchiveExists(FilePath)) {
        LogMessageFormat(LOG_LEVEL_INFO, "Dungeon drop tables unavailable: path=%s reason=file_missing", FilePath);
        return true;
    }

    Archive ArchiveData = { 0 };
    if (!ServerDataLoadArchive(&ArchiveData, FilePath, false)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon drop tables unavailable: path=%s reason=archive_open_failed", FilePath);
        return true;
    }

    Int32 ParentIndex = ArchiveNodeGetChildByPath(&ArchiveData, -1, "quest_dungeon_drops");
    if (ParentIndex < 0) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon drop tables unavailable: path=%s reason=root_missing", FilePath);
        ArchiveUnload(&ArchiveData);
        return true;
    }

    Int32 LoadedDungeonCount = 0;
    Int32 LoadedItemCount = 0;
    Int32 OptionPoolCount = 0;
    Int32 SkippedDungeonCount = 0;
    ArchiveIterator* DungeonIterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, ParentIndex, "dungeon");
    while (DungeonIterator) {
        Int32 DungeonID = 0;
        if (!ParseAttributeInt32(&ArchiveData, DungeonIterator->Index, "QDungeonIdx", &DungeonID)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon drop row skipped: reason=invalid_dungeon_id");
            DungeonIterator = ArchiveQueryNodeIteratorNext(&ArchiveData, DungeonIterator);
            continue;
        }

        RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
        if (!DungeonData) {
            SkippedDungeonCount += 1;
            LogMessageFormat(LOG_LEVEL_INFO, "Dungeon drop table skipped: dungeon=%d reason=unknown_dungeon", DungeonID);
            DungeonIterator = ArchiveQueryNodeIteratorNext(&ArchiveData, DungeonIterator);
            continue;
        }

        Int32 SuppressCurrency = 0;
        if (ParseAttributeInt32(&ArchiveData, DungeonIterator->Index, "SuppressAlz", &SuppressCurrency)) {
            DungeonData->SuppressCurrencyDrops = SuppressCurrency == 1;
        }
        Int32 BeforeCount = DungeonData->DropItemCount;
        ArchiveIterator* PoolIterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, DungeonIterator->Index, "MobDropPool");
        while (PoolIterator) {
            Int32 SpeciesID = 0;
            if (!ParseAttributeInt32(&ArchiveData, PoolIterator->Index, "SpeciesIdx", &SpeciesID) || SpeciesID <= 0) {
                LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon drop pool skipped: dungeon=%d reason=invalid_species", DungeonID);
                PoolIterator = ArchiveQueryNodeIteratorNext(&ArchiveData, PoolIterator);
                continue;
            }

            ArchiveIterator* ItemIterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, PoolIterator->Index, "item");
            while (ItemIterator) {
                if (!ServerParseDungeonDropItem(&ArchiveData, ItemIterator->Index, DungeonData, SpeciesID, false, &OptionPoolCount)) {
                    LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon drop item skipped: dungeon=%d species=%d reason=invalid_item_or_capacity",
                        DungeonID, SpeciesID);
                }
                ItemIterator = ArchiveQueryNodeIteratorNext(&ArchiveData, ItemIterator);
            }
            PoolIterator = ArchiveQueryNodeIteratorNext(&ArchiveData, PoolIterator);
        }

        PoolIterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, DungeonIterator->Index, "WorldDropPool");
        while (PoolIterator) {
            ArchiveIterator* ItemIterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, PoolIterator->Index, "item");
            while (ItemIterator) {
                if (!ServerParseDungeonDropItem(&ArchiveData, ItemIterator->Index, DungeonData, 0, true, &OptionPoolCount)) {
                    LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon common drop item skipped: dungeon=%d reason=invalid_item_or_capacity", DungeonID);
                }
                ItemIterator = ArchiveQueryNodeIteratorNext(&ArchiveData, ItemIterator);
            }
            PoolIterator = ArchiveQueryNodeIteratorNext(&ArchiveData, PoolIterator);
        }

        if (DungeonData->DropItemCount > BeforeCount) {
            LoadedDungeonCount += 1;
            LoadedItemCount += DungeonData->DropItemCount - BeforeCount;
        }
        DungeonIterator = ArchiveQueryNodeIteratorNext(&ArchiveData, DungeonIterator);
    }

    ArchiveUnload(&ArchiveData);
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Dungeon drop tables ready: dungeons=%d items=%d option_pool_items=%d unknown_dungeons=%d",
        LoadedDungeonCount, LoadedItemCount, OptionPoolCount, SkippedDungeonCount);
    return true;
}

static Bool ServerLoadOptionPoolValueNodes(
    Archive* ArchiveData,
    Int32 ParentIndex,
    CString Path,
    CString ValueAttribute,
    RTOptionPoolManagerRef Manager,
    Int32 PoolIndex,
    Int32 Type,
    Int32 ItemType,
    Int32 Level,
    Int32* LoadedCount,
    Int32* InvalidCount
) {
    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorByPathFirst(ArchiveData, ParentIndex, Path);
    while (Iterator) {
        Int32 Value = 0;
        Float32 Rate = 0;
        if (!ParseAttributeInt32(ArchiveData, Iterator->Index, ValueAttribute, &Value) ||
            !ParseAttributeFloat32(ArchiveData, Iterator->Index, "Rate", &Rate) ||
            !RTOptionPoolManagerAddValue(Manager, PoolIndex, Type, ItemType, Level, Value, Rate)) {
            (*InvalidCount)++;
            LogMessageFormat(LOG_LEVEL_ERROR,
                "Dungeon option-pool row skipped: pool=%d path=%s reason=invalid_value",
                PoolIndex, Path);
        }
        else {
            (*LoadedCount)++;
        }
        Iterator = ArchiveQueryNodeIteratorNext(ArchiveData, Iterator);
    }
    return true;
}

static Void ServerLoadOptionPoolGroups(
    Archive* ArchiveData,
    Int32 PoolNode,
    CString GroupPath,
    CString GroupElement,
    CString ValueElement,
    Bool HasLevel,
    RTOptionPoolManagerRef Manager,
    Int32 PoolIndex,
    Int32 Type,
    Int32* LoadedCount,
    Int32* InvalidCount
) {
    ArchiveIterator* GroupIterator = ArchiveQueryNodeIteratorByPathFirst(ArchiveData, PoolNode, GroupPath);
    while (GroupIterator) {
        Int32 ItemType = 0;
        Int32 Level = 0;
        Bool Parsed = ParseAttributeInt32(ArchiveData, GroupIterator->Index, "ItemType", &ItemType) &&
            (!HasLevel || ParseAttributeInt32(ArchiveData, GroupIterator->Index, "Level", &Level));
        if (!Parsed || ItemType < 0 || Level < 0) {
            (*InvalidCount)++;
            LogMessageFormat(LOG_LEVEL_ERROR,
                "Dungeon option-pool group skipped: pool=%d element=%s reason=invalid_group",
                PoolIndex, GroupElement);
            GroupIterator = ArchiveQueryNodeIteratorNext(ArchiveData, GroupIterator);
            continue;
        }

        ArchiveIterator* ValueIterator = ArchiveQueryNodeIteratorFirst(ArchiveData, GroupIterator->Index, ValueElement);
        while (ValueIterator) {
            Int32 Value = 0;
            Float32 Rate = 0;
            if (!ParseAttributeInt32(ArchiveData, ValueIterator->Index, "ForceIndex", &Value) ||
                !ParseAttributeFloat32(ArchiveData, ValueIterator->Index, "Rate", &Rate) ||
                !RTOptionPoolManagerAddValue(Manager, PoolIndex, Type, ItemType, Level, Value, Rate)) {
                (*InvalidCount)++;
                LogMessageFormat(LOG_LEVEL_ERROR,
                    "Dungeon option-pool option skipped: pool=%d element=%s reason=invalid_value",
                    PoolIndex, ValueElement);
            }
            else {
                (*LoadedCount)++;
            }
            ValueIterator = ArchiveQueryNodeIteratorNext(ArchiveData, ValueIterator);
        }
        GroupIterator = ArchiveQueryNodeIteratorNext(ArchiveData, GroupIterator);
    }
}

static Bool ServerLoadDungeonOptionPoolData(RTRuntimeRef Runtime, CString ServerDirectory) {
    Char FilePath[MAX_PATH];
    PathCombine(ServerDirectory, "quest_dungeon_option_pools.xml", FilePath);
    if (!ServerDataArchiveExists(FilePath)) {
        LogMessageFormat(LOG_LEVEL_INFO, "Dungeon option pools unavailable: path=%s reason=file_missing", FilePath);
        return true;
    }

    Archive ArchiveData = { 0 };
    if (!ServerDataLoadArchive(&ArchiveData, FilePath, false)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon option pools unavailable: path=%s reason=archive_open_failed", FilePath);
        return true;
    }

    Int32 ParentIndex = ArchiveNodeGetChildByPath(&ArchiveData, -1, "quest_dungeon_option_pools");
    if (ParentIndex < 0) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon option pools unavailable: path=%s reason=root_missing", FilePath);
        ArchiveUnload(&ArchiveData);
        return true;
    }

    Int32 LoadedCount = 0;
    Int32 InvalidCount = 0;
    ArchiveIterator* PoolIterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, ParentIndex, "Pool");
    while (PoolIterator) {
        Int32 PoolIndex = 0;
        if (!ParseAttributeInt32(&ArchiveData, PoolIterator->Index, "Index", &PoolIndex) || PoolIndex <= 0 ||
            !RTOptionPoolManagerAddPool(Runtime->OptionPoolManager, PoolIndex)) {
            InvalidCount++;
            LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon option pool skipped: reason=invalid_pool_index");
            PoolIterator = ArchiveQueryNodeIteratorNext(&ArchiveData, PoolIterator);
            continue;
        }

        ServerLoadOptionPoolValueNodes(&ArchiveData, PoolIterator->Index,
            "ItemLevelPool.ItemLevel", "Level", Runtime->OptionPoolManager, PoolIndex,
            RUNTIME_OPTION_POOL_VALUE_ITEM_LEVEL, 0, 0, &LoadedCount, &InvalidCount);
        ServerLoadOptionPoolValueNodes(&ArchiveData, PoolIterator->Index,
            "EpicLevelPool.EpicLevel", "Level", Runtime->OptionPoolManager, PoolIndex,
            RUNTIME_OPTION_POOL_VALUE_EPIC_LEVEL, 0, 0, &LoadedCount, &InvalidCount);
        ServerLoadOptionPoolGroups(&ArchiveData, PoolIterator->Index,
            "EpicOptionPool.EpicOptionGroup", "EpicOptionGroup", "EpicOption", true,
            Runtime->OptionPoolManager, PoolIndex, RUNTIME_OPTION_POOL_VALUE_EPIC_OPTION,
            &LoadedCount, &InvalidCount);
        ServerLoadOptionPoolValueNodes(&ArchiveData, PoolIterator->Index,
            "ForceSlotPool.ForceSlot", "Count", Runtime->OptionPoolManager, PoolIndex,
            RUNTIME_OPTION_POOL_VALUE_FORCE_SLOT, 0, 0, &LoadedCount, &InvalidCount);
        ServerLoadOptionPoolValueNodes(&ArchiveData, PoolIterator->Index,
            "ForceOptionSlotPool.ForceOptionSlot", "Count", Runtime->OptionPoolManager, PoolIndex,
            RUNTIME_OPTION_POOL_VALUE_FORCE_OPTION_SLOT, 0, 0, &LoadedCount, &InvalidCount);
        ServerLoadOptionPoolGroups(&ArchiveData, PoolIterator->Index,
            "ForceOptionPool.ForceOptionGroup", "ForceOptionGroup", "ForceOption", false,
            Runtime->OptionPoolManager, PoolIndex, RUNTIME_OPTION_POOL_VALUE_FORCE_OPTION,
            &LoadedCount, &InvalidCount);
        PoolIterator = ArchiveQueryNodeIteratorNext(&ArchiveData, PoolIterator);
    }
    ArchiveUnload(&ArchiveData);

    Int32 MissingPoolRows = 0;
    Bool MissingPoolIDs[4096] = { false };
    for (Int32 DungeonIndex = 0; DungeonIndex < Runtime->DungeonDataCount; DungeonIndex++) {
        RTDungeonDataRef DungeonData = &Runtime->DungeonData[DungeonIndex];
        for (Int32 DropIndex = 0; DropIndex < DungeonData->DropItemCount; DropIndex++) {
            Int32 PoolIndex = DungeonData->DropItems[DropIndex].Item.OptionPoolIndex;
            if (PoolIndex <= 0 || RTOptionPoolManagerContains(Runtime->OptionPoolManager, PoolIndex)) continue;
            MissingPoolRows++;
            if (PoolIndex < (Int32)(sizeof(MissingPoolIDs) / sizeof(MissingPoolIDs[0])) && !MissingPoolIDs[PoolIndex]) {
                MissingPoolIDs[PoolIndex] = true;
                LogMessageFormat(LOG_LEVEL_ERROR,
                    "Dungeon option pool missing: pool=%d; item remains without random options",
                    PoolIndex);
            }
        }
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Dungeon option pools ready: pools=%d definitions=%d invalid=%d missing_item_rows=%d",
        RTOptionPoolManagerGetPoolCount(Runtime->OptionPoolManager), LoadedCount, InvalidCount, MissingPoolRows);
    return true;
}

Bool ServerLoadDungeonData(
    ServerContextRef Server,
    CString RuntimeDirectory,
    CString ServerDirectory
) {
    Archive ArchiveData = { 0 };
    RTRuntimeRef Runtime = Server->Runtime;

    Archive* Archive = &Server->RuntimeData->Dungeon1;
    CString FailurePhase = "cont.enc quest dungeon metadata";
    Char FailureContext[128] = "startup";

    Int32 ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "cabal.cabal_quest_dungeon");
    if (ParentIndex < 0) goto error;

    ArchiveIterator* Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "dungeon");
    while (Iterator) {
        assert(Runtime->DungeonDataCount < RUNTIME_MEMORY_MAX_DUNGEON_COUNT);

        RTDungeonDataRef DungeonData = &Runtime->DungeonData[Runtime->DungeonDataCount];
        memset(DungeonData, 0, sizeof(struct _RTDungeonData));

        Int32 EntryItem[2] = { 0, 0 };
        if (ParseAttributeInt32Array(Archive, Iterator->Index, "enter_cd_item", EntryItem, 2, ':')) {
            DungeonData->EntryItem.ID = (UInt32)EntryItem[0];
            DungeonData->EntryItemOption = (UInt32)EntryItem[1];
        }

        ParseAttributeInt32(Archive, Iterator->Index, "create_type", &DungeonData->CreateType);
        ParseAttributeInt32(Archive, Iterator->Index, "enter_type", &DungeonData->EntryType);
        ParseAttributeInt32(Archive, Iterator->Index, "user_type", &DungeonData->PlayerType);

        if (!ParseAttributeInt32(Archive, Iterator->Index, "user_count", &DungeonData->MaxPlayerCount)) {
            DungeonData->MaxPlayerCount = 1;
        }

        ParseAttributeInt32(Archive, Iterator->Index, "ObjCount", &DungeonData->ObjectCount);

        if (!ParseAttributeInt32(Archive, Iterator->Index, "RemoveItem", &DungeonData->RemoveItem)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "enter_cd_level", &DungeonData->EntryConditionLevel)) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "enter_cd_class", DungeonData->EntryConditionClass, 2, ':')) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "enter_warp_id", &DungeonData->EntryWarpID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "fail_warp_npc_id", &DungeonData->FailWarpNpcID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "dead_warp_id", &DungeonData->DeadWarpID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "id", &DungeonData->DungeonID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "penalty_value", &DungeonData->PenaltyValue)) goto error;

        DungeonData->PatternPartCount = ParseAttributeInt32ArrayCounted(
            Archive,
            Iterator->Index,
            "pp_id",
            DungeonData->PatternPartIndices,
            RUNTIME_DUNGEON_MAX_PATTERN_PART_COUNT,
            ','
        );

        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "reward", DungeonData->Reward, 8, ':')) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "success_warp_npc_id", &DungeonData->SuccessWarpNpcID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "world_id", &DungeonData->WorldID)) goto error;
        if (!ParseAttributeString(Archive, Iterator->Index, "file", DungeonData->MapFile, sizeof(DungeonData->MapFile))) {
            DungeonData->MapFile[0] = '\0';
        }
        if (!ParseAttributeInt32(Archive, Iterator->Index, "next_dungeon_id", &DungeonData->NextDungeonID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "dungeon_type", &DungeonData->DungeonType)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "is_elite", &DungeonData->IsElite)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "elite_dungeon_boost", &DungeonData->EliteDungeonBoost)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "mission_timeout", &DungeonData->MissionTimeout)) goto error;

        Runtime->DungeonDataCount += 1;
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    // TODO: Load additional pattern part data
    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "pp");
    while (Iterator) {
        assert(Runtime->MissionDungeonPatternPartDataCount < RUNTIME_MEMORY_MAX_DUNGEON_PATTERN_PART_COUNT);

        RTMissionDungeonPatternPartDataRef PatternPartData = &Runtime->MissionDungeonPatternPartData[Runtime->MissionDungeonPatternPartDataCount];
        memset(PatternPartData, 0, sizeof(struct _RTMissionDungeonPatternPartData));

        if (!ParseAttributeInt32(Archive, Iterator->Index, "id", &PatternPartData->ID)) goto error;

        PatternPartData->MissionMobCount = ParseAttributeInt32Array2D(
            Archive,
            Iterator->Index,
            "mission_mobs",
            (Int32*)PatternPartData->MissionMobs,
            sizeof(struct _RTQuestUnitMobData) / sizeof(Int32),
            RUNTIME_MAX_QUEST_COUNTER_COUNT,
            ':',
            ','
        );

        /* cont.enc pp mission_gate="species:count": the room ends when its gate is broken (dungeon 76 pp 415 = 549:1),
           counted like mission_mobs. */
        PatternPartData->MissionMobCount += ParseAttributeInt32Array2D(
            Archive,
            Iterator->Index,
            "mission_gate",
            (Int32*)&PatternPartData->MissionMobs[PatternPartData->MissionMobCount],
            sizeof(struct _RTQuestUnitMobData) / sizeof(Int32),
            RUNTIME_MAX_QUEST_COUNTER_COUNT - PatternPartData->MissionMobCount,
            ':',
            ','
        );
        ParseAttributeInt32(Archive, Iterator->Index, "mission_npc", &PatternPartData->MissionNpcID);
        Char Mesh[32] = { 0 };
        if (ParseAttributeString(Archive, Iterator->Index, "mesh", Mesh, sizeof(Mesh)) &&
            sscanf(Mesh, "%d:%d", &PatternPartData->MeshX, &PatternPartData->MeshY) == 2) {
            PatternPartData->HasMesh = true;
        }

        Runtime->MissionDungeonPatternPartDataCount += 1;
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    FailurePhase = "cont.enc quest dungeon pattern parts";
    Archive = &Server->RuntimeData->Dungeon2;

    ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "cabal.cabal_mission_dungeon");
    if (ParentIndex < 0) goto error;

    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "dungeon");
    while (Iterator) {
        assert(Runtime->DungeonDataCount < RUNTIME_MEMORY_MAX_DUNGEON_COUNT);

        RTDungeonDataRef DungeonData = &Runtime->DungeonData[Runtime->DungeonDataCount];
        memset(DungeonData, 0, sizeof(struct _RTDungeonData));
        
        Int32 EntryItem[2] = { 0, 0 };
        if (ParseAttributeInt32Array(Archive, Iterator->Index, "enter_cd_item", EntryItem, 2, ':')) {
            DungeonData->EntryItem.ID = (UInt32)EntryItem[0];
            DungeonData->EntryItemOption = (UInt32)EntryItem[1];
        }

        ParseAttributeInt32(Archive, Iterator->Index, "create_type", &DungeonData->CreateType);
        ParseAttributeInt32(Archive, Iterator->Index, "enter_type", &DungeonData->EntryType);
        ParseAttributeInt32(Archive, Iterator->Index, "user_type", &DungeonData->PlayerType);

        if (!ParseAttributeInt32(Archive, Iterator->Index, "user_count", &DungeonData->MaxPlayerCount)) {
            DungeonData->MaxPlayerCount = 1;
        }
        
        ParseAttributeInt32(Archive, Iterator->Index, "ObjCount", &DungeonData->ObjectCount);

        if (!ParseAttributeInt32(Archive, Iterator->Index, "RemoveItem", &DungeonData->RemoveItem)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "enter_cd_level", &DungeonData->EntryConditionLevel)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "max_user", &DungeonData->MaxPlayerCount)) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "enter_cd_class", DungeonData->EntryConditionClass, 2, ':')) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "enter_warp_id", &DungeonData->EntryWarpID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "fail_warp_npc_id", &DungeonData->FailWarpNpcID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "dead_warp_id", &DungeonData->DeadWarpID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "id", &DungeonData->DungeonID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "penalty_value", &DungeonData->PenaltyValue)) goto error;
        
        DungeonData->PatternPartCount = ParseAttributeInt32ArrayCounted(
            Archive,
            Iterator->Index,
            "pp_id",
            DungeonData->PatternPartIndices,
            RUNTIME_DUNGEON_MAX_PATTERN_PART_COUNT,
            ','
        );

        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "reward", DungeonData->Reward, 8, ':')) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "success_warp_npc_id", &DungeonData->SuccessWarpNpcID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "world_id", &DungeonData->WorldID)) goto error;
        if (!ParseAttributeString(Archive, Iterator->Index, "file", DungeonData->MapFile, sizeof(DungeonData->MapFile))) {
            DungeonData->MapFile[0] = '\0';
        }
        if (!ParseAttributeInt32(Archive, Iterator->Index, "next_dungeon_id", &DungeonData->NextDungeonID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "warpnpc_set", &DungeonData->WarpNpcSetID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "useoddcircle_count", &DungeonData->UseOddCircleCount)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "dungeon_type", &DungeonData->DungeonType)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "useveradrix_count", &DungeonData->UseVeradrixCount)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "is_elite", &DungeonData->IsElite)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "elite_dungeon_boost", &DungeonData->EliteDungeonBoost)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "mission_timeout", &DungeonData->MissionTimeout)) goto error;

        Runtime->DungeonDataCount += 1;
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "pp");
    while (Iterator) {
        assert(Runtime->MissionDungeonPatternPartDataCount < RUNTIME_MEMORY_MAX_DUNGEON_PATTERN_PART_COUNT);

        RTMissionDungeonPatternPartDataRef PatternPartData = &Runtime->MissionDungeonPatternPartData[Runtime->MissionDungeonPatternPartDataCount];
        memset(PatternPartData, 0, sizeof(struct _RTMissionDungeonPatternPartData));

        if (!ParseAttributeInt32(Archive, Iterator->Index, "id", &PatternPartData->ID)) goto error;
        
        PatternPartData->MissionMobCount = ParseAttributeInt32Array2D(
            Archive,
            Iterator->Index,
            "mission_mobs",
            (Int32*)PatternPartData->MissionMobs,
            sizeof(struct _RTQuestUnitMobData) / sizeof(Int32),
            RUNTIME_MAX_QUEST_COUNTER_COUNT,
            ':',
            ','
        );

        /* cont.enc pp mission_gate="species:count": the room ends when its gate is broken (dungeon 76 pp 415 = 549:1),
           counted like mission_mobs. */
        PatternPartData->MissionMobCount += ParseAttributeInt32Array2D(
            Archive,
            Iterator->Index,
            "mission_gate",
            (Int32*)&PatternPartData->MissionMobs[PatternPartData->MissionMobCount],
            sizeof(struct _RTQuestUnitMobData) / sizeof(Int32),
            RUNTIME_MAX_QUEST_COUNTER_COUNT - PatternPartData->MissionMobCount,
            ':',
            ','
        );
        ParseAttributeInt32(Archive, Iterator->Index, "mission_npc", &PatternPartData->MissionNpcID);
        Char Mesh[32] = { 0 };
        if (ParseAttributeString(Archive, Iterator->Index, "mesh", Mesh, sizeof(Mesh)) &&
            sscanf(Mesh, "%d:%d", &PatternPartData->MeshX, &PatternPartData->MeshY) == 2) {
            PatternPartData->HasMesh = true;
        }

        Runtime->MissionDungeonPatternPartDataCount += 1;
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }


    FailurePhase = "cont2.enc mission dungeon metadata and parts";
    Archive = &Server->RuntimeData->Dungeon3;

    ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "cabal.cabal_mission_dungeon");
    if (ParentIndex < 0) goto error;

    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "dungeon");
    while (Iterator) {
        assert(Runtime->DungeonDataCount < RUNTIME_MEMORY_MAX_DUNGEON_COUNT);

        RTDungeonDataRef DungeonData = &Runtime->DungeonData[Runtime->DungeonDataCount];
        memset(DungeonData, 0, sizeof(struct _RTDungeonData));

        Int32 EntryItem[2] = { 0, 0 };
        if (ParseAttributeInt32Array(Archive, Iterator->Index, "enter_cd_item", EntryItem, 2, ':')) {
            DungeonData->EntryItem.ID = (UInt32)EntryItem[0];
            DungeonData->EntryItemOption = (UInt32)EntryItem[1];
        }

        ParseAttributeInt32(Archive, Iterator->Index, "create_type", &DungeonData->CreateType);
        ParseAttributeInt32(Archive, Iterator->Index, "enter_type", &DungeonData->EntryType);
        ParseAttributeInt32(Archive, Iterator->Index, "user_type", &DungeonData->PlayerType);

        if (!ParseAttributeInt32(Archive, Iterator->Index, "user_count", &DungeonData->MaxPlayerCount)) {
            DungeonData->MaxPlayerCount = 1;
        }

        ParseAttributeInt32(Archive, Iterator->Index, "ObjCount", &DungeonData->ObjectCount);

        if (!ParseAttributeInt32(Archive, Iterator->Index, "RemoveItem", &DungeonData->RemoveItem)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "enter_cd_level", &DungeonData->EntryConditionLevel)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "max_user", &DungeonData->MaxPlayerCount)) goto error;
        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "enter_cd_class", DungeonData->EntryConditionClass, 2, ':')) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "enter_warp_id", &DungeonData->EntryWarpID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "fail_warp_npc_id", &DungeonData->FailWarpNpcID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "dead_warp_id", &DungeonData->DeadWarpID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "id", &DungeonData->DungeonID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "penalty_value", &DungeonData->PenaltyValue)) goto error;

        DungeonData->PatternPartCount = ParseAttributeInt32ArrayCounted(
            Archive,
            Iterator->Index,
            "pp_id",
            DungeonData->PatternPartIndices,
            RUNTIME_DUNGEON_MAX_PATTERN_PART_COUNT,
            ','
        );

        if (!ParseAttributeInt32Array(Archive, Iterator->Index, "reward", DungeonData->Reward, 8, ':')) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "success_warp_npc_id", &DungeonData->SuccessWarpNpcID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "world_id", &DungeonData->WorldID)) goto error;
        if (!ParseAttributeString(Archive, Iterator->Index, "file", DungeonData->MapFile, sizeof(DungeonData->MapFile))) {
            DungeonData->MapFile[0] = '\0';
        }
        if (!ParseAttributeInt32(Archive, Iterator->Index, "next_dungeon_id", &DungeonData->NextDungeonID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "warpnpc_set", &DungeonData->WarpNpcSetID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "useoddcircle_count", &DungeonData->UseOddCircleCount)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "dungeon_type", &DungeonData->DungeonType)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "useveradrix_count", &DungeonData->UseVeradrixCount)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "is_elite", &DungeonData->IsElite)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "elite_dungeon_boost", &DungeonData->EliteDungeonBoost)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "mission_timeout", &DungeonData->MissionTimeout)) goto error;

        Runtime->DungeonDataCount += 1;
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "pp");
    while (Iterator) {
        assert(Runtime->MissionDungeonPatternPartDataCount < RUNTIME_MEMORY_MAX_DUNGEON_PATTERN_PART_COUNT);

        RTMissionDungeonPatternPartDataRef PatternPartData = &Runtime->MissionDungeonPatternPartData[Runtime->MissionDungeonPatternPartDataCount];
        memset(PatternPartData, 0, sizeof(struct _RTMissionDungeonPatternPartData));

        if (!ParseAttributeInt32(Archive, Iterator->Index, "id", &PatternPartData->ID)) goto error;

        PatternPartData->MissionMobCount = ParseAttributeInt32Array2D(
            Archive,
            Iterator->Index,
            "mission_mobs",
            (Int32*)PatternPartData->MissionMobs,
            sizeof(struct _RTQuestUnitMobData) / sizeof(Int32),
            RUNTIME_MAX_QUEST_COUNTER_COUNT,
            ':',
            ','
        );

        /* cont.enc pp mission_gate="species:count": the room ends when its gate is broken (dungeon 76 pp 415 = 549:1),
           counted like mission_mobs. */
        PatternPartData->MissionMobCount += ParseAttributeInt32Array2D(
            Archive,
            Iterator->Index,
            "mission_gate",
            (Int32*)&PatternPartData->MissionMobs[PatternPartData->MissionMobCount],
            sizeof(struct _RTQuestUnitMobData) / sizeof(Int32),
            RUNTIME_MAX_QUEST_COUNTER_COUNT - PatternPartData->MissionMobCount,
            ':',
            ','
        );
        ParseAttributeInt32(Archive, Iterator->Index, "mission_npc", &PatternPartData->MissionNpcID);
        Char Mesh[32] = { 0 };
        if (ParseAttributeString(Archive, Iterator->Index, "mesh", Mesh, sizeof(Mesh)) &&
            sscanf(Mesh, "%d:%d", &PatternPartData->MeshX, &PatternPartData->MeshY) == 2) {
            PatternPartData->HasMesh = true;
        }

        Runtime->MissionDungeonPatternPartDataCount += 1;
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    /* Load Dungeon Points (DP) from cont2.enc and cont3.enc */
    {
        Archive = &Server->RuntimeData->Dungeon2;
        Int32 DPNode = ArchiveNodeGetChildByPath(Archive, -1, "cabal.dungeon_point");
        if (DPNode >= 0) {
            ArchiveIterator* DPIter = ArchiveQueryNodeIteratorFirst(Archive, DPNode, "md");
            while (DPIter) {
                Int32 DungeonID = 0, DPValue = 0;
                if (ParseAttributeInt32(Archive, DPIter->Index, "index", &DungeonID) &&
                    ParseAttributeInt32(Archive, DPIter->Index, "dp", &DPValue)) {
                    RTDungeonDataRef Dungeon = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
                    if (Dungeon) Dungeon->RewardDP = DPValue;
                }
                DPIter = ArchiveQueryNodeIteratorNext(Archive, DPIter);
            }
        }

        Archive = &Server->RuntimeData->Dungeon3;
        DPNode = ArchiveNodeGetChildByPath(Archive, -1, "cabal.dungeon_point");
        if (DPNode >= 0) {
            ArchiveIterator* DPIter = ArchiveQueryNodeIteratorFirst(Archive, DPNode, "md");
            while (DPIter) {
                Int32 DungeonID = 0, DPValue = 0;
                if (ParseAttributeInt32(Archive, DPIter->Index, "index", &DungeonID) &&
                    ParseAttributeInt32(Archive, DPIter->Index, "dp", &DPValue)) {
                    RTDungeonDataRef Dungeon = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
                    if (Dungeon) Dungeon->RewardDP = DPValue;
                }
                DPIter = ArchiveQueryNodeIteratorNext(Archive, DPIter);
            }
        }

        /* Spawn_Rotation from cont3.enc */
        Int32 RotNode = ArchiveNodeGetChildByPath(Archive, -1, "cabal.Spawn_Rotation");
        if (RotNode >= 0) {
            ArchiveIterator* RotIter = ArchiveQueryNodeIteratorFirst(Archive, RotNode, "Dungeon");
            while (RotIter) {
                Int32 DungeonID = 0;
                if (ParseAttributeInt32(Archive, RotIter->Index, "Id", &DungeonID)) {
                    RTDungeonDataRef Dungeon = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
                    if (Dungeon) Dungeon->HasSpawnRotation = true;
                }
                RotIter = ArchiveQueryNodeIteratorNext(Archive, RotIter);
            }
        }

        /* Load overrides from quest_dungeon_dp.xml */
        Char DPPath[MAX_PATH];
        PathCombine(ServerDirectory, "quest_dungeon_dp.xml", DPPath);
        if (ServerDataArchiveExists(DPPath)) {
            Archive = &ArchiveData;
            if (ServerDataLoadArchive(Archive, DPPath, false)) {
                Int32 RootNode = ArchiveNodeGetChildByPath(Archive, -1, "quest_dungeon_dp");
                if (RootNode >= 0) {
                    ArchiveIterator* DPIter = ArchiveQueryNodeIteratorFirst(Archive, RootNode, "dp");
                    while (DPIter) {
                        Int32 DungeonID = 0, DPValue = 0;
                        if (ParseAttributeInt32(Archive, DPIter->Index, "Dungeon_Index", &DungeonID) &&
                            ParseAttributeInt32(Archive, DPIter->Index, "DP", &DPValue)) {
                            RTDungeonDataRef Dungeon = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
                            if (Dungeon) Dungeon->RewardDP = DPValue;
                        }
                        DPIter = ArchiveQueryNodeIteratorNext(Archive, DPIter);
                    }
                }
                ArchiveUnload(Archive);
            }
        }
    }

    Char FilePath[MAX_PATH];
    FailurePhase = "EP42 dungeon world templates";
    ServerLoadDungeonWorldTemplates(Runtime, RuntimeDirectory);

    FailurePhase = "quest_dungeon_trigger_to_event.xml";
    PathCombine(ServerDirectory, "quest_dungeon_trigger_to_event.xml", FilePath);

    Archive = &ArchiveData;
    if (!ServerDataLoadArchive(Archive, FilePath, false)) {
        snprintf(FailureContext, sizeof(FailureContext), "archive_open path=%.100s", FilePath);
        goto error;
    }

    ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "quest_dungeon_trigger_to_event");
    if (ParentIndex < 0) {
        snprintf(FailureContext, sizeof(FailureContext), "archive_root_missing path=%.100s", FilePath);
        goto error;
    }

    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "trigger");
    Int32 TriggerRow = 0;
    while (Iterator) {
        Int32 DungeonID;
        snprintf(FailureContext, sizeof(FailureContext), "trigger row=%d field=QDungeonIdx", TriggerRow);
        if (!ParseAttributeInt32(Archive, Iterator->Index, "QDungeonIdx", &DungeonID)) goto error;

        RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
        if (!DungeonData || !ServerReserveDungeonTrigger(DungeonData)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon trigger skipped: dungeon=%d reason=%s",
                DungeonID, DungeonData ? "trigger_capacity_or_memory" : "unknown_dungeon");
            Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
            continue;
        }

        RTDungeonTriggerDataRef TriggerData = &DungeonData->TriggerData[DungeonData->TriggerCount];
        memset(TriggerData, 0, sizeof(struct _RTDungeonTriggerData));        
        TriggerData->DungeonID = DungeonID;

        snprintf(FailureContext, sizeof(FailureContext), "trigger row=%d dungeon=%d field=TrgIdx", TriggerRow, DungeonID);
        if (!ParseAttributeInt32(Archive, Iterator->Index, "TrgIdx", &TriggerData->TriggerID)) goto error;
        snprintf(FailureContext, sizeof(FailureContext), "trigger row=%d dungeon=%d field=TrgType", TriggerRow, DungeonID);
        if (!ParseAttributeInt32(Archive, Iterator->Index, "TrgType", &TriggerData->TriggerType)) goto error;
        snprintf(FailureContext, sizeof(FailureContext), "trigger row=%d dungeon=%d field=TrgNpcIdx", TriggerRow, DungeonID);
        if (!ParseAttributeInt32(Archive, Iterator->Index, "TrgNpcIdx", &TriggerData->TriggerNpcID)) goto error;
        snprintf(FailureContext, sizeof(FailureContext), "trigger row=%d dungeon=%d field=EvtActGroupIdx", TriggerRow, DungeonID);
        if (!ParseAttributeInt32(Archive, Iterator->Index, "EvtActGroupIdx", &TriggerData->ActionGroupID)) goto error;
        
        TriggerData->LiveMobCount = ParseAttributeInt32ArrayCounted(
            Archive,
            Iterator->Index,
            "LiveStateMMapIdx",
            TriggerData->LiveMobs,
            RUNTIME_DUNGEON_TRIGGER_MAX_MOB_COUNT,
            ','
        );

        TriggerData->DeadMobCount = ParseAttributeInt32ArrayCounted(
            Archive,
            Iterator->Index,
            "DeadStateMMapIdx",
            TriggerData->DeadMobs,
            RUNTIME_DUNGEON_TRIGGER_MAX_MOB_COUNT,
            ','
        );

        DungeonData->TriggerCount += 1;
        DungeonData->ImportedTriggers = true;
        TriggerRow++;
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    FailurePhase = "quest_dungeon_act_group.xml";
    PathCombine(ServerDirectory, "quest_dungeon_act_group.xml", FilePath);

    ArchiveUnload(&ArchiveData);
    Archive = &ArchiveData;
    if (!ServerDataLoadArchive(Archive, FilePath, false)) goto error;

    ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "quest_dungeon_act_group");
    if (ParentIndex < 0) goto error;

    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "act");
    while (Iterator) {
        Int32 DungeonID;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "QDungeonIdx", &DungeonID)) goto error;

        RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
        Int32 ActionType;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "TgtAction", &ActionType)) goto error;
        /* EP36 (CabalOVA 4372): 10 = random spawn candidate ([RandomSpawn] picks how many), 11 = respawn the wave counter. */
        Bool RandomSpawn = ActionType == 10;
        if (RandomSpawn) ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN;
        if (ActionType == 11) ActionType = RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_REVIVE;
        if (!DungeonData || !ServerReserveDungeonTriggerAction(DungeonData) ||
            (ActionType != RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN &&
             ActionType != RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_KILL &&
             ActionType != RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_REVIVE &&
             ActionType != RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_DELETE &&
             ActionType != RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SOFT_DELETE &&
             ActionType != RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_KILL_BY_LINK_MOB &&
             ActionType != RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_EVENT_CALL)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon action skipped: dungeon=%d action=%d reason=%s",
                DungeonID, ActionType, DungeonData ? "action_capacity_or_unsupported" : "unknown_dungeon");
            Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
            continue;
        }
        
        RTDungeonTriggerActionDataRef TriggerActionData = &DungeonData->TriggerActionData[DungeonData->TriggerActionCount];
        memset(TriggerActionData, 0, sizeof(struct _RTDungeonTriggerActionData));
        TriggerActionData->DungeonID = DungeonID;

        if (!ParseAttributeInt32(Archive, Iterator->Index, "EvtActGroupIdx", &TriggerActionData->ActionGroupID)) goto error;
        TriggerActionData->ActionType = ActionType;
        TriggerActionData->RandomSpawn = RandomSpawn;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "TgtMMapIdx", &TriggerActionData->TargetID)) goto error;
        if (!ParseAttributeUInt64(Archive, Iterator->Index, "EvtDelay", &TriggerActionData->Delay)) goto error;

        DungeonData->TriggerActionCount += 1;
        DungeonData->ImportedTriggers = true;
        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    FailurePhase = "quest_dungeon_mobs.xml";
    PathCombine(ServerDirectory, "quest_dungeon_mobs.xml", FilePath);

    ArchiveUnload(&ArchiveData);
    Archive = &ArchiveData;
    if (!ServerDataLoadArchive(Archive, FilePath, false)) goto error;

    ParentIndex = ArchiveNodeGetChildByPath(Archive, -1, "quest_dungeon_mobs");
    if (ParentIndex < 0) goto error;

    Iterator = ArchiveQueryNodeIteratorFirst(Archive, ParentIndex, "mob");
    while (Iterator) {
        Int32 PatternPartID;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "PPIdx", &PatternPartID)) goto error;

        RTMissionDungeonPatternPartDataRef PatternPartData = RTRuntimeGetPatternPartByID(Runtime, PatternPartID);
        Int32 Species;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "SpeciesIdx", &Species)) goto error;
        if (!PatternPartData || PatternPartData->MobTable.Count >= RUNTIME_MEMORY_MAX_MOB_COUNT ||
            Species <= 0 || Species >= RUNTIME_MEMORY_MAX_MOB_DATA_COUNT || Runtime->MobData[Species].Index != Species) {
            LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon spawn skipped: pattern=%d species=%d reason=invalid_spawn_definition",
                PatternPartID, Species);
            Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
            continue;
        }

        RTMobRef Mob = RTMobTableAppend(&PatternPartData->MobTable);
        Mob->ID.EntityType = RUNTIME_ENTITY_TYPE_MOB;

        if (!ParseAttributeUInt16(Archive, Iterator->Index, "MobIdx", &Mob->ID.EntityIndex)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "PPIdx", &Mob->Spawn.PatternPartID)) goto error;
        Mob->Spawn.MobSpeciesID = Species;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "TrgIdxSpawn", &Mob->Spawn.SpawnTriggerID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "TrgIdxKill", &Mob->Spawn.KillTriggerID)) goto error;
        ParseAttributeInt32Array(Archive, Iterator->Index, "EvtProperty",
            Mob->Spawn.EventProperty, RUNTIME_MOB_MAX_EVENT_COUNT, ',');
        ParseAttributeInt32Array(Archive, Iterator->Index, "EvtMobs",
            Mob->Spawn.EventMobs, RUNTIME_MOB_MAX_EVENT_COUNT, ',');
        ParseAttributeInt32Array(Archive, Iterator->Index, "EvtInterval",
            Mob->Spawn.EventInterval, RUNTIME_MOB_MAX_EVENT_COUNT, ',');
        if (!ParseAttributeInt32(Archive, Iterator->Index, "PosX", &Mob->Spawn.AreaX)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "PosY", &Mob->Spawn.AreaY)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Width", &Mob->Spawn.AreaWidth)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Height", &Mob->Spawn.AreaHeight)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "SpwnInterval", &Mob->Spawn.SpawnInterval)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "SpwnCount", &Mob->Spawn.SpawnCount)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "SpawnDefault", &Mob->Spawn.SpawnDefault)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Grade", &Mob->Spawn.Grade)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Lv", &Mob->Spawn.Level)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "MissionGate", &Mob->Spawn.MissionGate)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "PerfectDrop", &Mob->Spawn.PerfectDrop)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Type", &Mob->Spawn.Type)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Min", &Mob->Spawn.Min)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Max", &Mob->Spawn.Max)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Authority", &Mob->Spawn.Authority)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Server_Mob", &Mob->Spawn.ServerMobID)) goto error;
        if (!ParseAttributeInt32(Archive, Iterator->Index, "Loot_Delay", &Mob->Spawn.LootDelay)) goto error;

        Mob->Data = &Runtime->MobData[Mob->Spawn.MobSpeciesID];
        Int32 Imported = 0;
        ParseAttributeInt32(Archive, Iterator->Index, "Imported", &Imported);
        Mob->IsInfiniteSpawn = !Imported;
        Mob->IsPermanentDeath = false;
        /* In EP42 MissionDungeon2, SpawnDefault=1 with SpwnCount=0 marks a one-time default spawn (e.g. 4342 gates 35/36). */
        Mob->RemainingSpawnCount = Imported
            ? ((Mob->Spawn.SpawnDefault && Mob->Spawn.SpawnCount == 0) ? 1 : Mob->Spawn.SpawnCount)
            : 0;


        Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator);
    }

    ArchiveUnload(&ArchiveData);

    FailurePhase = "quest_dungeon_drops.xml";
    if (!ServerLoadDungeonDropData(Runtime, ServerDirectory)) goto error;

    FailurePhase = "quest_dungeon_option_pools.xml";
    if (!ServerLoadDungeonOptionPoolData(Runtime, ServerDirectory)) goto error;

    FailurePhase = "quest_dungeon_time_controls.xml";
    if (!ServerLoadDungeonTimeControlData(Runtime, ServerDirectory)) goto error;
    if (!ServerLoadDungeonTimerData(Runtime, ServerDirectory)) goto error;

    FailurePhase = "quest_dungeon_mission_mobs.xml";
    if (!ServerLoadDungeonMissionGateData(Runtime, ServerDirectory)) goto error;

    FailurePhase = "quest_dungeon_random_spawn.xml";
    PathCombine(ServerDirectory, "quest_dungeon_random_spawn.xml", FilePath);
    if (ServerDataArchiveExists(FilePath)) {
        if (!ServerDataLoadArchive(&ArchiveData, FilePath, false)) goto error;
        ParentIndex = ArchiveNodeGetChildByPath(&ArchiveData, -1, "quest_dungeon_random_spawn");
        if (ParentIndex < 0) goto error;
        Int32 RuleCount = 0;
        for (Iterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, ParentIndex, "spawn");
            Iterator; Iterator = ArchiveQueryNodeIteratorNext(&ArchiveData, Iterator)) {
            Int32 DungeonID, PatternPartID, MobIndex, Min, Max;
            if (!ParseAttributeInt32(&ArchiveData, Iterator->Index, "QDungeonIdx", &DungeonID) ||
                !ParseAttributeInt32(&ArchiveData, Iterator->Index, "PPIdx", &PatternPartID) ||
                !ParseAttributeInt32(&ArchiveData, Iterator->Index, "MMapidx", &MobIndex) ||
                !ParseAttributeInt32(&ArchiveData, Iterator->Index, "Min", &Min) ||
                !ParseAttributeInt32(&ArchiveData, Iterator->Index, "Max", &Max)) goto error;
            RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
            RTMissionDungeonPatternPartDataRef Part = RTRuntimeGetPatternPartByID(Runtime, PatternPartID);
            /* The rule belongs to the action group fired by the spawn trigger (or kill trigger) of the marker mob. */
            Int32 SpawnTriggerID = 0;
            Int32 KillTriggerID = 0;
            for (Int32 Index = 0; Part && Index < Part->MobTable.Count; Index++) {
                if (Part->MobTable.Mobs[Index].ID.EntityIndex == MobIndex) {
                    SpawnTriggerID = Part->MobTable.Mobs[Index].Spawn.SpawnTriggerID;
                    KillTriggerID = Part->MobTable.Mobs[Index].Spawn.KillTriggerID;
                }
            }
            Int32 ActionGroupID = 0;
            for (Int32 Index = 0; DungeonData && SpawnTriggerID && Index < DungeonData->TriggerCount; Index++) {
                if (DungeonData->TriggerData[Index].TriggerID == SpawnTriggerID) ActionGroupID = DungeonData->TriggerData[Index].ActionGroupID;
            }
            if (!ActionGroupID && KillTriggerID) {
                for (Int32 Index = 0; DungeonData && Index < DungeonData->TriggerCount; Index++) {
                    if (DungeonData->TriggerData[Index].TriggerID == KillTriggerID) ActionGroupID = DungeonData->TriggerData[Index].ActionGroupID;
                }
            }
            if (!DungeonData || !ActionGroupID || DungeonData->RandomSpawnRuleCount >= 16) {
                LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon random spawn skipped: dungeon=%d pattern=%d mob=%d trigger=%d",
                    DungeonID, PatternPartID, MobIndex, SpawnTriggerID ? SpawnTriggerID : KillTriggerID);
                continue;
            }
            DungeonData->RandomSpawnRules[DungeonData->RandomSpawnRuleCount++] =
                (struct _RTDungeonRandomSpawnRule){ ActionGroupID, Min, Max };
            RuleCount++;
        }
        ArchiveUnload(&ArchiveData);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon random spawns ready: loaded=%d", RuleCount);
    }

    FailurePhase = "quest_dungeon_wave_sequence.xml";
    PathCombine(ServerDirectory, "quest_dungeon_wave_sequence.xml", FilePath);
    if (ServerDataArchiveExists(FilePath)) {
        if (!ServerDataLoadArchive(&ArchiveData, FilePath, false)) goto error;
        ParentIndex = ArchiveNodeGetChildByPath(&ArchiveData, -1, "quest_dungeon_wave_sequence");
        if (ParentIndex < 0) goto error;
        for (Iterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, ParentIndex, "wave");
            Iterator; Iterator = ArchiveQueryNodeIteratorNext(&ArchiveData, Iterator)) {
            Int32 DungeonID, Markers[RUNTIME_DUNGEON_MAX_WAVE_COUNT], FinalMob = -1;
            if (!ParseAttributeInt32(&ArchiveData, Iterator->Index, "QDungeonIdx", &DungeonID)) goto error;
            ParseAttributeInt32(&ArchiveData, Iterator->Index, "FinalMob", &FinalMob);
            Int32 MarkerCount = ParseAttributeInt32ArrayCounted(&ArchiveData, Iterator->Index, "Markers", Markers,
                RUNTIME_DUNGEON_MAX_WAVE_COUNT, ',');
            RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
            RTMissionDungeonPatternPartDataRef Part = DungeonData && DungeonData->PatternPartCount > 0
                ? RTRuntimeGetPatternPartByID(Runtime, DungeonData->PatternPartIndices[0]) : NULL;
            if (!Part) {
                LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon wave sequence skipped: dungeon=%d reason=unknown_dungeon", DungeonID);
                continue;
            }
            DungeonData->WaveMarkerCount = 0;
            DungeonData->WaveFinalMob = FinalMob;
            /* The entry room has no way into the arena (official start mechanism unknown): enter at the arena. */
            Int32 EntryWarp = 0;
            if (ParseAttributeInt32(&ArchiveData, Iterator->Index, "EntryWarp", &EntryWarp) && EntryWarp > 0) {
                DungeonData->EntryWarpID = EntryWarp;
            }
            for (Int32 Wave = 0; Wave < MarkerCount; Wave++) {
                Int32 SpawnTriggerID = 0, ActionGroupID = 0;
                for (Int32 Index = 0; Index < Part->MobTable.Count; Index++) {
                    if (Part->MobTable.Mobs[Index].ID.EntityIndex == Markers[Wave]) SpawnTriggerID = Part->MobTable.Mobs[Index].Spawn.SpawnTriggerID;
                }
                for (Int32 Index = 0; SpawnTriggerID && Index < DungeonData->TriggerCount; Index++) {
                    if (DungeonData->TriggerData[Index].TriggerID == SpawnTriggerID) ActionGroupID = DungeonData->TriggerData[Index].ActionGroupID;
                }
                if (!ActionGroupID) {
                    LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon wave marker skipped: dungeon=%d mob=%d trigger=%d",
                        DungeonID, Markers[Wave], SpawnTriggerID);
                    continue;
                }
                DungeonData->WaveMarkers[DungeonData->WaveMarkerCount] = Markers[Wave];
                DungeonData->WaveGroups[DungeonData->WaveMarkerCount++] = ActionGroupID;
            }
            LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon wave sequence ready: dungeon=%d waves=%d final_mob=%d",
                DungeonID, DungeonData->WaveMarkerCount, FinalMob);
        }
        ArchiveUnload(&ArchiveData);
    }

    FailurePhase = "dungeon_boost.xml";
    PathCombine(ServerDirectory, "dungeon_boost.xml", FilePath);
    if (ServerDataArchiveExists(FilePath)) {
        static const CString BoostParams[] = { "LEVEL", "HP", "ATTACK_RATE", "DEFENSE_RATE", "DEFENSE", "ATTACK", "EXP",
            "EVASION", "DAMAGE_REDUCTION", "ACCURACY", "PENETRATION" };
        struct _RTDungeonBoostData* Boost = &Runtime->DungeonBoost;
        memset(Boost, 0, sizeof(*Boost));
        if (!ServerDataLoadArchive(&ArchiveData, FilePath, false)) goto error;
        ParentIndex = ArchiveNodeGetChildByPath(&ArchiveData, -1, "dungeon_boost");
        if (ParentIndex < 0) goto error;
        for (Iterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, ParentIndex, "level");
            Iterator && Boost->LevelCount < RUNTIME_DUNGEON_BOOST_MAX_LEVEL_COUNT;
            Iterator = ArchiveQueryNodeIteratorNext(&ArchiveData, Iterator)) {
            if (!ParseAttributeInt32(&ArchiveData, Iterator->Index, "level", &Boost->Levels[Boost->LevelCount++])) goto error;
        }
        for (Iterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, ParentIndex, "formula");
            Iterator && Boost->FormulaCount < RUNTIME_DUNGEON_BOOST_MAX_FORMULA_COUNT;
            Iterator = ArchiveQueryNodeIteratorNext(&ArchiveData, Iterator)) {
            Char Param[32] = { 0 };
            if (!ParseAttributeString(&ArchiveData, Iterator->Index, "param", Param, sizeof(Param))) goto error;
            struct _RTDungeonBoostFormula* Formula = &Boost->Formulas[Boost->FormulaCount];
            Formula->Param = -1;
            for (Int32 Index = 0; Index < (Int32)(sizeof(BoostParams) / sizeof(BoostParams[0])); Index++) {
                if (!strcmp(Param, BoostParams[Index])) Formula->Param = Index;
            }
            if (Formula->Param < 0) {
                LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon boost formula skipped: param=%s", Param);
                continue;
            }
            if (!ParseAttributeInt32(&ArchiveData, Iterator->Index, "value", &Formula->Value)) goto error;
            if (!ParseAttributeInt32(&ArchiveData, Iterator->Index, "type", &Formula->ValueType)) goto error;
            Boost->FormulaCount++;
        }
        for (Iterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, ParentIndex, "limit");
            Iterator && Boost->LimitCount < RUNTIME_DUNGEON_BOOST_MAX_LIMIT_COUNT;
            Iterator = ArchiveQueryNodeIteratorNext(&ArchiveData, Iterator)) {
            struct _RTDungeonBoostLimit* Limit = &Boost->Limits[Boost->LimitCount++];
            if (!ParseAttributeInt32(&ArchiveData, Iterator->Index, "dungeon", &Limit->DungeonID)) goto error;
            if (!ParseAttributeInt32(&ArchiveData, Iterator->Index, "limit", &Limit->Limit)) goto error;
        }
        ArchiveUnload(&ArchiveData);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon boost ready: levels=%d formulas=%d limits=%d",
            Boost->LevelCount, Boost->FormulaCount, Boost->LimitCount);
    }

    FailurePhase = "quest_dungeon_clear_condition.xml";
    PathCombine(ServerDirectory, "quest_dungeon_clear_condition.xml", FilePath);
    if (ServerDataArchiveExists(FilePath)) {
        if (!ServerDataLoadArchive(&ArchiveData, FilePath, false)) goto error;
        ParentIndex = ArchiveNodeGetChildByPath(&ArchiveData, -1, "quest_dungeon_clear_condition");
        if (ParentIndex < 0) goto error;
        Int32 ClearConditionCount = 0;
        for (Iterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, ParentIndex, "clear");
            Iterator; Iterator = ArchiveQueryNodeIteratorNext(&ArchiveData, Iterator)) {
            Int32 DungeonID;
            if (!ParseAttributeInt32(&ArchiveData, Iterator->Index, "QDungeonIdx", &DungeonID)) goto error;
            RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
            if (!DungeonData) {
                LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon clear condition skipped: dungeon=%d reason=unknown_dungeon", DungeonID);
                continue;
            }
            DungeonData->ClearConditionMobCount = ParseAttributeInt32ArrayCounted(&ArchiveData, Iterator->Index,
                "MobIdx", DungeonData->ClearConditionMobIndices, sizeof(DungeonData->ClearConditionMobIndices) / sizeof(Int32), ',');
            Int32 RequiresKill = 0;
            ParseAttributeInt32(&ArchiveData, Iterator->Index, "RequiresKill", &RequiresKill);
            DungeonData->ClearConditionRequiresKill = RequiresKill == 1;
            ClearConditionCount++;
        }
        ArchiveUnload(&ArchiveData);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon clear conditions ready: loaded=%d", ClearConditionCount);
    }

    FailurePhase = "quest_dungeon_start_kill.xml";
    PathCombine(ServerDirectory, "quest_dungeon_start_kill.xml", FilePath);
    if (!ServerDataArchiveExists(FilePath)) {
        ServerLogDungeonDataReady(Runtime);
        return true;
    }
    if (!ServerDataLoadArchive(&ArchiveData, FilePath, false)) goto error;
    ParentIndex = ArchiveNodeGetChildByPath(&ArchiveData, -1, "quest_dungeon_start_kill");
    if (ParentIndex < 0) goto error;
    for (Iterator = ArchiveQueryNodeIteratorFirst(&ArchiveData, ParentIndex, "start");
        Iterator; Iterator = ArchiveQueryNodeIteratorNext(&ArchiveData, Iterator)) {
        Int32 DungeonID;
        if (!ParseAttributeInt32(&ArchiveData, Iterator->Index, "QDungeonIdx", &DungeonID)) goto error;
        RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
        if (!DungeonData) {
            LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon start trigger skipped: dungeon=%d reason=unknown_dungeon", DungeonID);
            continue;
        }
        DungeonData->ImportedTriggers = true;
        DungeonData->StartKillMobCount = ParseAttributeInt32ArrayCounted(&ArchiveData, Iterator->Index,
            "MobIdx", DungeonData->StartKillMobIndices, sizeof(DungeonData->StartKillMobIndices) / sizeof(Int32), ',');
    }
    ArchiveUnload(&ArchiveData);
    ServerLogDungeonDataReady(Runtime);
    return true;

error:
    LogMessageFormat(LOG_LEVEL_ERROR,
        "Dungeon data load failed: phase=%s context=%s dungeons=%d patterns=%d",
        FailurePhase, FailureContext, Runtime->DungeonDataCount, Runtime->MissionDungeonPatternPartDataCount);
    return false;
}
