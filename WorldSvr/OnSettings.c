#include "DatabaseConnection.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
#include <stdlib.h>
#endif

#define SETTINGS_MAX_DATA_LENGTH 4096

enum {
    SETTINGS_BLOCK_HOTKEYS,
    SETTINGS_BLOCK_OPTIONS,
    SETTINGS_BLOCK_MACROS,
    SETTINGS_BLOCK_COUNT,
};

#ifdef CABAL_DATABASE_POSTGRESQL
/* The client composes these blobs itself; they are stored untouched per character and returned by 2502. */
static PGconn* SettingsConnection;

static Bool SettingsConnectionReady(Void) {
    if (SettingsConnection && PQstatus(SettingsConnection) == CONNECTION_OK) return true;
    if (SettingsConnection) { PQfinish(SettingsConnection); SettingsConnection = NULL; }
    SettingsConnection = ServerOptionsConnectDatabase("cabal-settings");
    return SettingsConnection && PQstatus(SettingsConnection) == CONNECTION_OK;
}

static Bool SettingsStore(Int32 CharacterID, Int32 Block, const UInt8* Data, Int32 Length) {
    static const char* Statements[SETTINGS_BLOCK_COUNT] = {
        "INSERT INTO character_settings(character_id,hotkeys) VALUES($1::int,$2::bytea) ON CONFLICT (character_id) DO UPDATE SET hotkeys=EXCLUDED.hotkeys, updated_at=now()",
        "INSERT INTO character_settings(character_id,options) VALUES($1::int,$2::bytea) ON CONFLICT (character_id) DO UPDATE SET options=EXCLUDED.options, updated_at=now()",
        "INSERT INTO character_settings(character_id,macros) VALUES($1::int,$2::bytea) ON CONFLICT (character_id) DO UPDATE SET macros=EXCLUDED.macros, updated_at=now()",
    };
    if (Block < 0 || Block >= SETTINGS_BLOCK_COUNT || !SettingsConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", CharacterID);
    const char* Params[2] = {Id, (const char*)Data};
    int Lengths[2] = {0, Length};
    int Formats[2] = {0, 1};
    PGresult* Result = PQexecParams(SettingsConnection, Statements[Block], 2, NULL, Params, Lengths, Formats, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    if (!Ok) LogMessageFormat(LOG_LEVEL_ERROR, "Settings store failed for character %d block %d", CharacterID, Block);
    PQclear(Result);
    return Ok;
}

// Fills Blocks/Lengths (each SETTINGS_MAX_DATA_LENGTH wide); a missing row leaves everything empty.
static Bool SettingsLoad(Int32 CharacterID, UInt8 Blocks[SETTINGS_BLOCK_COUNT][SETTINGS_MAX_DATA_LENGTH], Int32 Lengths[SETTINGS_BLOCK_COUNT]) {
    for (Int32 Index = 0; Index < SETTINGS_BLOCK_COUNT; Index++) Lengths[Index] = 0;
    if (!SettingsConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", CharacterID);
    const char* Params[1] = {Id};
    PGresult* Result = PQexecParams(SettingsConnection, "SELECT hotkeys, options, macros FROM character_settings WHERE character_id=$1::int", 1, NULL, Params, NULL, NULL, 1);
    if (!Result || PQresultStatus(Result) != PGRES_TUPLES_OK) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Settings load failed for character %d", CharacterID);
        PQclear(Result);
        return false;
    }
    if (PQntuples(Result) == 1) {
        for (Int32 Index = 0; Index < SETTINGS_BLOCK_COUNT; Index++) {
            Int32 Length = PQgetlength(Result, 0, Index);
            if (Length > SETTINGS_MAX_DATA_LENGTH) continue;
            memcpy(Blocks[Index], PQgetvalue(Result, 0, Index), Length);
            Lengths[Index] = Length;
        }
    }
    PQclear(Result);
    return true;
}
#else
static Bool SettingsStore(Int32 CharacterID, Int32 Block, const UInt8* Data, Int32 Length) { (void)CharacterID; (void)Block; (void)Data; (void)Length; return false; }
static Bool SettingsLoad(Int32 CharacterID, UInt8 Blocks[SETTINGS_BLOCK_COUNT][SETTINGS_MAX_DATA_LENGTH], Int32 Lengths[SETTINGS_BLOCK_COUNT]) {
    (void)CharacterID; (void)Blocks;
    for (Int32 Index = 0; Index < SETTINGS_BLOCK_COUNT; Index++) Lengths[Index] = 0;
    return false;
}
#endif

static Void SettingsHandleStore(ClientContextRef Client, RTCharacterRef Character, UInt32 Length, UInt32 DataLength, const UInt8* Data, Int32 Block, Int32 HeaderLength) {
    if (!Character || !Client) return;
    // Invalid data is ignored (never disconnects): the previous stored settings stay intact.
    if (DataLength > SETTINGS_MAX_DATA_LENGTH || Length != (UInt32)HeaderLength + DataLength) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Settings block %d refused: length=%u data=%u", Block, Length, DataLength);
        return;
    }
    SettingsStore(Client->CharacterDatabaseID, Block, Data, (Int32)DataLength);
}

CLIENT_PROCEDURE_BINDING(GET_SETTINGS) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    // Experiment, off by default (Features.SettingsEnabled=1): no answer, like before this handler existed
    CString Disabled = (ServerOptionsGet()->SettingsEnabled ? "0" : "1");
    if (Disabled && strcmp(Disabled, "1") == 0) {
        LogMessage(LOG_LEVEL_ERROR, "GET_SETTINGS ignored (Features.SettingsEnabled=1)");
        return;
    }

    static UInt8 Blocks[SETTINGS_BLOCK_COUNT][SETTINGS_MAX_DATA_LENGTH];
    Int32 Lengths[SETTINGS_BLOCK_COUNT];
    SettingsLoad(Client->CharacterDatabaseID, Blocks, Lengths);

    S2C_DATA_GET_SETTINGS* Response = PacketInit(S2C_DATA_GET_SETTINGS);
    Response->Command = S2C_GET_SETTINGS;
    Response->HotKeysDataLength = Lengths[SETTINGS_BLOCK_HOTKEYS];
    Response->OptionsDataLength = Lengths[SETTINGS_BLOCK_OPTIONS];
    Response->MacrosDataLength = Lengths[SETTINGS_BLOCK_MACROS];
    for (Int32 Index = 0; Index < SETTINGS_BLOCK_COUNT; Index++) {
        if (Lengths[Index] > 0) PacketAppendMemoryCopy(Blocks[Index], Lengths[Index]);
    }
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(SET_SETTINGS_HOTKEYS) {
    SettingsHandleStore(Client, Character, Packet->Signature.Length, Packet->DataLength, Packet->Data, SETTINGS_BLOCK_HOTKEYS, sizeof(C2S_DATA_SET_SETTINGS_HOTKEYS));
}

CLIENT_PROCEDURE_BINDING(SET_SETTINGS_OPTIONS) {
    SettingsHandleStore(Client, Character, Packet->Signature.Length, Packet->DataLength, Packet->Data, SETTINGS_BLOCK_OPTIONS, sizeof(C2S_DATA_SET_SETTINGS_OPTIONS));
}

CLIENT_PROCEDURE_BINDING(SET_SETTINGS_MACROS) {
    SettingsHandleStore(Client, Character, Packet->Signature.Length, Packet->DataLength, Packet->Data, SETTINGS_BLOCK_MACROS, sizeof(C2S_DATA_SET_SETTINGS_MACROS));
}
