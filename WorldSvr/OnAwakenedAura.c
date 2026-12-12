#include "AwakenedAuraState.h"
#include "AuraMode.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "DatabaseConnection.h"
#include "ForceGemPrices.h"
#include "IPCProtocol.h"
#include "Notification.h"
#include "Server.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern Bool WalletSpendGems(Int32 AccountID, UInt64 Amount, UInt64* OutBalance);

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* AwakenedAuraConnection;

static Bool AwakenedAuraConnectionReady(Void) {
    if (AwakenedAuraConnection && PQstatus(AwakenedAuraConnection) == CONNECTION_OK) return true;
    if (AwakenedAuraConnection) { PQfinish(AwakenedAuraConnection); AwakenedAuraConnection = NULL; }
    AwakenedAuraConnection = ServerOptionsConnectDatabase("cabal-awakened-aura");
    return AwakenedAuraConnection && PQstatus(AwakenedAuraConnection) == CONNECTION_OK;
}
#endif

Bool AwakenedAuraStateLoad(Int32 CharacterID, struct _RTCharacterAwakenedAuraInfo* Info) {
    if (!Info) return false;
    memset(Info, 0, sizeof(*Info));
    if (CharacterID <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!AwakenedAuraConnectionReady()) return false;
    Char Id[16];
    snprintf(Id, sizeof(Id), "%d", CharacterID);
    const Char* Params[1] = { Id };
    PGresult* Result = PQexecParams(
        AwakenedAuraConnection,
        "SELECT points::text, accumulated_time::text, slot_count::text, slots FROM character_awakened_aura WHERE character_id = $1::int",
        1, NULL, Params, NULL, NULL, 1
    );
    if (!Result || PQresultStatus(Result) != PGRES_TUPLES_OK) {
        PQclear(Result);
        return false;
    }
    Info->Loaded = true;
    if (PQntuples(Result) == 1) {
        /* note: format=1 makes slots raw bytea, while ::text columns return UTF-8 digits in binary/text equally as ASCII bytes */
        Int32 PtsLen = PQgetlength(Result, 0, 0);
        Int32 TimeLen = PQgetlength(Result, 0, 1);
        Int32 CntLen = PQgetlength(Result, 0, 2);
        Char PtsBuf[32] = { 0 }, TimeBuf[32] = { 0 }, CntBuf[32] = { 0 };
        if (PtsLen > 0 && PtsLen < (Int32)sizeof(PtsBuf)) memcpy(PtsBuf, PQgetvalue(Result, 0, 0), (size_t)PtsLen);
        if (TimeLen > 0 && TimeLen < (Int32)sizeof(TimeBuf)) memcpy(TimeBuf, PQgetvalue(Result, 0, 1), (size_t)TimeLen);
        if (CntLen > 0 && CntLen < (Int32)sizeof(CntBuf)) memcpy(CntBuf, PQgetvalue(Result, 0, 2), (size_t)CntLen);
        unsigned long long Pts = strtoull(PtsBuf, NULL, 10);
        unsigned long long Secs = strtoull(TimeBuf, NULL, 10);
        unsigned long long Cnt = strtoull(CntBuf, NULL, 10);
        Info->Points = (UInt32)MIN(Pts, (unsigned long long)RUNTIME_AWAKENED_AURA_MAX_POINTS);
        Info->AccumulatedTime = (UInt32)MIN(Secs, (unsigned long long)RUNTIME_AWAKENED_AURA_MAX_TIME);
        Info->SlotCount = (UInt8)MIN(Cnt, (unsigned long long)RUNTIME_AWAKENED_AURA_MAX_SLOTS);
        Int32 PayloadLen = PQgetlength(Result, 0, 3);
        Int32 Expected = (Int32)Info->SlotCount * (Int32)sizeof(struct _RTAwakenedAuraSlot);
        if (PayloadLen == Expected && Expected > 0) {
            memcpy(Info->Slots, PQgetvalue(Result, 0, 3), (size_t)Expected);
        } else if (PayloadLen != Expected) {
            LogMessageFormat(LOG_LEVEL_ERROR, "Awakened Aura payload invalid: character=%d len=%d expected=%d",
                CharacterID, PayloadLen, Expected);
            Info->SlotCount = 0;
        }
    }
    PQclear(Result);
    return true;
#else
    Info->Loaded = true;
    return false;
#endif
}

Bool AwakenedAuraStateSave(Int32 CharacterID, const struct _RTCharacterAwakenedAuraInfo* Info) {
    if (!Info || CharacterID <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!AwakenedAuraConnectionReady()) return false;
    Char Id[16], PointsText[16], TimeText[16], CountText[16];
    UInt8 Count = MIN(Info->SlotCount, RUNTIME_AWAKENED_AURA_MAX_SLOTS);
    Int32 PayloadLen = (Int32)Count * (Int32)sizeof(struct _RTAwakenedAuraSlot);
    snprintf(Id, sizeof(Id), "%d", CharacterID);
    snprintf(PointsText, sizeof(PointsText), "%u", Info->Points);
    snprintf(TimeText, sizeof(TimeText), "%u", MIN(Info->AccumulatedTime, RUNTIME_AWAKENED_AURA_MAX_TIME));
    snprintf(CountText, sizeof(CountText), "%u", (UInt32)Count);
    const Char* Params[5] = { Id, PointsText, TimeText, CountText, (const Char*)Info->Slots };
    Int32 Lengths[5] = { 0, 0, 0, 0, PayloadLen };
    Int32 Formats[5] = { 0, 0, 0, 0, 1 };
    PGresult* Result = PQexecParams(
        AwakenedAuraConnection,
        "INSERT INTO character_awakened_aura (character_id, points, accumulated_time, slot_count, slots) "
        "VALUES ($1::int, $2::int, $3::int, $4::smallint, $5::bytea) "
        "ON CONFLICT (character_id) DO UPDATE SET "
        "points = EXCLUDED.points, accumulated_time = EXCLUDED.accumulated_time, "
        "slot_count = EXCLUDED.slot_count, slots = EXCLUDED.slots, updated_at = CURRENT_TIMESTAMP",
        5, NULL, Params, Lengths, Formats, 0
    );
    Bool Ok = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    if (!Ok) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Awakened Aura save failed: character=%d %s",
            CharacterID, Result ? PQresultErrorMessage(Result) : "");
    }
    PQclear(Result);
    return Ok;
#else
    return false;
#endif
}

UInt32 AwakenedAuraWriteInitialize(
    const struct _RTCharacterAwakenedAuraInfo* Info,
    UInt8* Frame,
    UInt32 Length,
    UInt32 Capacity
) {
    if (!Info || !Frame || Length < 8891 || Length > Capacity) return Length;
    memcpy(Frame + 8882, &Info->Points, sizeof(UInt32));
    memcpy(Frame + 8886, &Info->AccumulatedTime, sizeof(UInt32));
    UInt32 Count = MIN((UInt32)Info->SlotCount, RUNTIME_AWAKENED_AURA_MAX_SLOTS);
    UInt32 Bytes = Count * (UInt32)sizeof(struct _RTAwakenedAuraSlot);
    if (Bytes > Capacity - Length || Bytes > UINT16_MAX - Length) return Length;
    Frame[8890] = (UInt8)Count;
    if (Bytes > 0) {
        memcpy(Frame + Length, Info->Slots, Bytes);
    }
    ((PacketRef)Frame)->Length = (UInt16)(Length + Bytes);
    return Length + Bytes;
}

Void AwakenedAuraUpdateProgress(
    ServerContextRef Server,
    ClientContextRef Client,
    RTCharacterRef Character,
    Timestamp Now,
    Bool ForceSync
) {
    if (!Server || !Client || !Character) return;
    if (Character->AwakenedAuraModeTimestamp == 0) {
        if (!ForceSync && AuraModeActiveSkill(Character) > 0) {
            Character->AwakenedAuraModeTimestamp = Now;
            Character->AwakenedAuraLastNotifyTimestamp = Now;
            Character->AwakenedAuraLastSaveTimestamp = Now;
        }
        return;
    }

    if (Now <= Character->AwakenedAuraModeTimestamp) return;
    Timestamp ElapsedMs = Now - Character->AwakenedAuraModeTimestamp;
    UInt32 DeltaSeconds = (UInt32)(ElapsedMs / 1000ULL);
    if (DeltaSeconds == 0 && !ForceSync) return;

    Bool PointsChanged = false;
    Bool TimeChanged = false;
    if (DeltaSeconds > 0) {
        Character->AwakenedAuraModeTimestamp += (Timestamp)DeltaSeconds * 1000ULL;
        TimeChanged = RTAwakenedAuraAdvanceTime(&Character->AwakenedAuraInfo, DeltaSeconds, &PointsChanged);
    }

    if (ForceSync) {
        Character->AwakenedAuraModeTimestamp = 0;
    }

    Bool NotifyDue = ForceSync ? TimeChanged : (TimeChanged && (PointsChanged || Now - Character->AwakenedAuraLastNotifyTimestamp >= 5000ULL));
    if (NotifyDue) {
        Character->AwakenedAuraLastNotifyTimestamp = Now;
        RTCharacterNotifyData(Server->Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_AWAKENED_AURA_TIME);
        if (PointsChanged) {
            RTCharacterNotifyData(Server->Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_AWAKENED_AURA_POINT);
        }
    }

    Bool SaveDue = TimeChanged && (ForceSync || PointsChanged || Now - Character->AwakenedAuraLastSaveTimestamp >= 15000ULL);
    if (SaveDue && Client->CharacterDatabaseID > 0) {
        Character->AwakenedAuraLastSaveTimestamp = Now;
        AwakenedAuraStateSave(Client->CharacterDatabaseID, &Character->AwakenedAuraInfo);
    }
}

Void AwakenedAuraOnExit(ClientContextRef Client, RTCharacterRef Character, Timestamp Now) {
    if (!Client || !Character) return;
    if (Character->AwakenedAuraModeTimestamp > 0 && Now > Character->AwakenedAuraModeTimestamp) {
        UInt32 DeltaSeconds = (UInt32)((Now - Character->AwakenedAuraModeTimestamp) / 1000ULL);
        Bool PointsChanged = false;
        if (DeltaSeconds > 0 && RTAwakenedAuraAdvanceTime(&Character->AwakenedAuraInfo, DeltaSeconds, &PointsChanged)) {
            if (Client->CharacterDatabaseID > 0) {
                AwakenedAuraStateSave(Client->CharacterDatabaseID, &Character->AwakenedAuraInfo);
            }
        }
        Character->AwakenedAuraModeTimestamp = 0;
    }
}

CLIENT_PROCEDURE_BINDING(AWAKENED_AURA_OPEN_SLOT) {
    if (!Client || !Character) return;
    if (Packet->Signature.Length < sizeof(*Packet)) goto fail;

    UInt32 TotalSlots = (UInt32)Packet->Mat1SlotCount + (UInt32)Packet->Mat2SlotCount;
    if (TotalSlots > RUNTIME_INVENTORY_TOTAL_SIZE) goto fail;
    if (Packet->Signature.Length < sizeof(*Packet) + TotalSlots * sizeof(UInt16)) goto fail;

    struct _RTCharacterAwakenedAuraInfo BackupAura = Character->AwakenedAuraInfo;
    struct _RTCharacterInventoryInfo BackupInv = Character->InventoryInfo;
    UInt32 BackupSyncMask = Character->SyncMask;
    UInt32 BackupSyncPriority = Character->SyncPriority;

    Bool Ok = RTAwakenedAuraOpenSlot(
        Runtime,
        Character,
        Packet->Category,
        Packet->SlotIndex,
        Packet->Mat1SlotCount,
        Packet->Mat2SlotCount,
        TotalSlots > 0 ? Packet->InventorySlotIndex : NULL
    );
    if (Ok && !AwakenedAuraStateSave(Client->CharacterDatabaseID, &Character->AwakenedAuraInfo)) {
        Character->AwakenedAuraInfo = BackupAura;
        Character->InventoryInfo = BackupInv;
        Character->SyncMask = BackupSyncMask;
        Character->SyncPriority = BackupSyncPriority;
        Ok = false;
    }

    if (Ok) {
        LogMessageFormat(LOG_LEVEL_INFO, "Awakened Aura slot opened: character=%d cat=%u slot=%u",
            Client->CharacterDatabaseID, (UInt32)Packet->Category, (UInt32)Packet->SlotIndex);
    }

    S2C_DATA_AWAKENED_AURA_OPEN_SLOT* Response = PacketInit(S2C_DATA_AWAKENED_AURA_OPEN_SLOT);
    Response->Command = S2C_AWAKENED_AURA_OPEN_SLOT;
    Response->Result = Ok ? 1 : 0;
    SocketSend(Socket, Connection, Response);
    return;

fail:
    {
        S2C_DATA_AWAKENED_AURA_OPEN_SLOT* Response = PacketInit(S2C_DATA_AWAKENED_AURA_OPEN_SLOT);
        Response->Command = S2C_AWAKENED_AURA_OPEN_SLOT;
        Response->Result = 0;
        SocketSend(Socket, Connection, Response);
    }
}

CLIENT_PROCEDURE_BINDING(AWAKENED_AURA_LEVEL_UP) {
    if (!Client || !Character) return;
    if (Packet->Signature.Length < sizeof(*Packet)) goto fail;

    struct _RTCharacterAwakenedAuraInfo BackupAura = Character->AwakenedAuraInfo;
    Bool Ok = RTAwakenedAuraLevelUpSlot(Runtime, Character, Packet->Category, Packet->SlotIndex);
    if (Ok && !AwakenedAuraStateSave(Client->CharacterDatabaseID, &Character->AwakenedAuraInfo)) {
        Character->AwakenedAuraInfo = BackupAura;
        RTCharacterInitializeAttributes(Runtime, Character);
        Ok = false;
    }

    S2C_DATA_AWAKENED_AURA_LEVEL_UP* Response = PacketInit(S2C_DATA_AWAKENED_AURA_LEVEL_UP);
    Response->Command = S2C_AWAKENED_AURA_LEVEL_UP;
    Response->Result = Ok ? 1 : 0;
    SocketSend(Socket, Connection, Response);

    if (Ok) {
        RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_AWAKENED_AURA_POINT);
        LogMessageFormat(LOG_LEVEL_INFO, "Awakened Aura slot leveled: character=%d cat=%u slot=%u pts=%u",
            Client->CharacterDatabaseID, (UInt32)Packet->Category, (UInt32)Packet->SlotIndex, Character->AwakenedAuraInfo.Points);
    }
    return;

fail:
    {
        S2C_DATA_AWAKENED_AURA_LEVEL_UP* Response = PacketInit(S2C_DATA_AWAKENED_AURA_LEVEL_UP);
        Response->Command = S2C_AWAKENED_AURA_LEVEL_UP;
        Response->Result = 0;
        SocketSend(Socket, Connection, Response);
    }
}

Void AwakenedAuraHandleReset(
    ServerContextRef Server,
    SocketConnectionRef Connection,
    ClientContextRef Client,
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 Category
) {
    Int32 Price = -1;
    for (Int32 Index = 0; Index < (Int32)(sizeof(kForceGemPrices) / sizeof(kForceGemPrices[0])); Index++) {
        if (kForceGemPrices[Index].Pool == 27 && kForceGemPrices[Index].Index == Category) {
            Price = kForceGemPrices[Index].Price;
        }
    }

    S2C_DATA_PURCHASE_PREMIUM_SERVICE* Response = PacketInit(S2C_DATA_PURCHASE_PREMIUM_SERVICE);
    Response->Command = S2C_OVERLORD_MASTERY_RESET;
    Response->Result = 1;
    Response->ServiceType = 27;
    Response->ForceGemCount = (Int32)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];

    struct _RTCharacterAwakenedAuraInfo BackupAura = Character->AwakenedAuraInfo;
    Int32 Cleared = (Price >= 0) ? RTAwakenedAuraReset(&Character->AwakenedAuraInfo, Category) : 0;
    UInt64 Balance = 0;
    if (Price < 0 || Cleared <= 0 || !WalletSpendGems(Client->Account.AccountID, (UInt64)Price, &Balance)) {
        Character->AwakenedAuraInfo = BackupAura;
        SocketSend(Server->ClientSocket, Connection, Response);
        return;
    }

    AwakenedAuraStateSave(Client->CharacterDatabaseID, &Character->AwakenedAuraInfo);
    RTCharacterInitializeAttributes(Runtime, Character);

    Response->Result = 0;
    Response->ForceGemCount = Balance > 0x7fffffffULL ? 0x7fffffff : (Int32)Balance;
    SocketSend(Server->ClientSocket, Connection, Response);
    RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_AWAKENED_AURA_POINT);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Awakened Aura reset: character=%d cat=%d cleared=%d price=%d pts=%u",
        Client->CharacterDatabaseID, Category, Cleared, Price, Character->AwakenedAuraInfo.Points);
}
