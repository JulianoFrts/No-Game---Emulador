#pragma once

#include "CoreLib/Base.h"

EXTERN_C_BEGIN

#define BOT_QUEST_MAX 32
#define BOT_QUEST_MAX_NPCS 64
#define BOT_QUEST_MAX_QUEST_NPCS 16
#define BOT_QUEST_MAX_ITEMS 8
#define BOT_QUEST_MAX_TRIGGERS 32
#define BOT_QUEST_MAX_SLOTS 32
#define BOT_QUEST_MAX_TRIES 3

typedef enum {
    BOT_QUEST_PARTY_OPEN = 1,
    BOT_QUEST_PARTY_ACTION,
    BOT_QUEST_PARTY_CLOSE,
    BOT_QUEST_BEGIN,
    BOT_QUEST_NPC_ACTION,
    BOT_QUEST_CLEAR,
    BOT_QUEST_NPC_TRIGGER,
} BotQuestStepType;

typedef enum {
    BOT_QUEST_STATUS_PENDING = 0,
    BOT_QUEST_STATUS_OPEN,
    BOT_QUEST_STATUS_READY,      /* party quest objectives complete, waiting ACTION/CLOSE */
    BOT_QUEST_STATUS_CLEARED,
    BOT_QUEST_STATUS_ALREADY_DONE,
    BOT_QUEST_STATUS_BEGIN_OUTSIDE,
    BOT_QUEST_STATUS_FAILED,
} BotQuestStatusType;

typedef struct {
    BotQuestStepType Type;
    Int32 QuestID;
    Int32 NpcID;
    Bool HasPosition;
    Int32 X;
    Int32 Y;
    Int32 QuestSlot;
    Int32 NpcSetID;
    Int32 ActionIndex;
    Int32 InventorySlot;
} BotQuestStep;

typedef struct {
    Int32 NpcID;
    Int32 Order;
    Int32 World;
} BotQuestNpcRef;

typedef struct {
    Int32 ID;
    Bool Party;
    Int32 BeginNpc;
    Int32 NpcSet;
    BotQuestNpcRef Npcs[BOT_QUEST_MAX_QUEST_NPCS];
    Int32 NpcRefCount;
    Int32 MobCount;
    UInt32 Items[BOT_QUEST_MAX_ITEMS];
    Int32 ItemCount;
    BotQuestStatusType Status;
    Int32 Slot;
    Int32 NpcOrder;          /* personal quest: last NPC order done */
    Bool ActionDone;         /* party quest */
    Int32 Tries;
} BotQuestEntry;

typedef struct {
    Int32 ID;
    Int32 X;
    Int32 Y;
} BotQuestNpc;

typedef struct {
    Int32 TriggerID;
    Int32 NpcID;
    Bool Fired;
    Bool Exhausted;
    Int32 Tries;
} BotQuestTrigger;

/* NPC conversations and quest steps of one dungeon, built from the dungeon_plan line. */
typedef struct {
    BotQuestEntry Quests[BOT_QUEST_MAX];
    Int32 QuestCount;
    BotQuestNpc Npcs[BOT_QUEST_MAX_NPCS];
    Int32 NpcCount;
    BotQuestTrigger Triggers[BOT_QUEST_MAX_TRIGGERS];
    Int32 TriggerCount;
    Int32 FreeSlots[BOT_QUEST_MAX_SLOTS];
    Int32 FreeSlotCount;
    Int32 FreeQuestSlots[BOT_QUEST_MAX_SLOTS];
    Int32 FreeQuestSlotCount;
} BotQuest;

Bool BotQuestLoad(BotQuest* Quest, const char* Plan);
/* Next conversation to have, or false when nothing is left (or every try was used). */
Bool BotQuestNext(BotQuest* Quest, BotQuestStep* Step);
Void BotQuestResetRetries(BotQuest* Quest);

Void BotQuestOnEventLine(BotQuest* Quest, const char* Line);
Void BotQuestOnPartyResult(BotQuest* Quest, Int32 QuestID, BotQuestStepType Type, Bool Success);
Void BotQuestOnBeginResult(BotQuest* Quest, Int32 QuestID, Bool Success);
Void BotQuestOnNpcActionResult(BotQuest* Quest, Int32 QuestID, Bool Success);
Void BotQuestOnClearResult(BotQuest* Quest, Int32 QuestID, Bool Success);
Void BotQuestOnTriggerTried(BotQuest* Quest, Int32 NpcID);
const BotQuestNpc* BotQuestFindNpc(const BotQuest* Quest, Int32 NpcID);

/* Item kind (any binding/upgrade bits) required by a dungeon quest. */
Bool BotQuestWantsItem(const BotQuest* Quest, UInt64 ItemID);
Int32 BotQuestTakeInventorySlot(BotQuest* Quest);
BotQuestStatusType BotQuestStatus(const BotQuest* Quest, Int32 QuestID);
CString BotQuestStatusName(BotQuestStatusType Status);

EXTERN_C_END
