#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "DailyDungeon.h"
#include "Notification.h"
#include "Server.h"

CLIENT_PROCEDURE_BINDING(GET_UNKNOWN_2522) {
    (void)Packet;
    (void)Runtime;
    if (!Character || !(Client->Flags & CLIENT_FLAGS_CHARACTER_INDEX_LOADED) || Client->Account.AccountID < 1) {
        return SocketDisconnect(Socket, Connection);
    }

    DungeonDailyProgressEntry Progress[DUNGEON_DAILY_REWARD_MAX_PROGRESS];
    Int32 DayOfWeek = 0;
    Int32 ProgressCount = DungeonDailyListToday(
        Client->CharacterDatabaseID,
        Progress,
        DUNGEON_DAILY_REWARD_MAX_PROGRESS,
        &DayOfWeek
    );

    S2C_DATA_GET_UNKNOWN_2522* Response = PacketInit(S2C_DATA_GET_UNKNOWN_2522);
    Response->Command = S2C_GET_UNKNOWN_2522;
    Response->Unknown0 = 0;
    Response->ClearCountEntries = (UInt32)ProgressCount;
    Response->Unknown1 = 0;

    for (Int32 Index = 0; Index < ProgressCount; Index++) {
        S2C_DATA_DUNGEON_DAILY_CLEAR_COUNT* Clear = PacketAppendStruct(S2C_DATA_DUNGEON_DAILY_CLEAR_COUNT);
        Clear->DungeonID = Progress[Index].DungeonID;
        Clear->ClearCount = Progress[Index].ClearCount;
    }

    UInt32 MilestoneCount = 0;
    for (Int32 Index = 0; Index < ProgressCount; Index++) {
        const DungeonDailyRewardEntry* RewardEntry = DungeonDailyRewardLookup((Int32)Progress[Index].DungeonID);
        UInt32 Milestones[8] = { 0 };
        Int32 Count = DungeonDailyRewardCollectMilestones(
            RewardEntry,
            DayOfWeek,
            (Int32)Progress[Index].ClearCount,
            Milestones,
            8
        );
        for (Int32 M = 0; M < Count; M++) {
            S2C_DATA_DUNGEON_DAILY_MILESTONE* Entry = PacketAppendStruct(S2C_DATA_DUNGEON_DAILY_MILESTONE);
            Entry->DungeonID = Progress[Index].DungeonID;
            Entry->RequiredCount = Milestones[M];
            Entry->DayOfWeek = (UInt8)DayOfWeek;
            MilestoneCount++;
        }
    }

    Response->MilestoneEntries = MilestoneCount;
    return SocketSend(Socket, Connection, Response);
}