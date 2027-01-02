#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "DailyDungeon.h"
#include "Server.h"

_Static_assert(sizeof(S2C_DATA_TODAY_DUNGEON_REWARD) == 272, "S2C 2523 reward size");
_Static_assert(sizeof(S2C_DATA_GET_TODAY_DUNGEON) == 846, "S2C 2523 size");

/* Janela "Calabouco de Hoje". O cliente so pede de novo depois da resposta, entao ela sai sempre. */
CLIENT_PROCEDURE_BINDING(GET_TODAY_DUNGEON) {
    (void)Packet;
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    const DungeonDailyRewardEntry* Today[TODAY_DUNGEON_COUNT];
    Int32 Count = TodayDungeonList(Runtime, Today);
    DungeonDailyProgressEntry Progress[DUNGEON_DAILY_REWARD_MAX_PROGRESS];
    Int32 ProgressCount = DungeonDailyListToday(Client->CharacterDatabaseID, Progress, DUNGEON_DAILY_REWARD_MAX_PROGRESS, NULL);

    S2C_DATA_GET_TODAY_DUNGEON* Response = PacketInit(S2C_DATA_GET_TODAY_DUNGEON);
    Response->Command = S2C_GET_TODAY_DUNGEON;
    for (Int32 Index = 0; Index < Count; Index++) {
        const DungeonDailyRewardEntry* Entry = Today[Index];
        Response->Progress[Index].DungeonID = (UInt32)Entry->DungeonID;
        Response->Progress[Index].ClearCount = (UInt32)TodayDungeonClears(Entry, Progress, ProgressCount);
        Response->Rewards[Index].DungeonID = (UInt32)Entry->DungeonID;
        S2C_DATA_TODAY_DUNGEON_BOX* Box = &Response->Rewards[Index].Boxes[0];
        Box->RequiredCount = TODAY_DUNGEON_REQUIRED_CLEARS;
        Box->Items[0].Type = 4;
        Box->Items[0].ItemKind = TodayDungeonRewardItem(Entry);
    }
    return SocketSend(Socket, Connection, Response);
}
