#include "LegacyTicket.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "DatabaseConnection.h"
#include "Server.h"
#include <CoreLib/Archive.h>
#include <CoreLib/ParsePrimitives.h>
#include <CoreLib/ServerOptions.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#define LEGACY_TICKET_MAX_DUNGEONS 128
#define LEGACY_TICKET_GRADE_COUNT  6

typedef struct _LegacyDungeonPointEntry {
    Int32 DungeonID;
    UInt32 RewardPoint;
} LegacyDungeonPointEntry;

typedef struct _LegacyGradeThreshold {
    UInt32 Grade;
    UInt32 RequiredPoint;
} LegacyGradeThreshold;

typedef struct _LegacyRewardDef {
    UInt32 Grade;
    UInt64 TicketIdx;
    UInt64 TicketOption;
    Int32 DurationIdx;
} LegacyRewardDef;

static Int32 kLegacyLvLimit = 155;
static LegacyDungeonPointEntry kLegacyDungeons[LEGACY_TICKET_MAX_DUNGEONS];
static Int32 kLegacyDungeonCount = 0;

static LegacyGradeThreshold kLegacyGrades[LEGACY_TICKET_GRADE_COUNT] = {
    { 1, 0 }, { 2, 150 }, { 3, 300 }, { 4, 450 }, { 5, 600 }, { 6, 750 }
};

static LegacyRewardDef kLegacyRewards[LEGACY_TICKET_GRADE_COUNT] = {
    { 1, 67633301ULL, 1ULL, 14 },
    { 2, 67633302ULL, 1ULL, 14 },
    { 3, 67633303ULL, 1ULL, 14 },
    { 4, 67633304ULL, 1ULL, 14 },
    { 5, 67633305ULL, 1ULL, 14 },
    { 6, 67633306ULL, 1ULL, 14 }
};

static UInt32 LegacyTicketComputeGradeLoaded(UInt32 Points) {
    UInt32 Best = 1;
    for (Int32 Index = 0; Index < LEGACY_TICKET_GRADE_COUNT; Index++) {
        if (kLegacyGrades[Index].Grade >= 1 &&
            kLegacyGrades[Index].Grade <= LEGACY_TICKET_GRADE_COUNT &&
            Points >= kLegacyGrades[Index].RequiredPoint &&
            kLegacyGrades[Index].Grade > Best) {
            Best = kLegacyGrades[Index].Grade;
        }
    }
    return Best;
}

static const LegacyRewardDef* LegacyTicketLookupReward(Int32 Grade) {
    for (Int32 Index = 0; Index < LEGACY_TICKET_GRADE_COUNT; Index++) {
        if ((Int32)kLegacyRewards[Index].Grade == Grade) return &kLegacyRewards[Index];
    }
    return NULL;
}

Bool LegacyTicketLoadData(CString RuntimeDataPath) {
    if (!RuntimeDataPath || !RuntimeDataPath[0]) return false;

    Char FilePath[MAX_PATH] = { 0 };
    PathCombine(RuntimeDataPath, "LegacyTicket.enc", FilePath);
    if (!FileExists(FilePath)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "LegacyTicket file missing: %s", FilePath);
        return false;
    }

    Archive Arch = { 0 };
    if (!ArchiveLoadFromFileEncrypted(&Arch, FilePath, false)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "LegacyTicket failed to load: %s", FilePath);
        return false;
    }

    Int32 LvParent = ArchiveNodeGetChildByPath(&Arch, -1, "LegacyTicket.LegacyLvLimit");
    if (LvParent >= 0) {
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(&Arch, LvParent, "LegacyLvLimit");
             It;
             It = ArchiveQueryNodeIteratorNext(&Arch, It)) {
            Int32 LvLimit = 0;
            if (ParseAttributeInt32(&Arch, It->Index, "LvLimit", &LvLimit) && LvLimit > 0) {
                kLegacyLvLimit = LvLimit;
                break;
            }
        }
    }

    kLegacyDungeonCount = 0;
    Int32 PointsParent = ArchiveNodeGetChildByPath(&Arch, -1, "LegacyTicket.TicketPoint");
    if (PointsParent >= 0) {
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(&Arch, PointsParent, "TicketPoint");
             It;
             It = ArchiveQueryNodeIteratorNext(&Arch, It)) {
            if (kLegacyDungeonCount >= LEGACY_TICKET_MAX_DUNGEONS) break;
            Int32 DungeonID = 0;
            UInt32 Points = 0;
            if (ParseAttributeInt32(&Arch, It->Index, "DungeonIdx", &DungeonID) &&
                ParseAttributeUInt32(&Arch, It->Index, "RewardPoint", &Points) &&
                DungeonID > 0 && Points > 0) {
                kLegacyDungeons[kLegacyDungeonCount].DungeonID = DungeonID;
                kLegacyDungeons[kLegacyDungeonCount].RewardPoint = Points;
                kLegacyDungeonCount++;
            }
        }
    }

    Int32 GradeCount = 0;
    Int32 GradesParent = ArchiveNodeGetChildByPath(&Arch, -1, "LegacyTicket.TicketGrade");
    if (GradesParent >= 0) {
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(&Arch, GradesParent, "TicketGrade");
             It;
             It = ArchiveQueryNodeIteratorNext(&Arch, It)) {
            UInt32 Grade = 0, ReqPoints = 0;
            if (ParseAttributeUInt32(&Arch, It->Index, "Grade", &Grade) &&
                ParseAttributeUInt32(&Arch, It->Index, "RequiredPoint", &ReqPoints) &&
                Grade >= 1 && Grade <= LEGACY_TICKET_GRADE_COUNT) {
                kLegacyGrades[Grade - 1].Grade = Grade;
                kLegacyGrades[Grade - 1].RequiredPoint = ReqPoints;
                GradeCount++;
            }
        }
    }

    Int32 RewardCount = 0;
    Int32 RewardsParent = ArchiveNodeGetChildByPath(&Arch, -1, "LegacyTicket.TicketReward");
    if (RewardsParent >= 0) {
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(&Arch, RewardsParent, "TicketGrade");
             It;
             It = ArchiveQueryNodeIteratorNext(&Arch, It)) {
            UInt32 Grade = 0;
            UInt64 Idx = 0, Opt = 0;
            Int32 DurIdx = 14;
            if (ParseAttributeUInt32(&Arch, It->Index, "Grade", &Grade) &&
                ParseAttributeUInt64(&Arch, It->Index, "TicketIdx", &Idx) &&
                ParseAttributeUInt64(&Arch, It->Index, "TicketOption", &Opt) &&
                ParseAttributeInt32(&Arch, It->Index, "Durationidx", &DurIdx) &&
                Grade >= 1 && Grade <= LEGACY_TICKET_GRADE_COUNT) {
                kLegacyRewards[Grade - 1].Grade = Grade;
                kLegacyRewards[Grade - 1].TicketIdx = Idx;
                kLegacyRewards[Grade - 1].TicketOption = Opt;
                kLegacyRewards[Grade - 1].DurationIdx = DurIdx;
                RewardCount++;
            }
        }
    }

    ArchiveUnload(&Arch);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "LegacyTicket loaded: lv_limit=%d dungeons=%d grades=%d rewards=%d",
        kLegacyLvLimit, kLegacyDungeonCount, GradeCount, RewardCount);
    return kLegacyDungeonCount > 0;
}

UInt32 LegacyTicketLookupDungeonPoints(Int32 DungeonID) {
    for (Int32 Index = 0; Index < kLegacyDungeonCount; Index++) {
        if (kLegacyDungeons[Index].DungeonID == DungeonID) {
            return kLegacyDungeons[Index].RewardPoint;
        }
    }
    return 0;
}

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* LegacyConn = NULL;

static Bool LegacyConnReady(Void) {
    if (LegacyConn && PQstatus(LegacyConn) == CONNECTION_OK) return true;
    if (LegacyConn) {
        PQfinish(LegacyConn);
        LegacyConn = NULL;
    }
    LegacyConn = ServerOptionsConnectDatabase("cabal-legacy-ticket");
    if (!LegacyConn || PQstatus(LegacyConn) != CONNECTION_OK) {
        if (LegacyConn) {
            PQfinish(LegacyConn);
            LegacyConn = NULL;
        }
        return false;
    }
    return true;
}

static Bool LegacyParseSignedText(PGresult* Res, Int32 Row, Int32 Col, long long* Out) {
    if (!Res || PQgetisnull(Res, Row, Col)) return false;
    Int32 Len = PQgetlength(Res, Row, Col);
    if (Len <= 0 || Len >= 32) return false;
    Char Buf[32];
    memcpy(Buf, PQgetvalue(Res, Row, Col), (size_t)Len);
    Buf[Len] = '\0';
    errno = 0;
    Char* End = NULL;
    long long Val = strtoll(Buf, &End, 10);
    if (errno != 0 || !End || *End != '\0') return false;
    *Out = Val;
    return true;
}
#endif

static Void LegacyTicketSendResetNotice(ServerContextRef Server, ClientContextRef Client, UInt64 NextResetAt) {
    if (!Server || !Server->ClientSocket || !Client || !Client->Connection) return;
    S2C_DATA_NFY_LEGACY_TICKET_RESET* Notify = PacketInit(S2C_DATA_NFY_LEGACY_TICKET_RESET);
    Notify->Command = S2C_NFY_LEGACY_TICKET_RESET;
    Notify->NextResetTimestamp = NextResetAt;
    SocketSend(Server->ClientSocket, Client->Connection, Notify);
}

static Bool LegacyTicketApplyResetIfDue(
    ServerContextRef Server,
    ClientContextRef Client,
    RTCharacterRef Character,
    Bool NotifyClient
) {
    if (!Client || !Character || !Character->LegacyTicket.Loaded) return false;

    Int64 NowEpoch = (Int64)time(NULL);
    Int32 UtcOff = (Int32)ServerOptionsGet()->UtcOffsetHours;
    Int32 Weekday = (Int32)ServerOptionsGet()->LegacyTicketResetWeekday;
    Int32 Hour = (Int32)ServerOptionsGet()->LegacyTicketResetHour;
    struct _RTCharacterLegacyTicketState* State = &Character->LegacyTicket;
    UInt64 ScheduledReset = LegacyTicketComputeNextReset(NowEpoch, UtcOff, Weekday, Hour);

    if (State->NextResetAt != 0 && (UInt64)NowEpoch < State->NextResetAt) {
        // A reset saved under an older schedule (e.g. Wednesday) moves to the configured one without wiping progress.
        if (State->NextResetAt > ScheduledReset) {
            State->NextResetAt = ScheduledReset;
            LegacyTicketSaveCharacter(Client->CharacterDatabaseID, State);
            if (NotifyClient && Server) LegacyTicketSendResetNotice(Server, Client, State->NextResetAt);
        }
        return false;
    }

    State->CurrentPoints = 0;
    State->CurrentRunCount = 0;
    State->RewardSlotCount = 0;
    State->PendingDungeonID = 0;
    State->PendingPoints = 0;
    memset(State->Slots, 0, sizeof(State->Slots));
    State->NextResetAt = ScheduledReset;

    LegacyTicketSaveCharacter(Client->CharacterDatabaseID, State);
    if (NotifyClient && Server) {
        LegacyTicketSendResetNotice(Server, Client, State->NextResetAt);
    }
    return true;
}

Void LegacyTicketLoadCharacter(ClientContextRef Client, RTCharacterRef Character) {
    if (!Character) return;
    memset(&Character->LegacyTicket, 0, sizeof(Character->LegacyTicket));
    if (!Client || Client->CharacterDatabaseID <= 0) return;

    struct _RTCharacterLegacyTicketState* State = &Character->LegacyTicket;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (LegacyConnReady()) {
        Char ParamCid[16];
        snprintf(ParamCid, sizeof(ParamCid), "%d", Client->CharacterDatabaseID);
        const Char* Params[] = { ParamCid };
        PGresult* Res = PQexecParams(
            LegacyConn,
            "SELECT next_reset_at::text, current_points::text, current_run_count::text, reward_slot_count::text, reward_slots "
            "FROM character_legacy_ticket WHERE character_id = $1::int LIMIT 1",
            1, NULL, Params, NULL, NULL, 1
        );
        if (Res && PQresultStatus(Res) == PGRES_TUPLES_OK) {
            if (PQntuples(Res) == 1) {
                long long ResetAt = 0, Points = 0, RunCount = 0, SlotCount = 0;
                if (LegacyParseSignedText(Res, 0, 0, &ResetAt) &&
                    LegacyParseSignedText(Res, 0, 1, &Points) &&
                    LegacyParseSignedText(Res, 0, 2, &RunCount) &&
                    LegacyParseSignedText(Res, 0, 3, &SlotCount)) {
                    State->NextResetAt = ResetAt > 0 ? (UInt64)ResetAt : 0ULL;
                    State->CurrentPoints = Points > 0 ? (UInt32)Points : 0U;
                    State->CurrentRunCount = (RunCount >= 0 && RunCount <= RUNTIME_LEGACY_TICKET_RUNS_PER_RELIC)
                        ? (UInt32)RunCount : 0U;

                    if (SlotCount < 0) SlotCount = 0;
                    if (SlotCount > RUNTIME_LEGACY_TICKET_MAX_SLOTS) SlotCount = RUNTIME_LEGACY_TICKET_MAX_SLOTS;
                    Int32 ByteLen = PQgetlength(Res, 0, 4);
                    Int32 ExpectedLen = (Int32)SlotCount * (Int32)sizeof(struct _RTLegacyTicketSlot);
                    if (ExpectedLen > 0 && ByteLen == ExpectedLen) {
                        memcpy(State->Slots, PQgetvalue(Res, 0, 4), (size_t)ExpectedLen);
                        State->RewardSlotCount = (UInt32)SlotCount;
                    }
                }
            }
            PQclear(Res);
        } else {
            if (Res) PQclear(Res);
            PQfinish(LegacyConn);
            LegacyConn = NULL;
        }
    }
#endif

    State->Loaded = true;
    LegacyTicketApplyResetIfDue(NULL, Client, Character, false);
}

Bool LegacyTicketSaveCharacter(Int32 CharacterDatabaseID, const struct _RTCharacterLegacyTicketState* State) {
    if (CharacterDatabaseID <= 0 || !State) return false;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!LegacyConnReady()) return false;

    UInt32 SlotCount = MIN(State->RewardSlotCount, (UInt32)RUNTIME_LEGACY_TICKET_MAX_SLOTS);
    UInt32 RunCount = MIN(State->CurrentRunCount, (UInt32)RUNTIME_LEGACY_TICKET_RUNS_PER_RELIC);
    Int32 SlotBytes = (Int32)SlotCount * (Int32)sizeof(struct _RTLegacyTicketSlot);
    static const UInt8 EmptyByte = 0;

    Char ParamCid[16], ParamReset[32], ParamPoints[16], ParamRuns[16], ParamCount[16];
    snprintf(ParamCid, sizeof(ParamCid), "%d", CharacterDatabaseID);
    snprintf(ParamReset, sizeof(ParamReset), "%llu", (unsigned long long)State->NextResetAt);
    snprintf(ParamPoints, sizeof(ParamPoints), "%u", State->CurrentPoints);
    snprintf(ParamRuns, sizeof(ParamRuns), "%u", RunCount);
    snprintf(ParamCount, sizeof(ParamCount), "%u", SlotCount);

    const Char* Params[6] = {
        ParamCid,
        ParamReset,
        ParamPoints,
        ParamRuns,
        ParamCount,
        SlotBytes > 0 ? (const Char*)State->Slots : (const Char*)&EmptyByte
    };
    Int32 Lengths[6] = { 0, 0, 0, 0, 0, SlotBytes };
    Int32 Formats[6] = { 0, 0, 0, 0, 0, 1 };

    PGresult* Res = PQexecParams(
        LegacyConn,
        "INSERT INTO character_legacy_ticket "
        "(character_id, next_reset_at, current_points, current_run_count, reward_slot_count, reward_slots, updated_at) "
        "VALUES ($1::int, $2::bigint, $3::int, $4::int, $5::int, $6::bytea, now()) "
        "ON CONFLICT (character_id) DO UPDATE SET "
        "next_reset_at = EXCLUDED.next_reset_at, current_points = EXCLUDED.current_points, "
        "current_run_count = EXCLUDED.current_run_count, reward_slot_count = EXCLUDED.reward_slot_count, "
        "reward_slots = EXCLUDED.reward_slots, updated_at = now()",
        6, NULL, Params, Lengths, Formats, 0
    );

    Bool Ok = Res && PQresultStatus(Res) == PGRES_COMMAND_OK;
    if (!Ok) {
        LogMessageFormat(LOG_LEVEL_ERROR, "LegacyTicket save failed: char=%d %s",
            CharacterDatabaseID, Res ? PQresultErrorMessage(Res) : "");
        if (!Res) {
            PQfinish(LegacyConn);
            LegacyConn = NULL;
        }
    }
    if (Res) PQclear(Res);
    return Ok;
#else
    return false;
#endif
}

Void LegacyTicketOnDungeonComplete(RTCharacterRef Character, Int32 DungeonID) {
    if (!Character) return;
    if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < kLegacyLvLimit) return;
    if (Character->LegacyTicket.RewardSlotCount >= RUNTIME_LEGACY_TICKET_MAX_SLOTS) return;

    UInt32 Points = LegacyTicketLookupDungeonPoints(DungeonID);
    if (Points == 0) return;

    Character->LegacyTicket.PendingDungeonID = DungeonID;
    Character->LegacyTicket.PendingPoints = Points;
}

Void LegacyTicketUpdateAll(ServerContextRef Server) {
    if (!Server || !Server->ClientSocket) return;

    static Int64 LastCheckEpoch = 0;
    Int64 NowEpoch = (Int64)time(NULL);
    if (NowEpoch == LastCheckEpoch) return;
    LastCheckEpoch = NowEpoch;

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client || !Client->Connection || Client->CharacterEntity.Serial == 0 || Client->CharacterDatabaseID <= 0) continue;
        if (Client->ReturnToSelectionPending || Client->ChannelTransferNotified) continue;

        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
        if (!Character || !Character->LegacyTicket.Loaded) continue;

        LegacyTicketApplyResetIfDue(Server, Client, Character, true);
    }
}

CLIENT_PROCEDURE_BINDING(LEGACY_TICKET_CLAIM_POINTS) {
    (void)Packet;
    S2C_DATA_LEGACY_TICKET_CLAIM_POINTS* Response = PacketInit(S2C_DATA_LEGACY_TICKET_CLAIM_POINTS);
    Response->Command = S2C_LEGACY_TICKET_CLAIM_POINTS;
    Response->UnlockedSlotIndex = -1;
    Response->UnlockedGrade = -1;

    if (!Client || !Character) {
        return SocketSend(Socket, Connection, Response);
    }
    if (!Character->LegacyTicket.Loaded) {
        LegacyTicketLoadCharacter(Client, Character);
    }

    LegacyTicketApplyResetIfDue(Server, Client, Character, true);

    struct _RTCharacterLegacyTicketState* State = &Character->LegacyTicket;
    Timestamp NowMs = GetMonotonicMilliseconds();
    if (State->ClaimCooldownUntil > 0 && NowMs < State->ClaimCooldownUntil) {
        Response->NewPoints = State->CurrentPoints;
        Response->NewRunCount = State->CurrentRunCount;
        return SocketSend(Socket, Connection, Response);
    }
    if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < kLegacyLvLimit ||
        State->PendingPoints == 0 ||
        State->RewardSlotCount >= RUNTIME_LEGACY_TICKET_MAX_SLOTS) {
        Response->NewPoints = State->CurrentPoints;
        Response->NewRunCount = State->CurrentRunCount;
        return SocketSend(Socket, Connection, Response);
    }

    struct _RTCharacterLegacyTicketState Backup = *State;
    State->CurrentPoints += State->PendingPoints;
    State->CurrentRunCount += 1;
    State->PendingDungeonID = 0;
    State->PendingPoints = 0;
    State->ClaimCooldownUntil = NowMs + LEGACY_TICKET_ACTION_COOLDOWN_MS;

    if (State->CurrentRunCount >= RUNTIME_LEGACY_TICKET_RUNS_PER_RELIC) {
        UInt32 Grade = LegacyTicketComputeGradeLoaded(State->CurrentPoints);
        Int32 Idx = (Int32)State->RewardSlotCount;
        State->Slots[Idx].SlotIndex = Idx;
        State->Slots[Idx].Grade = (Int32)Grade;
        State->Slots[Idx].Received = 0;
        State->RewardSlotCount += 1;
        State->CurrentPoints = 0;
        State->CurrentRunCount = 0;
        Response->UnlockedSlotIndex = Idx;
        Response->UnlockedGrade = (Int32)Grade;
    }

    if (!LegacyTicketSaveCharacter(Client->CharacterDatabaseID, State)) {
        *State = Backup;
        State->ClaimCooldownUntil = NowMs + LEGACY_TICKET_ACTION_COOLDOWN_MS;
        Response->Result = 0;
        Response->UnlockedSlotIndex = -1;
        Response->UnlockedGrade = -1;
        Response->NewPoints = State->CurrentPoints;
        Response->NewRunCount = State->CurrentRunCount;
        return SocketSend(Socket, Connection, Response);
    }

    Response->Result = 1;
    Response->NewPoints = State->CurrentPoints;
    Response->NewRunCount = State->CurrentRunCount;
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(LEGACY_TICKET_RECEIVE_REWARD) {
    S2C_DATA_LEGACY_TICKET_RECEIVE_REWARD* Response = PacketInit(S2C_DATA_LEGACY_TICKET_RECEIVE_REWARD);
    Response->Command = S2C_LEGACY_TICKET_RECEIVE_REWARD;

    if (!Client || !Character) {
        return SocketSend(Socket, Connection, Response);
    }
    if (!Character->LegacyTicket.Loaded) {
        LegacyTicketLoadCharacter(Client, Character);
    }

    if (LegacyTicketApplyResetIfDue(Server, Client, Character, true)) {
        return SocketSend(Socket, Connection, Response);
    }

    struct _RTCharacterLegacyTicketState* State = &Character->LegacyTicket;
    Timestamp NowMs = GetMonotonicMilliseconds();
    if (State->ReceiveCooldownUntil > 0 && NowMs < State->ReceiveCooldownUntil) {
        return SocketSend(Socket, Connection, Response);
    }
    if (Packet->SlotIndex >= State->RewardSlotCount ||
        Packet->SlotIndex >= RUNTIME_LEGACY_TICKET_MAX_SLOTS ||
        State->Slots[Packet->SlotIndex].Received != 0 ||
        Packet->InventorySlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE ||
        RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)Packet->InventorySlotIndex) != NULL) {
        return SocketSend(Socket, Connection, Response);
    }

    const LegacyRewardDef* Reward = LegacyTicketLookupReward(State->Slots[Packet->SlotIndex].Grade);
    if (!Reward) {
        return SocketSend(Socket, Connection, Response);
    }

    struct _RTItemSlot NewSlot = { 0 };
    NewSlot.Item.Serial = Reward->TicketIdx;
    NewSlot.ItemOptions = Reward->TicketOption;
    NewSlot.ItemDuration.Serial = RTItemDurationWord(Reward->DurationIdx, 0);
    NewSlot.SlotIndex = (UInt16)Packet->InventorySlotIndex;

    if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &NewSlot)) {
        return SocketSend(Socket, Connection, Response);
    }

    State->Slots[Packet->SlotIndex].Received = 1;
    State->ReceiveCooldownUntil = NowMs + LEGACY_TICKET_ACTION_COOLDOWN_MS;
    if (!LegacyTicketSaveCharacter(Client->CharacterDatabaseID, State)) {
        State->Slots[Packet->SlotIndex].Received = 0;
        RTInventoryClearSlot(Runtime, &Character->InventoryInfo, NewSlot.SlotIndex);
        return SocketSend(Socket, Connection, Response);
    }

    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;

    Response->Result = 1;
    Response->ItemKind = NewSlot.Item.Serial;
    Response->ItemSerial = 0;
    Response->ItemOption = NewSlot.ItemOptions;
    Response->InventorySlotIndex = NewSlot.SlotIndex;
    Response->ItemDuration = NewSlot.ItemDuration.Serial;
    return SocketSend(Socket, Connection, Response);
}
