#include "RuntimeDataLib/RuntimeDataLib.h"
#include <assert.h>
#include <stdio.h>

Bool RTRuntimeDataContextLoadArchive(RTRuntimeDataContextRef Context, Archive* Archive);

static Void load(RTRuntimeDataContextRef context, CString source) {
    Archive archive;
    ArchiveLoadEmpty(&archive);
    assert(ArchiveParseFromSource(&archive, source, (Int32)strlen(source), true));
    assert(RTRuntimeDataContextLoadArchive(context, &archive));
    ArchiveUnload(&archive);
}

int main(void) {
    RTRuntimeDataContextRef context = RTRuntimeDataContextCreate();
    printf("Runtime data context: %zu bytes\n", sizeof(*context));

    /* EP35: cabal.enc, root cabal. */
    load(context,
        "<cabal><cabal_reputation>"
        "<reputation class=\"1\" class_name=\"r1\" min_reputation=\"0\" promote_reputation=\"10000\" />"
        "</cabal_reputation></cabal>");
    assert(context->HonorLevelFormulaCount == 1);
    assert(RTRuntimeDataHonorLevelFormulaGet(context, 1)->MaxPoint == 10000);

    /* EP42: the table moved to Const.enc and the highest bands exceed Int32. */
    load(context,
        "<Const><cabal_reputation>"
        "<reputation class=\"-18\" class_name=\"r-18\" min_reputation=\"-2147483648\" promote_reputation=\"-1310720000\" />"
        "<reputation class=\"30\" class_name=\"r30\" min_reputation=\"90000000000\" promote_reputation=\"90000000001\" />"
        "</cabal_reputation></Const>");
    assert(context->HonorLevelFormulaCount == 3);
    assert(RTRuntimeDataHonorLevelFormulaGet(context, -18)->MinPoint == INT32_MIN);
    assert(RTRuntimeDataHonorLevelFormulaGet(context, 30)->MinPoint == 90000000000LL);
    assert(RTRuntimeDataHonorLevelFormulaGet(context, 30)->MaxPoint == 90000000001LL);

    /* EP42 smob.enc: a species links up to 12 effects (EP35 at most 8). */
    Char source[4096] = "<cabal_mob><mob_efx_index><mob_num speciesIdx=\"3105\">";
    for (Int32 i = 0; i < 12; i++) {
        Char link[64];
        snprintf(link, sizeof(link), "<mob_efx_link effect_num=\"%d\" />", 100 + i);
        strcat(source, link);
    }
    strcat(source, "</mob_num></mob_efx_index></cabal_mob>");
    load(context, source);
    assert(context->MobEffectIndexCount == 1);
    assert(context->MobEffectIndexList[0].MobEffectLinkCount == 12);

    load(context,
        "<assistant><buff>"
        "<assistant_buff id=\"1\" buff_group=\"1\" skill_lv=\"3\" skill_type=\"1\" trigger_value=\"0\" />"
        "<assistant_buff id=\"2\" buff_group=\"1\" skill_type=\"1\" trigger_type=\"7\" trigger_value=\"15\">"
        "<skill_value order=\"0\" forcecode_id=\"4\" value=\"5\" limit_value=\"6\" duration_time=\"7\" cool_time=\"8\" />"
        "</assistant_buff></buff></assistant>");
    assert(context->AssistantBuffCount == 2);
    assert(context->MercenaryBuffCount == 0);
    assert(context->AssistantBuffList[0].SkillLevel == 3);
    assert(context->AssistantBuffList[1].TriggerType == 7);
    assert(context->AssistantBuffList[1].SkillLevel == 0);
    assert(context->AssistantBuffList[1].AssistantBuffSkillValueCount == 1);

    const char limit_upgrade[] = "<cabal_limit_upgrade><core_option_level><core_level=\"12\">"
        "<level option_level=\"7\" /></core_level></core_option_level></cabal_limit_upgrade>";
    Archive limit_archive;
    ArchiveLoadEmpty(&limit_archive);
    assert(RTRuntimeDataParseLimitUpgrade(&limit_archive, limit_upgrade, sizeof(limit_upgrade) - 1));
    assert(RTRuntimeDataContextLoadArchive(context, &limit_archive));
    assert(context->LimitUpgradeCoreCount == 1);
    assert(context->LimitUpgradeCoreList[0].Level == 12);
    assert(context->LimitUpgradeCoreList[0].LimitUpgradeCoreOptionList[0].Level == 7);
    ArchiveUnload(&limit_archive);

    load(context,
        "<GuildDungeon><GDungeon><GDungeonIdx DungeonIdx=\"4349\"/></GDungeon>"
        "<GDungeonReward><GDReward RewardIdx=\"1\" BoxItemIdx=\"33556603\" BoxItemOption=\"1151\""
        " BoxPeriodType=\"0\" BoxDurationIdx=\"0\" TokenItemIdx=\"33556602\" TokenCount=\"1\""
        " TokenPeriodType=\"0\" TokenDurationIdx=\"0\" SkillIdx=\"593\" DummyBoxIdx1=\"33556637\""
        " DummyBoxIdx2=\"33556642\" OpenTime=\"28200\"/></GDungeonReward>"
        "<GDLobby><GDLobbyLimit LobbyIdx=\"134\" LobbyGuildLv=\"1\" LobbyCharLv=\"160\"/></GDLobby></GuildDungeon>");
    assert(RTRuntimeDataGuildDungeonGet(context, 4349));
    assert(RTRuntimeDataGuildDungeonRewardGet(context, 1)->TokenItemID == 33556602);
    assert(RTRuntimeDataGuildDungeonRewardGet(context, 1)->BoxItemOptions == 1151);
    assert(RTRuntimeDataGuildDungeonLobbyGet(context, 134)->MinCharacterLevel == 160);

    load(context,
        "<GuildTreasure><GTBoxCount><GTBoxMaxCount GTBoxMax=\"400\"/></GTBoxCount>"
        "<GTGrade><GTGradeInfo Grade=\"1\" RequiredExp=\"20000\" GoldBoxExp=\"10000\"/></GTGrade>"
        "<GTList><GTListInfo Category=\"0\" Type=\"0\" Value=\"300\"/></GTList>"
        "<GTMinScore><MinScore Minimum=\"20\"/></GTMinScore></GuildTreasure>");
    assert(context->GuildTreasureLimitList[0].MaxBoxCount == 400);
    assert(RTRuntimeDataGuildTreasureGradeGet(context, 1)->GoldBoxExp == 10000);
    assert(context->GuildTreasureRuleList[0].Value == 300);
    assert(context->GuildTreasureMinScoreList[0].Minimum == 20);

    /* EP42 counts must fit: ability 65, smob 2640/288/1045/176, title details 19. */
    assert(sizeof(context->PassiveAbilityCostList) / sizeof(context->PassiveAbilityCostList[0]) > 65);
    assert(sizeof(context->MobAttackList) / sizeof(context->MobAttackList[0]) > 2640);
    assert(sizeof(context->MobSkillList) / sizeof(context->MobSkillList[0]) > 288);
    assert(sizeof(context->MobAttackIndexList) / sizeof(context->MobAttackIndexList[0]) > 1045);
    assert(sizeof(context->MobEffectIndexList) / sizeof(context->MobEffectIndexList[0]) > 176);
    assert(sizeof(context->TitleList[0].TitleDetailList) / sizeof(context->TitleList[0].TitleDetailList[0]) > 19);

    RTRuntimeDataContextDestroy(context);
    return 0;
}
