#include "DungeonRanking.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "DatabaseConnection.h"
#include "RuntimeLib/Dungeon.h"
#include "RuntimeLib/World.h"
#include <CoreLib/ServerOptions.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Ranking dos calaboucos (abas Solo e Grupo da janela de entrada, C2S/S2C 2115, cliente 0x1405A00B0): melhor tempo de cada personagem no
 * solo e de cada lider no grupo. O cliente escolhe a aba pelo limite de jogadores do calabouco. A seta compara com a posicao da virada do dia. */

#define RANKING_SINGLE_COUNT 30
#define RANKING_PARTY_COUNT 20
#define RANKING_PARTY_MEMBERS 7

_Static_assert(sizeof(S2C_DUNGEON_RANKING_SINGLE) == 29, "S2C 2115 single");
_Static_assert(sizeof(S2C_DUNGEON_RANKING_PARTY) == 216, "S2C 2115 party");

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>

static PGconn* RankingConnection(Void) {
    static PGconn* Database;
    if (Database && PQstatus(Database) != CONNECTION_OK) {
        PQfinish(Database);
        Database = NULL;
    }
    if (!Database) Database = ServerOptionsConnectDatabase("cabal-dungeon-ranking");
    return Database && PQstatus(Database) == CONNECTION_OK ? Database : NULL;
}

/* O primeiro byte do nome e o tamanho com o terminador (cliente 0x1405A04E0) */
static Void RankingCopyName(Char* Target, const Char* Name) {
    size_t Length = strnlen(Name, 16);
    Target[0] = (Char)(Length + 1);
    memcpy(Target + 1, Name, Length);
}

static UInt8 RankingByte(PGresult* Rows, Int32 Row, Int32 Column) {
    return (UInt8)MIN(atoi(PQgetvalue(Rows, Row, Column)), 255);
}

static PGresult* RankingQuery(const Char* Query, Int32 DungeonID, Int32 CharacterID) {
    PGconn* Database = RankingConnection();
    if (!Database) return NULL;
    Char Dungeon[16], Character[16];
    snprintf(Dungeon, sizeof(Dungeon), "%d", DungeonID);
    snprintf(Character, sizeof(Character), "%d", CharacterID);
    const char* Values[] = { Dungeon, Character };
    PGresult* Rows = PQexecParams(Database, Query, CharacterID ? 2 : 1, NULL, Values, NULL, NULL, 0);
    if (!Rows || PQresultStatus(Rows) != PGRES_TUPLES_OK) {
        LogMessageFormat(LOG_LEVEL_ERROR, "DUNGEON_RANKING query failed: dungeon=%d %s", DungeonID, PQerrorMessage(Database));
        PQclear(Rows);
        return NULL;
    }
    return Rows;
}

#define RANKING_TODAY "(date_trunc('day', now() AT TIME ZONE 'America/Sao_Paulo') AT TIME ZONE 'America/Sao_Paulo')"

static Void RankingFillSingle(S2C_DATA_DUNGEON_RANKING* Response, Int32 DungeonID, Int32 CharacterID) {
    PGresult* Rows = RankingQuery(
        "WITH runs AS (SELECT m.character_id, m.level, m.battle_style, r.elapsed_seconds, r.finished_at "
        "  FROM dungeon_ranking_runs r JOIN dungeon_ranking_members m ON m.run_id = r.id WHERE r.dungeon_id = $1::int AND NOT r.party), "
        "best AS (SELECT DISTINCT ON (character_id) * FROM runs ORDER BY character_id, elapsed_seconds, finished_at), "
        "ranked AS (SELECT *, row_number() OVER (ORDER BY elapsed_seconds, finished_at, character_id) AS position FROM best), "
        "old_best AS (SELECT DISTINCT ON (character_id) * FROM runs WHERE finished_at < " RANKING_TODAY
        "  ORDER BY character_id, elapsed_seconds, finished_at), "
        "old_ranked AS (SELECT character_id, row_number() OVER (ORDER BY elapsed_seconds, finished_at, character_id) AS position FROM old_best) "
        "SELECT n.position, COALESCE(o.position, 0), c.id * 16 + c.\"index\", n.elapsed_seconds, n.battle_style, n.level, c.name, "
        "  (n.character_id = $2::int)::int "
        "FROM ranked n JOIN characters c ON c.id = n.character_id LEFT JOIN old_ranked o ON o.character_id = n.character_id "
        "WHERE n.position <= 30 OR n.character_id = $2::int ORDER BY n.position", DungeonID, CharacterID);
    for (Int32 Row = 0; Rows && Row < PQntuples(Rows); Row++) {
        S2C_DUNGEON_RANKING_SINGLE Entry;
        memset(&Entry, 0, sizeof(Entry));
        Entry.CurrentRank = RankingByte(Rows, Row, 0);
        Entry.BeforeRank = RankingByte(Rows, Row, 1);
        Entry.CharacterIndex = atoi(PQgetvalue(Rows, Row, 2));
        Entry.ClearTime = (UInt32)strtoul(PQgetvalue(Rows, Row, 3), NULL, 10);
        Entry.BattleStyle = RankingByte(Rows, Row, 4);
        Entry.Level = RankingByte(Rows, Row, 5);
        RankingCopyName(Entry.CharacterName, PQgetvalue(Rows, Row, 6));
        if (atoi(PQgetvalue(Rows, Row, 0)) <= RANKING_SINGLE_COUNT && Row < RANKING_SINGLE_COUNT) Response->SingleData[Row] = Entry;
        if (atoi(PQgetvalue(Rows, Row, 7))) Response->MySingleRank = Entry;
    }
    PQclear(Rows);
}

static Void RankingFillParty(S2C_DATA_DUNGEON_RANKING* Response, Int32 DungeonID) {
    PGresult* Rows = RankingQuery(
        "WITH runs AS (SELECT * FROM dungeon_ranking_runs WHERE dungeon_id = $1::int AND party), "
        "best AS (SELECT DISTINCT ON (leader_id) * FROM runs ORDER BY leader_id, elapsed_seconds, finished_at), "
        "ranked AS (SELECT *, row_number() OVER (ORDER BY elapsed_seconds, finished_at, leader_id) AS position FROM best), "
        "old_best AS (SELECT DISTINCT ON (leader_id) * FROM runs WHERE finished_at < " RANKING_TODAY
        "  ORDER BY leader_id, elapsed_seconds, finished_at), "
        "old_ranked AS (SELECT leader_id, row_number() OVER (ORDER BY elapsed_seconds, finished_at, leader_id) AS position FROM old_best) "
        "SELECT n.position, COALESCE(o.position, 0), l.id * 16 + l.\"index\", l.name, n.elapsed_seconds, "
        "  c.id * 16 + c.\"index\", c.name, m.battle_style, m.level "
        "FROM ranked n JOIN characters l ON l.id = n.leader_id JOIN dungeon_ranking_members m ON m.run_id = n.id "
        "JOIN characters c ON c.id = m.character_id LEFT JOIN old_ranked o ON o.leader_id = n.leader_id "
        "WHERE n.position <= 20 ORDER BY n.position, (m.character_id = n.leader_id) DESC, c.name", DungeonID, 0);
    Int32 Members = 0, Previous = 0;
    for (Int32 Row = 0; Rows && Row < PQntuples(Rows); Row++) {
        Int32 Position = atoi(PQgetvalue(Rows, Row, 0));
        if (Position < 1 || Position > RANKING_PARTY_COUNT) continue;
        S2C_DUNGEON_RANKING_PARTY* Party = &Response->PartyData[Position - 1];
        UInt32 ClearTime = (UInt32)strtoul(PQgetvalue(Rows, Row, 4), NULL, 10);
        if (Position != Previous) {
            Previous = Position;
            Members = 0;
            Party->CurrentRank = (UInt8)Position;
            Party->BeforeRank = RankingByte(Rows, Row, 1);
            Party->LeaderCharacterIndex = atoi(PQgetvalue(Rows, Row, 2));
            RankingCopyName(Party->LeaderName, PQgetvalue(Rows, Row, 3));
            Party->ClearTime = ClearTime;
        }
        if (Members >= RANKING_PARTY_MEMBERS) continue;
        S2C_DUNGEON_RANKING_PARTY_MEMBER* Member = &Party->Members[Members++];
        Member->CharacterIndex = atoi(PQgetvalue(Rows, Row, 5));
        Member->ClearTime = ClearTime;
        RankingCopyName(Member->CharacterName, PQgetvalue(Rows, Row, 6));
        Member->BattleStyle = RankingByte(Rows, Row, 7);
        Member->Level = RankingByte(Rows, Row, 8);
    }
    PQclear(Rows);
}

Void DungeonRankingOnComplete(ServerContextRef Server, ClientContextRef Client, RTWorldRef World, Int32 ElapsedSeconds) {
    if (!Server || !Server->ClientSocket || !Client || !World) return;
    Char IDs[256] = "{", Levels[256] = "{", Styles[256] = "{";
    size_t IDLength = 1, LevelLength = 1, StyleLength = 1;
    Int32 Count = 0, LeaderID = 0;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count && Count < RANKING_PARTY_MEMBERS; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Player = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Player || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) || Player->CharacterEntity.Serial < 1) continue;
        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Player->CharacterEntity);
        if (!Character || RTRuntimeGetWorldByCharacter(Server->Runtime, Character) != World || Character->GMDungeonVisitor ||
            !RTDungeonGetMember(World, Character->CharacterIndex, false)) continue;
        if (Character->TestBotGM || RTCharacterIsGM(Character)) return; /* GM nunca entra no ranking, nem o grupo em que ele jogou */
        const Char* Separator = Count ? "," : "";
        IDLength += (size_t)snprintf(IDs + IDLength, sizeof(IDs) - IDLength, "%s%d", Separator, Player->CharacterDatabaseID);
        LevelLength += (size_t)snprintf(Levels + LevelLength, sizeof(Levels) - LevelLength, "%s%d", Separator,
            (Int32)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level);
        StyleLength += (size_t)snprintf(Styles + StyleLength, sizeof(Styles) - StyleLength, "%s%d", Separator,
            (Int32)(Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3)));
        if (!LeaderID || Player->PartyLeaderIndex == (UInt32)Player->CharacterIndex) LeaderID = Player->CharacterDatabaseID;
        Count++;
    }
    PGconn* Database = Count ? RankingConnection() : NULL;
    if (!Database) return;
    IDs[IDLength] = Levels[LevelLength] = Styles[StyleLength] = '}';

    /* Quem saiu antes do fim nao aparece, mas a partida continua sendo de grupo */
    const Bool Party = World->DungeonMemberCount > 1;
    Char Dungeon[16], Elapsed[16], Leader[16];
    snprintf(Dungeon, sizeof(Dungeon), "%d", World->DungeonID);
    snprintf(Elapsed, sizeof(Elapsed), "%d", MAX(ElapsedSeconds, 1));
    snprintf(Leader, sizeof(Leader), "%d", LeaderID);
    const char* Values[] = { Dungeon, Party ? "true" : "false", Elapsed, Leader, IDs, Levels, Styles };
    PGresult* Result = PQexecParams(Database,
        "WITH run AS (INSERT INTO dungeon_ranking_runs (dungeon_id, party, elapsed_seconds, leader_id) "
        "  VALUES ($1::int, $2::boolean, $3::int, $4::int) RETURNING id) "
        "INSERT INTO dungeon_ranking_members (run_id, character_id, level, battle_style) "
        "SELECT run.id, m.character_id, m.level, m.battle_style FROM run, "
        "  unnest($5::int[], $6::int[], $7::int[]) AS m(character_id, level, battle_style)", 7, NULL, Values, NULL, NULL, 0);
    Bool Saved = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    LogMessageFormat(Saved ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR, "DUNGEON_RANKING run: dungeon=%d party=%d players=%d leader=%d seconds=%d saved=%d %s",
        World->DungeonID, (Int32)Party, Count, LeaderID, ElapsedSeconds, (Int32)Saved, Saved ? "" : PQerrorMessage(Database));
    PQclear(Result);
}
#else
Void DungeonRankingOnComplete(ServerContextRef Server, ClientContextRef Client, RTWorldRef World, Int32 ElapsedSeconds) {
    (void)Server; (void)Client; (void)World; (void)ElapsedSeconds;
}
#endif

CLIENT_PROCEDURE_BINDING(DUNGEON_RANKING) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    S2C_DATA_DUNGEON_RANKING* Response = PacketInit(S2C_DATA_DUNGEON_RANKING);
    Response->Command = S2C_DUNGEON_RANKING;
    Response->DungeonID = (Int32)Packet->DungeonID;

    time_t Now = time(NULL);
    struct tm* Tm = localtime(&Now);
    if (Tm) {
        Response->CurrentRankingDate = ((UInt32)(Tm->tm_year - 100) & 0x7F) | (((UInt32)(Tm->tm_mon + 1) & 0x0F) << 7) |
            (((UInt32)Tm->tm_mday & 0x1F) << 11) | (((UInt32)Tm->tm_hour & 0x1F) << 16);
    }
#ifdef CABAL_DATABASE_POSTGRESQL
    if (Response->DungeonID > 0 && Client->CharacterDatabaseID > 0) {
        RankingFillSingle(Response, Response->DungeonID, Client->CharacterDatabaseID);
        RankingFillParty(Response, Response->DungeonID);
    }
#endif
    SocketSend(Socket, Connection, Response);
}
