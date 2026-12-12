#include "DatabaseConnection.h"
#include "EditorPresence.h"
#include "EditorPresencePolicy.h"
#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
#include <stdlib.h>

/* Shared account locks on this dedicated connection conflict with the editor's
   exclusive transaction lock. Never use the normal character-save connection. */
typedef struct _EditorLease { Int32 CharacterID; struct _EditorLease* Next; } EditorLease;
static PGconn* Presence;
static EditorLease* Leases;
static Bool Enabled, Healthy;
static Int32 WorldID;
static Timestamp LastPoll;

static Bool QueryBool(const char* SQL, Int32 Value) {
    char Text[24]; snprintf(Text, sizeof(Text), "%d", Value);
    const char* Values[] = { Text };
    PGresult* Result = PQexecParams(Presence, SQL, 1, NULL, Values, NULL, NULL, 0);
    Bool Success = Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1;
    Bool ValueResult = Success && strcmp(PQgetvalue(Result, 0, 0), "t") == 0;
    if (!Success) Healthy = false;
    PQclear(Result);
    return ValueResult;
}

Void EditorPresenceStart(ServerContextRef Server) {
    const char* Flag = (ServerOptionsGet()->EditorPresence ? "1" : "0");
    Enabled = Flag && strcmp(Flag, "1") == 0;
    if (!Enabled) return;
    WorldID = Server->Config->WorldSvr.WorldID;
    char AppName[80]; snprintf(AppName, sizeof(AppName), "cabal-editor-presence-%d", WorldID);
    Presence = ServerOptionsConnectDatabase(AppName);
    Healthy = Presence && PQstatus(Presence) == CONNECTION_OK;
    if (!Healthy || !QueryBool("INSERT INTO editor_world_presence(world_id,backend_pid,heartbeat) VALUES($1,pg_backend_pid(),clock_timestamp()) ON CONFLICT(world_id) DO UPDATE SET backend_pid=pg_backend_pid(),heartbeat=clock_timestamp() RETURNING true", WorldID)) {
        FatalError("Editor character presence could not initialize; no unsafe fallback");
    }
    LogMessage(LOG_LEVEL_INFO, "Editor presence ready (character loading/runtime/final-save locks)");
}

Bool EditorPresenceAcquire(Int32 CharacterID) {
    if (!Enabled) return true;
    if (!Healthy || CharacterID < 1) return false;
    for (EditorLease* Lease = Leases; Lease; Lease = Lease->Next) if (Lease->CharacterID == CharacterID) return true;
    if (!QueryBool("SELECT pg_try_advisory_lock_shared(1128350273,$1::integer)", CharacterID)) return false;
    EditorLease* Lease = malloc(sizeof(*Lease));
    if (!Lease) FatalError("Editor lease allocation failed");
    Lease->CharacterID = CharacterID; Lease->Next = Leases; Leases = Lease;
    return true;
}

Void EditorPresencePoll(ServerContextRef Server) {
    if (!Enabled || !Healthy) return;
    Timestamp Now = GetMonotonicMilliseconds();
    if (Now - LastPoll < (Timestamp)ServerOptionsGet()->EditorPresencePollMs) return;
    LastPoll = Now;
    EditorLease** Link = &Leases;
    while (*Link) {
        EditorLease* Lease = *Link;
        Bool Active = false, Saving = false, Loading = false;
        for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
            SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
            ClientContextRef Client = Connection ? Connection->Userdata : NULL;
            if (Client && Client->CharacterDatabaseID == Lease->CharacterID) {
                Active |= Client->CharacterEntity.Serial > 0;
                Loading |= Client->EditorCharacterLoading;
            }
        }
        for (Int32 Index = 0; Index < Server->CharacterSaveCount; Index++) {
            if (Server->CharacterSaves[Index].CharacterID == Lease->CharacterID) { Saving = true; break; }
        }
        if (EditorPresenceKeepLease(Active, Saving, Loading)) { Link = &Lease->Next; continue; }
        if (!QueryBool("SELECT pg_advisory_unlock_shared(1128350273,$1::integer)", Lease->CharacterID)) return;
        *Link = Lease->Next; free(Lease);
    }
    if (!QueryBool("UPDATE editor_world_presence SET heartbeat=clock_timestamp() WHERE world_id=$1 AND backend_pid=pg_backend_pid() RETURNING true", WorldID)) {
        Healthy = false;
        LogMessage(LOG_LEVEL_ERROR, "Editor presence unavailable; character verification blocked");
    }
}

Void EditorPresenceStop(Void) {
    if (Presence) PQfinish(Presence);
    Presence = NULL; Healthy = false;
    while (Leases) { EditorLease* Next = Leases->Next; free(Leases); Leases = Next; }
}
#else
Void EditorPresenceStart(ServerContextRef Server) { (void)Server; }
Bool EditorPresenceAcquire(Int32 CharacterID) { (void)CharacterID; return true; }
Void EditorPresencePoll(ServerContextRef Server) { (void)Server; }
Void EditorPresenceStop(Void) {}
#endif
