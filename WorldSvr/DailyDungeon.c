#include "DailyDungeon.h"
#include "Context.h"
#include "DatabaseConnection.h"
#include "Server.h"
#include "EventPass.h"
#include <CoreLib/Archive.h>
#include <CoreLib/ParsePrimitives.h>
#include <CoreLib/ServerDataArchive.h>
#include <CoreLib/ServerOptions.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static DungeonDailyRewardEntry kRewardEntries[DUNGEON_DAILY_REWARD_MAX_DUNGEONS];
static Int32 kRewardEntryCount = 0;
static UInt64 kRewardOptionCubeID = DUNGEON_DAILY_REWARD_DEFAULT_OPTION_CUBE_ID;

static Int32 DungeonDailyLocalDayOfWeek(Void) {
    Int32 Offset = ServerOptionsGet() ? (Int32)ServerOptionsGet()->UtcOffsetHours : -3;
    time_t LocalEpoch = time(NULL) + (time_t)Offset * 3600;
    struct tm LocalTm = { 0 };
#ifdef _WIN32
    gmtime_s(&LocalTm, &LocalEpoch);
#else
    gmtime_r(&LocalEpoch, &LocalTm);
#endif
    return LocalTm.tm_wday;
}

Bool DungeonDailyRewardLoadData(CString ServerDataPath) {
    if (!ServerDataPath || !ServerDataPath[0]) return false;

    Char FilePath[MAX_PATH] = { 0 };
    PathCombine(ServerDataPath, "dungeon_daily_rewards.xml", FilePath);
    if (!ServerDataArchiveExists(FilePath)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "DungeonDailyRewards file missing: %s", FilePath);
        return false;
    }

    Archive Arch = { 0 };
    if (!ServerDataLoadArchive(&Arch, FilePath, false)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "DungeonDailyRewards failed to parse: %s", FilePath);
        return false;
    }

    kRewardEntryCount = 0;
    kRewardOptionCubeID = DUNGEON_DAILY_REWARD_DEFAULT_OPTION_CUBE_ID;

    Int32 RootNode = ArchiveNodeGetChildByPath(&Arch, -1, "dungeon_daily_rewards");
    if (RootNode >= 0) {
        UInt64 OptCube = 0;
        if (ParseAttributeUInt64(&Arch, RootNode, "option_cube_id", &OptCube) && OptCube > 0) {
            kRewardOptionCubeID = OptCube;
        }
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(&Arch, RootNode, "dungeon");
             It;
             It = ArchiveQueryNodeIteratorNext(&Arch, It)) {
            if (kRewardEntryCount >= DUNGEON_DAILY_REWARD_MAX_DUNGEONS) break;
            DungeonDailyRewardEntry Entry = { 0 };
            if (ParseAttributeInt32(&Arch, It->Index, "id", &Entry.DungeonID) && Entry.DungeonID > 0) {
                ParseAttributeString(&Arch, It->Index, "name", Entry.Name, sizeof(Entry.Name));
                ParseAttributeUInt64(&Arch, It->Index, "entry_item", &Entry.EntryItemID);
                ParseAttributeUInt64(&Arch, It->Index, "entry_option", &Entry.EntryItemOption);
                ParseAttributeUInt64(&Arch, It->Index, "cube_item", &Entry.CubeItemID);
                Entry.OptionCubeItemID = kRewardOptionCubeID;
                kRewardEntries[kRewardEntryCount++] = Entry;
            }
        }
    }

    ArchiveUnload(&Arch);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "DungeonDailyRewards loaded: dungeons=%d option_cube=%llu",
        kRewardEntryCount, (unsigned long long)kRewardOptionCubeID);
    return kRewardEntryCount > 0;
}

const DungeonDailyRewardEntry* DungeonDailyRewardLookup(Int32 DungeonID) {
    for (Int32 Index = 0; Index < kRewardEntryCount; Index++) {
        if (kRewardEntries[Index].DungeonID == DungeonID) return &kRewardEntries[Index];
    }
    return NULL;
}

UInt64 DungeonDailyRewardGetOptionCubeID(Void) {
    return kRewardOptionCubeID;
}

Int32 TodayDungeonList(RTRuntimeRef Runtime, const DungeonDailyRewardEntry* OutEntries[TODAY_DUNGEON_COUNT]) {
    const DungeonDailyRewardEntry* Pool[DUNGEON_DAILY_REWARD_MAX_DUNGEONS];
    Int32 PoolCount = 0;
    for (Int32 Index = 0; Index < kRewardEntryCount; Index++) {
        const DungeonDailyRewardEntry* Entry = &kRewardEntries[Index];
        if (!Entry->CubeItemID || !RTRuntimeGetDungeonDataByID(Runtime, Entry->DungeonID)) continue;
        Bool Known = false;
        for (Int32 Other = 0; Other < PoolCount && !Known; Other++) Known = Pool[Other]->CubeItemID == Entry->CubeItemID;
        if (!Known) Pool[PoolCount++] = Entry;
    }

    /* A semente e so o dia local (o mesmo fuso da contagem diaria): todos os canais sorteiam os mesmos tres */
    Int32 Offset = ServerOptionsGet() ? (Int32)ServerOptionsGet()->UtcOffsetHours : -3;
    UInt64 State = (UInt64)(((Int64)time(NULL) + (Int64)Offset * 3600) / 86400);
    Int32 Count = MIN((Int32)TODAY_DUNGEON_COUNT, PoolCount);
    for (Int32 Index = 0; Index < Count; Index++) {
        State = State * 6364136223846793005ULL + 1442695040888963407ULL;
        Int32 Picked = Index + (Int32)((State >> 33) % (UInt64)(PoolCount - Index));
        OutEntries[Index] = Pool[Picked];
        Pool[Picked] = Pool[Index];
    }
    return Count;
}

Int32 TodayDungeonClears(const DungeonDailyRewardEntry* Entry, const DungeonDailyProgressEntry* Progress, Int32 ProgressCount) {
    Int32 Clears = 0;
    for (Int32 Index = 0; Index < ProgressCount; Index++) {
        const DungeonDailyRewardEntry* Done = DungeonDailyRewardLookup((Int32)Progress[Index].DungeonID);
        if (Done && Done->CubeItemID == Entry->CubeItemID) Clears += (Int32)Progress[Index].ClearCount;
    }
    return Clears;
}

UInt64 TodayDungeonRewardItem(const DungeonDailyRewardEntry* Entry) {
    return Entry->CubeItemID | RUNTIME_ITEM_MASK_CHARACTER_BINDING | RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER;
}

Void TodayDungeonOnComplete(struct _ServerContext* Server, struct _ClientContext* Client, Int32 DungeonID) {
    const DungeonDailyRewardEntry* Done = DungeonDailyRewardLookup(DungeonID);
    if (!Done || !Done->CubeItemID || !Server->OnSendSystemMail || !Client->CharacterName[0]) return;
    const DungeonDailyRewardEntry* Today[TODAY_DUNGEON_COUNT];
    Int32 Count = TodayDungeonList(Server->Runtime, Today);
    for (Int32 Index = 0; Index < Count; Index++) {
        if (Today[Index]->CubeItemID != Done->CubeItemID) continue;
        DungeonDailyProgressEntry Progress[DUNGEON_DAILY_REWARD_MAX_PROGRESS];
        Int32 ProgressCount = DungeonDailyListToday(Client->CharacterDatabaseID, Progress, DUNGEON_DAILY_REWARD_MAX_PROGRESS, NULL);
        if (TodayDungeonClears(Done, Progress, ProgressCount) != TODAY_DUNGEON_REQUIRED_CLEARS) return;
        struct _RTItemSlot Slot;
        memset(&Slot, 0, sizeof(Slot));
        Slot.Item.Serial = TodayDungeonRewardItem(Done);
        Slot.ItemDuration.Serial = RTItemDurationWord(31, 0);
        Bool Sent = Server->OnSendSystemMail(MAIL_KIND_DAILY_DUNGEON, "GM", Client->CharacterName, "Calabouco de Hoje",
            "Recompensa adicional do Calabouco de Hoje.", 0, &Slot, 1);
        LogMessageFormat(Sent ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR, "TODAY_DUNGEON reward: character=%d dungeon=%d item=%llu sent=%d",
            Client->CharacterDatabaseID, DungeonID, (unsigned long long)Done->CubeItemID, (Int32)Sent);
        return;
    }
}

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>

static PGconn* GetDailyDungeonConnection(Void) {
    static PGconn* Database;
    if (Database && PQstatus(Database) != CONNECTION_OK) {
        PQfinish(Database);
        Database = NULL;
    }
    if (!Database) Database = ServerOptionsConnectDatabase("cabal-dungeon-daily");
    return Database && PQstatus(Database) == CONNECTION_OK ? Database : NULL;
}

static Int32 ReadDailyResult(PGresult* Rows, Int32 CharacterID, Int32 DungeonID) {
    Bool Valid = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1 && !PQgetisnull(Rows, 0, 0);
    Int32 Count = Valid ? atoi(PQgetvalue(Rows, 0, 0)) : DUNGEON_DAILY_UNAVAILABLE;
    if (!Valid) LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon daily count unavailable: character=%d dungeon=%d",
        CharacterID, DungeonID);
    PQclear(Rows);
    return Count;
}

Int32 DungeonDailyCompleted(Int32 CharacterID, Int32 DungeonID) {
    PGconn* Database = GetDailyDungeonConnection();
    if (!Database || CharacterID <= 0 || DungeonID <= 0) return DUNGEON_DAILY_UNAVAILABLE;
    Char Character[16], Dungeon[16];
    snprintf(Character, sizeof(Character), "%d", CharacterID);
    snprintf(Dungeon, sizeof(Dungeon), "%d", DungeonID);
    const char* Values[] = { Character, Dungeon };
    return ReadDailyResult(PQexecParams(Database,
        "SELECT dungeon_daily_completed($1::integer,$2::integer)", 2, NULL, Values, NULL, NULL, 0),
        CharacterID, DungeonID);
}

Int32 DungeonDailyListToday(
    Int32 CharacterID,
    DungeonDailyProgressEntry* OutEntries,
    Int32 MaxEntries,
    Int32* OutDayOfWeek
) {
    Int32 DayOfWeek = DungeonDailyLocalDayOfWeek();
    if (OutDayOfWeek) *OutDayOfWeek = DayOfWeek;
    if (!OutEntries || MaxEntries <= 0 || CharacterID <= 0) return 0;

    PGconn* Database = GetDailyDungeonConnection();
    if (!Database) return 0;

    Char CharacterKey[16];
    snprintf(CharacterKey, sizeof(CharacterKey), "%d", CharacterID);
    const char* Values[] = { CharacterKey };
    PGresult* Rows = PQexecParams(
        Database,
        "WITH today AS (SELECT (CURRENT_TIMESTAMP AT TIME ZONE 'America/Sao_Paulo')::date AS day) "
        "SELECT EXTRACT(DOW FROM today.day)::integer, c.dungeon_id, count(*)::integer "
        "FROM today "
        "LEFT JOIN dungeon_daily_completions c ON c.character_id = $1::integer AND c.play_date = today.day "
        "GROUP BY today.day, c.dungeon_id "
        "ORDER BY c.dungeon_id NULLS LAST",
        1, NULL, Values, NULL, NULL, 0
    );
    if (!Rows || PQresultStatus(Rows) != PGRES_TUPLES_OK) {
        if (Rows) PQclear(Rows);
        return 0;
    }

    Int32 Written = 0;
    Int32 RowCount = PQntuples(Rows);
    if (RowCount > 0 && !PQgetisnull(Rows, 0, 0)) {
        DayOfWeek = atoi(PQgetvalue(Rows, 0, 0));
        if (OutDayOfWeek) *OutDayOfWeek = DayOfWeek;
    }
    for (Int32 Index = 0; Index < RowCount && Written < MaxEntries; Index++) {
        if (PQgetisnull(Rows, Index, 1) || PQgetisnull(Rows, Index, 2)) continue;
        Int32 Did = atoi(PQgetvalue(Rows, Index, 1));
        Int32 Clears = atoi(PQgetvalue(Rows, Index, 2));
        if (Did <= 0 || Clears <= 0) continue;
        OutEntries[Written].DungeonID = (UInt32)Did;
        OutEntries[Written].ClearCount = (UInt32)Clears;
        Written++;
    }
    PQclear(Rows);
    return Written;
}

Int32 DungeonDailyFinish(struct _RTDungeonMember* Member, Int32 DungeonID, Int32 CharacterID, Int32 ElapsedSeconds) {
    PGconn* Database = GetDailyDungeonConnection();
    if (!Database || !Member || CharacterID <= 0) return DUNGEON_DAILY_UNAVAILABLE;
    if (!Member->CompletionID[0]) {
        PGresult* Key = PQexec(Database, "SELECT gen_random_uuid()::text");
        Bool Valid = Key && PQresultStatus(Key) == PGRES_TUPLES_OK && PQntuples(Key) == 1 && PQgetlength(Key, 0, 0) == 36;
        if (Valid) memcpy(Member->CompletionID, PQgetvalue(Key, 0, 0), sizeof(Member->CompletionID));
        PQclear(Key);
        if (!Valid) return DUNGEON_DAILY_UNAVAILABLE;
    }
    Char Character[16], Dungeon[16], Elapsed[16];
    snprintf(Character, sizeof(Character), "%d", CharacterID);
    snprintf(Dungeon, sizeof(Dungeon), "%d", DungeonID);
    snprintf(Elapsed, sizeof(Elapsed), "%d", ElapsedSeconds);
    const char* Values[] = { Member->CompletionID, Character, Dungeon, Elapsed };
    return ReadDailyResult(PQexecParams(Database,
        "SELECT dungeon_daily_finish($1::uuid,$2::integer,$3::integer,$4::integer)", 4, NULL, Values, NULL, NULL, 0),
        CharacterID, DungeonID);
}
#else
Int32 DungeonDailyCompleted(Int32 CharacterID, Int32 DungeonID) { (void)CharacterID; (void)DungeonID; return 0; }
Int32 DungeonDailyListToday(Int32 CharacterID, DungeonDailyProgressEntry* OutEntries, Int32 MaxEntries, Int32* OutDayOfWeek) {
    (void)CharacterID; (void)OutEntries; (void)MaxEntries;
    if (OutDayOfWeek) *OutDayOfWeek = DungeonDailyLocalDayOfWeek();
    return 0;
}
Int32 DungeonDailyFinish(struct _RTDungeonMember* Member, Int32 DungeonID, Int32 CharacterID, Int32 ElapsedSeconds) {
    (void)Member; (void)DungeonID; (void)CharacterID; (void)ElapsedSeconds;
    return 0;
}
#endif

Void DungeonDailyRewardOnComplete(
    struct _ServerContext* Server,
    struct _ClientContext* Client,
    RTCharacterRef Character,
    Int32 DungeonID,
    Int32 CompletedCount
) {
    (void)Character;
    if (!Server || !Server->OnSendSystemMail || !Client || !Client->CharacterName[0]) return;
    if (DungeonID <= 0 || CompletedCount <= 0) return;

    const DungeonDailyRewardEntry* Entry = DungeonDailyRewardLookup(DungeonID);
    if (!Entry) return;

    Int32 DayOfWeek = DungeonDailyLocalDayOfWeek();
    struct _RTItemSlot Slots[4];
    Int32 SlotCount = DungeonDailyRewardBuildItemsForCount(Entry, DayOfWeek, CompletedCount, Slots, 4);
    if (SlotCount <= 0) return;

    CString Name = Entry->Name[0] ? Entry->Name : "Calabouço diário";
    Char Body[256];
    snprintf(
        Body,
        sizeof(Body),
        "Você recebeu esta recompensa por concluir %s %d %s hoje. O correio expira após 90 dias.",
        Name, CompletedCount, CompletedCount == 1 ? "vez" : "vezes"
    );
    Bool Sent = Server->OnSendSystemMail(MAIL_KIND_DAILY_DUNGEON, "GM", Client->CharacterName, "Recompensa Diaria de Calabouco", Body, 0, Slots, SlotCount);
    if (Sent) {
        /* EventPass "Receber a primeira recompensa do Calabouco Diario" */
        if (CompletedCount == 1) EventPassCount(Server, Client, EVENT_PASS_MISSION_DAILY_DUNGEON, 0, 1);
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "Dungeon daily reward mailed: character=%d dungeon=%d count=%d items=%d",
            Client->CharacterDatabaseID, DungeonID, CompletedCount, SlotCount);
    } else {
        LogMessageFormat(LOG_LEVEL_ERROR,
            "Dungeon daily reward mail failed: character=%d dungeon=%d count=%d items=%d",
            Client->CharacterDatabaseID, DungeonID, CompletedCount, SlotCount);
    }
}

Int32 DungeonDailyRemainingPlaytime(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 CharacterID, UInt32 DungeonID) {
#ifdef CABAL_DATABASE_POSTGRESQL
    RTRuntimeDataContextRef Data = Runtime->Context;
    RTDataDungeonGroupRef Group = RTRuntimeDataDungeonGroupGet(Data, DungeonID);
    if (!Group || Group->DungeonGroup == 0) return DUNGEON_PLAYTIME_UNLIMITED;

    RTDataDungeonTimeRef Schedule = RTRuntimeDataDungeonTimeGet(Data, Group->DungeonGroup);
    PGconn* Database = GetDailyDungeonConnection();
    if (!Schedule || !Database || CharacterID <= 0) return 0;

    Char CharacterKey[16];
    Char DungeonKeys[sizeof(Data->DungeonGroupList) / sizeof(Data->DungeonGroupList[0]) * 12 + 3] = "{";
    size_t Length = 1;
    for (Int32 Index = 0; Index < Data->DungeonGroupCount; Index++) {
        RTDataDungeonGroupRef Member = &Data->DungeonGroupList[Index];
        if (Member->DungeonGroup != Group->DungeonGroup) continue;
        Length += snprintf(DungeonKeys + Length, sizeof(DungeonKeys) - Length,
            "%s%d", Length == 1 ? "" : ",", Member->DungeonIndex);
    }
    DungeonKeys[Length++] = '}';
    DungeonKeys[Length] = '\0';
    snprintf(CharacterKey, sizeof(CharacterKey), "%d", CharacterID);
    Char GroupKey[16];
    snprintf(GroupKey, sizeof(GroupKey), "%d", Group->DungeonGroup);
    const char* Values[] = { CharacterKey, DungeonKeys, GroupKey };
    /* Tempo usado menos o comprado no dia (0101): fica negativo quando sobra tempo comprado */
    PGresult* Rows = PQexecParams(Database,
        "WITH today AS (SELECT (CURRENT_TIMESTAMP AT TIME ZONE 'America/Sao_Paulo')::date AS day) "
        "SELECT EXTRACT(DOW FROM today.day)::integer, COALESCE(SUM(runs.elapsed_seconds), 0) - "
        "COALESCE((SELECT charges.seconds FROM character_dungeon_time_charges AS charges WHERE charges.character_id = $1::integer "
        "AND charges.dungeon_group = $3::integer AND charges.play_date = today.day), 0) "
        "FROM today LEFT JOIN dungeon_daily_completions AS runs ON runs.play_date = today.day "
        "AND runs.character_id = $1::integer AND runs.dungeon_id = ANY($2::integer[]) "
        "GROUP BY today.day", 3, NULL, Values, NULL, NULL, 0);
    if (!Rows || PQresultStatus(Rows) != PGRES_TUPLES_OK || PQntuples(Rows) != 1) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon playtime unavailable: character=%d group=%d",
            CharacterID, Group->DungeonGroup);
        PQclear(Rows);
        return 0;
    }
    Int32 DayOfWeek = atoi(PQgetvalue(Rows, 0, 0));
    Int64 Used = strtoll(PQgetvalue(Rows, 0, 1), NULL, 10);
    PQclear(Rows);
    for (Int32 Index = 0; Index < Schedule->DungeonPlayTimeCount; Index++) {
        RTDataDungeonPlayTimeRef Day = &Schedule->DungeonPlayTimeList[Index];
        if (Day->DayOfWeek != DayOfWeek) continue;
        Int64 Remaining = (Int64)Day->PlayTime + Character->PremiumDungeonPlayTimeSeconds - Used;
        return (Int32)MAX(0, MIN(Remaining, DUNGEON_PLAYTIME_MAXIMUM));
    }
    return 0;
#else
    return DUNGEON_PLAYTIME_UNLIMITED;
#endif
}

/* Indices de item_duration usados pelos pacotes */
static Int32 DungeonChargeSeconds(Int32 DurationIndex) {
    switch (DurationIndex) {
    case 27: return 30 * 60;
    case 1: return 60 * 60;
    case 2: return 120 * 60;
    case 3: return 180 * 60;
    case 4: return 240 * 60;
    default: return 0;
    }
}

Int32 DungeonTimeChargeCheck(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 CharacterID, UInt32 DungeonID, Int32 Index,
    DungeonTimeOffer* Offer) {
    memset(Offer, 0, sizeof(*Offer));
    RTRuntimeDataContextRef Data = Runtime->Context;
    RTDataDungeonGroupRef Group = Data ? RTRuntimeDataDungeonGroupGet(Data, DungeonID) : NULL;
    if (!Group || Group->DungeonGroup <= 0) return DUNGEON_CHARGE_INVALID;

    Bool Allowed = false;
    for (Int32 Row = 0; Row < Data->PlayTimeChargeFlagCount; Row++) {
        if (Data->PlayTimeChargeFlagList[Row].Index == Group->DungeonGroup) Allowed = Data->PlayTimeChargeFlagList[Row].Flag == 1;
    }
    for (Int32 Row = 0; Allowed && Row < Data->DungeonChargeCount; Row++) {
        RTDataDungeonChargeRef Charge = &Data->DungeonChargeList[Row];
        if (Charge->Index != Index || Charge->UseFlag != 1) continue;
        Offer->Seconds = DungeonChargeSeconds(Charge->Duration);
        Offer->PriceAlz = Charge->Price;
    }
    Offer->Group = Group->DungeonGroup;
    if (Offer->Seconds <= 0 || Offer->PriceAlz == 0) return DUNGEON_CHARGE_INVALID;

    /* Mesma conta do cliente (0x1407D5F30): o total tem de ficar abaixo de 24 horas */
    const Int32 Remaining = DungeonDailyRemainingPlaytime(Runtime, Character, CharacterID, DungeonID);
    if (Remaining < 0) return DUNGEON_CHARGE_INVALID;
    return Remaining + Offer->Seconds >= DUNGEON_PLAYTIME_MAXIMUM ? DUNGEON_CHARGE_MAXIMUM : DUNGEON_CHARGE_OK;
}

Int32 DungeonTimeCharge(Int32 AccountID, Int32 CharacterID, const DungeonTimeOffer* Offer, Int32 Gems, UInt64* Balance, Bool* NoGems) {
    *Balance = 0;
    *NoGems = false;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* Database = GetDailyDungeonConnection();
    if (!Database) return 0;
    Char Account[16], Character[16], Group[16], Seconds[16], Price[16];
    snprintf(Account, sizeof(Account), "%d", AccountID);
    snprintf(Character, sizeof(Character), "%d", CharacterID);
    snprintf(Group, sizeof(Group), "%d", Offer->Group);
    snprintf(Seconds, sizeof(Seconds), "%d", Offer->Seconds);
    snprintf(Price, sizeof(Price), "%d", Gems);
    const char* Values[] = { Account, Character, Group, Seconds, Price };
    PGresult* Rows = PQexecParams(Database,
        "SELECT dungeon_time_charge($1::integer,$2::integer,$3::integer,$4::integer,$5::bigint)::text", 5, NULL, Values, NULL, NULL, 0);
    Int32 Committed = 0;
    if (!Rows || PQstatus(Database) != CONNECTION_OK) {
        Committed = -1;
    } else if (PQresultStatus(Rows) != PGRES_TUPLES_OK || PQntuples(Rows) != 1 || PQgetisnull(Rows, 0, 0)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon time charge failed (migration 0101 required): %s", PQerrorMessage(Database));
    } else if (PQgetvalue(Rows, 0, 0)[0] == '-') {
        *NoGems = true;
    } else {
        *Balance = strtoull(PQgetvalue(Rows, 0, 0), NULL, 10);
        Committed = 1;
    }
    PQclear(Rows);
    return Committed;
#else
    (void)AccountID; (void)CharacterID; (void)Offer; (void)Gems;
    return 0;
#endif
}
