#include "DatabaseConnection.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "NewbieSupportData.h"
#include <time.h>
#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
#include <stdlib.h>

/* A reward can be received once per character. The claim row is inserted before the item is granted (the primary key
 * makes the claim atomic across channels and relogs) and removed again if the grant fails. Fails closed. */
static PGconn* ClaimsConnection;

static Bool NewbieClaimsReady(Void) {
    if (ClaimsConnection && PQstatus(ClaimsConnection) == CONNECTION_OK) return true;
    if (ClaimsConnection) { PQfinish(ClaimsConnection); ClaimsConnection = NULL; }
    ClaimsConnection = ServerOptionsConnectDatabase("cabal-newbie-claims");
    return ClaimsConnection && PQstatus(ClaimsConnection) == CONNECTION_OK;
}

// Returns 1 when the claim was recorded now, 0 when it already existed, -1 on a database failure
static Int32 NewbieClaimInsert(Int32 CharacterID, UInt32 Category, UInt32 Cond1, UInt32 Cond2, UInt32 RewardIndex) {
    if (!NewbieClaimsReady()) return -1;
    char Values[5][16];
    snprintf(Values[0], 16, "%d", CharacterID); snprintf(Values[1], 16, "%u", Category); snprintf(Values[2], 16, "%u", Cond1);
    snprintf(Values[3], 16, "%u", Cond2); snprintf(Values[4], 16, "%u", RewardIndex);
    const char* Params[] = {Values[0], Values[1], Values[2], Values[3], Values[4]};
    PGresult* Result = PQexecParams(ClaimsConnection, "INSERT INTO newbie_support_claims(character_id,category,cond1,cond2,reward_index) VALUES($1::int,$2::smallint,$3::smallint,$4::smallint,$5::smallint) ON CONFLICT DO NOTHING RETURNING 1", 5, NULL, Params, NULL, NULL, 0);
    Int32 Inserted = (Result && PQresultStatus(Result) == PGRES_TUPLES_OK) ? (PQntuples(Result) == 1 ? 1 : 0) : -1;
    PQclear(Result);
    return Inserted;
}

static Void NewbieClaimRemove(Int32 CharacterID, UInt32 Category, UInt32 Cond1, UInt32 Cond2, UInt32 RewardIndex) {
    if (!NewbieClaimsReady()) return;
    char Values[5][16];
    snprintf(Values[0], 16, "%d", CharacterID); snprintf(Values[1], 16, "%u", Category); snprintf(Values[2], 16, "%u", Cond1);
    snprintf(Values[3], 16, "%u", Cond2); snprintf(Values[4], 16, "%u", RewardIndex);
    const char* Params[] = {Values[0], Values[1], Values[2], Values[3], Values[4]};
    PGresult* Result = PQexecParams(ClaimsConnection, "DELETE FROM newbie_support_claims WHERE character_id=$1::int AND category=$2::smallint AND cond1=$3::smallint AND cond2=$4::smallint AND reward_index=$5::smallint", 5, NULL, Params, NULL, NULL, 0);
    PQclear(Result);
}
#else
static Int32 NewbieClaimInsert(Int32 CharacterID, UInt32 Category, UInt32 Cond1, UInt32 Cond2, UInt32 RewardIndex) { (void)CharacterID; (void)Category; (void)Cond1; (void)Cond2; (void)RewardIndex; return 1; }
static Void NewbieClaimRemove(Int32 CharacterID, UInt32 Category, UInt32 Cond1, UInt32 Cond2, UInt32 RewardIndex) { (void)CharacterID; (void)Category; (void)Cond1; (void)Cond2; (void)RewardIndex; }
#endif

/* A mesma conferencia do cliente (0x1401DF3B4): 0 = nivel, 1 = grau de tecnica e o nivel dentro dele, 2 = grau de honra */
static Bool NewbieConditionReached(RTCharacterRef Character, UInt32 Category, Int32 Value1, Int32 Value2) {
    switch (Category) {
    case 0: return (Int32)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level >= Value1;
    case 1: return (Int32)Character->Info.Skill.Rank > Value1 ||
        ((Int32)Character->Info.Skill.Rank == Value1 && (Int32)Character->Info.Skill.Level >= Value2);
    case 2: return (Int32)Character->Info.Honor.Rank >= Value1;
    default: return false;
    }
}

CLIENT_PROCEDURE_BINDING(NEWBIE_SUPPORT) {
    if (!Character) goto error;

    LogMessageFormat(
        LOG_LEVEL_INFO,
        "Processing NewbieSupport request: character=%d cat=%u cond1=%u cond2=%u rewardIdx=%u slots=%u",
        Character->CharacterIndex,
        (UInt32)Packet->CategoryType,
        (UInt32)Packet->ConditionValue1,
        (UInt32)Packet->ConditionValue2,
        (UInt32)Packet->RewardIndex,
        (UInt32)Packet->InventorySlotCount
    );

    S2C_DATA_NEWBIE_SUPPORT* Response = PacketInit(S2C_DATA_NEWBIE_SUPPORT);
    Response->Command = S2C_NEWBIE_SUPPORT;
    Response->Result = 0; // default failure

    const struct _NewbieRewardItem* RewardItem = NewbieSupportFindItem(
        Packet->CategoryType,
        Packet->ConditionValue1,
        Packet->ConditionValue2,
        Packet->RewardIndex
    );

    if (!RewardItem) {
        LogMessageFormat(LOG_LEVEL_WARNING, "NewbieSupport item not found for cat=%u cond1=%u cond2=%u idx=%u",
            Packet->CategoryType, Packet->ConditionValue1, Packet->ConditionValue2, Packet->RewardIndex);
        return SocketSend(Socket, Connection, Response);
    }

    // The goal must have been reached; Result 2 is the client message 2404
    if (!NewbieConditionReached(Character, Packet->CategoryType, Packet->ConditionValue1, Packet->ConditionValue2)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "NewbieSupport refused: character=%d cat=%u cond=%u/%u not reached (level=%d skill=%d/%d honor=%d)",
            Client->CharacterDatabaseID, (UInt32)Packet->CategoryType, (UInt32)Packet->ConditionValue1, (UInt32)Packet->ConditionValue2,
            (Int32)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level, (Int32)Character->Info.Skill.Rank,
            (Int32)Character->Info.Skill.Level, (Int32)Character->Info.Honor.Rank);
        Response->Result = 2;
        return SocketSend(Socket, Connection, Response);
    }

    // Check BattleStyle flag if specified
    Int32 BattleStyleIndex = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
    UInt32 BattleStyleFlag = 1 << (BattleStyleIndex - 1);
    if (RewardItem->BattleStyleFlag && !(RewardItem->BattleStyleFlag & BattleStyleFlag)) {
        LogMessageFormat(LOG_LEVEL_WARNING, "NewbieSupport BS mismatch: itemBS=%u charBS=%u (flag=%u)",
            RewardItem->BattleStyleFlag, BattleStyleIndex, BattleStyleFlag);
        return SocketSend(Socket, Connection, Response);
    }

    /* Um item por slot: quem diz quantos sao e a tabela, nao o pacote (antes 50 slots davam 50 copias) */
    if (Packet->InventorySlotCount < 1 || Packet->InventorySlotCount > 50 ||
        Packet->InventorySlotCount > MAX(1, RewardItem->Count)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "NewbieSupport refused: character=%d slots=%u reward_count=%u",
            Character->CharacterIndex, (UInt32)Packet->InventorySlotCount, RewardItem->Count);
        return SocketSend(Socket, Connection, Response);
    }

    // Validate that all requested slots are in range and unoccupied
    for (UInt8 i = 0; i < Packet->InventorySlotCount; i++) {
        UInt16 SlotIndex = Packet->InventorySlotIndex[i];
        if (SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) return SocketSend(Socket, Connection, Response);
        for (UInt8 Previous = 0; Previous < i; Previous++) {
            if (Packet->InventorySlotIndex[Previous] == SlotIndex) return SocketSend(Socket, Connection, Response);
        }
        if (RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex) != NULL) {
            LogMessageFormat(LOG_LEVEL_WARNING, "NewbieSupport slot %u occupied", SlotIndex);
            return SocketSend(Socket, Connection, Response);
        }
    }

    // Result 3 ("Solicitacao incorreta") when this reward was already received by the character
    Int32 Claimed = NewbieClaimInsert(Client->CharacterDatabaseID, Packet->CategoryType, Packet->ConditionValue1, Packet->ConditionValue2, Packet->RewardIndex);
    if (Claimed < 0) {
        LogMessageFormat(LOG_LEVEL_ERROR, "NewbieSupport claim could not be recorded for character %d; refused", Client->CharacterDatabaseID);
        return SocketSend(Socket, Connection, Response);
    }
    if (Claimed == 0) {
        LogMessageFormat(LOG_LEVEL_INFO, "NewbieSupport reward already received: character=%d cat=%u cond1=%u cond2=%u idx=%u",
            Client->CharacterDatabaseID, (UInt32)Packet->CategoryType, (UInt32)Packet->ConditionValue1, (UInt32)Packet->ConditionValue2, (UInt32)Packet->RewardIndex);
        Response->Result = 3;
        return SocketSend(Socket, Connection, Response);
    }

    // Insert items into inventory: all of them or none, because a failure gives the claim back
    static struct _RTCharacterInventoryInfo InventoryBackup;
    memcpy(&InventoryBackup, &Character->InventoryInfo, sizeof(InventoryBackup));
    for (UInt8 i = 0; i < Packet->InventorySlotCount; i++) {
        UInt16 SlotIndex = Packet->InventorySlotIndex[i];
        struct _RTItemSlot NewSlot = { 0 };
        NewSlot.Item.Serial = RewardItem->ItemKind;
        NewSlot.ItemOptions = RewardItem->Option;
        NewSlot.ItemDuration.Serial = RTItemDurationWord(RewardItem->Duration, 0); // data value is a duration type (31 permanent, 20 = 90 days)
        NewSlot.SlotIndex = SlotIndex;

        if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &NewSlot)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "Failed to insert NewbieSupport item into slot %u", SlotIndex);
            memcpy(&Character->InventoryInfo, &InventoryBackup, sizeof(InventoryBackup));
            NewbieClaimRemove(Client->CharacterDatabaseID, Packet->CategoryType, Packet->ConditionValue1, Packet->ConditionValue2, Packet->RewardIndex);
            return SocketSend(Socket, Connection, Response);
        }
    }

    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

    Response->Result = 1; // 1 = Success in client
    LogMessageFormat(LOG_LEVEL_INFO, "NewbieSupport granted successfully to character %d (%u slots)",
        Character->CharacterIndex, (UInt32)Packet->InventorySlotCount);

    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}

UInt32 NewbieSupportWriteInitialize(
    Int32 CharacterID,
    UInt8* Frame,
    UInt32 Length,
    UInt32 Capacity
) {
    if (!Frame || Length < 0x34c3U || Length > 65535U || Capacity < Length) return Length;

    UInt64 Expiration = (UInt64)time(NULL) + 90ULL * 86400ULL;
    memcpy(Frame + 12274, &Expiration, sizeof(UInt64));

    UInt16 ClaimCount = 0;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (CharacterID > 0 && NewbieClaimsReady()) {
        char Value[16];
        snprintf(Value, sizeof(Value), "%d", CharacterID);
        const char* Params[] = { Value };
        PGresult* Result = PQexecParams(
            ClaimsConnection,
            "SELECT category, cond1, cond2, reward_index FROM newbie_support_claims WHERE character_id = $1::int ORDER BY category, cond1, cond2, reward_index",
            1, NULL, Params, NULL, NULL, 0
        );
        if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK) {
            Int32 RowCount = PQntuples(Result);
            UInt32 MaxCount = MIN(65535U - Length, Capacity - Length) / 4U;
            if ((UInt32)RowCount > MaxCount) {
                LogMessageFormat(LOG_LEVEL_ERROR, "NewbieSupport claims truncated on login: character=%d total=%d max=%u",
                    CharacterID, RowCount, MaxCount);
                RowCount = (Int32)MaxCount;
            }
            for (Int32 Index = 0; Index < RowCount; Index++) {
                UInt32 Offset = Length + (UInt32)Index * 4U;
                Frame[Offset + 0] = (UInt8)atoi(PQgetvalue(Result, Index, 0));
                Frame[Offset + 1] = (UInt8)atoi(PQgetvalue(Result, Index, 1));
                Frame[Offset + 2] = (UInt8)atoi(PQgetvalue(Result, Index, 2));
                Frame[Offset + 3] = (UInt8)atoi(PQgetvalue(Result, Index, 3));
            }
            ClaimCount = (UInt16)RowCount;
        }
        PQclear(Result);
    }
#else
    (void)CharacterID;
#endif

    memcpy(Frame + 12282, &ClaimCount, sizeof(UInt16));
    UInt32 NewLength = Length + (UInt32)ClaimCount * 4U;
    ((PacketRef)Frame)->Length = (UInt16)NewLength;
    return NewLength;
}
