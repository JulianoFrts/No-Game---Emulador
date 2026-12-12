#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "DailyDungeon.h"

static Void AppendDungeonRewardEntry(
    UInt8 Position,
    UInt32 RepeatCount,
    UInt32 RewardCount
) {
    S2C_DATA_GET_DUNGEON_REWARD_LIST_ENTRY* Entry = PacketAppendStruct(S2C_DATA_GET_DUNGEON_REWARD_LIST_ENTRY);
    Entry->Position = Position;
    Entry->RepeatCount = RepeatCount;
    Entry->RewardCount = RewardCount;
}

static Void AppendDungeonRewardItem(
    UInt64 ItemKind,
    UInt64 ItemOption,
    UInt32 DurationIdx,
    UInt16 Count
) {
    S2C_DATA_DUNGEON_REWARD_ITEM* Item = PacketAppendStruct(S2C_DATA_DUNGEON_REWARD_ITEM);
    Item->Type = 4;
    Item->ItemKind = ItemKind;
    Item->ItemOption = ItemOption;
    Item->DurationIdx = DurationIdx;
    Item->Count = Count;
}

Void SendDungeonRewardProgress(
    SocketRef Socket,
    SocketConnectionRef Connection,
    RTRuntimeRef Runtime,
    Int32 DungeonID,
    Int32 Completed
) {
    (void)Completed;
    S2C_DATA_GET_DUNGEON_REWARD_LIST* Response = PacketInit(S2C_DATA_GET_DUNGEON_REWARD_LIST);
    Response->Command = S2C_GET_DUNGEON_REWARD_LIST;
    Response->DungeonID = (UInt32)DungeonID;

    const DungeonDailyRewardEntry* RewardEntry = DungeonDailyRewardLookup(DungeonID);
    Response->RewardFlags = RewardEntry ? 11U : 0U;

    RTDungeonDataRef DungeonData = Runtime ? RTRuntimeGetDungeonDataByID(Runtime, DungeonID) : NULL;
    UInt64 RewardDP = DungeonData ? (UInt64)MAX(0, DungeonData->RewardDP) : 0ULL;
    UInt64 OptionCubeID = DungeonDailyRewardGetOptionCubeID();

    for (UInt8 Tab = 0; Tab <= 6; Tab++) {
        AppendDungeonRewardEntry(Tab, 0, 0);
        if (!RewardEntry || RewardEntry->CubeItemID == 0) continue;

        UInt64 CubeKind = RewardEntry->CubeItemID | RUNTIME_ITEM_MASK_CHARACTER_BINDING | RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER;
        UInt64 OptionKind = OptionCubeID | RUNTIME_ITEM_MASK_CHARACTER_BINDING | RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER;

        AppendDungeonRewardEntry(Tab, 5, 1);
        AppendDungeonRewardItem(CubeKind, 0, 0, 0);

        AppendDungeonRewardEntry(Tab, 10, 1);
        AppendDungeonRewardItem(OptionKind, 0, 0, 0);

        if (Tab == 0 || Tab == 6) {
            AppendDungeonRewardEntry(Tab, 15, 2);
            AppendDungeonRewardItem(CubeKind, 0, 0, 0);
            AppendDungeonRewardItem(OptionKind, 0, 0, 0);
        }
    }

    AppendDungeonRewardEntry(7, 0, 1);
    S2C_DATA_DUNGEON_REWARD_DP* Dp = PacketAppendStruct(S2C_DATA_DUNGEON_REWARD_DP);
    Dp->Type = 8;
    Dp->Value = RewardDP;
    Dp->Unknown = 0;

    if (RewardEntry && RewardEntry->EntryItemID > 0) {
        UInt64 EntryKind = RewardEntry->EntryItemID | RUNTIME_ITEM_MASK_CHARACTER_BINDING;
        UInt32 Duration7Days = (UInt32)RTItemDurationIndexForDays(DUNGEON_DAILY_REWARD_ENTRY_DAYS);

        AppendDungeonRewardEntry(7, 1, 1);
        AppendDungeonRewardItem(EntryKind, RewardEntry->EntryItemOption, Duration7Days, 1);

        AppendDungeonRewardEntry(7, 3, 1);
        AppendDungeonRewardItem(EntryKind, RewardEntry->EntryItemOption, Duration7Days, 1);
    }

    Response->PayloadLength = (UInt32)(Response->Signature.Length - sizeof(S2C_DATA_GET_DUNGEON_REWARD_LIST));
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(GET_DUNGEON_REWARD_LIST) {
    if (!Character || Packet->Signature.Length < sizeof(*Packet)) return SocketDisconnect(Socket, Connection);
    if (Client->ClientVersion == 681) {
        Int32 Completed = DungeonDailyCompleted(Client->CharacterDatabaseID, Packet->DungeonID);
        return SendDungeonRewardProgress(Socket, Connection, Runtime, Packet->DungeonID, Completed);
    }
    S2C_DATA_GET_DUNGEON_REWARD_LIST* Response = PacketInit(S2C_DATA_GET_DUNGEON_REWARD_LIST);
    Response->Command = S2C_GET_DUNGEON_REWARD_LIST;
    Response->DungeonID = Packet->DungeonID;
    return SocketSend(Socket, Connection, Response);
}
