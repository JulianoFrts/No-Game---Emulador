#include "RuntimeDataLib/RuntimeDataLib.h"
#include <assert.h>
#include <stdio.h>

Bool RTRuntimeDataContextLoadArchive(RTRuntimeDataContextRef Context, Archive* Archive);

static void load(RTRuntimeDataContextRef context, CString source) {
    Archive archive;
    ArchiveLoadEmpty(&archive);
    assert(ArchiveParseFromSource(&archive, source, (Int32)strlen(source), false));
    assert(RTRuntimeDataContextLoadArchive(context, &archive));
    ArchiveUnload(&archive);
}

int main(int argc, char** argv) {
    RTRuntimeDataContextRef ctx = RTRuntimeDataContextCreate();
    Bool encrypted = argc == 4 && strcmp(argv[1], "--encrypted") == 0;
    if (argc == 3 || encrypted) {
        for (int i = encrypted ? 2 : 1; i < argc; i++) {
            Archive archive;
            ArchiveLoadEmpty(&archive);
            assert(encrypted ? ArchiveLoadFromFileEncrypted(&archive, argv[i], true)
                             : ArchiveLoadFromFile(&archive, argv[i], true));
            assert(RTRuntimeDataContextLoadArchive(ctx, &archive));
            ArchiveUnload(&archive);
        }
        assert(ctx->StellarGroupCount == 1);
        assert(ctx->StellarGroupList[0].StellarLineCount == 5);
        assert(ctx->MercenaryDefinitionCount == 29);
        assert(ctx->MercenaryAttackCount == 19);
        assert(ctx->MercenaryBuffCount == 119);
        assert(ctx->MercenaryCreationCount == 4);
        assert(ctx->MercenaryLimitCount == 29);
        assert(ctx->MercenaryPromotionCount == 108);
        assert(ctx->MercenaryFamiliarityCount == 11);
        assert(ctx->MercenaryFamiliarityRewardCount == 55);
        for (int i = 0; i < ctx->MercenaryDefinitionCount; i++)
            assert(ctx->MercenaryDefinitionList[i].DurationMs == 600000);
        assert(ctx->MercenaryDefinitionList[0].MercenaryGradeList[0].MercenaryLevelCount == 10);
        assert(ctx->MercenaryAttackList[0].MercenaryAttackGradeList[0].MercenaryAttackLevelList[0].Attack1Delay == 2003);
    } else {
        /* Values and case-sensitive names from the extracted BR EP42 XML. */
        load(ctx, "<stellar_ability><stellar_main><stellar_info group_id=\"1\"><detail line_no=\"1\">"
            "<group grade=\"1\" forcecode_per=\"201\" Itemkind=\"33557332\" itemcount=\"4\" mingrade=\"0\" maxgrade=\"4\"/>"
            "</detail></stellar_info></stellar_main><fixed_grade><fixed_info group_id=\"1\"><detail line_no=\"1\">"
            "<group grade=\"1\" Itemkind=\"33557331\" itemcount=\"1\"/>"
            "</detail></fixed_info></fixed_grade><set_ability><set_info group_id=\"1\"><detail line_no=\"1\">"
            "<group grade=\"1\" grade_count=\"4\" force_code1=\"132\" Value1=\"1\" value_type1=\"2\" force_code2=\"5\" Value2=\"9\" value_type2=\"1\"/>"
            "</detail></set_info></set_ability></stellar_ability>");
        RTDataStellarGroupRef group = RTRuntimeDataStellarGroupGet(ctx, 1);
        assert(group && !RTRuntimeDataStellarGroupGet(ctx, 2));
        RTDataStellarLineRef line = RTRuntimeDataStellarLineGet(group, 1);
        assert(line && line->StellarGradeCount == 1);
        assert(line->StellarGradeList[0].ItemID == 33557332);
        assert(line->StellarGradeList[0].ItemCount == 4);
        assert(ctx->StellarConversionGroupList[0].StellarConversionLineList[0].StellarConversionGradeList[0].ItemID == 33557331);
        assert(ctx->StellarSetGroupList[0].StellarSetLineList[0].StellarSetGradeList[0].ForceValue2 == 9);

        load(ctx, "<assistant><main><assistant_id id=\"1\" card_item=\"33555569\" category=\"1\" order=\"1\" duration=\"600000\" req_lv=\"100\" attack_use=\"1\" move_speed=\"421\" ani_speed=\"24\" social_id=\"370\" Familiarity_Group=\"0\">"
            "<Grade grade=\"1\"><Level lv=\"1\" passive_single=\"1\" passive_party=\"0\" trigger_single=\"0\" active_party=\"0\" lvup_item=\"67108895\" lvup_item_num=\"10\" success_rate=\"1000\"/></Grade>"
            "</assistant_id></main><item><summon_item summon_item=\"33555594\"/></item>"
            "<gradeup><assistatnt_gradeup assistant_id=\"1\" grade=\"1\" gradeup_item=\"33555560\" value=\"20\" success_rate=\"1000\"/></gradeup>"
            "<Familiarity><group group_ID=\"0\"><Familiarity familiarity=\"1\" exp_max=\"6000\" reward_index=\"1\"/></group></Familiarity>"
            "<Familiarity_Reward><reward reward_index=\"1\"><Familiarity Order=\"0\" focecode=\"6\" Value=\"10\" value_type=\"1\"/></reward></Familiarity_Reward></assistant>");
        RTDataMercenaryDefinitionRef merc = RTRuntimeDataMercenaryDefinitionGet(ctx, 1);
        assert(merc && merc->DurationMs == 600000 && merc->RequiredLevel == 100);
        assert(merc->MercenaryGradeList[0].MercenaryLevelList[0].LevelItemCount == 10);
        assert(ctx->MercenarySummonItemList[0].ItemID == 33555594);
        assert(ctx->MercenaryPromotionList[0].SuccessRate == 1000);
        assert(ctx->MercenaryFamiliarityList[0].MercenaryFamiliarityLevelList[0].ExpMax == 6000);
        assert(ctx->MercenaryFamiliarityRewardList[0].MercenaryFamiliarityForceList[0].ForceID == 6);

        /* A present but incomplete EP42 definition must fail, never become a
         * usable mercenary with a zero duration silently. */
        Archive invalid;
        ArchiveLoadEmpty(&invalid);
        CString missing = "<assistant><main><assistant_id id=\"2\" card_item=\"33555570\" category=\"1\" order=\"2\"/></main></assistant>";
        assert(ArchiveParseFromSource(&invalid, missing, (Int32)strlen(missing), false));
        assert(!RTRuntimeDataContextLoadArchive(ctx, &invalid));
        ArchiveUnload(&invalid);

        /* Loading too many valid records must stop at capacity. */
        Char overflow[1024] = "<assistant><item>";
        for (int i = 0; i < 9; i++) strcat(overflow, "<summon_item summon_item=\"33555594\"/>");
        strcat(overflow, "</item></assistant>");
        ArchiveLoadEmpty(&invalid);
        assert(ArchiveParseFromSource(&invalid, overflow, (Int32)strlen(overflow), false));
        assert(!RTRuntimeDataContextLoadArchive(ctx, &invalid));
        assert(ctx->MercenarySummonItemCount == 8);
        ArchiveUnload(&invalid);
    }
    RTRuntimeDataContextDestroy(ctx);
    puts("stellar/mercenary data: OK");
    return 0;
}
