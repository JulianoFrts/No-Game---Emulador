#include "GuildState.h"
#include "DatabaseConnection.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
#endif

Bool ServerLoadCharacterGuildInfo(
    Int32 CharacterID,
    UInt32* GuildID,
    Char* GuildName,
    Int32 MaxNameLen,
    UInt32* GuildLevel,
    UInt32* GuildPermissions
) {
    if (GuildID) *GuildID = 0;
    if (GuildName && MaxNameLen > 0) GuildName[0] = 0;
    if (GuildLevel) *GuildLevel = 0;
    if (GuildPermissions) *GuildPermissions = 0;

    if (CharacterID <= 0) return true;

#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* Database = ServerOptionsConnectDatabase("cabal-character-guild-info");
    if (!Database || PQstatus(Database) != CONNECTION_OK) {
        if (Database) PQfinish(Database);
        LogMessage(LOG_LEVEL_WARNING, "Character guild info lookup unavailable");
        return false;
    }

    Char Param[16];
    snprintf(Param, sizeof(Param), "%d", CharacterID);
    const Char* Parameters[] = { Param };
    PGresult* Rows = PQexecParams(Database,
        "SELECT g.id, g.name, g.level, COALESCE(gg.permissions, 0) "
        "FROM guild_members gm "
        "JOIN guilds g ON g.id = gm.guild_id "
        "LEFT JOIN guild_groups gg ON gg.guild_id = gm.guild_id AND gg.group_index = gm.group_index "
        "WHERE gm.character_id = $1::int LIMIT 1",
        1, NULL, Parameters, NULL, NULL, 0);
    PQfinish(Database);

    if (!Rows || PQresultStatus(Rows) != PGRES_TUPLES_OK) {
        if (Rows) PQclear(Rows);
        LogMessage(LOG_LEVEL_WARNING, "Character guild info lookup failed");
        return false;
    }

    if (PQntuples(Rows) == 1) {
        if (GuildID) *GuildID = (UInt32)atoi(PQgetvalue(Rows, 0, 0));
        if (GuildName && MaxNameLen > 0) {
            strncpy(GuildName, PQgetvalue(Rows, 0, 1), MaxNameLen - 1);
            GuildName[MaxNameLen - 1] = 0;
        }
        if (GuildLevel) *GuildLevel = (UInt32)atoi(PQgetvalue(Rows, 0, 2));
        if (GuildPermissions) *GuildPermissions = (UInt32)strtoul(PQgetvalue(Rows, 0, 3), NULL, 10);
    }

    PQclear(Rows);
    return true;
#else
    return true;
#endif
}

Bool ServerLoadCharacterGuild(Int32 CharacterID, UInt32* GuildID, Char* GuildName, Int32 MaxNameLen) {
    return ServerLoadCharacterGuildInfo(CharacterID, GuildID, GuildName, MaxNameLen, NULL, NULL);
}

Int32 ServerGuildCreate(Int32 CharacterID, const Char* GuildName) {
    if (CharacterID <= 0 || !GuildName || !GuildName[0]) return 0;

#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* Database = ServerOptionsConnectDatabase("cabal-guild-create");
    if (!Database || PQstatus(Database) != CONNECTION_OK) {
        if (Database) PQfinish(Database);
        LogMessage(LOG_LEVEL_ERROR, "Guild create database connection failed");
        return 0;
    }

    Char ParamFounder[16];
    snprintf(ParamFounder, sizeof(ParamFounder), "%d", CharacterID);
    const Char* Parameters[] = { ParamFounder, GuildName };
    PGresult* Rows = PQexecParams(Database,
        "SELECT guild_create($1::int, $2::text, 30)",
        2, NULL, Parameters, NULL, NULL, 0);
    PQfinish(Database);

    if (!Rows || PQresultStatus(Rows) != PGRES_TUPLES_OK || PQntuples(Rows) != 1) {
        if (Rows) PQclear(Rows);
        LogMessage(LOG_LEVEL_ERROR, "Guild create query failed");
        return 0;
    }

    if (PQgetisnull(Rows, 0, 0)) {
        PQclear(Rows);
        return 0;
    }

    Int32 CreatedID = atoi(PQgetvalue(Rows, 0, 0));
    PQclear(Rows);
    return CreatedID;
#else
    return 0;
#endif
}
