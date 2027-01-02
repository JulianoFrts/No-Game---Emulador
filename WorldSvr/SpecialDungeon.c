#include "SpecialDungeon.h"
#include "Server.h"
#include "Context.h"
#include "DatabaseConnection.h"
#include <CoreLib/ServerOptions.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>

static PGconn* SpecialDungeonGetConnection(Void) {
    static PGconn* Database = NULL;
    if (Database && PQstatus(Database) != CONNECTION_OK) {
        PQfinish(Database);
        Database = NULL;
    }
    if (!Database) {
        Database = ServerOptionsConnectDatabase("cabal-special-dungeons");
    }
    return (Database && PQstatus(Database) == CONNECTION_OK) ? Database : NULL;
}
#endif

Int32 SpecialDungeonGetDailyLimit(Int32 DungeonID) {
    if (DungeonID == 4337) return 7;   /* Boss Arena: 7 entries daily */
    if (DungeonID == 4372) return 3;   /* Challenge Dungeon: 3 entries daily */
    return 99;                         /* Standard daily limit */
}

Void SpecialDungeonOnComplete(
    ServerContextRef Server,
    SocketRef Socket,
    SocketConnectionRef Connection,
    ClientContextRef Client,
    RTCharacterRef Character,
    RTWorldRef World,
    Int32 ElapsedSeconds
) {
    if (!Client || !Character || !World || Client->CharacterDatabaseID <= 0) return;

    Int32 DungeonID = World->DungeonID;
    Int64 Now = (Int64)time(NULL);

#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* Database = SpecialDungeonGetConnection();
    if (!Database) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Special dungeon DB unavailable: dungeon=%d character=%d",
            DungeonID, Client->CharacterDatabaseID);
        return;
    }

    Char ParamCid[16], ParamNow[32], ParamScore[32], ParamExtra[32], ParamExtra2[32];
    snprintf(ParamCid, sizeof(ParamCid), "%d", Client->CharacterDatabaseID);
    snprintf(ParamNow, sizeof(ParamNow), "%lld", (long long)Now);

    if (DungeonID == 4337) {
        /* Boss Arena (4337) */
        Int64 Score = (Int64)MAX(1000, 100000 - ElapsedSeconds * 100);
        snprintf(ParamScore, sizeof(ParamScore), "%lld", (long long)Score);

        const char* Params[] = { ParamCid, ParamNow, ParamScore };
        PGresult* Res = PQexecParams(
            Database,
            "INSERT INTO character_boss_arena (character_id, season_id, daily_entries, last_entry_at, best_score, today_best_score) "
            "VALUES ($1::int, 1, 1, $2::bigint, $3::bigint, $3::bigint) "
            "ON CONFLICT (character_id) DO UPDATE SET "
            "daily_entries = character_boss_arena.daily_entries + 1, "
            "last_entry_at = EXCLUDED.last_entry_at, "
            "best_score = GREATEST(character_boss_arena.best_score, EXCLUDED.best_score), "
            "today_best_score = GREATEST(character_boss_arena.today_best_score, EXCLUDED.today_best_score), "
            "updated_at = now();",
            3, NULL, Params, NULL, NULL, 0
        );
        if (Res) PQclear(Res);

        LogMessageFormat(LOG_LEVEL_INFO,
            "Special dungeon complete [Boss Arena]: character=%d score=%lld elapsed=%ds",
            Client->CharacterDatabaseID, (long long)Score, ElapsedSeconds);
    } else if (DungeonID == 4372) {
        /* Challenge Dungeon (4372) */
        Int64 Score = (Int64)MAX(1000, 200000 - ElapsedSeconds * 150);
        snprintf(ParamScore, sizeof(ParamScore), "%lld", (long long)Score);

        const char* Params[] = { ParamCid, ParamNow, ParamScore };
        PGresult* Res = PQexecParams(
            Database,
            "INSERT INTO character_challenge_dungeon (character_id, season_id, best_stage, best_score, current_stage, current_score, daily_entries, last_entry_at) "
            "VALUES ($1::int, 1, 15, $3::bigint, 15, $3::bigint, 1, $2::bigint) "
            "ON CONFLICT (character_id) DO UPDATE SET "
            "best_stage = GREATEST(character_challenge_dungeon.best_stage, 15), "
            "best_score = GREATEST(character_challenge_dungeon.best_score, EXCLUDED.best_score), "
            "current_stage = 15, "
            "current_score = EXCLUDED.current_score, "
            "daily_entries = character_challenge_dungeon.daily_entries + 1, "
            "last_entry_at = EXCLUDED.last_entry_at, "
            "updated_at = now();",
            3, NULL, Params, NULL, NULL, 0
        );
        if (Res) PQclear(Res);

        LogMessageFormat(LOG_LEVEL_INFO,
            "Special dungeon complete [Challenge Dungeon]: character=%d stage=15 score=%lld elapsed=%ds",
            Client->CharacterDatabaseID, (long long)Score, ElapsedSeconds);
    } else if (DungeonID == 4349) {
        /* Guild Dungeon (4349) */
        if (Client->GuildID > 0) {
            Char ParamGid[16];
            snprintf(ParamGid, sizeof(ParamGid), "%u", Client->GuildID);
            Int64 Score = (Int64)MAX(1000, 150000 - ElapsedSeconds * 100);
            snprintf(ParamScore, sizeof(ParamScore), "%lld", (long long)Score);

            const char* Params[] = { ParamGid, ParamScore, ParamNow };
            PGresult* Res = PQexecParams(
                Database,
                "INSERT INTO guild_dungeon_state (guild_id, difficulty, boost_step, current_score, best_score, last_run_at) "
                "VALUES ($1::int, 1, 0, $2::bigint, $2::bigint, $3::bigint) "
                "ON CONFLICT (guild_id) DO UPDATE SET "
                "current_score = EXCLUDED.current_score, "
                "best_score = GREATEST(guild_dungeon_state.best_score, EXCLUDED.best_score), "
                "last_run_at = EXCLUDED.last_run_at, "
                "updated_at = now();",
                3, NULL, Params, NULL, NULL, 0
            );
            if (Res) PQclear(Res);

            LogMessageFormat(LOG_LEVEL_INFO,
                "Special dungeon complete [Guild Dungeon]: guild=%u character=%d score=%lld elapsed=%ds",
                Client->GuildID, Client->CharacterDatabaseID, (long long)Score, ElapsedSeconds);
        }
    } else if (DungeonID >= 4386 && DungeonID <= 4388) {
        /* Solo Raid Stages 1..3 */
        Int32 Stage = (DungeonID == 4386) ? 1 : (DungeonID == 4387) ? 2 : 3;
        snprintf(ParamExtra, sizeof(ParamExtra), "%d", DungeonID);
        snprintf(ParamExtra2, sizeof(ParamExtra2), "%d", Stage);
        snprintf(ParamScore, sizeof(ParamScore), "%d", ElapsedSeconds);

        const char* Params[] = { ParamCid, ParamExtra, ParamExtra2, ParamScore, ParamNow };
        PGresult* Res = PQexecParams(
            Database,
            "INSERT INTO character_solo_raid (character_id, raid_id, stage_reached, best_clear_time, daily_clears, last_clear_at) "
            "VALUES ($1::int, $2::int, $3::int, $4::int, 1, $5::bigint) "
            "ON CONFLICT (character_id) DO UPDATE SET "
            "stage_reached = GREATEST(character_solo_raid.stage_reached, EXCLUDED.stage_reached), "
            "best_clear_time = CASE WHEN character_solo_raid.best_clear_time = 0 THEN EXCLUDED.best_clear_time ELSE LEAST(character_solo_raid.best_clear_time, EXCLUDED.best_clear_time) END, "
            "daily_clears = character_solo_raid.daily_clears + 1, "
            "last_clear_at = EXCLUDED.last_clear_at, "
            "updated_at = now();",
            5, NULL, Params, NULL, NULL, 0
        );
        if (Res) PQclear(Res);

        LogMessageFormat(LOG_LEVEL_INFO,
            "Special dungeon complete [Solo Raid]: character=%d dungeon=%d stage=%d clear_time=%ds",
            Client->CharacterDatabaseID, DungeonID, Stage, ElapsedSeconds);
    }
#endif
}
