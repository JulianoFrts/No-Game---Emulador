#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "RuntimeLib/RuntimeLib.h"
#include "RuntimeLib/Myth.h"
#include "MythInitialize.h"

Bool RTRuntimeDataContextLoadArchive(RTRuntimeDataContextRef Context, Archive* Archive);

#define FRAME_LENGTH 0x34c3U

/* Barra do cliente (CabalMain 0x1402240d4 / 0x14021ca84): (Exp - Base(MNv)) / Req(MNv), em milesimos de % */
static Int64 ClientPercentMilli(RTRuntimeDataContextRef Context, Int32 Level, UInt64 Exp) {
    Int64 Base = (Int64)RTCharacterGetMythCumulativeBaseExp(Context, Level, 0);
    Int64 Req = (Int64)RTCharacterGetMythScaledReqExp(Context, Level, 0);
    return ((Int64)Exp - Base) * 100000 / Req;
}

int main(int argc, char** argv) {
    assert(argc == 2);
    RTRuntimeRef Runtime = calloc(1, sizeof(struct _RTRuntime));
    assert(Runtime);
    Runtime->Context = RTRuntimeDataContextCreate();
    Archive Archive;
    ArchiveLoadEmpty(&Archive);
    assert(ArchiveLoadFromFile(&Archive, argv[1], true));
    assert(RTRuntimeDataContextLoadArchive(Runtime->Context, &Archive));
    ArchiveUnload(&Archive);
    for (Int32 i = 0; i < RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX + 1; i++) {
        Runtime->BattleStyleLevelFormulaData[i].BaseHP = 100;
        Runtime->BattleStyleLevelFormulaData[i].BaseMP = 50;
    }

    /* Conta do relato: MNv 9 com 0 no cliente = -776,655% */
    assert(RTCharacterGetMythCumulativeBaseExp(Runtime->Context, 9, 0) == 385791548320ULL);
    assert(RTCharacterGetMythScaledReqExp(Runtime->Context, 9, 0) == 49673497940ULL);
    assert(ClientPercentMilli(Runtime->Context, 9, 0) == -776654);

    /* Estado atual do personagem 1 no banco (myth_data, 20/11): MNv 9, MXP acumulado 414.168.342.248 */
    RTCharacterRef Character = calloc(1, sizeof(struct _RTCharacter));
    assert(Character);
    Character->Info.Style.BattleStyle = 1;
    Character->MythInfo.Level = 9;
    Character->MythInfo.Exp = 414168342248ULL;
    Character->MythInfo.Points = 30;
    assert(!RTCharacterNormalizeMythState(Runtime, Character) || Character->MythInfo.Exp == 414168342248ULL);
    assert(Character->MythInfo.Exp == 414168342248ULL);

    UInt8* Frame = calloc(1, 65535);
    assert(Frame);
    UInt32 Length = MythWriteInitialize(Runtime->Context, &Character->MythInfo, Frame, FRAME_LENGTH, 65535);
    assert(Length == FRAME_LENGTH);
    Int32 Level = 0;
    UInt64 Exp = 0;
    memcpy(&Level, Frame + 0x2fc8, sizeof(Level));
    memcpy(&Exp, Frame + 0x2fcc, sizeof(Exp));
    assert(Level == 9 && Exp == 414168342248ULL);
    assert(ClientPercentMilli(Runtime->Context, Level, Exp) == 57126);   /* 28.376.793.928 / 49.673.497.940 = 57,1266% */
    printf("[PASS] INITIALIZE writes cumulative MXP: MNv 9 bar = 57.127%%\n");

    /* Formato antigo (resto dentro do nivel, 0 logo apos subir) e migrado para o acumulado: barra em 0%, nunca negativa */
    Character->MythInfo.Exp = 0;
    assert(RTCharacterNormalizeMythState(Runtime, Character));
    assert(Character->MythInfo.Exp == 385791548320ULL);
    memset(Frame, 0, 65535);
    MythWriteInitialize(Runtime->Context, &Character->MythInfo, Frame, FRAME_LENGTH, 65535);
    memcpy(&Exp, Frame + 0x2fcc, sizeof(Exp));
    assert(ClientPercentMilli(Runtime->Context, 9, Exp) == 0);

    /* Qualquer resto antigo vira Base + resto */
    Character->MythInfo.Exp = 28376793928ULL;
    assert(RTCharacterNormalizeMythState(Runtime, Character));
    assert(Character->MythInfo.Exp == 414168342248ULL);
    printf("[PASS] legacy in-level MXP migrates to cumulative, bar never negative\n");

    /* MNv 0 (Mitico nao liberado): bloco nao e escrito */
    Character->MythInfo.Level = 0;
    memset(Frame, 0, 65535);
    assert(MythWriteInitialize(Runtime->Context, &Character->MythInfo, Frame, FRAME_LENGTH, 65535) == FRAME_LENGTH);
    memcpy(&Level, Frame + 0x2fc8, sizeof(Level));
    assert(Level == 0);
    printf("ALL MYTH INITIALIZE TESTS PASSED\n");
    return 0;
}
