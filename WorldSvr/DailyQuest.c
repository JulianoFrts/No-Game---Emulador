#include "DailyQuest.h"
#include "ClientProtocol.h"
#include "ClientSocket.h"
#include "DatabaseConnection.h"
#include "Server.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

/* Mesma virada das missoes diarias do Passe (EventPass.c): 13:00 UTC */
#define DAILY_QUEST_DAY_SECONDS   86400
#define DAILY_QUEST_RESET_SECONDS 46800

/* Registro do login: 12 bits de quest e 4 de entregas */
#define DAILY_QUEST_WIRE_MAX_ID     0xFFF
#define DAILY_QUEST_WIRE_MAX_CLEARS 15

static Int32 DailyQuestPeriod(Void) {
    return (Int32)(((Int64)time(NULL) - DAILY_QUEST_RESET_SECONDS) / DAILY_QUEST_DAY_SECONDS);
}

static struct _DailyQuestEntry* DailyQuestFind(ClientContextRef Client, Int32 QuestID) {
    for (Int32 Index = 0; Index < Client->DailyQuestCount; Index++) {
        if (Client->DailyQuests[Index].QuestID == QuestID) return &Client->DailyQuests[Index];
    }
    return NULL;
}

static struct _DailyQuestEntry* DailyQuestAdd(ClientContextRef Client, Int32 QuestID, Int32 Clears) {
    if (Client->DailyQuestCount >= MAX_DAILY_QUEST_COUNT) return NULL;
    struct _DailyQuestEntry* Entry = &Client->DailyQuests[Client->DailyQuestCount++];
    Entry->QuestID = QuestID;
    Entry->Clears = Clears;
    return Entry;
}

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* DailyQuestConnection(Void) {
    static PGconn* DB = NULL;
    if (DB && PQstatus(DB) != CONNECTION_OK) {
        PQfinish(DB);
        DB = NULL;
    }
    if (!DB) DB = ServerOptionsConnectDatabase("cabal-daily-quest");
    return DB && PQstatus(DB) == CONNECTION_OK ? DB : NULL;
}
#endif

Bool DailyQuestLoad(ClientContextRef Client, Int32 CharacterID) {
    Client->DailyQuestCount = 0;
    Client->DailyQuestLoaded = false;
    Client->DailyQuestPeriod = DailyQuestPeriod();
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = DailyQuestConnection();
    if (!DB) return false;
    Char Character[16], Period[16];
    snprintf(Character, sizeof(Character), "%d", CharacterID);
    snprintf(Period, sizeof(Period), "%d", Client->DailyQuestPeriod);
    const char* Values[] = { Character, Period };
    PGresult* Rows = PQexecParams(DB,
        "SELECT quest_id, clears FROM character_daily_quest WHERE character_id = $1::int AND period = $2::int ORDER BY quest_id",
        2, NULL, Values, NULL, NULL, 0);
    Bool Success = PQresultStatus(Rows) == PGRES_TUPLES_OK;
    for (Int32 Row = 0; Success && Row < PQntuples(Rows); Row++) {
        DailyQuestAdd(Client, atoi(PQgetvalue(Rows, Row, 0)), atoi(PQgetvalue(Rows, Row, 1)));
    }
    PQclear(Rows);
    Client->DailyQuestLoaded = Success;
    return Success;
#else
    (void)CharacterID;
    Client->DailyQuestLoaded = true;
    return true;
#endif
}

Void DailyQuestClearFlags(RTRuntimeRef Runtime, struct _RTCharacterQuestFlagInfo* Flags) {
    for (Int32 Index = 0; Index < Runtime->QuestDataCount; Index++) {
        RTQuestDataRef Quest = &Runtime->QuestData[Index];
        if (!RTQuestIsDaily(Quest) || Quest->ID < 0 ||
            Quest->ID >= RUNTIME_CHARACTER_QUEST_FLAG_SIZE * RUNTIME_CHARACTER_MAX_QUEST_FLAG_COUNT) continue;
        Flags->Flags[Quest->ID / RUNTIME_CHARACTER_QUEST_FLAG_SIZE] &= (UInt8)~(1 << (Quest->ID % RUNTIME_CHARACTER_QUEST_FLAG_SIZE));
    }
}

UInt32 DailyQuestAppendInitialize(ClientContextRef Client) {
    UInt32 Records = 0;
    for (Int32 Index = 0; Index < Client->DailyQuestCount; Index++) {
        const struct _DailyQuestEntry* Entry = &Client->DailyQuests[Index];
        if (Entry->QuestID <= 0 || Entry->QuestID > DAILY_QUEST_WIRE_MAX_ID) continue;
        PacketAppendValue(UInt16, (UInt16)(Entry->QuestID | MIN(Entry->Clears, DAILY_QUEST_WIRE_MAX_CLEARS) << 12));
        Records++;
    }
    return Records;
}

Bool DailyQuestCanBegin(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character, Int32 QuestID) {
    RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, QuestID);
    if (!Quest || !RTQuestIsDaily(Quest)) return true;

    /* Sem saber o que ja foi feito hoje, recusa em vez de liberar premio repetido */
    if (!Client->DailyQuestLoaded && !DailyQuestLoad(Client, Client->CharacterDatabaseID)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Daily quest state unavailable: character=%d quest=%d (migration 0093 required)",
            Client->CharacterDatabaseID, QuestID);
        return false;
    }
    for (Int32 Index = 0; Index < Character->QuestSlotInfo.Count; Index++) {
        if (Character->QuestSlotInfo.QuestSlot[Index].QuestIndex == QuestID) return false;
    }
    const struct _DailyQuestEntry* Entry = DailyQuestFind(Client, QuestID);
    if (!Entry || Entry->Clears < Quest->DailyCount) return true;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Daily quest limit reached: character=%d quest=%d clears=%d limit=%d",
        Client->CharacterDatabaseID, QuestID, Entry->Clears, Quest->DailyCount);
    return false;
}

Void DailyQuestOnClear(ClientContextRef Client, RTQuestDataRef Quest) {
    if (!RTQuestIsDaily(Quest)) return;

    struct _DailyQuestEntry* Entry = DailyQuestFind(Client, Quest->ID);
    if (Entry) Entry->Clears++;
    else Entry = DailyQuestAdd(Client, Quest->ID, 1);

    Bool Saved = true;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = DailyQuestConnection();
    Char Character[16], QuestID[16], Period[16];
    snprintf(Character, sizeof(Character), "%d", Client->CharacterDatabaseID);
    snprintf(QuestID, sizeof(QuestID), "%d", Quest->ID);
    snprintf(Period, sizeof(Period), "%d", Client->DailyQuestPeriod);
    const char* Values[] = { Character, QuestID, Period };
    PGresult* Result = DB ? PQexecParams(DB,
        "INSERT INTO character_daily_quest AS q (character_id, quest_id, period, clears) VALUES ($1::int, $2::int, $3::int, 1) "
        "ON CONFLICT (character_id, quest_id) DO UPDATE SET "
        "clears = CASE WHEN q.period = EXCLUDED.period THEN q.clears + 1 ELSE 1 END, period = EXCLUDED.period",
        3, NULL, Values, NULL, NULL, 0) : NULL;
    Saved = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    PQclear(Result);
#endif
    LogMessageFormat(Saved ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR, "Daily quest cleared: character=%d quest=%d clears=%d limit=%d saved=%d",
        Client->CharacterDatabaseID, Quest->ID, Entry ? Entry->Clears : 0, Quest->DailyCount, Saved ? 1 : 0);
}

/* Uma vez na subida: quais quests dos dados sao diarias (quest:nivel minimo-maximo:vezes por dia) */
static Void DailyQuestLogCatalog(RTRuntimeRef Runtime) {
    Char Line[900];
    Int32 Length = 0, Count = 0;
    Line[0] = '\0';
    for (Int32 Index = 0; Index < Runtime->QuestDataCount; Index++) {
        RTQuestDataRef Quest = &Runtime->QuestData[Index];
        if (!RTQuestIsDaily(Quest)) continue;
        Count++;
        if (Length > (Int32)sizeof(Line) - 40) continue;
        Length += snprintf(Line + Length, sizeof(Line) - Length, " %d:%d-%d:%d", Quest->ID, Quest->Condition.Level,
            Quest->Condition.MaxLevel, Quest->DailyCount);
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Daily quests: count=%d list=%s", Count, Line);
}

Void DailyQuestUpdate(ServerContextRef Server) {
    static Int32 LastPeriod = 0;
    Int32 Period = DailyQuestPeriod();
    if (Period == LastPeriod) return;
    if (LastPeriod == 0) DailyQuestLogCatalog(Server->Runtime);
    LastPeriod = Period;

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client || Client->CharacterEntity.Serial < 1 || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;
        Client->DailyQuestCount = 0;
        Client->DailyQuestPeriod = Period;
        Client->DailyQuestLoaded = true;
        S2C_DATA_NFY_DAILY_QUEST_RESET* Packet = PacketInit(S2C_DATA_NFY_DAILY_QUEST_RESET);
        Packet->Command = S2C_NFY_DAILY_QUEST_RESET;
        SocketSend(Server->ClientSocket, Connection, Packet);
    }
}
