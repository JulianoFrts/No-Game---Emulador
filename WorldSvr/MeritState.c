#include "MeritState.h"
#include "ClientProtocol.h"
#include "DatabaseConnection.h"
#include "Server.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Merito: estado por personagem (character_merit, migracao 0040). O payload e o proprio bloco do INITIALIZE: 78 bytes fixos e os
   registros (Ouro 8 B; Platina e Diamante: paginas 5 B, slots abertos 4 B, maestrias 9 B, especiais 13 B), na ordem do leitor
   0x14088f3ce do cliente EP42. */

#define MERIT_PAYLOAD_MAX (MERIT_FIXED_SIZE + 8 * RUNTIME_CHARACTER_MAX_GOLD_MERIT_SLOT_COUNT + RUNTIME_MERIT_EXTENDED_COUNT * \
    (5 * RUNTIME_MERIT_MAX_MEMORIZE_COUNT + 4 * RUNTIME_MERIT_MAX_SLOT_COUNT + 9 * RUNTIME_MERIT_MAX_SLOT_COUNT + 13 * RUNTIME_MERIT_MAX_SPECIAL_SLOT_COUNT))

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* MeritConnection;

static Bool MeritConnectionReady(Void) {
    if (MeritConnection && PQstatus(MeritConnection) == CONNECTION_OK) return true;
    if (MeritConnection) { PQfinish(MeritConnection); MeritConnection = NULL; }
    MeritConnection = ServerOptionsConnectDatabase("cabal-merit");
    return MeritConnection && PQstatus(MeritConnection) == CONNECTION_OK;
}
#endif

static Void MeritPut(UInt8 *Buffer, Int32 Offset, const Void *Value, Int32 Size) {
    if (Buffer) memcpy(Buffer + Offset, Value, Size);
}

/* Bloco fixo: +0x2156 Ouro {i32 slots, i32 exp, i32 pontos}; +0x2162 Platina e +0x2181 Diamante {u8 liberado, i32 exp, i32 pontos,
   u8 pagina, i32 maestria abrindo, u64 liberacao, u16 paginas, u16 abertos, u16 maestrias, u16 especiais, [Diamante: i32 exp especial],
   u8 paginas extras} */
Int32 MeritSerialize(struct _RTCharacterMeritInfo *Info, UInt8 *Fixed, UInt8 *Records, Int32 Capacity) {
    Int32 Offset = 0;
    if (Fixed) memset(Fixed, 0, MERIT_FIXED_SIZE);
    MeritPut(Fixed, 0x00, &Info->GoldSlotCount, 4);
    MeritPut(Fixed, 0x04, &Info->GoldExp, 4);
    MeritPut(Fixed, 0x08, &Info->GoldPoints, 4);
    Int32 GoldBytes = 8 * Info->GoldSlotCount;
    if (Records && Offset + GoldBytes <= Capacity) memcpy(Records + Offset, Info->GoldSlots, GoldBytes);
    Offset += GoldBytes;
    for (Int32 Grade = 0; Grade < RUNTIME_MERIT_EXTENDED_COUNT; Grade++) {
        struct _RTMeritExtendedInfo *Extended = &Info->Extended[Grade];
        Int32 Base = (Grade == 0) ? 0x0c : 0x2b;
        UInt16 Counts[4] = { (UInt16)Extended->MemorizeCount, (UInt16)Extended->UnlockedCount, (UInt16)Extended->MasteryCount, (UInt16)Extended->SpecialCount };
        MeritPut(Fixed, Base + 0x00, &Extended->IsEnabled, 1);
        MeritPut(Fixed, Base + 0x01, &Extended->Exp, 4);
        MeritPut(Fixed, Base + 0x05, &Extended->Points, 4);
        MeritPut(Fixed, Base + 0x09, &Extended->ActiveMemorizeIndex, 1);
        MeritPut(Fixed, Base + 0x0a, &Extended->OpenSlotMasteryIndex, 4);
        MeritPut(Fixed, Base + 0x0e, &Extended->OpenSlotUnlockTime, 8);
        MeritPut(Fixed, Base + 0x16, Counts, 8);
        if (Grade == 1) {
            MeritPut(Fixed, Base + 0x1e, &Extended->SpecialMasteryExp, 4);
            MeritPut(Fixed, Base + 0x22, &Extended->ExtendedMemorizeCount, 1);
        } else {
            MeritPut(Fixed, Base + 0x1e, &Extended->ExtendedMemorizeCount, 1);
        }
        Int32 Parts[4] = { 5 * Counts[0], 4 * Counts[1], 9 * Counts[2], 13 * Counts[3] };
        const Void *Sources[4] = { Extended->Memorize, Extended->Unlocked, Extended->Masteries, Extended->Specials };
        for (Int32 Part = 0; Part < 4; Part++) {
            if (Records && Offset + Parts[Part] <= Capacity) memcpy(Records + Offset, Sources[Part], Parts[Part]);
            Offset += Parts[Part];
        }
    }
    return Offset;
}

static Bool MeritDeserialize(const UInt8 *Payload, Int32 Length, struct _RTCharacterMeritInfo *Info) {
    memset(Info, 0, sizeof(*Info));
    if (Length < MERIT_FIXED_SIZE) return false;
    const UInt8 *Fixed = Payload;
    Int32 Offset = MERIT_FIXED_SIZE;
    memcpy(&Info->GoldSlotCount, Fixed + 0x00, 4);
    memcpy(&Info->GoldExp, Fixed + 0x04, 4);
    memcpy(&Info->GoldPoints, Fixed + 0x08, 4);
    if (Info->GoldSlotCount < 0 || Info->GoldSlotCount > RUNTIME_CHARACTER_MAX_GOLD_MERIT_SLOT_COUNT || Offset + 8 * Info->GoldSlotCount > Length) goto invalid;
    memcpy(Info->GoldSlots, Payload + Offset, 8 * Info->GoldSlotCount);
    Offset += 8 * Info->GoldSlotCount;
    for (Int32 Grade = 0; Grade < RUNTIME_MERIT_EXTENDED_COUNT; Grade++) {
        struct _RTMeritExtendedInfo *Extended = &Info->Extended[Grade];
        Int32 Base = (Grade == 0) ? 0x0c : 0x2b;
        UInt16 Counts[4];
        memcpy(&Extended->IsEnabled, Fixed + Base + 0x00, 1);
        memcpy(&Extended->Exp, Fixed + Base + 0x01, 4);
        memcpy(&Extended->Points, Fixed + Base + 0x05, 4);
        memcpy(&Extended->ActiveMemorizeIndex, Fixed + Base + 0x09, 1);
        memcpy(&Extended->OpenSlotMasteryIndex, Fixed + Base + 0x0a, 4);
        memcpy(&Extended->OpenSlotUnlockTime, Fixed + Base + 0x0e, 8);
        memcpy(Counts, Fixed + Base + 0x16, 8);
        if (Grade == 1) {
            memcpy(&Extended->SpecialMasteryExp, Fixed + Base + 0x1e, 4);
            memcpy(&Extended->ExtendedMemorizeCount, Fixed + Base + 0x22, 1);
        } else {
            memcpy(&Extended->ExtendedMemorizeCount, Fixed + Base + 0x1e, 1);
        }
        Int32 Limits[4] = { RUNTIME_MERIT_MAX_MEMORIZE_COUNT, RUNTIME_MERIT_MAX_SLOT_COUNT, RUNTIME_MERIT_MAX_SLOT_COUNT, RUNTIME_MERIT_MAX_SPECIAL_SLOT_COUNT };
        Int32 Sizes[4] = { 5, 4, 9, 13 };
        Void *Targets[4] = { Extended->Memorize, Extended->Unlocked, Extended->Masteries, Extended->Specials };
        for (Int32 Part = 0; Part < 4; Part++) {
            if (Counts[Part] > Limits[Part] || Offset + Sizes[Part] * Counts[Part] > Length) goto invalid;
            memcpy(Targets[Part], Payload + Offset, Sizes[Part] * Counts[Part]);
            Offset += Sizes[Part] * Counts[Part];
        }
        Extended->MemorizeCount = Counts[0];
        Extended->UnlockedCount = Counts[1];
        Extended->MasteryCount = Counts[2];
        Extended->SpecialCount = Counts[3];
    }
    return true;
invalid:
    memset(Info, 0, sizeof(*Info));
    return false;
}

Bool MeritLoad(Int32 CharacterID, struct _RTCharacterMeritInfo *Info) {
    memset(Info, 0, sizeof(*Info));
    if (CharacterID <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MeritConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", CharacterID);
    const char* Params[1] = { Id };
    // Resultado binario: o payload volta como bytes, sem o escape do bytea
    PGresult* Result = PQexecParams(MeritConnection, "SELECT payload FROM character_merit WHERE character_id = $1::int",
        1, NULL, Params, NULL, NULL, 1);
    if (!Result || PQresultStatus(Result) != PGRES_TUPLES_OK) { PQclear(Result); return false; }
    if (PQntuples(Result) == 1 && !MeritDeserialize((const UInt8*)PQgetvalue(Result, 0, 0), PQgetlength(Result, 0, 0), Info)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Merit payload invalid: character=%d length=%d", CharacterID, PQgetlength(Result, 0, 0));
    }
    PQclear(Result);
    return true;
#else
    return false;
#endif
}

Bool MeritSave(Int32 CharacterID, struct _RTCharacterMeritInfo *Info) {
    if (CharacterID <= 0 || !Info->Dirty) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MeritConnectionReady()) return false;
    static UInt8 Payload[MERIT_PAYLOAD_MAX];
    Int32 Length = MERIT_FIXED_SIZE + MeritSerialize(Info, Payload, Payload + MERIT_FIXED_SIZE, MERIT_PAYLOAD_MAX - MERIT_FIXED_SIZE);
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", CharacterID);
    const char* Params[2] = { Id, (const char*)Payload };
    int Lengths[2] = { 0, Length };
    int Formats[2] = { 0, 1 };
    PGresult* Result = PQexecParams(MeritConnection,
        "INSERT INTO character_merit (character_id, payload) VALUES ($1::int, $2::bytea) "
        "ON CONFLICT (character_id) DO UPDATE SET payload = EXCLUDED.payload, updated_at = CURRENT_TIMESTAMP",
        2, NULL, Params, Lengths, Formats, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    if (!Ok) LogMessageFormat(LOG_LEVEL_ERROR, "Merit save failed: character=%d %s", CharacterID, Result ? PQresultErrorMessage(Result) : "");
    else Info->Dirty = false;
    PQclear(Result);
    return Ok;
#else
    return false;
#endif
}

Void MeritUpdateOpenSlots(SocketRef Socket, SocketConnectionRef Connection, ClientContextRef Client, RTRuntimeRef Runtime, RTCharacterRef Character) {
    if (!Client || !Character) return;
    Int32 Opened[3] = { 0, 0, 0 };
    if (RTCharacterMeritUpdateOpenSlot(Runtime, Character, RUNTIME_MERIT_GRADE_PLATINUM, Opened) > 0) {
        S2C_DATA_MERIT_OPEN_SLOT_DONE* Notification = PacketInit(S2C_DATA_MERIT_OPEN_SLOT_DONE);
        Notification->Command = S2C_MERIT_OPEN_SLOT_DONE;
        Notification->MasteryIndex = Opened[0];
        SocketSend(Socket, Connection, Notification);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "MERIT slot opened: character=%d grade=1 mastery=%d", Client->CharacterDatabaseID, Opened[0]);
    }
    Int32 DiamondOpened[3] = { 0, 0, 0 };
    if (RTCharacterMeritUpdateOpenSlot(Runtime, Character, RUNTIME_MERIT_GRADE_DIAMOND, DiamondOpened) > 0) {
        S2C_DATA_DIAMOND_MERIT_OPEN_SLOT_DONE* Notification = PacketInit(S2C_DATA_DIAMOND_MERIT_OPEN_SLOT_DONE);
        Notification->Command = S2C_DIAMOND_MERIT_OPEN_SLOT_DONE;
        memcpy(Notification->MasteryIndex, DiamondOpened, sizeof(DiamondOpened));
        SocketSend(Socket, Connection, Notification);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "MERIT slot opened: character=%d grade=2 mastery=%d,%d,%d", Client->CharacterDatabaseID,
            DiamondOpened[0], DiamondOpened[1], DiamondOpened[2]);
    }
    MeritSave(Client->CharacterDatabaseID, &Character->MeritInfo);
}

Void MeritUpdateAll(ServerContextRef Server) {
    static Timestamp LastCheck;
    Timestamp Now = GetMonotonicMilliseconds();
    if (Now - LastCheck < 1000 || !Server || !Server->ClientSocket) return;
    LastCheck = Now;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index += 1) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = (ClientContextRef)Connection->Userdata;
        if (!Client || Client->Account.AccountID <= 0 || Client->CharacterEntity.Serial == 0 || Client->ReturnToSelectionPending) continue;
        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
        if (!Character || (!Character->MeritInfo.Extended[0].OpenSlotMasteryIndex && !Character->MeritInfo.Extended[1].OpenSlotMasteryIndex)) continue;
        MeritUpdateOpenSlots(Server->ClientSocket, Connection, Client, Server->Runtime, Character);
    }
}
