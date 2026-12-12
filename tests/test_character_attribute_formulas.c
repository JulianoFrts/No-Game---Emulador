#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdlib.h>

Bool RTRuntimeDataContextLoadArchive(RTRuntimeDataContextRef Context, Archive* Archive);
static void configure(RTRuntimeRef runtime) {
    Archive archive;
    const char *xml = "<cabal><char_newhp>"
        "<newhp bs=\"1\" bdelta=\"551\" /><newhp bs=\"2\" bdelta=\"402\" />"
        "<newhp bs=\"3\" bdelta=\"79\" /><newhp bs=\"4\" bdelta=\"184\" />"
        "<newhp bs=\"5\" bdelta=\"481\" /><newhp bs=\"6\" bdelta=\"320\" />"
        "<newhp bs=\"7\" bdelta=\"376\" /><newhp bs=\"8\" bdelta=\"210\" />"
        "<newhp bs=\"9\" bdelta=\"230\" /></char_newhp></cabal>";
    ArchiveLoadEmpty(&archive);
    assert(ArchiveParseFromSource(&archive, xml, (Int32)strlen(xml), true));
    assert(RTRuntimeDataContextLoadArchive(runtime->Context, &archive));
    ArchiveUnload(&archive);
    runtime->BattleStyleLevelFormulaData[0].BaseHP = 55;
    runtime->BattleStyleLevelFormulaData[0].DeltaHP = 30;
    runtime->BattleStyleLevelFormulaData[0].BaseMP = 20;
    runtime->BattleStyleLevelFormulaData[0].DeltaMP = 10;
    runtime->BattleStyleStatsFormulaData[0].HP[0] = 1;
    runtime->BattleStyleStatsFormulaData[0].HPSlopeID = 105;
    runtime->SlopeFormulaDataCount = 1;
    runtime->BattleStyleSlopeFormulaData[0].SlopeID = 105;
    runtime->BattleStyleSlopeFormulaData[0].SlopeCount = 1;
    runtime->BattleStyleSlopeFormulaData[0].Slopes[0].Slope = 790;
}
int main(void) {
    RTRuntimeRef runtime = RTRuntimeCreate(NULL, NULL);
    RTCharacterRef character = calloc(1, sizeof(*character));
    assert(character);
    configure(runtime);
    character->ClientVersion = 681;
    character->Info.Style.BattleStyle = 1;
    character->Info.Style.BattleRank = 10;
    character->Info.Level[0].Level = 200;
    character->Info.Skill.Rank = 10;
    character->Info.Stat[0] = 535;
    character->Info.Resource.DiffHP = 100;
    character->Info.Resource.DiffMP = 50;
    RTCharacterInitializeAttributes(runtime, character);
    /* EP42 client 0x1405047b8/0x14050486c and rank.enc, without equipment. */
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] == 2290);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] == 1029);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 2190);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] == 979);
    assert(RTCharacterResourceRankBonus(runtime, character, true) == 1216);
    assert(RTCharacterResourceRankBonus(runtime, character, false) == 810);
    /* INITIALIZE bases stay 1074/219: the EP42 client adds ranks exactly once. */
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] - RTCharacterResourceRankBonus(runtime, character, true) == 1074);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] - RTCharacterResourceRankBonus(runtime, character, false) == 219);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_CRITICAL_RATE] == 5);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_CRITICAL_RATE_MAX] == 50);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE] == 20);
    RTCharacterAddHP(runtime, character, 10000, true);
    RTCharacterAddMP(runtime, character, 10000, true);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 2290);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] == 1029);
    assert(character->Info.Resource.DiffHP == 0 && character->Info.Resource.DiffMP == 0);
    /* item.enc 1058/740 contribute 200 + 70 HP: the attached 2560 maximum. */
    runtime->ItemDataCount = 2;
    runtime->ItemData[0].ItemID = 1058;
    runtime->ItemData[0].ItemType = RUNTIME_ITEM_TYPE_EPAULET;
    runtime->ItemData[0].Options[0] = 1;
    runtime->ItemData[0].Options[1] = 200;
    runtime->ItemData[1].ItemID = 740;
    runtime->ItemData[1].ItemType = RUNTIME_ITEM_TYPE_AMULET;
    runtime->ItemData[1].Options[0] = 1;
    runtime->ItemData[1].Options[1] = 70;
    runtime->ItemData[1].Options[4] = 2;
    runtime->ItemData[1].Options[5] = 30;
    character->EquipmentInfo.Count = 2;
    character->EquipmentInfo.Slots[0].Item.ID = 1058;
    character->EquipmentInfo.Slots[0].SlotIndex = 6;
    character->EquipmentInfo.Slots[1].Item.ID = 740;
    character->EquipmentInfo.Slots[1].SlotIndex = 7;
    RTCharacterRefreshEquipmentAttributes(runtime, character);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] == 2560);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] == 1059);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 2290);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] == 1029);
    assert(character->Info.Resource.DiffHP == 270 && character->Info.Resource.DiffMP == 30);
    assert(RTCharacterInitializeResourceBase(runtime, character, true) == 1074);
    assert(RTCharacterInitializeResourceBase(runtime, character, false) == 219);
    /* Reloading the saved deficit keeps the same current value. */
    RTCharacterInitializeAttributes(runtime, character);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 2290);
    RTCharacterAddHP(runtime, character, 10000, true);
    RTCharacterAddMP(runtime, character, 10000, true);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 2560);
    character->EquipmentInfo.Count = 0;
    RTCharacterRefreshEquipmentAttributes(runtime, character);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 2290);
    assert(character->Info.Resource.DiffHP == 0);
    /* Rank one has no rank supplement, preserving level-one initial resources. */
    character->Info.Style.BattleRank = 1;
    character->Info.Skill.Rank = 1;
    character->Info.Level[0].Level = 1;
    character->Info.Stat[0] = 0;
    RTCharacterInitializeAttributes(runtime, character);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] == 55);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] == 20);
    /* Battle rank 7 excludes the new-HP term; rank 8 includes it with integer truncation. */
    character->Info.Style.BattleRank = 7;
    RTCharacterInitializeAttributes(runtime, character);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] == 55);
    character->Info.Style.BattleRank = 8;
    RTCharacterInitializeAttributes(runtime, character);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] == 55 + 239);
    /* The negotiated legacy profile keeps the existing maximum formula. */
    character->ClientVersion = 275;
    character->Info.Style.BattleRank = 10;
    character->Info.Skill.Rank = 10;
    character->Info.Level[0].Level = 200;
    character->Info.Stat[0] = 535;
    RTCharacterInitializeAttributes(runtime, character);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] == 1074);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] == 219);
    /* All nine EP42 classes, fixed examples from rank.enc and native formulas. */
    const int hp[] = {55,50,40,40,46,47,51,40,40};
    const int mp[] = {20,20,30,30,25,25,20,30,30};
    const int deltaHP[] = {30,30,20,20,25,25,25,20,20};
    const int deltaMP[] = {10,10,20,20,15,15,9,20,20};
    const int expectedHP[] = {1868,1753,1306,1383,1707,1590,1635,1402,1417};
    const int expectedMP[] = {1029,1029,1238,1238,1133,1133,1009,1238,1238};
    character->ClientVersion = 681;
    character->Info.Stat[0] = 0;
    for (int index = 0; index < 9; index++) {
        runtime->BattleStyleLevelFormulaData[index].BaseHP = hp[index];
        runtime->BattleStyleLevelFormulaData[index].BaseMP = mp[index];
        runtime->BattleStyleLevelFormulaData[index].DeltaHP = deltaHP[index];
        runtime->BattleStyleLevelFormulaData[index].DeltaMP = deltaMP[index];
        character->Info.Style.BattleStyle = (index+1)&7;
        character->Info.Style.ExtendedBattleStyle = (index+1)>>3;
        RTCharacterInitializeAttributes(runtime, character);
        assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] == expectedHP[index]);
        assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] == expectedMP[index]);
        character->Info.Level[0].Level = 1;
        character->Info.Skill.Rank = 1;
        character->Info.Style.BattleRank = 1;
        RTCharacterInitializeAttributes(runtime, character);
        assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] == hp[index]);
        assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] == mp[index]);
        character->Info.Level[0].Level = 200;
        character->Info.Skill.Rank = 10;
        character->Info.Style.BattleRank = 10;
    }
    /* Stellar STR contributes through the existing class slope without
     * changing the saved base STR or accumulating on repeated recalculation. */
    character->Info.Style.BattleStyle=1;character->Info.Style.ExtendedBattleStyle=0;
    RTCharacterInitializeAttributes(runtime,character);
    Int32 baselineHP=character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];
    runtime->Context->StellarGroupCount=1;runtime->Context->StellarGroupList[0].ID=1;
    runtime->Context->StellarGroupList[0].StellarLineCount=1;
    runtime->Context->StellarGroupList[0].StellarLineList[0].ID=1;
    runtime->Context->StellarSetGroupCount=1;runtime->Context->StellarSetGroupList[0].ID=1;
    runtime->Context->StellarSetGroupList[0].StellarSetLineCount=1;
    RTDataStellarSetLineRef stellarLine=&runtime->Context->StellarSetGroupList[0].StellarSetLineList[0];
    stellarLine->ID=1;stellarLine->StellarSetGradeCount=1;
    stellarLine->StellarSetGradeList[0].RequiredCount=4;
    character->StellarLinkInfo.Loaded=true;character->StellarLinkInfo.Count=1;
    character->StellarLinkInfo.Slots[0]=(struct _RTStellarLinkSlot){1,1,0,1,45,100,1};
    RTCharacterInitializeAttributes(runtime,character);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX]==baselineHP+79);
    RTCharacterInitializeAttributes(runtime,character);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX]==baselineHP+79 && character->Info.Stat[0]==0);
    character->StellarLinkInfo.Count=0;RTCharacterInitializeAttributes(runtime,character);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX]==baselineHP);
    free(character);
    RTRuntimeDestroy(runtime);
    return 0;
}
