#include "RuntimeDataLoader.h"

#include "CoreLib/Encryption.h"

RTRuntimeDataContextRef RTRuntimeDataContextCreate() {
	RTRuntimeDataContextRef Context = malloc(sizeof(struct _RTRuntimeDataContext));
	if (!Context) FatalError("Memory allocation failed!");

	memset(Context, 0, sizeof(struct _RTRuntimeDataContext));
	return Context;
}

Void RTRuntimeDataContextDestroy(
	RTRuntimeDataContextRef Context
) {
	assert(Context);
	free(Context);
}

// A query may list alternative paths separated by '|' for tables that moved between client versions,
// the first path found in the archive is used
static ArchiveIterator* RTRuntimeDataQueryFirst(
    Archive* Archive,
    CString Queries,
    Char* Query,
    Int32 QueryLength
) {
    CString Cursor = Queries;
    while (true) {
        CString Separator = strchr(Cursor, '|');
        Int32 Length = Separator ? (Int32)(Separator - Cursor) : (Int32)strlen(Cursor);
        if (Length >= QueryLength) Length = QueryLength - 1;

        memcpy(Query, Cursor, Length);
        Query[Length] = '\0';

        ArchiveIterator* Iterator = ArchiveQueryNodeIteratorByPathFirst(Archive, -1, Query);
        if (Iterator || !Separator) return Iterator;

        Cursor = Separator + 1;
    }
}

Bool RTRuntimeDataContextLoadArchive(
    RTRuntimeDataContextRef Context,
    Archive* Archive
) {
    ArchiveIterator* Iterator = NULL;
    /* Both files call the buff node assistant.buff.assistant_buff, but only
     * new_assistant has the rank/level main.assistant_id tree and value pairs.
     * Don't append modern buffs to the legacy table (or parse legacy scalars
     * with the modern pair reader). */
    Bool ModernAssistant=ArchiveNodeGetChildByPath(Archive,-1,"assistant.main.assistant_id")>=0;

#define RUNTIME_DATA_TYPE_BEGIN(__NAME__, __QUERY__, __COUNT__) \
    { \
        Char Query[MAX_PATH]; \
        CString PropertyQuery = NULL; \
        Iterator = RTRuntimeDataQueryFirst(Archive, __QUERY__, Query, sizeof(Query)); \
        if ((!strcmp(#__NAME__,"MercenaryBuff") && !ModernAssistant) || \
            (!strcmp(#__NAME__,"AssistantBuff") && ModernAssistant)) Iterator=NULL; \
        while (Iterator) { \
            if (Context->CONCAT(__NAME__, Count) >= __COUNT__) { \
                LogMessageFormat(LOG_LEVEL_ERROR, "Runtime data capacity exceeded in %s", Query); \
                goto error; \
            } \
            CONCAT3(RTData, __NAME__, Ref) Data = &Context->CONCAT(__NAME__, List)[Context->CONCAT(__NAME__, Count)];

#define RUNTIME_DATA_PROPERTY(__TYPE__, __NAME__, __QUERY__) \
            PropertyQuery = __QUERY__; \
            if (!CONCAT(ParseAttribute, __TYPE__)(Archive, Iterator->Index, PropertyQuery, &Data->__NAME__)) { \
                LogMessageFormat(LOG_LEVEL_ERROR, "Couldn't parse attribute %s in %s\n", PropertyQuery, Query); \
                goto error; \
            }

#define RUNTIME_DATA_PROPERTY_ARRAY(__TYPE__, __NAME__, __QUERY__, __COUNT__, __SEPARATOR__) \
            PropertyQuery = __QUERY__; \
            if (!CONCAT3(ParseAttribute, __TYPE__, Array)(Archive, Iterator->Index, PropertyQuery, Data->__NAME__, __COUNT__, __SEPARATOR__)) { \
                LogMessageFormat(LOG_LEVEL_ERROR, "Couldn't parse attribute %s in %s\n", PropertyQuery, Query); \
                goto error; \
            }

#define RUNTIME_DATA_PROPERTY_OPTIONAL(__TYPE__, __NAME__, __QUERY__) \
            PropertyQuery = __QUERY__; \
            if (ArchiveNodeGetAttributeByName(Archive, Iterator->Index, PropertyQuery) < 0) { \
                Data->__NAME__ = 0; \
            } else if (!CONCAT(ParseAttribute, __TYPE__)(Archive, Iterator->Index, PropertyQuery, &Data->__NAME__)) { \
                LogMessageFormat(LOG_LEVEL_ERROR, "Couldn't parse attribute %s in %s", PropertyQuery, Query); \
                goto error; \
            }

#define RUNTIME_DATA_TYPE_BEGIN_CHILD(__NAME__, __QUERY__, __COUNT__) \
            { \
                CString Query = __QUERY__; \
                ArchiveIterator* ChildIterator = ArchiveQueryNodeIteratorFirst(Archive, Iterator->Index, Query); \
                while (ChildIterator) { \
                    ArchiveIterator* Iterator = ChildIterator; \
                    if (Data->CONCAT(__NAME__, Count) >= __COUNT__) { \
                        LogMessageFormat(LOG_LEVEL_ERROR, "Runtime data capacity exceeded in %s", Query); \
                        goto error; \
                    } \
                    CONCAT3(RTData, __NAME__, Ref) ChildData = &Data->CONCAT(__NAME__, List)[Data->CONCAT(__NAME__, Count)]; \
                    { \
                        CONCAT3(RTData, __NAME__, Ref) Data = ChildData;
    
#define RUNTIME_DATA_TYPE_END_CHILD(__NAME__, __COUNT__) \
                    } \
                    Data->CONCAT(__NAME__, Count) += 1; \
                    ChildIterator = ArchiveQueryNodeIteratorNext(Archive, ChildIterator); \
                } \
            }

#define RUNTIME_DATA_TYPE_END(__NAME__) \
           Context->CONCAT(__NAME__, Count) += 1; \
           Iterator = ArchiveQueryNodeIteratorNext(Archive, Iterator); \
        } \
    }

#include "Macro.h"

    return true;

error:
    return false;
}

Bool RTRuntimeDataParseLimitUpgrade(Archive* Archive, CString Source, Int32 Length) {
    const Char malformed[] = "<core_level=\"";
    const Char repaired[] = "<core_level level=\"";
    const Int32 tokenLength = sizeof(malformed) - 1;
    const Int32 extra = sizeof(repaired) - sizeof(malformed);
    if (Length <= 0 || Length > INT32_MAX / 2) return false;

    Char* normalized = malloc((size_t)Length * 2 + 1);
    if (!normalized) return false;
    Int32 written = 0;
    for (Int32 offset = 0; offset < Length;) {
        if (Length - offset >= tokenLength && memcmp(Source + offset, malformed, tokenLength) == 0) {
            memcpy(normalized + written, repaired, tokenLength + extra);
            written += tokenLength + extra;
            offset += tokenLength;
        } else {
            normalized[written++] = Source[offset++];
        }
    }
    normalized[written] = '\0';
    Bool success = ArchiveParseFromSource(Archive, normalized, written, false) &&
        ArchiveNodeGetChildByPath(Archive, -1, "cabal_limit_upgrade.core_option_level") >= 0;
    free(normalized);
    return success;
}

Bool RTRuntimeDataParseStellarForce(Archive* archive,CString source,Int32 length) {
    if (!archive || !source || length<=0) return false;
    /* EP42 ships <stellar_Force> ... </stellar_force>. Normalize precisely
     * this known closing-tag typo in a disposable copy; never rewrite .enc. */
    Char* normalized=malloc((size_t)length+1);
    if (!normalized) return false;
    memcpy(normalized,source,length);normalized[length]=0;
    const Char wrong[]="</stellar_force>";
    const Char correct[]="</stellar_Force>";
    for (Int32 i=0;i<=length-(Int32)(sizeof(wrong)-1);i++)
        if (!memcmp(normalized+i,wrong,sizeof(wrong)-1)) memcpy(normalized+i,correct,sizeof(correct)-1);
    Bool ok=ArchiveParseFromSource(archive,normalized,length,false) &&
        ArchiveNodeGetChildByPath(archive,-1,"stellar_Force")>=0;
    free(normalized);return ok;
}

Bool RTRuntimeDataContextLoad(
	RTRuntimeDataContextRef Context,
	CString Directory
) {
    assert(Context);

    const CString RuntimeDataFileList[] = {
        "ability.enc",
        "achievement.enc",
        "assistant.enc",
        "Awaken_auramode.enc",
        "BattleStyleChange.enc",
        "boss_resistlist.enc",
        "BossArena.enc",
        "cabal.enc",
        "caz.enc",
        "ChallengeMissionData.enc",
        "change_shape.enc",
        "chaos_upgrade.enc",
        "chat_balloon.enc",
        "checkAB.enc",
        "Collection.enc",
        // EP42: server constants and cabal_reputation moved here from cabal.enc
        "Const.enc",
        "cont.enc",
        "cont2.enc",
        "cont3.enc",
        "craft.enc",
        "custom.enc",
        "destroy.enc",
        "divineupgrade.enc",
        "DropEffect.enc",
        "dungeon_timelimit.enc",
        "effecter.enc",
        "Enchant.enc",
        "EnvironmentSetting.enc",
        "event_enchant.enc",
        "extra_obj.enc",
        "FieldBossRaid.enc",
        // "fieldwar.enc",
        "forcecore_option.enc",
        "ForceWing.enc",
        "guide.enc",
        "GuildDungeon.enc",
        "GuildTreasure.enc",
        "honor_medal.enc",
        "keymap.enc",
        "limit_upgrade.enc",
        "mapinfo.enc",
        "market.enc",
        "meister.enc",
        "meritsystem.enc",
        "missionbattle.enc",
        "new_assistant.enc",
        "NPCShop.enc",
        "overloadmastery.enc",
        "Myth.enc",
        "pet.enc",
        "pvpbattle.enc",
        "quest.enc",
        "RandomWarp.enc",
        "rank.enc",
        "request.enc",
        "secretshop.enc",
        "seteffect.enc",
        "Skill_Enhanced.enc",
        "skill.enc",
        "smob.enc",
        "SpecialBox.enc",
        "stellar.enc",
        "stellarforce.enc",
        "title.enc",
        "Transform.enc",
        "WarAdventage.enc",
    };
    Int32 RuntimeDataFileCount = sizeof(RuntimeDataFileList) / sizeof(RuntimeDataFileList[0]);

    Archive ArchiveData;
    Archive* Archive = &ArchiveData;
    ArchiveLoadEmpty(Archive);

    Bool Loaded = true;
    Bool HasNewAssistant = FileExists(PathCombineNoAlloc(Directory, "new_assistant.enc"));
    for (Int32 FileIndex = 0; FileIndex < RuntimeDataFileCount; FileIndex += 1) {
        CString FileName = RuntimeDataFileList[FileIndex];
        if (HasNewAssistant && strcmp(FileName, "assistant.enc") == 0) continue;
        CString FilePath = PathCombineNoAlloc(Directory, FileName);

        // Client versions differ in files (EP42 has no assistant.enc/title.enc, EP35 no Const.enc);
        // a missing file must not stop the files after it from loading
        if (!FileExists(FilePath)) {
            LogMessageFormat(LOG_LEVEL_WARNING, "Runtime data not present in this client: %s", FileName);
            continue;
        }

        LogMessageFormat(LOG_LEVEL_INFO, "Loading runtime data: %s", FileName);

        Bool Success;
        if (strcmp(FileName, "limit_upgrade.enc") == 0 || strcmp(FileName, "stellarforce.enc") == 0) {
            UInt8* source = NULL;
            Int32 length = 0;
            Success = EncryptionDecryptFile(FilePath, &source, &length);
            if (Success) {
                Success = strcmp(FileName,"stellarforce.enc")==0 ?
                    RTRuntimeDataParseStellarForce(Archive,(CString)source,length) :
                    RTRuntimeDataParseLimitUpgrade(Archive, (CString)source, length);
                free(source);
            }
        } else {
            Success = ArchiveLoadFromFileEncryptedNoAlloc(Archive, FilePath, true);
        }
        if (!Success) {
            LogMessageFormat(LOG_LEVEL_ERROR, "Error loading runtime data: %s", FileName);
            Loaded = false;
        }
        else if (!RTRuntimeDataContextLoadArchive(Context, Archive)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "Incomplete runtime data: %s", FileName);
            Loaded = false;
        }

        Bool KeepCapacity = true;
        ArchiveClear(Archive, KeepCapacity);
    }

    ArchiveUnload(Archive);

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Stellar/Mercenary data: groups=%d assistants=%d attacks=%d promotions=%d familiarity=%d rewards=%d buffs=%d",
        Context->StellarGroupCount, Context->MercenaryDefinitionCount, Context->MercenaryAttackCount,
        Context->MercenaryPromotionCount, Context->MercenaryFamiliarityCount, Context->MercenaryFamiliarityRewardCount, Context->MercenaryBuffCount);

    // Diagnostico (15/11): o aprender maestria Overlord recusava com "mastery_data_missing"
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Overlord data: base=%d value=%d exp=%d start=%d",
        Context->OverlordMasteryBaseCount, Context->OverlordMasteryValueCount,
        Context->OverlordMasteryExpCount, Context->OverlordMasteryStartCount);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Merit data: gold_formula=%d platinum_formula=%d diamond_formula=%d categories=%d values=%d slot_times=%d special_values=%d",
        Context->GoldMeritScoreFormulaCount, Context->PlatinumMeritScoreFormulaCount, Context->DiamondMeritScoreFormulaCount,
        Context->MeritMasteryCategoryCount, Context->MeritMasteryValueCount, Context->MeritMasterySlotOpenTimeCount,
        Context->MeritMasterySpecialMasteryValueCount);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Merit data: slot_open_categories=%d grades=%d special_materials=%d groups=%d fees=%d scores=%d honors=%d",
        Context->MeritMasterySlotOpenCategoryCount, Context->MeritMasteryGradeCount, Context->MeritMasterySpecialMasteryMaterialCount,
        Context->MeritMasteryGroupCount, Context->MeritMedalEvaluationFeeCount, Context->MeritMedalRewardScoreCount, Context->MeritMedalRewardHonorCount);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Honor medal data: groups=%d grades=%d slot_counts=%d slot_open=%d prices=%d values=%d seals=%d",
        Context->HonorMedalBasicCategoryCount ? Context->HonorMedalBasicCategoryList[0].HonorMedalBasicMedalCount : 0,
        Context->HonorMedalScoreCategoryCount ? Context->HonorMedalScoreCategoryList[0].HonorMedalScoreMedalCount : 0,
        Context->HonorMedalSlotCountCategoryCount ? Context->HonorMedalSlotCountCategoryList[0].HonorMedalSlotCountMedalCount : 0,
        Context->HonorMedalSlotOpenCategoryCount ? Context->HonorMedalSlotOpenCategoryList[0].HonorMedalSlotOpenMedalCount : 0,
        Context->HonorMedalSlotPriceCategoryCount ? Context->HonorMedalSlotPriceCategoryList[0].HonorMedalSlotPriceMedalCount : 0,
        Context->HonorMedalValueCategoryCount ? Context->HonorMedalValueCategoryList[0].HonorMedalValueMedalCount : 0,
        Context->HonorMedalSealCount);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Myth data: exp=%d slot_pages=%d slots=%d locks=%d grades=%d tiers=%d values=%d stigma=%d",
        Context->MythExpCount, Context->MythSlotPageCount,
        Context->MythSlotPageCount ? Context->MythSlotPageList[0].MythSlotInfoCount : 0,
        Context->MythLockPageCount ? Context->MythLockPageList[0].MythLockInfoCount : 0,
        Context->MythGradeInfoCount, Context->MythOptTierCount, Context->MythSlotValueCount, Context->MythStigmaInfoCount);
    return Loaded;
}

#define RUNTIME_DATA_TYPE_INDEX(__NAME__, __TYPE__, __FIELD__) \
CONCAT3(RTData, __NAME__, Ref) CONCAT3(RTRuntimeData, __NAME__, Get)( \
	RTRuntimeDataContextRef Context, \
	__TYPE__ __FIELD__ \
) { \
    /* O contador nao pode se chamar Index: quando a chave tambem e "Index" ele escondia o parametro e a busca comparava com a \
       posicao, nunca achando o registro (15/11: maestria Overlord "mastery_data_missing") */ \
    for (Int32 RuntimeDataPosition = 0; RuntimeDataPosition < Context->CONCAT(__NAME__, Count); RuntimeDataPosition++) { \
        CONCAT3(RTData, __NAME__, Ref) Data = &Context->CONCAT(__NAME__, List)[RuntimeDataPosition]; \
        if (Data->__FIELD__ == __FIELD__) { \
            return Data; \
        } \
    } \
 \
    return NULL; \
}

#define RUNTIME_DATA_TYPE_INDEX_PAIR(__NAME__, __TYPE_1__, __FIELD_1__, __TYPE_2__, __FIELD_2__) \
CONCAT3(RTData, __NAME__, Ref) CONCAT3(RTRuntimeData, __NAME__, Get)( \
	RTRuntimeDataContextRef Context, \
	__TYPE_1__ __FIELD_1__, \
	__TYPE_2__ __FIELD_2__ \
) { \
    for (Int32 RuntimeDataPosition = 0; RuntimeDataPosition < Context->CONCAT(__NAME__, Count); RuntimeDataPosition++) { \
        CONCAT3(RTData, __NAME__, Ref) Data = &Context->CONCAT(__NAME__, List)[RuntimeDataPosition]; \
        if (Data->__FIELD_1__ == __FIELD_1__ && Data->__FIELD_2__ == __FIELD_2__) return Data; \
    } \
    return NULL; \
}

#define RUNTIME_DATA_TYPE_INDEX_RANGE(__NAME__, __TYPE__, __MIN__, __MAX__) \
CONCAT3(RTData, __NAME__, Ref) CONCAT3(RTRuntimeData, __NAME__, Get)( \
	RTRuntimeDataContextRef Context, \
	__TYPE__ Value \
) { \
    for (Int32 RuntimeDataPosition = 0; RuntimeDataPosition < Context->CONCAT(__NAME__, Count); RuntimeDataPosition++) { \
        CONCAT3(RTData, __NAME__, Ref) Data = &Context->CONCAT(__NAME__, List)[RuntimeDataPosition]; \
        if (Data->__MIN__ <= Value && Value <= Data->__MAX__) return Data; \
    } \
    return NULL; \
}

#define RUNTIME_DATA_TYPE_INDEX_CHILD(__PARENT__, __NAME__, __TYPE__, __FIELD__) \
CONCAT3(RTData, __NAME__, Ref) CONCAT3(RTRuntimeData, __NAME__, Get)( \
	CONCAT3(RTData, __PARENT__, Ref) Parent, \
	__TYPE__ __FIELD__ \
) { \
    for (Int32 RuntimeDataPosition = 0; RuntimeDataPosition < Parent->CONCAT(__NAME__, Count); RuntimeDataPosition++) { \
        CONCAT3(RTData, __NAME__, Ref) Data = &Parent->CONCAT(__NAME__, List)[RuntimeDataPosition]; \
        if (Data->__FIELD__ == __FIELD__) return Data; \
    } \
    return NULL; \
}

#define RUNTIME_DATA_TYPE_INDEX_CHILD_PAIR(__PARENT__, __NAME__, __TYPE_1__, __FIELD_1__, __TYPE_2__, __FIELD_2__) \
CONCAT3(RTData, __NAME__, Ref) CONCAT3(RTRuntimeData, __NAME__, Get)( \
	CONCAT3(RTData, __PARENT__, Ref) Parent, \
	__TYPE_1__ __FIELD_1__, \
	__TYPE_2__ __FIELD_2__ \
) { \
    for (Int32 RuntimeDataPosition = 0; RuntimeDataPosition < Parent->CONCAT(__NAME__, Count); RuntimeDataPosition++) { \
        CONCAT3(RTData, __NAME__, Ref) Data = &Parent->CONCAT(__NAME__, List)[RuntimeDataPosition]; \
        if (Data->__FIELD_1__ == __FIELD_1__ && Data->__FIELD_2__ == __FIELD_2__) return Data; \
    } \
    return NULL; \
}

#include "Macro.h"

Int32 RTRuntimeDataCharacterRankUpConditionGet(
    RTRuntimeDataContextRef Context,
    Int32 Rank,
    Int32 BattleStyleIndex
) {
    for (Int32 RankIndex = 0; RankIndex < Context->CharacterRankUpConditionCount; RankIndex += 1) {
        if (Context->CharacterRankUpConditionList[RankIndex].Rank != Rank) continue;

        assert(Context->CharacterRankUpConditionList[RankIndex].ConditionCount == 1);

        switch (BattleStyleIndex) {
        case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_WA:
            return Context->CharacterRankUpConditionList[RankIndex].ConditionList[0].WA;

        case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_BL:
            return Context->CharacterRankUpConditionList[RankIndex].ConditionList[0].BL;

        case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_WI:
            return Context->CharacterRankUpConditionList[RankIndex].ConditionList[0].WI;

        case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FA:
            return Context->CharacterRankUpConditionList[RankIndex].ConditionList[0].FA;

        case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FS:
            return Context->CharacterRankUpConditionList[RankIndex].ConditionList[0].FS;

        case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FB:
            return Context->CharacterRankUpConditionList[RankIndex].ConditionList[0].FB;

        case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_GL:
            return Context->CharacterRankUpConditionList[RankIndex].ConditionList[0].GL;

        case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_FG:
            return Context->CharacterRankUpConditionList[RankIndex].ConditionList[0].FG;

        case RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_DM:
            return Context->CharacterRankUpConditionList[RankIndex].ConditionList[0].DM;

        default:
            FatalError("Given BattleStyleIndex doesn't exist!");
            return 0;
        }
    }
}
