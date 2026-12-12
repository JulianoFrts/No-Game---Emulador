#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "RuntimeLib/RuntimeLib.h"
#include "RuntimeLib/Myth.h"

Bool RTRuntimeDataContextLoadArchive(RTRuntimeDataContextRef Context, Archive* Archive);

static Void FillMxpTable(RTRuntimeDataContextRef Context) {
    Context->MythMxpDungeonCount = 3;
    Context->MythMxpDungeonList[0] = (struct _RTDataMythMxpDungeon){ .DungeonID = 4366, .HardMode = 0, .WeightExp = 680 };
    Context->MythMxpDungeonList[1] = (struct _RTDataMythMxpDungeon){ .DungeonID = 4263, .HardMode = 0, .WeightExp = 350 };
    Context->MythMxpDungeonList[2] = (struct _RTDataMythMxpDungeon){ .DungeonID = 4263, .HardMode = 1, .WeightExp = 350 };
}

static Void TestFormula(Void) {
    RTRuntimeDataContextRef Context = RTRuntimeDataContextCreate();
    FillMxpTable(Context);
    assert(RTCharacterMythExpForDungeon(Context, 4366, 0, 1000) == 6800);
    assert(RTCharacterMythExpForDungeon(Context, 4366, 0, 12345) == 83946);   /* 12345 x 680 / 100 */
    assert(RTCharacterMythExpForDungeon(Context, 4366, 0, 1) == 6);           /* resto truncado como no oficial */
    assert(RTCharacterMythExpForDungeon(Context, 4263, 1, 1000) == 3500);
    assert(RTCharacterMythExpForDungeon(Context, 4366, 1, 1000) == 0);        /* sem entrada no modo dificil */
    assert(RTCharacterMythExpForDungeon(Context, 4100, 0, 1000) == 0);        /* dungeon fora do Get_Mxp */
    assert(RTCharacterMythExpForDungeon(Context, 0, 0, 1000) == 0);           /* campo */
    UInt64 Big = UINT64_MAX / 10;
    assert(RTCharacterMythExpForDungeon(Context, 4366, 0, Big) == (Big / 100) * 680 + ((Big % 100) * 680) / 100);
    RTRuntimeDataContextDestroy(Context);
    printf("[PASS] MXP = EXP x W_EXP / 100 only inside Get_Mxp dungeons\n");
}

static RTRuntimeRef CreateRuntime(Void) {
    RTRuntimeRef Runtime = calloc(1, sizeof(struct _RTRuntime));
    assert(Runtime);
    Runtime->Context = RTRuntimeDataContextCreate();
    Runtime->Context->MythExpCount = 10;
    for (Int32 i = 0; i < 10; i++) {
        Runtime->Context->MythExpList[i].Level = i + 1;
        Runtime->Context->MythExpList[i].RequiredExp = 1000000ULL * (i + 1);
        Runtime->Context->MythExpList[i].Points = 3;
    }
    FillMxpTable(Runtime->Context);
    for (Int32 i = 0; i < RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX + 1; i++) {
        Runtime->BattleStyleLevelFormulaData[i].BaseHP = 100;
        Runtime->BattleStyleLevelFormulaData[i].BaseMP = 50;
    }
    return Runtime;
}

static Void TestMonsterExp(Void) {
    RTRuntimeRef Runtime = CreateRuntime();
    RTCharacterRef Character = calloc(1, sizeof(struct _RTCharacter));
    assert(Character);
    Character->ID.Serial = 77;
    Character->Info.Style.BattleStyle = 1;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 200;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level = 100;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp = 555;
    RTCharacterQuestFlagSet(Character, RUNTIME_CHARACTER_MYTH_QUEST_INDEX);
    Character->MythInfo.Level = 1;
    Character->Info.Position.WorldID = 40;

    /* Campo (sem instancia): nem MXP nem OXP */
    RTCharacterAddMonsterExp(Runtime, Character, 1000);
    assert(Character->MythInfo.Exp == 0);
    assert(Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp == 555);

    /* Dentro da Floresta do Desespero (4366): 1000 de EXP = 6800 MXP */
    Runtime->DungeonInstanceCount = 1;
    Runtime->Dungeons[0].WorldIndex = 40;
    Runtime->Dungeons[0].DungeonID = 4366;
    Runtime->Dungeons[0].CharacterCount = 1;
    Runtime->Dungeons[0].Characters[0].Serial = Character->ID.Serial;
    RTCharacterAddMonsterExp(Runtime, Character, 1000);
    assert(Character->MythInfo.Exp == 6800);
    assert(Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp == 555);

    /* Dungeon fora da lista */
    Runtime->Dungeons[0].DungeonID = 4100;
    RTCharacterAddMonsterExp(Runtime, Character, 1000);
    assert(Character->MythInfo.Exp == 6800);

    /* EXP generica (quest/elixir de EXP) no ONv 100 nao vira MXP */
    RTCharacterAddExp(Runtime, Character, 1000);
    assert(Character->MythInfo.Exp == 6800);
    printf("[PASS] monster EXP: MXP only in Get_Mxp dungeons, OXP never becomes MXP\n");
}

static Void TestRealData(CString MythPath, CString TablePath) {
    RTRuntimeDataContextRef Data = RTRuntimeDataContextCreate();
    RTRuntimeDataContextRef Rates = RTRuntimeDataContextCreate();
    Archive Archive;
    ArchiveLoadEmpty(&Archive);
    assert(ArchiveLoadFromFile(&Archive, MythPath, true));
    assert(RTRuntimeDataContextLoadArchive(Data, &Archive));
    ArchiveUnload(&Archive);
    ArchiveLoadEmpty(&Archive);
    assert(ArchiveLoadFromFile(&Archive, TablePath, false));
    assert(RTRuntimeDataContextLoadArchive(Rates, &Archive));
    ArchiveUnload(&Archive);

    Int32 Listed = 0;
    for (Int32 Mode = 0; Mode < Data->MythGetMxpModeCount; Mode++) Listed += Data->MythGetMxpModeList[Mode].MythGetMxpDungeonCount;
    assert(Data->MythGetMxpModeCount == 2 && Listed == 40);
    assert(Rates->MythMxpDungeonCount == 40);
    assert(RTCharacterMythValidateMxpDungeons(Data, Rates));
    assert(RTCharacterMythExpForDungeon(Rates, 4366, 0, 100) == 680);   /* CabalOVA */
    assert(RTCharacterMythExpForDungeon(Rates, 4385, 0, 100) == 516);   /* EP42 novo: media das 27 */
    assert(RTCharacterMythExpForDungeon(Rates, 4220, 1, 100) == 108);   /* modo dificil */

    /* Uma dungeon do Get_Mxp sem W_EXP invalida a tabela */
    Rates->MythMxpDungeonList[0].DungeonID = 1;
    assert(!RTCharacterMythValidateMxpDungeons(Data, Rates));
    RTRuntimeDataContextDestroy(Data);
    RTRuntimeDataContextDestroy(Rates);
    printf("[PASS] myth_mxp_dungeons.xml covers the 40 Get_Mxp entries of Myth.enc EP42\n");
}

int main(int argc, char** argv) {
    if (argc == 3) {
        TestRealData(argv[1], argv[2]);
        return 0;
    }
    TestFormula();
    TestMonsterExp();
    printf("ALL MYTH MXP TESTS PASSED\n");
    return 0;
}
