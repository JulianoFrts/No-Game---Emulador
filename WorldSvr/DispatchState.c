#include "DispatchState.h"
#include "RuntimeLib/Runtime.h"
#include "RuntimeLib/Character.h"
#include "DatabaseConnection.h"
#include <errno.h>
#include <stdlib.h>

#ifdef CABAL_DATABASE_POSTGRESQL
/* Colunas de cada missao em character_dispatch.missions (a ordem esta na 0084) */
#define DISPATCH_MISSION_NUMBERS 23
/* Laboratorio (0085): categoria, slot e nivel; categoria, slot, progresso e hora; categoria e pet */
#define DISPATCH_LAB_LEVEL_NUMBERS 3
#define DISPATCH_RESEARCH_NUMBERS 4
#define DISPATCH_SUPPORT_NUMBERS 2
/* Buffs (0086): fim e renovacao automatica de cada buff e os itens dos slots de pocao */
#define DISPATCH_BUFF_NUMBERS (2 * RUNTIME_DISPATCH_BUFF_COUNT + RUNTIME_DISPATCH_POTION_SLOT_COUNT)
/* Loja (0089): id da oferta, hora em que a contagem zera e quantidade comprada */
#define DISPATCH_PURCHASE_NUMBERS 3
#define DISPATCH_LAB_LEVELS_MAX (RUNTIME_DISPATCH_LAB_CATEGORY_COUNT * RUNTIME_DISPATCH_LAB_SLOT_COUNT)
#define DISPATCH_NUMBER_TEXT_SIZE 21 /* 20 digitos e o separador */

static PGconn* DispatchDatabase(Void) {
    static PGconn* DB;
    if (DB && PQstatus(DB) != CONNECTION_OK) { PQfinish(DB); DB = NULL; }
    if (!DB) DB = ServerOptionsConnectDatabase("cabal-dispatch");
    return DB && PQstatus(DB) == CONNECTION_OK ? DB : NULL;
}

/* Le de 0 a Capacity numeros separados por virgula. -1 = texto invalido */
static Int32 DispatchParseNumbers(const Char* Text, Int32 Capacity, Int64* Out) {
    Int32 Count = 0;
    if (!Text) return -1;
    while (*Text) {
        if (Count >= Capacity || *Text < '0' || *Text > '9') return -1;
        Char* End = NULL;
        errno = 0;
        long long Value = strtoll(Text, &End, 10);
        if (errno || Value < 0 || (*End && *End != ',')) return -1;
        Out[Count++] = Value;
        if (!*End) break;
        Text = End + 1;
        if (!*Text) return -1;
    }
    return Count;
}

static Bool DispatchParseNumber(const Char* Text, Int64 Max, Int64* Out) {
    return DispatchParseNumbers(Text, 1, Out) == 1 && *Out <= Max;
}

/* Texto "{a,b,...}" alocado; quem chama libera */
static Char* DispatchFormatArray(const Int64* Values, Int32 Count) {
    size_t Capacity = (size_t)Count * DISPATCH_NUMBER_TEXT_SIZE + 3, Length = 1;
    Char* Text = malloc(Capacity);
    if (!Text) return NULL;
    Text[0] = '{';
    for (Int32 Index = 0; Index < Count; Index++) {
        Length += (size_t)snprintf(Text + Length, Capacity - Length, "%s%lld", Index ? "," : "", (long long)Values[Index]);
    }
    snprintf(Text + Length, Capacity - Length, "}");
    return Text;
}

static Bool DispatchReadMission(const Int64* In, struct _RTDispatchMission* Mission) {
    for (Int32 Index = 0; Index < 6; Index++) if (In[Index] > UINT8_MAX) return false;
    Mission->Map = (UInt8)In[0];
    Mission->Slot = (UInt8)In[1];
    Mission->Grade = (UInt8)In[2];
    Mission->Type = (UInt8)In[3];
    Mission->TimeIndex = (UInt8)In[4];
    Mission->ConditionMask = (UInt8)In[5];
    for (Int32 Index = 0; Index < RUNTIME_DISPATCH_CONDITION_COUNT; Index++) {
        if (In[6 + 2 * Index] > INT32_MAX || In[7 + 2 * Index] > INT32_MAX) return false;
        Mission->Conditions[Index].Value1 = (Int32)In[6 + 2 * Index];
        Mission->Conditions[Index].Value2 = (Int32)In[7 + 2 * Index];
    }
    for (Int32 Index = 0; Index < RUNTIME_DISPATCH_MAX_PETS; Index++) {
        if (In[16 + Index] > UINT32_MAX) return false;
        Mission->Pets[Index] = (UInt32)In[16 + Index];
    }
    Mission->EndTime = In[21];
    Mission->RestEndTime = In[22];
    return true;
}

static Void DispatchWriteMission(Int64* Out, const struct _RTDispatchMission* Mission) {
    Out[0] = Mission->Map;
    Out[1] = Mission->Slot;
    Out[2] = Mission->Grade;
    Out[3] = Mission->Type;
    Out[4] = Mission->TimeIndex;
    Out[5] = Mission->ConditionMask;
    for (Int32 Index = 0; Index < RUNTIME_DISPATCH_CONDITION_COUNT; Index++) {
        Out[6 + 2 * Index] = Mission->Conditions[Index].Value1;
        Out[7 + 2 * Index] = Mission->Conditions[Index].Value2;
    }
    for (Int32 Index = 0; Index < RUNTIME_DISPATCH_MAX_PETS; Index++) Out[16 + Index] = Mission->Pets[Index];
    Out[21] = Mission->EndTime;
    Out[22] = Mission->RestEndTime;
}

static Bool DispatchReadLab(const Char* LevelsText, const Char* ResearchesText, const Char* SupportText, struct _RTDispatchInfo* Info) {
    Int64 Levels[DISPATCH_LAB_LEVELS_MAX * DISPATCH_LAB_LEVEL_NUMBERS];
    Int64 Researches[RUNTIME_DISPATCH_MAX_RESEARCHES * DISPATCH_RESEARCH_NUMBERS];
    Int64 Support[RUNTIME_DISPATCH_MAX_SUPPORT_PETS * DISPATCH_SUPPORT_NUMBERS];
    const Int32 LevelNumbers = DispatchParseNumbers(LevelsText, DISPATCH_LAB_LEVELS_MAX * DISPATCH_LAB_LEVEL_NUMBERS, Levels);
    const Int32 ResearchNumbers = DispatchParseNumbers(ResearchesText, RUNTIME_DISPATCH_MAX_RESEARCHES * DISPATCH_RESEARCH_NUMBERS, Researches);
    const Int32 SupportNumbers = DispatchParseNumbers(SupportText, RUNTIME_DISPATCH_MAX_SUPPORT_PETS * DISPATCH_SUPPORT_NUMBERS, Support);
    if (LevelNumbers < 0 || LevelNumbers % DISPATCH_LAB_LEVEL_NUMBERS || ResearchNumbers < 0 || ResearchNumbers % DISPATCH_RESEARCH_NUMBERS ||
        SupportNumbers < 0 || SupportNumbers % DISPATCH_SUPPORT_NUMBERS) return false;

    for (Int32 Index = 0; Index < LevelNumbers; Index += DISPATCH_LAB_LEVEL_NUMBERS) {
        const Int64* In = &Levels[Index];
        if (In[0] >= RUNTIME_DISPATCH_LAB_CATEGORY_COUNT || In[1] >= RUNTIME_DISPATCH_LAB_SLOT_COUNT || In[2] > UINT8_MAX) return false;
        Info->LabLevels[In[0]][In[1]] = (UInt8)In[2];
    }
    Info->ResearchCount = ResearchNumbers / DISPATCH_RESEARCH_NUMBERS;
    for (Int32 Index = 0; Index < Info->ResearchCount; Index++) {
        const Int64* In = &Researches[Index * DISPATCH_RESEARCH_NUMBERS];
        if (In[0] > UINT8_MAX || In[1] > UINT8_MAX) return false;
        Info->Researches[Index].Category = (UInt8)In[0];
        Info->Researches[Index].Slot = (UInt8)In[1];
        Info->Researches[Index].Progress = In[2];
        Info->Researches[Index].UpdateTime = In[3];
    }
    Info->SupportPetCount = SupportNumbers / DISPATCH_SUPPORT_NUMBERS;
    for (Int32 Index = 0; Index < Info->SupportPetCount; Index++) {
        const Int64* In = &Support[Index * DISPATCH_SUPPORT_NUMBERS];
        if (In[0] > UINT8_MAX || In[1] > UINT32_MAX) return false;
        Info->SupportPets[Index].Category = (UInt8)In[0];
        Info->SupportPets[Index].Pet = (UInt32)In[1];
    }
    return true;
}

static Char* DispatchFormatLabLevels(const struct _RTDispatchInfo* Info) {
    Int64 Values[DISPATCH_LAB_LEVELS_MAX * DISPATCH_LAB_LEVEL_NUMBERS];
    Int32 Count = 0;
    for (Int32 Category = 0; Category < RUNTIME_DISPATCH_LAB_CATEGORY_COUNT; Category++) {
        for (Int32 Slot = 0; Slot < RUNTIME_DISPATCH_LAB_SLOT_COUNT; Slot++) {
            if (!Info->LabLevels[Category][Slot]) continue;
            Values[Count++] = Category;
            Values[Count++] = Slot;
            Values[Count++] = Info->LabLevels[Category][Slot];
        }
    }
    return DispatchFormatArray(Values, Count);
}

static Char* DispatchFormatResearches(const struct _RTDispatchInfo* Info) {
    Int64 Values[RUNTIME_DISPATCH_MAX_RESEARCHES * DISPATCH_RESEARCH_NUMBERS];
    Int32 Count = 0;
    for (Int32 Index = 0; Index < Info->ResearchCount; Index++) {
        Values[Count++] = Info->Researches[Index].Category;
        Values[Count++] = Info->Researches[Index].Slot;
        Values[Count++] = Info->Researches[Index].Progress;
        Values[Count++] = Info->Researches[Index].UpdateTime;
    }
    return DispatchFormatArray(Values, Count);
}

static Char* DispatchFormatSupportPets(const struct _RTDispatchInfo* Info) {
    Int64 Values[RUNTIME_DISPATCH_MAX_SUPPORT_PETS * DISPATCH_SUPPORT_NUMBERS];
    Int32 Count = 0;
    for (Int32 Index = 0; Index < Info->SupportPetCount; Index++) {
        Values[Count++] = Info->SupportPets[Index].Category;
        Values[Count++] = Info->SupportPets[Index].Pet;
    }
    return DispatchFormatArray(Values, Count);
}

static Bool DispatchReadBuffs(const Char* Text, struct _RTDispatchInfo* Info) {
    Int64 Values[DISPATCH_BUFF_NUMBERS];
    if (DispatchParseNumbers(Text, DISPATCH_BUFF_NUMBERS, Values) != DISPATCH_BUFF_NUMBERS) return false;
    for (Int32 Kind = 0; Kind < RUNTIME_DISPATCH_BUFF_COUNT; Kind++) {
        Info->BuffEndTimes[Kind] = Values[2 * Kind];
        Info->BuffAutoRenew[Kind] = Values[2 * Kind + 1] != 0;
    }
    for (Int32 Slot = 0; Slot < RUNTIME_DISPATCH_POTION_SLOT_COUNT; Slot++) {
        const Int64 Item = Values[2 * RUNTIME_DISPATCH_BUFF_COUNT + Slot];
        if (Item > INT32_MAX) return false;
        Info->PotionItems[Slot] = (Int32)Item;
    }
    return true;
}

static Char* DispatchFormatBuffs(const struct _RTDispatchInfo* Info) {
    Int64 Values[DISPATCH_BUFF_NUMBERS];
    for (Int32 Kind = 0; Kind < RUNTIME_DISPATCH_BUFF_COUNT; Kind++) {
        Values[2 * Kind] = Info->BuffEndTimes[Kind];
        Values[2 * Kind + 1] = Info->BuffAutoRenew[Kind] ? 1 : 0;
    }
    for (Int32 Slot = 0; Slot < RUNTIME_DISPATCH_POTION_SLOT_COUNT; Slot++) {
        Values[2 * RUNTIME_DISPATCH_BUFF_COUNT + Slot] = Info->PotionItems[Slot];
    }
    return DispatchFormatArray(Values, DISPATCH_BUFF_NUMBERS);
}

static Bool DispatchReadShop(const Char* Text, struct _RTDispatchInfo* Info) {
    Int64 Values[RUNTIME_DISPATCH_SHOP_MAX_OFFERS * DISPATCH_PURCHASE_NUMBERS];
    const Int32 Numbers = DispatchParseNumbers(Text, RUNTIME_DISPATCH_SHOP_MAX_OFFERS * DISPATCH_PURCHASE_NUMBERS, Values);
    if (Numbers < 0 || Numbers % DISPATCH_PURCHASE_NUMBERS) return false;
    Info->ShopPurchaseCount = Numbers / DISPATCH_PURCHASE_NUMBERS;
    for (Int32 Index = 0; Index < Info->ShopPurchaseCount; Index++) {
        const Int64* In = &Values[Index * DISPATCH_PURCHASE_NUMBERS];
        if (In[0] > INT32_MAX || In[2] > INT32_MAX) return false;
        Info->ShopPurchases[Index].OfferID = (Int32)In[0];
        Info->ShopPurchases[Index].ResetTime = In[1];
        Info->ShopPurchases[Index].Bought = (Int32)In[2];
    }
    return true;
}

static Char* DispatchFormatShop(const struct _RTDispatchInfo* Info) {
    Int64 Values[RUNTIME_DISPATCH_SHOP_MAX_OFFERS * DISPATCH_PURCHASE_NUMBERS];
    Int32 Count = 0;
    for (Int32 Index = 0; Index < Info->ShopPurchaseCount; Index++) {
        Values[Count++] = Info->ShopPurchases[Index].OfferID;
        Values[Count++] = Info->ShopPurchases[Index].ResetTime;
        Values[Count++] = Info->ShopPurchases[Index].Bought;
    }
    return DispatchFormatArray(Values, Count);
}
#endif

Bool DispatchStateLoad(Int32 AccountID, Int32 CharacterID, struct _RTDispatchInfo* Info) {
    RTDispatchReset(Info);
    if (AccountID <= 0 || CharacterID <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = DispatchDatabase();
    if (!DB) return false;
    Char AccountText[16], CharacterText[16];
    snprintf(AccountText, sizeof(AccountText), "%d", AccountID);
    snprintf(CharacterText, sizeof(CharacterText), "%d", CharacterID);
    const Char* Values[] = { AccountText, CharacterText };
    PGresult* Rows = PQexecParams(DB,
        "SELECT d.revision, d.grade, d.exp, array_to_string(d.crystals, ','), d.refresh_count, d.refresh_day, "
        "array_to_string(d.missions, ','), array_to_string(d.rests, ','), "
        "array_to_string(d.lab_levels, ','), array_to_string(d.researches, ','), array_to_string(d.support_pets, ','), "
        "array_to_string(d.buffs, ','), array_to_string(d.shop, ',') "
        "FROM characters c LEFT JOIN character_dispatch d ON d.character_id = c.id "
        "WHERE c.account_id = $1::int AND c.id = $2::int",
        2, NULL, Values, NULL, NULL, 0);
    Bool Ok = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1;
    if (Ok && !PQgetisnull(Rows, 0, 0)) {
        Int64 Revision = 0, Grade = 0, RefreshCount = 0, Crystals[RUNTIME_DISPATCH_CRYSTAL_COUNT];
        Int64 Missions[RUNTIME_DISPATCH_MAX_MISSIONS * DISPATCH_MISSION_NUMBERS], Rests[RUNTIME_DISPATCH_MAX_RESTS * 2];
        Int32 MissionNumbers = DispatchParseNumbers(PQgetvalue(Rows, 0, 6), RUNTIME_DISPATCH_MAX_MISSIONS * DISPATCH_MISSION_NUMBERS, Missions);
        Int32 RestNumbers = DispatchParseNumbers(PQgetvalue(Rows, 0, 7), RUNTIME_DISPATCH_MAX_RESTS * 2, Rests);
        Ok = DispatchParseNumber(PQgetvalue(Rows, 0, 0), INT64_MAX - 1, &Revision) &&
            DispatchParseNumber(PQgetvalue(Rows, 0, 1), INT32_MAX, &Grade) &&
            DispatchParseNumber(PQgetvalue(Rows, 0, 2), INT64_MAX - 1, &Info->Exp) &&
            DispatchParseNumbers(PQgetvalue(Rows, 0, 3), RUNTIME_DISPATCH_CRYSTAL_COUNT, Crystals) == RUNTIME_DISPATCH_CRYSTAL_COUNT &&
            DispatchParseNumber(PQgetvalue(Rows, 0, 4), INT32_MAX, &RefreshCount) &&
            DispatchParseNumber(PQgetvalue(Rows, 0, 5), INT64_MAX - 1, &Info->RefreshDay) &&
            MissionNumbers >= 0 && MissionNumbers % DISPATCH_MISSION_NUMBERS == 0 && RestNumbers >= 0 && RestNumbers % 2 == 0;
        if (Ok) {
            Info->Revision = (UInt64)Revision;
            Info->Grade = (Int32)Grade;
            Info->RefreshCount = (Int32)RefreshCount;
            for (Int32 Index = 0; Index < RUNTIME_DISPATCH_CRYSTAL_COUNT; Index++) {
                if (Crystals[Index] > INT32_MAX) Ok = false;
                Info->Crystals[Index] = (Int32)Crystals[Index];
            }
            Info->MissionCount = MissionNumbers / DISPATCH_MISSION_NUMBERS;
            for (Int32 Index = 0; Index < Info->MissionCount; Index++) {
                if (!DispatchReadMission(&Missions[Index * DISPATCH_MISSION_NUMBERS], &Info->Missions[Index])) Ok = false;
            }
            Info->RestCount = RestNumbers / 2;
            for (Int32 Index = 0; Index < Info->RestCount; Index++) {
                if (Rests[2 * Index] > UINT32_MAX) Ok = false;
                Info->Rests[Index].Pet = (UInt32)Rests[2 * Index];
                Info->Rests[Index].EndTime = Rests[2 * Index + 1];
            }
            Ok = Ok && DispatchReadLab(PQgetvalue(Rows, 0, 8), PQgetvalue(Rows, 0, 9), PQgetvalue(Rows, 0, 10), Info) &&
                DispatchReadBuffs(PQgetvalue(Rows, 0, 11), Info) && DispatchReadShop(PQgetvalue(Rows, 0, 12), Info) &&
                RTDispatchValidate(Info);
        }
    }
    if (Rows) PQclear(Rows);
    if (!Ok) RTDispatchReset(Info);
    Info->Loaded = Ok;
    return Ok;
#else
    return false;
#endif
}

Int32 DispatchStateCommit(Int32 AccountID, Int32 CharacterID, struct _RTDispatchInfo* After,
    RTCharacterInventoryInfoRef BeforeInventory, RTCharacterInventoryInfoRef AfterInventory) {
    if (AccountID <= 0 || CharacterID <= 0 || !RTDispatchValidate(After) || !BeforeInventory != !AfterInventory) return 0;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = DispatchDatabase();
    if (!DB) return -1;
    Int64 Crystals[RUNTIME_DISPATCH_CRYSTAL_COUNT];
    Int64 Missions[RUNTIME_DISPATCH_MAX_MISSIONS * DISPATCH_MISSION_NUMBERS], Rests[RUNTIME_DISPATCH_MAX_RESTS * 2];
    for (Int32 Index = 0; Index < RUNTIME_DISPATCH_CRYSTAL_COUNT; Index++) Crystals[Index] = After->Crystals[Index];
    for (Int32 Index = 0; Index < After->MissionCount; Index++) DispatchWriteMission(&Missions[Index * DISPATCH_MISSION_NUMBERS], &After->Missions[Index]);
    for (Int32 Index = 0; Index < After->RestCount; Index++) {
        Rests[2 * Index] = After->Rests[Index].Pet;
        Rests[2 * Index + 1] = After->Rests[Index].EndTime;
    }

    Int32 Status = 0;
    Char* CrystalsText = DispatchFormatArray(Crystals, RUNTIME_DISPATCH_CRYSTAL_COUNT);
    Char* MissionsText = DispatchFormatArray(Missions, After->MissionCount * DISPATCH_MISSION_NUMBERS);
    Char* RestsText = DispatchFormatArray(Rests, After->RestCount * 2);
    Char* LevelsText = DispatchFormatLabLevels(After);
    Char* ResearchesText = DispatchFormatResearches(After);
    Char* SupportText = DispatchFormatSupportPets(After);
    Char* BuffsText = DispatchFormatBuffs(After);
    Char* ShopText = DispatchFormatShop(After);
    if (CrystalsText && MissionsText && RestsText && LevelsText && ResearchesText && SupportText && BuffsText && ShopText) {
        Char AccountText[16], CharacterText[16], RevisionText[32], GradeText[16], ExpText[32], RefreshText[16], DayText[32];
        snprintf(AccountText, sizeof(AccountText), "%d", AccountID);
        snprintf(CharacterText, sizeof(CharacterText), "%d", CharacterID);
        snprintf(RevisionText, sizeof(RevisionText), "%llu", (unsigned long long)After->Revision);
        snprintf(GradeText, sizeof(GradeText), "%d", After->Grade);
        snprintf(ExpText, sizeof(ExpText), "%lld", (long long)After->Exp);
        snprintf(RefreshText, sizeof(RefreshText), "%d", After->RefreshCount);
        snprintf(DayText, sizeof(DayText), "%lld", (long long)After->RefreshDay);

        const Char* Values[] = { AccountText, CharacterText, RevisionText, (const Char*)BeforeInventory, (const Char*)AfterInventory,
            GradeText, ExpText, CrystalsText, RefreshText, DayText, MissionsText, RestsText,
            LevelsText, ResearchesText, SupportText, BuffsText, ShopText };
        const Int32 InventoryLength = BeforeInventory ? (Int32)sizeof(struct _RTCharacterInventoryInfo) : 0;
        const Int32 Lengths[17] = { 0, 0, 0, InventoryLength, InventoryLength };
        const Int32 Formats[17] = { 0, 0, 0, 1, 1 };
        PGresult* Rows = PQexecParams(DB,
            "SELECT dispatch_commit($1::int, $2::int, $3::bigint, $4::bytea, $5::bytea, $6::int, $7::bigint, "
            "$8::int[], $9::int, $10::bigint, $11::bigint[], $12::bigint[], $13::bigint[], $14::bigint[], $15::bigint[], "
            "$16::bigint[], $17::bigint[])::text",
            17, NULL, Values, Lengths, Formats, 0);
        Status = -1;
        if (Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1 && !PQgetisnull(Rows, 0, 0)) {
            Int64 Revision = 0;
            if (!strcmp(PQgetvalue(Rows, 0, 0), "-1")) Status = 0;
            else if (DispatchParseNumber(PQgetvalue(Rows, 0, 0), INT64_MAX - 1, &Revision) && (UInt64)Revision == After->Revision + 1) {
                After->Revision = (UInt64)Revision;
                Status = 1;
            }
        }
        if (Status < 0) LogMessageFormat(LOG_LEVEL_ERROR, "Dispatch commit failed: character=%d error=%s", CharacterID, PQerrorMessage(DB));
        if (Rows) PQclear(Rows);
    }
    free(CrystalsText);
    free(MissionsText);
    free(RestsText);
    free(LevelsText);
    free(ResearchesText);
    free(SupportText);
    free(BuffsText);
    free(ShopText);
    return Status;
#else
    return -1;
#endif
}

Int32 DispatchStatePetCatalog(const UInt32** Pets) {
    static UInt32 Catalog[RUNTIME_DISPATCH_MAX_CATALOG];
    static Int32 Count = 0;
    *Pets = Catalog;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (Count) return Count;
    PGconn* DB = DispatchDatabase();
    if (!DB) return 0;
    /* A condicao de pet guarda o item num Int32 */
    PGresult* Rows = PQexec(DB, "SELECT item_id FROM wardrobe_item_slot WHERE slot_index = 6 AND item_id BETWEEN 1 AND 2147483647 ORDER BY item_id");
    if (Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK) {
        Int32 Total = MIN(PQntuples(Rows), RUNTIME_DISPATCH_MAX_CATALOG), Read = 0;
        Int64 Value = 0;
        while (Read < Total && DispatchParseNumber(PQgetvalue(Rows, Read, 0), INT32_MAX, &Value)) Catalog[Read++] = (UInt32)Value;
        if (Read == Total) Count = Total;
    } else {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dispatch pet catalog unavailable: %s", PQerrorMessage(DB));
    }
    if (Rows) PQclear(Rows);
#endif
    return Count;
}

Int32 DispatchStateOwnsPets(Int32 AccountID, const UInt32 Pets[RUNTIME_DISPATCH_MAX_PETS]) {
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = DispatchDatabase();
    if (!DB) return -1;
    Int64 Items[RUNTIME_DISPATCH_MAX_PETS];
    Int32 Count = 0, Status = -1;
    for (Int32 Index = 0; Index < RUNTIME_DISPATCH_MAX_PETS; Index++) if (Pets[Index]) Items[Count++] = Pets[Index];
    Char AccountText[16];
    Char* ItemsText = DispatchFormatArray(Items, Count);
    if (!ItemsText) return -1;
    snprintf(AccountText, sizeof(AccountText), "%d", AccountID);
    const Char* Values[] = { AccountText, ItemsText };
    PGresult* Rows = PQexecParams(DB,
        "SELECT count(DISTINCT o.item_id) FROM wardrobe_owned o JOIN wardrobe_item_slot s ON s.item_id = o.item_id AND s.slot_index = 6 "
        "WHERE o.account_id = $1::int AND o.item_id = ANY($2::bigint[])",
        2, NULL, Values, NULL, NULL, 0);
    Int64 Owned = 0;
    if (Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1 &&
        DispatchParseNumber(PQgetvalue(Rows, 0, 0), INT32_MAX, &Owned)) Status = Owned == Count;
    if (Status < 0) LogMessageFormat(LOG_LEVEL_ERROR, "Dispatch pet ownership check failed: account=%d error=%s", AccountID, PQerrorMessage(DB));
    if (Rows) PQclear(Rows);
    free(ItemsText);
    return Status;
#else
    return -1;
#endif
}
