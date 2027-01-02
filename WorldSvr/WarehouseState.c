#include "DatabaseConnection.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "WarehouseState.h"
#include "Server.h"

Void WarehouseMarkChanged(RTRuntimeRef Runtime, struct _ClientContext* Client) {
    if (!Client) return;
    Client->WarehouseChanged = true;
    if (!Runtime || Client->CharacterEntity.Serial < 1) return;
    RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Client->CharacterEntity);
    if (Character) Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
}

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>

// Same connection settings as OnMail.c
static PGconn* WarehouseConnection;

static Bool WarehouseConnectionReady(Void) {
    if (WarehouseConnection && PQstatus(WarehouseConnection) == CONNECTION_OK) return true;
    if (WarehouseConnection) { PQfinish(WarehouseConnection); WarehouseConnection = NULL; }
    WarehouseConnection = ServerOptionsConnectDatabase("cabal-warehouse");
    return WarehouseConnection && PQstatus(WarehouseConnection) == CONNECTION_OK;
}

Void WarehouseTouch(Int32 AccountID) {
    if (!WarehouseConnectionReady()) return;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", AccountID);
    const char* Params[1] = {Id};
    PGresult* Result = PQexecParams(WarehouseConnection,
        "INSERT INTO editor_warehouse_open(account_id, last_activity) VALUES($1::int, now()) ON CONFLICT (account_id) DO UPDATE SET last_activity = now()",
        1, NULL, Params, NULL, NULL, 0);
    PQclear(Result);
}

Bool WarehouseReload(Int32 AccountID, struct _RTCharacterWarehouseInfo* Warehouse) {
    if (!WarehouseConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", AccountID);
    const char* Params[1] = {Id};
    int Formats[1] = {0};
    PGresult* Result = PQexecParams(WarehouseConnection, "SELECT warehouse_data FROM accounts WHERE account_id = $1::int", 1, NULL, Params, NULL, Formats, 1);
    Bool Ok = false;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) {
        if (PQgetlength(Result, 0, 0) == (int)sizeof(struct _RTCharacterWarehouseInfo)) {
            memcpy(Warehouse, PQgetvalue(Result, 0, 0), sizeof(struct _RTCharacterWarehouseInfo));
            Ok = true;
        } else {
            LogMessageFormat(LOG_LEVEL_WARNING, "WarehouseReload: account %d has %d bytes, expected %d", AccountID, PQgetlength(Result, 0, 0), (Int32)sizeof(struct _RTCharacterWarehouseInfo));
        }
    }
    PQclear(Result);
    return Ok;
}
/* Copy of the saved data of a character (stats, level, style and visible equipment); used to dress the GM bot like a real character */
Bool CharacterTemplateLoad(Int32 CharacterID, struct _RTCharacterInfo* Info, struct _RTCharacterEquipmentInfo* Equipment) {
    if (!WarehouseConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", CharacterID);
    const char* Params[1] = {Id};
    PGresult* Result = PQexecParams(WarehouseConnection, "SELECT character_data, equipment_data FROM characters WHERE id = $1::int", 1, NULL, Params, NULL, NULL, 1);
    Bool Ok = false;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) {
        if (PQgetlength(Result, 0, 0) == (int)sizeof(*Info) && PQgetlength(Result, 0, 1) == (int)sizeof(*Equipment)) {
            memcpy(Info, PQgetvalue(Result, 0, 0), sizeof(*Info));
            memcpy(Equipment, PQgetvalue(Result, 0, 1), sizeof(*Equipment));
            Ok = true;
        } else {
            LogMessageFormat(LOG_LEVEL_WARNING, "CharacterTemplateLoad: character %d has %d + %d bytes, expected %d + %d", CharacterID, PQgetlength(Result, 0, 0), PQgetlength(Result, 0, 1), (Int32)sizeof(*Info), (Int32)sizeof(*Equipment));
        }
    }
    PQclear(Result);
    return Ok;
}
#endif
#ifndef CABAL_DATABASE_POSTGRESQL
Bool CharacterTemplateLoad(Int32 CharacterID, struct _RTCharacterInfo* Info, struct _RTCharacterEquipmentInfo* Equipment) { (void)CharacterID; (void)Info; (void)Equipment; return false; }
Void WarehouseTouch(Int32 AccountID) { (void)AccountID; }
Bool WarehouseReload(Int32 AccountID, struct _RTCharacterWarehouseInfo* Warehouse) { (void)AccountID; (void)Warehouse; return false; }
#endif