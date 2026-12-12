#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "RuntimeLib/RuntimeLib.h"
#include "RuntimeLib/Myth.h"

Bool RTRuntimeDataContextLoadArchive(RTRuntimeDataContextRef Context, Archive* Archive);

/* Bilhete fixo ou sequencial: percorre todos os bilhetes de 0..Bound-1 */
struct _Tickets { UInt32 Next; Bool Fail; };
static Bool SequentialDraw(Void* Context, UInt32 Bound, UInt32* Ticket) {
    struct _Tickets* Tickets = Context;
    if (Tickets->Fail) return false;
    *Ticket = Tickets->Next++ % Bound;
    return true;
}

static RTRuntimeRef CreateRuntime(Void) {
    RTRuntimeRef Runtime = calloc(1, sizeof(struct _RTRuntime));
    assert(Runtime);
    Runtime->Context = RTRuntimeDataContextCreate();
    assert(Runtime->Context);
    for (Int32 i = 0; i < RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX + 1; i++) {
        Runtime->BattleStyleLevelFormulaData[i].BaseHP = 100;
        Runtime->BattleStyleLevelFormulaData[i].BaseMP = 50;
    }
    return Runtime;
}

/* Myth.enc minimo: pagina 0, slot 1, forcas 211 (1..16) e 1 (10..35), tier 74 com graus 1..4 */
static Void FillMythFixture(RTRuntimeDataContextRef Data) {
    Data->MythSlotPageCount = 1;
    Data->MythSlotPageList[0].MasteryIndex = 0;
    Data->MythSlotPageList[0].MythSlotInfoCount = 1;
    Data->MythSlotPageList[0].MythSlotInfoList[0] = (struct _RTDataMythSlotInfo){ .SlotIndex = 1, .CostPoint = 3, .RestoreCost = 22 };
    Data->MythSlotValueCount = 1;
    Data->MythSlotValueList[0].SlotIndex = 1;
    Data->MythSlotValueList[0].MythSlotForceValueCount = 2;
    Data->MythSlotValueList[0].MythSlotForceValueList[0] = (struct _RTDataMythSlotForceValue){ .ForceID = 211, .ValueType = 1, .MinValue = 1, .MaxValue = 16 };
    Data->MythSlotValueList[0].MythSlotForceValueList[1] = (struct _RTDataMythSlotForceValue){ .ForceID = 1, .ValueType = 1, .MinValue = 10, .MaxValue = 35 };
    Data->MythOptTierCount = 1;
    Data->MythOptTierList[0].Tier = 74;
    Data->MythOptTierList[0].MythOptTierInfoCount = 4;
    for (Int32 i = 0; i < 4; i++) Data->MythOptTierList[0].MythOptTierInfoList[i] = (struct _RTDataMythOptTierInfo){ .Level = i + 1, .Point = 100 * (i + 1) };
}

/* Pool com pesos 1,2,3,4: 10 bilhetes no total */
static Void FillRollFixture(RTRuntimeDataContextRef Rates) {
    Rates->MythRollSlotCount = 1;
    Rates->MythRollSlotList[0] = (struct _RTDataMythRollSlot){ .PageIndex = 0, .SlotIndex = 1, .PoolIndex = 7 };
    Rates->MythRollPoolCount = 1;
    Rates->MythRollPoolList[0].ID = 7;
    Rates->MythRollPoolList[0].MythRollEntryCount = 4;
    Rates->MythRollPoolList[0].MythRollEntryList[0] = (struct _RTDataMythRollEntry){ .ForceID = 211, .Value = 1, .ValueType = 1, .Tier = 74, .Grade = 1, .Weight = 1 };
    Rates->MythRollPoolList[0].MythRollEntryList[1] = (struct _RTDataMythRollEntry){ .ForceID = 211, .Value = 9, .ValueType = 1, .Tier = 74, .Grade = 2, .Weight = 2 };
    Rates->MythRollPoolList[0].MythRollEntryList[2] = (struct _RTDataMythRollEntry){ .ForceID = 1, .Value = 20, .ValueType = 1, .Tier = 74, .Grade = 3, .Weight = 3 };
    Rates->MythRollPoolList[0].MythRollEntryList[3] = (struct _RTDataMythRollEntry){ .ForceID = 1, .Value = 35, .ValueType = 1, .Tier = 74, .Grade = 4, .Weight = 4 };
}

static RTCharacterRef CreateMythCharacter(Void) {
    RTCharacterRef Character = calloc(1, sizeof(struct _RTCharacter));
    assert(Character);
    Character->Info.Style.BattleStyle = 1;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 200;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level = 100;
    Character->MythInfo.Level = 1;
    Character->MythInfo.Points = 1000;
    return Character;
}

static Void TestValidation(Void) {
    RTRuntimeDataContextRef Data = RTRuntimeDataContextCreate();
    RTRuntimeDataContextRef Rates = RTRuntimeDataContextCreate();
    FillMythFixture(Data);
    FillRollFixture(Rates);
    assert(RTCharacterMythValidateRollPool(Data, Rates));

    Rates->MythRollPoolList[0].MythRollEntryList[0].ForceID = 999;      /* forca fora do Value_info */
    assert(!RTCharacterMythValidateRollPool(Data, Rates));
    FillRollFixture(Rates);
    Rates->MythRollPoolList[0].MythRollEntryList[3].Value = 36;         /* acima do Max_value */
    assert(!RTCharacterMythValidateRollPool(Data, Rates));
    FillRollFixture(Rates);
    Rates->MythRollPoolList[0].MythRollEntryList[3].Grade = 5;          /* grau sem Tier_Info */
    assert(!RTCharacterMythValidateRollPool(Data, Rates));
    FillRollFixture(Rates);
    Rates->MythRollPoolList[0].MythRollEntryList[1].ValueType = 2;      /* tipo de valor diferente */
    assert(!RTCharacterMythValidateRollPool(Data, Rates));
    FillRollFixture(Rates);
    Rates->MythRollSlotList[0].PoolIndex = 8;                           /* slot sem pool */
    assert(!RTCharacterMythValidateRollPool(Data, Rates));
    FillRollFixture(Rates);
    for (Int32 i = 0; i < 4; i++) Rates->MythRollPoolList[0].MythRollEntryList[i].Weight = 0;
    assert(!RTCharacterMythValidateRollPool(Data, Rates));

    RTRuntimeDataContextDestroy(Data);
    RTRuntimeDataContextDestroy(Rates);
    printf("[PASS] myth roll pool validation rejects inconsistent rows\n");
}

static Void TestLearnUsesOfficialRows(Void) {
    RTRuntimeRef Runtime = CreateRuntime();
    FillMythFixture(Runtime->Context);
    RTCharacterRef Character = CreateMythCharacter();
    struct _Tickets Tickets = { 0 };
    RTCharacterMythSetDraw(SequentialDraw, &Tickets);

    /* Sem pool instalado: recusa sem gastar pontos */
    assert(!RTCharacterMythLearnSlot(Runtime, Character, 0, 1));
    assert(Character->MythInfo.Points == 1000 && Character->MythInfo.SlotCount == 0);

    FillRollFixture(Runtime->Context);
    /* Falha do RNG: recusa sem gastar pontos */
    Tickets.Fail = true;
    assert(!RTCharacterMythLearnSlot(Runtime, Character, 0, 1));
    assert(Character->MythInfo.Points == 1000 && Character->MythInfo.SlotCount == 0);
    Tickets.Fail = false;

    /* 10 bilhetes = cobertura exata da tabela: cada linha sai exatamente "peso" vezes */
    Int32 Counts[4] = { 0 };
    for (Int32 Roll = 0; Roll < 10; Roll++) {
        assert(RTCharacterMythLearnSlot(Runtime, Character, 0, 1));
        const struct _RTMythSlot* Slot = &Character->MythInfo.Slots[0];
        assert(Character->MythInfo.SlotCount == 1);
        assert(Slot->Tier == 74 && Slot->Grade >= 1 && Slot->Grade <= 4);
        const struct _RTDataMythRollEntry* Expected = &Runtime->Context->MythRollPoolList[0].MythRollEntryList[Slot->Grade - 1];
        assert(Slot->ForceID == (UInt32)Expected->ForceID && Slot->Value == Expected->Value);
        Counts[Slot->Grade - 1]++;
    }
    assert(Counts[0] == 1 && Counts[1] == 2 && Counts[2] == 3 && Counts[3] == 4);
    assert(Character->MythInfo.Points == 1000 - 10 * 3);
    assert(Character->MythInfo.HasRestoreSlot == 1);

    /* Bilhetes nas bordas: 0 -> linha 1, 1 -> linha 2, 9 -> linha 4 */
    Tickets.Next = 0;
    assert(RTCharacterMythLearnSlot(Runtime, Character, 0, 1) && Character->MythInfo.Slots[0].Grade == 1);
    assert(RTCharacterMythLearnSlot(Runtime, Character, 0, 1) && Character->MythInfo.Slots[0].Grade == 2);
    Tickets.Next = 9;
    assert(RTCharacterMythLearnSlot(Runtime, Character, 0, 1) && Character->MythInfo.Slots[0].Grade == 4);

    RTCharacterMythSetDraw(NULL, NULL);
    printf("[PASS] myth slot learning draws one official row (force, value, tier, grade)\n");
}

/* Estigma: Open_Slot 1 (so o slot 1); grau 0->1 custa 5, 1->2 custa 3, grau 2 e o maximo (Open_value 0) */
static Void TestStigma(Void) {
    RTRuntimeRef Runtime = CreateRuntime();
    FillMythFixture(Runtime->Context);
    FillRollFixture(Runtime->Context);
    RTRuntimeDataContextRef Context = Runtime->Context;
    Context->MythStigmaCondCount = 1;
    Context->MythStigmaCondList[0].OpenSlot = 1;
    Context->MythStigmaInfoCount = 3;
    Context->MythStigmaInfoList[0] = (struct _RTDataMythStigmaInfo){ .StigmaGrade = 0, .OpenValue = 5, .BonusPoint = 0 };
    Context->MythStigmaInfoList[1] = (struct _RTDataMythStigmaInfo){ .StigmaGrade = 1, .OpenValue = 3, .BonusPoint = 10 };
    Context->MythStigmaInfoList[2] = (struct _RTDataMythStigmaInfo){ .StigmaGrade = 2, .OpenValue = 0, .BonusPoint = 15 };
    struct _Tickets Tickets = { 0 };
    RTCharacterMythSetDraw(SequentialDraw, &Tickets);
    RTCharacterRef Character = CreateMythCharacter();

    /* O slot que completa a arvore nao conta: o Estigma abre depois dele */
    assert(RTCharacterMythLearnSlot(Runtime, Character, 0, 1));
    assert(Character->MythInfo.StigmaGrade == 0 && Character->MythInfo.StigmaExp == 0);
    assert(RTCharacterMythLearnSlot(Runtime, Character, 0, 1));          /* +3 */
    assert(Character->MythInfo.StigmaGrade == 0 && Character->MythInfo.StigmaExp == 3);
    assert(RTCharacterMythLearnSlot(Runtime, Character, 0, 1));          /* 6 >= 5 -> grau 1, sobra 1 */
    assert(Character->MythInfo.StigmaGrade == 1 && Character->MythInfo.StigmaExp == 1);
    Int32 HolyWithoutBonus = Character->MythInfo.HolyPower - 10;
    assert(RTCharacterMythLearnSlot(Runtime, Character, 0, 1));          /* 4 >= 3 -> grau 2 (maximo), sobra 1 */
    assert(Character->MythInfo.StigmaGrade == 2 && Character->MythInfo.StigmaExp == 1);
    assert(RTCharacterMythLearnSlot(Runtime, Character, 0, 1));
    assert(Character->MythInfo.StigmaGrade == 2);
    Int32 Tier = Character->MythInfo.Slots[0].Grade;
    assert(Character->MythInfo.HolyPower == 100 * Tier + 15);            /* Opt_Tier (100 x grau) + bonus do grau 2 */
    (void)HolyWithoutBonus;

    /* Estado antigo (Estigma sem a arvore completa) e zerado na normalizacao */
    Context->MythStigmaCondList[0].OpenSlot = 2;
    Character->MythInfo.StigmaGrade = 2;
    Character->MythInfo.StigmaExp = 7;
    assert(RTCharacterNormalizeMythState(Runtime, Character));
    assert(Character->MythInfo.StigmaGrade == 0 && Character->MythInfo.StigmaExp == 0);
    assert(Character->MythInfo.HolyPower == 100 * Tier);

    RTCharacterMythSetDraw(NULL, NULL);
    printf("[PASS] stigma counts only MPT spent after all slots, grades cost Open_value, bonus enters holy power\n");
}

/* Patente: cumulativa por Poder Sagrado, e cai junto quando o Poder Sagrado cai */
static Void TestRank(Void) {
    RTRuntimeRef Runtime = CreateRuntime();
    RTRuntimeDataContextRef Context = Runtime->Context;
    Context->MythGradeInfoCount = 3;
    Context->MythGradeInfoList[0] = (struct _RTDataMythGradeInfo){ .GradeID = 1, .GradePoint = 0, .ForceID = 1, .Value = 50 };
    Context->MythGradeInfoList[1] = (struct _RTDataMythGradeInfo){ .GradeID = 2, .GradePoint = 4000, .ForceID = 1, .Value = 30 };
    Context->MythGradeInfoList[2] = (struct _RTDataMythGradeInfo){ .GradeID = 3, .GradePoint = 7000, .ForceID = 1, .Value = 100 };
    RTCharacterRef Character = CreateMythCharacter();
    static const Int32 Holy[] = { 295, 4000, 6999, 7000, 3999 };
    static const Int32 Hp[] = { 50, 80, 80, 180, 50 };
    for (Int32 Index = 0; Index < 5; Index++) {
        memset(Character->Attributes.Values, 0, sizeof(Character->Attributes.Values));
        Character->MythInfo.HolyPower = Holy[Index];
        RTCharacterApplyMythAttributes(Runtime, Character);
        assert(Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] == Hp[Index]);
    }
    printf("[PASS] myth rank (Serafim, Querubim...) is cumulative and drops with holy power\n");
}

static Void TestRealData(CString MythPath, CString PoolPath) {
    RTRuntimeDataContextRef Data = RTRuntimeDataContextCreate();
    RTRuntimeDataContextRef Rates = RTRuntimeDataContextCreate();
    Archive Archive;
    ArchiveLoadEmpty(&Archive);
    assert(ArchiveLoadFromFile(&Archive, MythPath, true)); /* mesmo modo do RuntimeDataLoader para .enc */
    assert(RTRuntimeDataContextLoadArchive(Data, &Archive));
    ArchiveUnload(&Archive);
    ArchiveLoadEmpty(&Archive);
    assert(ArchiveLoadFromFile(&Archive, PoolPath, false));
    assert(RTRuntimeDataContextLoadArchive(Rates, &Archive));
    ArchiveUnload(&Archive);

    assert(Rates->MythRollSlotCount == 78);
    assert(Rates->MythRollPoolCount == 43);
    Int32 Entries = 0;
    for (Int32 Pool = 0; Pool < Rates->MythRollPoolCount; Pool++) {
        Int64 Total = 0;
        for (Int32 Entry = 0; Entry < Rates->MythRollPoolList[Pool].MythRollEntryCount; Entry++) {
            Total += Rates->MythRollPoolList[Pool].MythRollEntryList[Entry].Weight;
        }
        assert(Total == 1000000);
        Entries += Rates->MythRollPoolList[Pool].MythRollEntryCount;
    }
    assert(Entries == 1373);
    assert(RTCharacterMythValidateRollPool(Data, Rates));

    /* Pool 0 (slot 1), forca 211: valores oficiais nao lineares e grau 4 o mais provavel */
    RTDataMythRollPoolRef Pool0 = RTRuntimeDataMythRollPoolGet(Rates, 0);
    assert(Pool0);
    static const Int32 Values[10] = { 1, 2, 3, 4, 5, 6, 7, 9, 12, 16 };
    static const Int32 Weights[10] = { 10000, 20000, 30000, 40000, 30000, 30000, 20000, 10000, 6000, 4000 };
    for (Int32 Index = 0; Index < 10; Index++) {
        RTDataMythRollEntryRef Entry = &Pool0->MythRollEntryList[Index];
        assert(Entry->ForceID == 211 && Entry->Grade == Index + 1);
        assert(Entry->Value == Values[Index] && Entry->Weight == Weights[Index]);
    }

    RTRuntimeDataContextDestroy(Data);
    RTRuntimeDataContextDestroy(Rates);
    printf("[PASS] official myth option pool: 78 slots, 43 pools, 1373 rows, valid against Myth.enc EP42\n");
}

int main(int argc, char** argv) {
    if (argc == 3) {
        TestRealData(argv[1], argv[2]);
        return 0;
    }
    TestValidation();
    TestLearnUsesOfficialRows();
    TestStigma();
    TestRank();
    printf("ALL MYTH ROLL POOL TESTS PASSED\n");
    return 0;
}
