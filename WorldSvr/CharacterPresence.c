#include "CharacterPresence.h"
#include "DatabaseConnection.h"
#include "Server.h"
#include <stdio.h>

static Void PresenceExecute(const Char* Query, Int32 Count, const char* const* Values) {
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = ServerOptionsConnectDatabase("cabal-character-presence");
    if (!DB || PQstatus(DB) != CONNECTION_OK) {
        if (DB) PQfinish(DB);
        LogMessage(LOG_LEVEL_ERROR, "Character presence not saved: database unavailable");
        return;
    }
    PGresult* Result = PQexecParams(DB, Query, Count, NULL, Values, NULL, NULL, 0);
    if (PQresultStatus(Result) != PGRES_COMMAND_OK) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Character presence not saved (migration 0100 required): %s", PQerrorMessage(DB));
    }
    PQclear(Result);
    PQfinish(DB);
#else
    (void)Query;
    (void)Count;
    (void)Values;
#endif
}

Void CharacterPresenceReset(ServerContextRef Server) {
    if (!Server || !Server->Config) return;
    Char World[16];
    snprintf(World, sizeof(World), "%d", (Int32)Server->Config->WorldSvr.WorldID);
    const char* Values[] = { World };
    PresenceExecute("UPDATE character_presence SET left_at = now() WHERE world_id = $1::int AND left_at IS NULL", 1, Values);
}

Void CharacterPresenceEnter(ServerContextRef Server, ClientContextRef Client, SocketConnectionRef Connection) {
    if (!Server || !Client || !Connection || Client->CharacterDatabaseID < 1) return;
    Char Character[16], World[16];
    snprintf(Character, sizeof(Character), "%d", Client->CharacterDatabaseID);
    snprintf(World, sizeof(World), "%d", (Int32)Server->Config->WorldSvr.WorldID);
    const char* Values[] = { Character, World, Connection->AddressIP };
    PresenceExecute("INSERT INTO character_presence (character_id, world_id, session_ip) VALUES ($1::int, $2::int, $3::text) "
        "ON CONFLICT (character_id) DO UPDATE SET world_id = EXCLUDED.world_id, session_ip = EXCLUDED.session_ip, "
        "entered_at = now(), left_at = NULL", 3, Values);
}

Void CharacterPresenceLeave(ServerContextRef Server, ClientContextRef Client) {
    if (!Server || !Client || Client->CharacterDatabaseID < 1) return;
    Char Character[16], World[16];
    snprintf(Character, sizeof(Character), "%d", Client->CharacterDatabaseID);
    snprintf(World, sizeof(World), "%d", (Int32)Server->Config->WorldSvr.WorldID);
    const char* Values[] = { Character, World };
    /* So se ainda estiver neste canal: na troca, o canal novo pode ja ter gravado a entrada */
    PresenceExecute("UPDATE character_presence SET left_at = now() WHERE character_id = $1::int AND world_id = $2::int AND left_at IS NULL",
        2, Values);
}
