#include "DungeonHold.h"
#include "DatabaseConnection.h"
#include "Server.h"
#include <stdio.h>
#include <string.h>

#define DUNGEON_HOLD_NOTICE_CHANNEL (772 - 6)
#define DUNGEON_HOLD_NOTICE_DUNGEON (773 - 6)
#define DUNGEON_HOLD_NOTICE_EXPIRES (777 - 6)

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* HoldConnection(Void) {
    static PGconn* Connection;
    if (Connection && PQstatus(Connection) != CONNECTION_OK) { PQfinish(Connection); Connection = NULL; }
    if (!Connection) Connection = ServerOptionsConnectDatabase("cabal-dungeon-hold");
    return Connection && PQstatus(Connection) == CONNECTION_OK ? Connection : NULL;
}
#endif

static Void HoldWrite(ServerContextRef Server, Int32 CharacterID, Int32 DungeonID, Int64 Remaining);

#ifdef CABAL_DATABASE_POSTGRESQL
static Void HoldExpireCharacter(Int32 CharacterID) {
    if (CharacterID <= 0) return;
    PGconn* DB = HoldConnection();
    if (!DB) return;
    char ID[16];
    snprintf(ID, sizeof ID, "%d", CharacterID);
    const char* Values[] = { ID };
    PGresult* Result = PQexecParams(DB,
        "UPDATE dungeon_instance_hold SET expires_at = now() - interval '1 second' "
        "WHERE character_id = $1::int AND expires_at > now()",
        1, NULL, Values, NULL, NULL, 0);
    PQclear(Result);
}
#endif

Bool DungeonHoldOnExit(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    if (!Server || !Client || !Character || Client->CharacterDatabaseID <= 0) return false;
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);
    if (!World || (World->Type != RUNTIME_WORLD_TYPE_DUNGEON && World->Type != RUNTIME_WORLD_TYPE_QUEST_DUNGEON) || World->DungeonID <= 0) return false;
    if (Server->Flags & SERVER_FLAGS_SHUTTING_DOWN) {
        /* Reinicio/desligamento do canal: nao cria guarda; grava apenas o calabouco ja expirado
           para o proximo login posicionar na porta/saida dele sem aviso de calabouco em progresso. */
        HoldWrite(Server, Client->CharacterDatabaseID, World->DungeonID, -1);
        return false;
    }
    /* Pausada, a saida retoma (RTWorldDespawnCharacter); o prazo da missao conta desde a pausa */
    Timestamp Now = World->DungeonPaused && World->DungeonPausedAt ? World->DungeonPausedAt : GetMonotonicMilliseconds();
    /* RTDungeonHold so guarda quando ele e o ultimo dentro; no grupo, com outros la, a instancia segue e ele volta por ela */
    if (!RTDungeonHold(World, Client->CharacterDatabaseID,
            Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Now)) {
        /* Sem guarda (outros dentro, terminado, sem tempo): grava so qual calabouco era, ja vencido, para o login cair na saida dele */
        HoldWrite(Server, Client->CharacterDatabaseID, World->DungeonID, -1);
        return false;
    }
    Timestamp Deadline = RTDungeonHoldDeadline(World);
    Int64 Remaining = Deadline > Now ? (Int64)((Deadline - Now) / 1000) : 0;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon held: character=%d dungeon=%d world=%d seconds=%lld channel=%u",
        Client->CharacterDatabaseID, World->DungeonID, World->WorldIndex, (long long)Remaining, (UInt32)Server->Config->WorldSvr.WorldID);
    HoldWrite(Server, Client->CharacterDatabaseID, World->DungeonID, Remaining);
    return true;
}

Void DungeonHoldExpireChannel(ServerContextRef Server) {
    if (!Server || !Server->Config) return;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = HoldConnection();
    if (!DB) return;
    char Channel[8];
    snprintf(Channel, sizeof Channel, "%u", (UInt32)Server->Config->WorldSvr.WorldID);
    const char* Values[] = { Channel };
    PGresult* Result = PQexecParams(DB,
        "UPDATE dungeon_instance_hold SET expires_at = now() - interval '1 second' "
        "WHERE channel = $1::smallint AND expires_at > now()",
        1, NULL, Values, NULL, NULL, 0);
    if (!Result || PQresultStatus(Result) != PGRES_COMMAND_OK) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon hold channel expiration failed: channel=%u",
            (UInt32)Server->Config->WorldSvr.WorldID);
    } else {
        const char* Affected = PQcmdTuples(Result);
        if (Affected && Affected[0] && strcmp(Affected, "0") != 0) {
            LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon holds expired for channel=%u count=%s",
                (UInt32)Server->Config->WorldSvr.WorldID, Affected);
        }
    }
    PQclear(Result);
#endif
}

static Void HoldWrite(ServerContextRef Server, Int32 CharacterID, Int32 DungeonID, Int64 Remaining) {
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = HoldConnection();
    if (!DB) return;
    char ID[16], Channel[8], Dungeon[16], Seconds[24];
    snprintf(ID, sizeof ID, "%d", CharacterID);
    snprintf(Channel, sizeof Channel, "%u", (UInt32)Server->Config->WorldSvr.WorldID);
    snprintf(Dungeon, sizeof Dungeon, "%d", DungeonID);
    snprintf(Seconds, sizeof Seconds, "%lld", (long long)Remaining);
    const char* Values[] = { ID, Channel, Dungeon, Seconds };
    PGresult* Result = PQexecParams(DB,
        "INSERT INTO dungeon_instance_hold (character_id, channel, dungeon_id, expires_at) "
        "VALUES ($1::int, $2::smallint, $3::int, now() + make_interval(secs => $4::int)) "
        "ON CONFLICT (character_id) DO UPDATE SET channel = EXCLUDED.channel, dungeon_id = EXCLUDED.dungeon_id, "
        "expires_at = EXCLUDED.expires_at", 4, NULL, Values, NULL, NULL, 0);
    if (!Result || PQresultStatus(Result) != PGRES_COMMAND_OK) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon hold notice not saved: character=%d", CharacterID);
    }
    PQclear(Result);
#else
    (void)Server; (void)CharacterID; (void)DungeonID; (void)Remaining;
#endif
}

Int32 DungeonHoldLastDungeon(Int32 CharacterID) {
    if (CharacterID <= 0) return 0;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = HoldConnection();
    if (!DB) return 0;
    char ID[16];
    snprintf(ID, sizeof ID, "%d", CharacterID);
    const char* Values[] = { ID };
    PGresult* Rows = PQexecParams(DB, "SELECT dungeon_id FROM dungeon_instance_hold WHERE character_id = $1::int",
        1, NULL, Values, NULL, NULL, 0);
    Int32 DungeonID = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1 ? atoi(PQgetvalue(Rows, 0, 0)) : 0;
    PQclear(Rows);
    return DungeonID;
#else
    return 0;
#endif
}

Bool DungeonHoldWriteNotice(ServerContextRef Server, RTCharacterRef Character, Int32 CharacterID, UInt8* PartyInfoData, Int32 Length) {
    if (CharacterID <= 0 || !PartyInfoData || Length < DUNGEON_HOLD_NOTICE_EXPIRES + 8) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = HoldConnection();
    if (!DB) return false;
    char ID[16];
    snprintf(ID, sizeof ID, "%d", CharacterID);
    const char* Values[] = { ID };
    PGresult* Rows = PQexecParams(DB,
        "SELECT channel, dungeon_id, extract(epoch FROM expires_at)::bigint FROM dungeon_instance_hold "
        "WHERE character_id = $1::int AND expires_at > now()", 1, NULL, Values, NULL, NULL, 0);
    Bool Found = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1;
    if (Found) {
        UInt8 Channel = (UInt8)atoi(PQgetvalue(Rows, 0, 0));
        UInt32 Dungeon = (UInt32)strtoul(PQgetvalue(Rows, 0, 1), NULL, 10);
        UInt64 Expires = (UInt64)strtoull(PQgetvalue(Rows, 0, 2), NULL, 10);
        if (Server && Server->Config && Server->Runtime &&
            Channel == (UInt8)Server->Config->WorldSvr.WorldID) {
            Bool Alive = Character &&
                RTRuntimeFindHeldDungeon(Server->Runtime, Character, (Int32)Dungeon, GetMonotonicMilliseconds()) != NULL;
            if (!Alive) {
                PQclear(Rows);
                HoldExpireCharacter(CharacterID);
                LogMessageFormat(LOG_LEVEL_CONNECTION,
                    "Dungeon hold notice suppressed (instance absent in RAM): character=%d channel=%u dungeon=%u",
                    CharacterID, (UInt32)Channel, Dungeon);
                return false;
            }
        }
        PartyInfoData[DUNGEON_HOLD_NOTICE_CHANNEL] = Channel;
        memcpy(PartyInfoData + DUNGEON_HOLD_NOTICE_DUNGEON, &Dungeon, 4);
        memcpy(PartyInfoData + DUNGEON_HOLD_NOTICE_EXPIRES, &Expires, 8);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon hold notice: character=%d channel=%u dungeon=%u expires=%llu",
            CharacterID, (UInt32)Channel, Dungeon, (unsigned long long)Expires);
    }
    PQclear(Rows);
    return Found;
#else
    (void)Server; (void)Character;
    return false;
#endif
}

Void DungeonHoldClear(Int32 CharacterID) {
    if (CharacterID <= 0) return;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = HoldConnection();
    if (!DB) return;
    char ID[16];
    snprintf(ID, sizeof ID, "%d", CharacterID);
    const char* Values[] = { ID };
    PQclear(PQexecParams(DB, "DELETE FROM dungeon_instance_hold WHERE character_id = $1::int", 1, NULL, Values, NULL, NULL, 0));
#endif
}
