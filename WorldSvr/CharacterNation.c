#include "CharacterNation.h"
#include "DatabaseConnection.h"
#include <stdio.h>
#include <stdlib.h>

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>

static PGresult* LoadNations(Int32 AccountID, Int32 CharacterID) {
    PGconn* Database = ServerOptionsConnectDatabase("cabal-character-nation");
    if (!Database || PQstatus(Database) != CONNECTION_OK) {
        if (Database) PQfinish(Database);
        LogMessage(LOG_LEVEL_WARNING, "Character nation lookup unavailable");
        return NULL;
    }

    char Account[16], Character[16];
    snprintf(Account, sizeof(Account), "%d", AccountID);
    snprintf(Character, sizeof(Character), "%d", CharacterID);
    const char* Parameters[] = { Account, Character };
    PGresult* Rows = PQexecParams(Database,
        "SELECT id,nation FROM characters WHERE account_id=$1::int AND ($2::int=0 OR id=$2::int)",
        2, NULL, Parameters, NULL, NULL, 0);
    PQfinish(Database);
    if (!Rows || PQresultStatus(Rows) != PGRES_TUPLES_OK) {
        if (Rows) PQclear(Rows);
        LogMessage(LOG_LEVEL_WARNING, "Character nation lookup failed");
        return NULL;
    }
    return Rows;
}
#endif

Void ServerLoadCharacterNations(Int32 AccountID, GAME_DATA_CHARACTER_INDEX* Characters) {
#ifdef CABAL_DATABASE_POSTGRESQL
    PGresult* Rows = LoadNations(AccountID, 0);
    if (!Rows) return;
    for (Int32 Row = 0; Row < PQntuples(Rows); Row++) {
        Int32 ID = atoi(PQgetvalue(Rows, Row, 0));
        Int32 Nation = atoi(PQgetvalue(Rows, Row, 1));
        if (Nation < 0 || Nation > 3) continue;
        for (Int32 Slot = 0; Slot < MAX_CHARACTER_COUNT; Slot++) {
            if (Characters[Slot].ID == ID) {
                /* S2C 133 +46 (EP42_CHARACTER_INDEX.NationMask): o receptor 0x1409040d4 le a nacao nos 4 bits baixos (byte & 0x0F,
                   1 Capella, 2 Procyon, 3 GM) e uma flag nos 4 altos. Mandar 1 << Nation deixava Procyon como 4 e o cliente recusava
                   a Missao de Guerra (msg 822 "Somente personagens com nacao...", sub_14093ED28 exige 1..3). */
                Characters[Slot].NationMask = (UInt8)Nation;
                break;
            }
        }
    }
    PQclear(Rows);
#else
    (void)AccountID;
    (void)Characters;
#endif
}

UInt8 ServerLoadCharacterNation(Int32 AccountID, Int32 CharacterID) {
#ifdef CABAL_DATABASE_POSTGRESQL
    PGresult* Rows = LoadNations(AccountID, CharacterID);
    if (!Rows) return 0;
    Int32 Nation = PQntuples(Rows) == 1 ? atoi(PQgetvalue(Rows, 0, 1)) : 0;
    PQclear(Rows);
    return (UInt8)(Nation >= 0 && Nation <= 3 ? Nation : 0);
#else
    (void)AccountID;
    (void)CharacterID;
    return 0;
#endif
}

Bool ServerSaveCharacterNation(Int32 CharacterID, UInt8 Nation) {
#ifdef CABAL_DATABASE_POSTGRESQL
    /* So Capella (1) e Procyon (2): o jogo nunca pode gravar GM (3) nem tirar a nacao */
    if (CharacterID <= 0 || (Nation != 1 && Nation != 2)) return false;
    PGconn* Database = ServerOptionsConnectDatabase("cabal-character-nation");
    if (!Database || PQstatus(Database) != CONNECTION_OK) {
        if (Database) PQfinish(Database);
        return false;
    }
    char Character[16], Value[8];
    snprintf(Character, sizeof(Character), "%d", CharacterID);
    snprintf(Value, sizeof(Value), "%u", (UInt32)Nation);
    const char* Parameters[] = { Character, Value };
    PGresult* Result = PQexecParams(Database, "UPDATE characters SET nation=$2::smallint WHERE id=$1::int", 2, NULL, Parameters, NULL, NULL, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_COMMAND_OK && atoi(PQcmdTuples(Result)) == 1;
    if (Result) PQclear(Result);
    PQfinish(Database);
    return Ok;
#else
    (void)CharacterID;
    (void)Nation;
    return false;
#endif
}
