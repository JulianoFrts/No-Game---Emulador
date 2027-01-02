#include "Bm3ComboConfig.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "DatabaseConnection.h"
#include "Server.h"
#include <stdio.h>
#include <string.h>

/* Configuracao de Combo do Modo Batalha 3 (EP42). C2S 3155 (emissor 0x1404B420C, 31 bytes): u32 tecnica, u8 Repeticao Automatica,
   3 x {u8 golpes[4] (1 = A, 2 = B), u8 ligado}, u8 especialidade. Resposta oficial S2C 3156 so com o cabecalho (captura 17/11).
   Guardada por personagem em character_bm3_combo (migracao 0048) e usada no Fatal (Bm3Synergy.c). */

static Void DecodeConfig(struct _RTBm3ComboConfig* Config, const UInt8* Data) {
    memset(Config, 0, sizeof(*Config));
    memcpy(&Config->Technique, Data, 4);
    Config->AutoRepeat = Data[4];
    for (Int32 Row = 0; Row < 3; Row++) {
        memcpy(Config->Rows[Row], Data + 5 + Row * 5, 4);
        Config->RowOn[Row] = Data[5 + Row * 5 + 4];
    }
    Config->Specialty = Data[20];
    Config->Loaded = true;
}

static Bool ValidConfig(const UInt8* Data) {
    if (Data[4] > 1 || Data[20] > 3) return false;
    for (Int32 Row = 0; Row < 3; Row++) {
        for (Int32 Hit = 0; Hit < 4; Hit++) if (Data[5 + Row * 5 + Hit] > 2) return false;
        if (Data[5 + Row * 5 + 4] > 1) return false;
    }
    return true;
}

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* Bm3Connection(Void) {
    static PGconn* Connection;
    if (Connection && PQstatus(Connection) != CONNECTION_OK) { PQfinish(Connection); Connection = NULL; }
    if (!Connection) Connection = ServerOptionsConnectDatabase("cabal-bm3-combo");
    return Connection && PQstatus(Connection) == CONNECTION_OK ? Connection : NULL;
}
#endif

Bool Bm3ComboConfigLoad(RTCharacterRef Character, Int32 CharacterID) {
    if (!Character || CharacterID <= 0) return false;
    memset(&Character->Bm3Config, 0, sizeof(Character->Bm3Config));
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = Bm3Connection();
    if (!DB) return false;
    char ID[16];
    snprintf(ID, sizeof ID, "%d", CharacterID);
    const char* Values[] = { ID };
    PGresult* Rows = PQexecParams(DB, "SELECT config FROM character_bm3_combo WHERE character_id = $1::int", 1, NULL, Values, NULL, NULL, 1);
    Bool Ok = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK;
    if (Ok && PQntuples(Rows) == 1 && PQgetlength(Rows, 0, 0) == 21 && ValidConfig((const UInt8*)PQgetvalue(Rows, 0, 0))) {
        DecodeConfig(&Character->Bm3Config, (const UInt8*)PQgetvalue(Rows, 0, 0));
    }
    PQclear(Rows);
    return Ok;
#else
    return false;
#endif
}

static Bool Bm3ComboConfigSave(Int32 CharacterID, const UInt8* Data) {
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = Bm3Connection();
    if (!DB) return false;
    char ID[16];
    snprintf(ID, sizeof ID, "%d", CharacterID);
    const char* Values[] = { ID, (const char*)Data };
    int Lengths[] = { 0, 21 }, Formats[] = { 0, 1 };
    PGresult* Result = PQexecParams(DB,
        "INSERT INTO character_bm3_combo (character_id, config) VALUES ($1::int, $2::bytea) "
        "ON CONFLICT (character_id) DO UPDATE SET config = EXCLUDED.config, updated_at = now()",
        2, NULL, Values, Lengths, Formats, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    PQclear(Result);
    return Ok;
#else
    return false;
#endif
}

/* Login EP42 (S2C 142): o leitor 0x14088D5A8 -> 0x1404BBD40 le u32 predefinicao ativa (<= 4) em +0x3469 e 5 predefinicoes de 17 bytes
   em +0x346D {u8 Repeticao Automatica, 3 x {u8 golpes[4], u8 ligado}, u8 especialidade}. Oficial (capturas de 17/11): predefinicao 0 =
   a configuracao salva, as outras = 01 e zeros. Zerado, o cliente fechava ao abrir a janela de configuracao. */
Void Bm3ComboConfigWriteInitialize(RTCharacterRef Character, UInt8* Frame) {
    if (!Character || !Frame) return;
    UInt32 Preset = 0;
    memcpy(Frame + 0x3469, &Preset, sizeof(Preset));
    for (Int32 Index = 0; Index < 5; Index++) {
        UInt8* Record = Frame + 0x346D + Index * 17;
        memset(Record, 0, 17);
        Record[0] = 1;
        if (Index == 0 && Character->Bm3Config.Loaded) {
            const struct _RTBm3ComboConfig* C = &Character->Bm3Config;
            Record[0] = C->AutoRepeat;
            for (Int32 Row = 0; Row < 3; Row++) {
                memcpy(Record + 1 + Row * 5, C->Rows[Row], 4);
                Record[1 + Row * 5 + 4] = C->RowOn[Row];
            }
            Record[16] = C->Specialty;
        }
    }
}

CLIENT_PROCEDURE_BINDING(BM3_COMBO_CONFIG) {
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) return;
    S2C_DATA_BM3_COMBO_CONFIG* Response = PacketInit(S2C_DATA_BM3_COMBO_CONFIG);
    Response->Command = S2C_BM3_COMBO_CONFIG;
    if (!ValidConfig(Packet->Data)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "BM3 combo config refused: character=%d reason=invalid", Client->CharacterDatabaseID);
        return;
    }
    DecodeConfig(&Character->Bm3Config, Packet->Data);
    Bool Saved = Bm3ComboConfigSave(Client->CharacterDatabaseID, Packet->Data);
    const struct _RTBm3ComboConfig* C = &Character->Bm3Config;
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "BM3 combo config: character=%d auto=%u rows=%u%u%u%u/%u %u%u%u%u/%u %u%u%u%u/%u specialty=%u saved=%d",
        Client->CharacterDatabaseID, C->AutoRepeat,
        C->Rows[0][0], C->Rows[0][1], C->Rows[0][2], C->Rows[0][3], C->RowOn[0],
        C->Rows[1][0], C->Rows[1][1], C->Rows[1][2], C->Rows[1][3], C->RowOn[1],
        C->Rows[2][0], C->Rows[2][1], C->Rows[2][2], C->Rows[2][3], C->RowOn[2], C->Specialty, Saved ? 1 : 0);
    SocketSend(Socket, Connection, Response);
}
