#pragma once

#include "RuntimeLib/Runtime.h"
#include "NetLib/Socket.h"
#include <string.h>

enum { DUNGEON_DAILY_LIMIT = 99, DUNGEON_DAILY_LIMIT_REACHED = -1, DUNGEON_DAILY_UNAVAILABLE = -2 };
enum { DUNGEON_PLAYTIME_UNLIMITED = -1 };

#define DUNGEON_DAILY_REWARD_DEFAULT_OPTION_CUBE_ID 33554588ULL
#define DUNGEON_DAILY_REWARD_ENTRY_DAYS             7
#define DUNGEON_DAILY_REWARD_MAX_DUNGEONS           128
#define DUNGEON_DAILY_REWARD_MAX_PROGRESS           64

struct _ServerContext;
struct _ClientContext;

typedef struct _DungeonDailyRewardEntry {
    Int32 DungeonID;
    Char Name[128];
    UInt64 EntryItemID;
    UInt64 EntryItemOption;
    UInt64 CubeItemID;
    UInt64 OptionCubeItemID;
} DungeonDailyRewardEntry;

typedef struct _DungeonDailyProgressEntry {
    UInt32 DungeonID;
    UInt32 ClearCount;
} DungeonDailyProgressEntry;

static inline Int32 DungeonDailyRewardCollectMilestones(
    const DungeonDailyRewardEntry* Entry,
    Int32 DayOfWeek,
    Int32 CompletedCount,
    UInt32* OutRequiredCounts,
    Int32 MaxOut
) {
    if (!Entry || !OutRequiredCounts || MaxOut <= 0 || CompletedCount <= 0) return 0;

    Int32 Count = 0;
    if (Entry->EntryItemID > 0) {
        if (CompletedCount >= 1 && Count < MaxOut) OutRequiredCounts[Count++] = 1;
        if (CompletedCount >= 3 && Count < MaxOut) OutRequiredCounts[Count++] = 3;
    }
    if (Entry->CubeItemID > 0) {
        if (CompletedCount >= 5 && Count < MaxOut) OutRequiredCounts[Count++] = 5;
        if (CompletedCount >= 10 && Count < MaxOut) OutRequiredCounts[Count++] = 10;
        if ((DayOfWeek == 0 || DayOfWeek == 6) && CompletedCount >= 15 && Count < MaxOut) {
            OutRequiredCounts[Count++] = 15;
        }
    }
    return Count;
}

static inline Int32 DungeonDailyRewardBuildItemsForCount(
    const DungeonDailyRewardEntry* Entry,
    Int32 DayOfWeek,
    Int32 ExactCount,
    struct _RTItemSlot* OutSlots,
    Int32 MaxOut
) {
    if (!Entry || !OutSlots || MaxOut <= 0 || ExactCount <= 0) return 0;

    Int32 Count = 0;
    if (ExactCount == 1 || ExactCount == 3) {
        if (Entry->EntryItemID > 0 && Count < MaxOut) {
            struct _RTItemSlot* Slot = &OutSlots[Count++];
            memset(Slot, 0, sizeof(*Slot));
            Slot->Item.Serial = Entry->EntryItemID | RUNTIME_ITEM_MASK_CHARACTER_BINDING;
            Slot->ItemOptions = Entry->EntryItemOption;
            Slot->SlotIndex = (UInt16)(Count - 1);
            Slot->ItemDuration.Serial = RTItemDurationWord(
                RTItemDurationIndexForDays(DUNGEON_DAILY_REWARD_ENTRY_DAYS),
                DUNGEON_DAILY_REWARD_ENTRY_DAYS
            );
        }
        return Count;
    }

    if (Entry->CubeItemID == 0) return 0;
    UInt64 OptionCubeID = Entry->OptionCubeItemID > 0
        ? Entry->OptionCubeItemID
        : DUNGEON_DAILY_REWARD_DEFAULT_OPTION_CUBE_ID;
    UInt32 PermanentDuration = RTItemDurationWord(31, 0);

    if (ExactCount == 5 && Count < MaxOut) {
        struct _RTItemSlot* Slot = &OutSlots[Count++];
        memset(Slot, 0, sizeof(*Slot));
        Slot->Item.Serial = Entry->CubeItemID | RUNTIME_ITEM_MASK_CHARACTER_BINDING | RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER;
        Slot->SlotIndex = (UInt16)(Count - 1);
        Slot->ItemDuration.Serial = PermanentDuration;
    } else if (ExactCount == 10 && Count < MaxOut) {
        struct _RTItemSlot* Slot = &OutSlots[Count++];
        memset(Slot, 0, sizeof(*Slot));
        Slot->Item.Serial = OptionCubeID | RUNTIME_ITEM_MASK_CHARACTER_BINDING | RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER;
        Slot->SlotIndex = (UInt16)(Count - 1);
        Slot->ItemDuration.Serial = PermanentDuration;
    } else if (ExactCount == 15 && (DayOfWeek == 0 || DayOfWeek == 6)) {
        if (Count < MaxOut) {
            struct _RTItemSlot* Slot = &OutSlots[Count++];
            memset(Slot, 0, sizeof(*Slot));
            Slot->Item.Serial = Entry->CubeItemID | RUNTIME_ITEM_MASK_CHARACTER_BINDING | RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER;
            Slot->SlotIndex = (UInt16)(Count - 1);
            Slot->ItemDuration.Serial = PermanentDuration;
        }
        if (Count < MaxOut) {
            struct _RTItemSlot* Slot = &OutSlots[Count++];
            memset(Slot, 0, sizeof(*Slot));
            Slot->Item.Serial = OptionCubeID | RUNTIME_ITEM_MASK_CHARACTER_BINDING | RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER;
            Slot->SlotIndex = (UInt16)(Count - 1);
            Slot->ItemDuration.Serial = PermanentDuration;
        }
    }

    return Count;
}

Bool DungeonDailyRewardLoadData(CString ServerDataPath);
const DungeonDailyRewardEntry* DungeonDailyRewardLookup(Int32 DungeonID);
UInt64 DungeonDailyRewardGetOptionCubeID(Void);

Int32 DungeonDailyCompleted(Int32 CharacterID, Int32 DungeonID);
Int32 DungeonDailyListToday(Int32 CharacterID, DungeonDailyProgressEntry* OutEntries, Int32 MaxEntries, Int32* OutDayOfWeek);
Int32 DungeonDailyRemainingPlaytime(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 CharacterID, UInt32 DungeonID);
Int32 DungeonDailyFinish(RTWorldRef World, Int32 CharacterID, Int32 ElapsedSeconds);

Void DungeonDailyRewardOnComplete(
    struct _ServerContext* Server,
    struct _ClientContext* Client,
    RTCharacterRef Character,
    Int32 DungeonID,
    Int32 CompletedCount
);

Void SendDungeonRewardProgress(
    SocketRef Socket,
    SocketConnectionRef Connection,
    RTRuntimeRef Runtime,
    Int32 DungeonID,
    Int32 Completed
);
