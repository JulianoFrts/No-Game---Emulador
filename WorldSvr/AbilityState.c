#include "AbilityState.h"
#include "ClientProtocol.h"
#include "DatabaseConnection.h"
#include "Server.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* AbilityConnection;

static Bool AbilityConnectionReady(Void) {
    if (AbilityConnection && PQstatus(AbilityConnection) == CONNECTION_OK) return true;
    if (AbilityConnection) { PQfinish(AbilityConnection); AbilityConnection = NULL; }
    AbilityConnection = ServerOptionsConnectDatabase("cabal-ability");
    return AbilityConnection && PQstatus(AbilityConnection) == CONNECTION_OK;
}
#endif

static Void Clamp(struct _RTCharacterSoulAbilityInfo *Info) {
    if (Info->EssenceCount > RUNTIME_SOUL_ABILITY_MAX_ESSENCE) Info->EssenceCount = RUNTIME_SOUL_ABILITY_MAX_ESSENCE;
    if (Info->BlendedCount > RUNTIME_SOUL_ABILITY_MAX_BLENDED) Info->BlendedCount = RUNTIME_SOUL_ABILITY_MAX_BLENDED;
    if (Info->KarmaCount > RUNTIME_SOUL_ABILITY_MAX_KARMA) Info->KarmaCount = RUNTIME_SOUL_ABILITY_MAX_KARMA;
}

/* Payload de 1062 bytes (antes de 20/11: 48 Essencia, 32 Suprema, 48 Karma). Copia campo a campo para o formato atual; a Suprema
   antiga nunca marcava a ativa, entao a primeira passa a ser a ativa como o cliente faz. */
Bool AbilityStateDecodeLegacy(const UInt8* Data, Int32 Length, struct _RTCharacterSoulAbilityInfo *Info) {
    if (!Data || !Info || Length != RUNTIME_SOUL_ABILITY_LEGACY_PAYLOAD) return false;
    memset(Info, 0, sizeof(*Info));
    memcpy(Info, Data, 6);
    const UInt8* Cursor = Data + 6;
    for (Int32 Index = 0; Index < 48; Index++, Cursor += 8) if (Index < RUNTIME_SOUL_ABILITY_MAX_ESSENCE) memcpy(&Info->Essence[Index], Cursor, 8);
    for (Int32 Index = 0; Index < 32; Index++, Cursor += 12) if (Index < RUNTIME_SOUL_ABILITY_MAX_BLENDED) memcpy(&Info->Blended[Index], Cursor, 12);
    for (Int32 Index = 0; Index < 48; Index++, Cursor += 6) if (Index < RUNTIME_SOUL_ABILITY_MAX_KARMA) memcpy(&Info->Karma[Index], Cursor, 6);
    Clamp(Info);
    Bool AnyActive = false;
    for (Int32 Index = 0; Index < Info->BlendedCount; Index++) if (Info->Blended[Index].Active) AnyActive = true;
    if (!AnyActive && Info->BlendedCount > 0) Info->Blended[0].Active = 1;
    return true;
}

UInt8 AbilityExtendSlots(struct _RTCharacterSoulAbilityInfo *Info, Int32 Tab) {
    if (!Info) return 1;
    if (Tab == RUNTIME_SOUL_ABILITY_ESSENCE) {
        if (RUNTIME_SOUL_ABILITY_ESSENCE_BASE_SLOTS + Info->EssenceExtraSlots >= RUNTIME_SOUL_ABILITY_MAX_ESSENCE) return ABILITY_SLOT_EXTEND_LIMIT;
        Info->EssenceExtraSlots += 1;
    } else if (Tab == RUNTIME_SOUL_ABILITY_BLENDED) {
        if (RUNTIME_SOUL_ABILITY_BLENDED_BASE_SLOTS + Info->BlendedExtraSlots >= RUNTIME_SOUL_ABILITY_MAX_BLENDED) return ABILITY_SLOT_EXTEND_LIMIT;
        Info->BlendedExtraSlots += 1;
    } else if (Tab == RUNTIME_SOUL_ABILITY_KARMA) {
        if (RUNTIME_SOUL_ABILITY_KARMA_BASE_SLOTS + Info->KarmaExtraSlots >= RUNTIME_SOUL_ABILITY_MAX_KARMA) return ABILITY_SLOT_EXTEND_LIMIT;
        Info->KarmaExtraSlots += 1;
    } else return 1;
    return 0;
}

Bool AbilityStateLoad(Int32 CharacterID, struct _RTCharacterSoulAbilityInfo *Info) {
    memset(Info, 0, sizeof(*Info));
    if (CharacterID <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!AbilityConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", CharacterID);
    const char* Params[1] = { Id };
    PGresult* Result = PQexecParams(AbilityConnection, "SELECT payload FROM character_soul_ability WHERE character_id = $1::int",
        1, NULL, Params, NULL, NULL, 1);
    if (!Result || PQresultStatus(Result) != PGRES_TUPLES_OK) { PQclear(Result); return false; }
    if (PQntuples(Result) == 1) {
        Int32 Length = PQgetlength(Result, 0, 0);
        if (Length == (Int32)sizeof(*Info)) memcpy(Info, PQgetvalue(Result, 0, 0), sizeof(*Info));
        else if (!AbilityStateDecodeLegacy((const UInt8*)PQgetvalue(Result, 0, 0), Length, Info))
            LogMessageFormat(LOG_LEVEL_ERROR, "Soul ability payload invalid: character=%d length=%d", CharacterID, Length);
    }
    PQclear(Result);
    Clamp(Info);
    return true;
#else
    return false;
#endif
}

Bool AbilityStateSave(Int32 CharacterID, struct _RTCharacterSoulAbilityInfo *Info) {
    if (CharacterID <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!AbilityConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", CharacterID);
    const char* Params[2] = { Id, (const char*)Info };
    int Lengths[2] = { 0, (int)sizeof(*Info) };
    int Formats[2] = { 0, 1 };
    PGresult* Result = PQexecParams(AbilityConnection,
        "INSERT INTO character_soul_ability (character_id, payload) VALUES ($1::int, $2::bytea) "
        "ON CONFLICT (character_id) DO UPDATE SET payload = EXCLUDED.payload, updated_at = CURRENT_TIMESTAMP",
        2, NULL, Params, Lengths, Formats, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    if (!Ok) LogMessageFormat(LOG_LEVEL_ERROR, "Soul ability save failed: character=%d %s", CharacterID, Result ? PQresultErrorMessage(Result) : "");
    PQclear(Result);
    return Ok;
#else
    return false;
#endif
}

UInt32 AbilityStateWriteInitialize(struct _RTCharacterSoulAbilityInfo *Info, UInt8 *Frame, UInt32 Length, UInt32 Capacity, UInt32 Offset,
    UInt32 *OutBytes) {
    if (OutBytes) *OutBytes = 0;
    Frame[0x3C9] = Info->EssenceExtraSlots;
    Frame[0x3CB] = Info->BlendedExtraSlots;
    Frame[0x3CD] = Info->KarmaExtraSlots;
    UInt32 Bytes = 8U * Info->EssenceCount + 12U * Info->BlendedCount + 6U * Info->KarmaCount;
    if (!Bytes || Offset > Length || Bytes > Capacity - Length || Bytes > UINT16_MAX - Length) return Length;
    memmove(Frame + Offset + Bytes, Frame + Offset, Length - Offset);
    UInt8 *Cursor = Frame + Offset;
    for (Int32 Index = 0; Index < Info->EssenceCount; Index++) { memcpy(Cursor, &Info->Essence[Index], 8); Cursor += 8; }
    for (Int32 Index = 0; Index < Info->BlendedCount; Index++) { memcpy(Cursor, &Info->Blended[Index], 12); Cursor += 12; }
    for (Int32 Index = 0; Index < Info->KarmaCount; Index++) { memcpy(Cursor, &Info->Karma[Index], 6); Cursor += 6; }
    Frame[0x3C8] = Info->EssenceCount;
    Frame[0x3CA] = Info->BlendedCount;
    Frame[0x3CC] = Info->KarmaCount;
    ((PacketRef)Frame)->Length = (UInt16)(Length + Bytes);
    if (OutBytes) *OutBytes = Bytes;
    return Length + Bytes;
}
