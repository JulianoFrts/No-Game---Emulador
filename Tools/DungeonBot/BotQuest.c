#include "BotQuest.h"
#include "BotEvents.h"
#include <stdlib.h>
#include <string.h>

/* RuntimeLib/Item.h RUNTIME_ITEM_MASK_INDEX: binding and upgrade bits removed. */
#define BOT_ITEM_MASK_INDEX (~(0x1000u | 0x80000u | 0x100000u | 0x3E000u))

/* Calls Visit for every {...} object of the array "Key":[...] (one nesting level allowed inside). */
static Int32 BotQuestEachObject(const char* Line, const char* Key, Void (*Visit)(Void* Context, const char* Object, Int32 Length), Void* Context) {
    const char* Cursor = BotJsonFind(Line, Key);
    if (!Cursor || *Cursor != '[') return 0;
    Cursor++;
    Int32 Count = 0;
    while (*Cursor && *Cursor != ']') {
        if (*Cursor != '{') { Cursor++; continue; }
        const char* Begin = Cursor;
        Int32 Depth = 0;
        do {
            if (*Cursor == '{' || *Cursor == '[') Depth++;
            else if (*Cursor == '}' || *Cursor == ']') Depth--;
            Cursor++;
        } while (*Cursor && Depth > 0);
        Visit(Context, Begin, (Int32)(Cursor - Begin));
        Count++;
    }
    return Count;
}

static Char* BotQuestCopy(const char* Object, Int32 Length) {
    Char* Copy = malloc((size_t)Length + 1);
    memcpy(Copy, Object, (size_t)Length);
    Copy[Length] = '\0';
    return Copy;
}

static Void BotQuestVisitNpc(Void* Context, const char* Object, Int32 Length) {
    BotQuest* Quest = Context;
    if (Quest->NpcCount >= BOT_QUEST_MAX_NPCS) return;
    Char* Copy = BotQuestCopy(Object, Length);
    Quest->Npcs[Quest->NpcCount++] = (BotQuestNpc){ (Int32)BotJsonInt(Copy, "id", 0),
        (Int32)BotJsonInt(Copy, "x", 0), (Int32)BotJsonInt(Copy, "y", 0) };
    free(Copy);
}

static Void BotQuestVisitTrigger(Void* Context, const char* Object, Int32 Length) {
    BotQuest* Quest = Context;
    Char* Copy = BotQuestCopy(Object, Length);
    if (BotJsonInt(Copy, "kind", 0) == 3 && Quest->TriggerCount < BOT_QUEST_MAX_TRIGGERS) {
        Quest->Triggers[Quest->TriggerCount++] = (BotQuestTrigger){
            .TriggerID = (Int32)BotJsonInt(Copy, "trigger", 0), .NpcID = (Int32)BotJsonInt(Copy, "npc", 0) };
    }
    free(Copy);
}

static Void BotQuestVisitQuestNpc(Void* Context, const char* Object, Int32 Length) {
    BotQuestEntry* Entry = Context;
    if (Entry->NpcRefCount >= BOT_QUEST_MAX_QUEST_NPCS) return;
    Char* Copy = BotQuestCopy(Object, Length);
    Entry->Npcs[Entry->NpcRefCount++] = (BotQuestNpcRef){ (Int32)BotJsonInt(Copy, "npc", 0),
        (Int32)BotJsonInt(Copy, "order", 0), (Int32)BotJsonInt(Copy, "world", 0) };
    free(Copy);
}

static Void BotQuestVisitItem(Void* Context, const char* Object, Int32 Length) {
    BotQuestEntry* Entry = Context;
    if (Entry->ItemCount >= BOT_QUEST_MAX_ITEMS) return;
    Char* Copy = BotQuestCopy(Object, Length);
    Entry->Items[Entry->ItemCount++] = (UInt32)BotJsonInt(Copy, "item", 0) & BOT_ITEM_MASK_INDEX;
    free(Copy);
}

static Void BotQuestVisitMob(Void* Context, const char* Object, Int32 Length) {
    (void)Object; (void)Length;
    ((BotQuestEntry*)Context)->MobCount++;
}

static Void BotQuestVisitQuest(Void* Context, const char* Object, Int32 Length) {
    BotQuest* Quest = Context;
    if (Quest->QuestCount >= BOT_QUEST_MAX) return;
    Char* Copy = BotQuestCopy(Object, Length);
    BotQuestEntry* Entry = &Quest->Quests[Quest->QuestCount++];
    memset(Entry, 0, sizeof(*Entry));
    Entry->ID = (Int32)BotJsonInt(Copy, "id", 0);
    Entry->Party = BotJsonInt(Copy, "party", 0) != 0;
    Entry->BeginNpc = (Int32)BotJsonInt(Copy, "begin_npc", -1);
    Entry->NpcSet = (Int32)BotJsonInt(Copy, "npc_set", 0);
    Entry->Slot = -1;
    Entry->NpcOrder = -1;
    BotQuestEachObject(Copy, "npcs", BotQuestVisitQuestNpc, Entry);
    BotQuestEachObject(Copy, "mobs", BotQuestVisitMob, Entry);
    BotQuestEachObject(Copy, "items", BotQuestVisitItem, Entry);
    free(Copy);
}

static BotQuestEntry* BotQuestFind(BotQuest* Quest, Int32 QuestID) {
    for (Int32 Index = 0; Index < Quest->QuestCount; Index++) {
        if (Quest->Quests[Index].ID == QuestID) return &Quest->Quests[Index];
    }
    return NULL;
}

static const BotQuestNpc* BotQuestNpcPosition(const BotQuest* Quest, Int32 NpcID) {
    for (Int32 Index = 0; Index < Quest->NpcCount; Index++) {
        if (Quest->Npcs[Index].ID == NpcID) return &Quest->Npcs[Index];
    }
    return NULL;
}

const BotQuestNpc* BotQuestFindNpc(const BotQuest* Quest, Int32 NpcID) {
    return BotQuestNpcPosition(Quest, NpcID);
}

static Void BotQuestVisitActive(Void* Context, const char* Object, Int32 Length) {
    BotQuest* Quest = Context;
    Char* Copy = BotQuestCopy(Object, Length);
    BotQuestEntry* Entry = BotQuestFind(Quest, (Int32)BotJsonInt(Copy, "quest", 0));
    if (Entry) {
        Entry->Status = BOT_QUEST_STATUS_OPEN;
        Entry->Slot = (Int32)BotJsonInt(Copy, "slot", -1);
        Entry->NpcOrder = (Int32)BotJsonInt(Copy, "npc_order", 0) - 1;
    }
    free(Copy);
}

Bool BotQuestLoad(BotQuest* Quest, const char* Plan) {
    memset(Quest, 0, sizeof(*Quest));
    if (!Plan) return false;
    BotQuestEachObject(Plan, "npcs", BotQuestVisitNpc, Quest);
    BotQuestEachObject(Plan, "triggers", BotQuestVisitTrigger, Quest);
    BotQuestEachObject(Plan, "quests", BotQuestVisitQuest, Quest);
    Quest->FreeSlotCount = BotJsonIntArray(Plan, "free_slots", Quest->FreeSlots, BOT_QUEST_MAX_SLOTS);
    if (Quest->FreeSlotCount < 0) Quest->FreeSlotCount = 0;
    Quest->FreeQuestSlotCount = BotJsonIntArray(Plan, "free_quest_slots", Quest->FreeQuestSlots, BOT_QUEST_MAX_SLOTS);
    if (Quest->FreeQuestSlotCount < 0) Quest->FreeQuestSlotCount = 0;
    BotQuestEachObject(Plan, "active_quests", BotQuestVisitActive, Quest);

    Int32 Done[BOT_QUEST_MAX];
    Int32 DoneCount = BotJsonIntArray(Plan, "done_quests", Done, BOT_QUEST_MAX);
    for (Int32 Index = 0; Index < DoneCount; Index++) {
        BotQuestEntry* Entry = BotQuestFind(Quest, Done[Index]);
        if (Entry) Entry->Status = BOT_QUEST_STATUS_ALREADY_DONE;
    }
    for (Int32 Index = 0; Index < Quest->QuestCount; Index++) {
        BotQuestEntry* Entry = &Quest->Quests[Index];
        if (Entry->Party || Entry->Status != BOT_QUEST_STATUS_PENDING) continue;
        if (Entry->BeginNpc < 0 || !BotQuestNpcPosition(Quest, Entry->BeginNpc)) Entry->Status = BOT_QUEST_STATUS_BEGIN_OUTSIDE;
    }
    return true;
}

Void BotQuestResetRetries(BotQuest* Quest) {
    for (Int32 Index = 0; Index < Quest->QuestCount; Index++) {
        if (Quest->Quests[Index].Status != BOT_QUEST_STATUS_FAILED) Quest->Quests[Index].Tries = 0;
    }
    for (Int32 Index = 0; Index < Quest->TriggerCount; Index++) {
        if (!Quest->Triggers[Index].Exhausted) Quest->Triggers[Index].Tries = 0;
    }
}

static Void BotQuestSetNpc(const BotQuest* Quest, BotQuestStep* Step, Int32 NpcID) {
    Step->NpcID = NpcID;
    const BotQuestNpc* Npc = BotQuestNpcPosition(Quest, NpcID);
    Step->HasPosition = Npc && (Npc->X > 0 || Npc->Y > 0);
    Step->X = Npc ? Npc->X : 0;
    Step->Y = Npc ? Npc->Y : 0;
}

/* NPC where a party quest is opened and handed in: the dungeon's NPC trigger, else its own first NPC. */
static Int32 BotQuestPartyNpc(const BotQuest* Quest, const BotQuestEntry* Entry) {
    if (Quest->TriggerCount > 0) return Quest->Triggers[0].NpcID;
    if (Entry->NpcRefCount > 0) return Entry->Npcs[0].NpcID;
    return 0;
}

static Bool BotQuestTry(BotQuestEntry* Entry) {
    if (Entry->Tries >= BOT_QUEST_MAX_TRIES) {
        if (Entry->Status != BOT_QUEST_STATUS_CLEARED && Entry->Status != BOT_QUEST_STATUS_READY) Entry->Status = BOT_QUEST_STATUS_FAILED;
        return false;
    }
    Entry->Tries++;
    return true;
}

Bool BotQuestNext(BotQuest* Quest, BotQuestStep* Step) {
    memset(Step, 0, sizeof(*Step));

    for (Int32 Index = 0; Index < Quest->QuestCount; Index++) {
        BotQuestEntry* Entry = &Quest->Quests[Index];
        if (!Entry->Party || Entry->Status != BOT_QUEST_STATUS_PENDING) continue;
        if (!BotQuestTry(Entry)) continue;
        Step->Type = BOT_QUEST_PARTY_OPEN;
        Step->QuestID = Entry->ID;
        BotQuestSetNpc(Quest, Step, BotQuestPartyNpc(Quest, Entry));
        return true;
    }

    for (Int32 Index = 0; Index < Quest->TriggerCount; Index++) {
        BotQuestTrigger* Trigger = &Quest->Triggers[Index];
        if (Trigger->Fired || Trigger->Exhausted || Trigger->Tries >= BOT_QUEST_MAX_TRIES) continue;
        Bool OpenedByParty = false;
        for (Int32 QuestIndex = 0; QuestIndex < Quest->QuestCount; QuestIndex++) {
            if (Quest->Quests[QuestIndex].Party && Quest->Quests[QuestIndex].Status != BOT_QUEST_STATUS_PENDING &&
                BotQuestPartyNpc(Quest, &Quest->Quests[QuestIndex]) == Trigger->NpcID) OpenedByParty = true;
        }
        if (OpenedByParty) continue;
        Trigger->Tries++;
        Step->Type = BOT_QUEST_NPC_TRIGGER;
        BotQuestSetNpc(Quest, Step, Trigger->NpcID);
        return true;
    }

    for (Int32 Index = 0; Index < Quest->QuestCount; Index++) {
        BotQuestEntry* Entry = &Quest->Quests[Index];
        if (Entry->Party) continue;
        if (Entry->Status == BOT_QUEST_STATUS_PENDING) {
            if (Quest->FreeQuestSlotCount <= 0 || !BotQuestTry(Entry)) continue;
            Step->Type = BOT_QUEST_BEGIN;
            Step->QuestID = Entry->ID;
            Step->QuestSlot = Quest->FreeQuestSlots[0];
            BotQuestSetNpc(Quest, Step, Entry->BeginNpc);
            return true;
        }
        if (Entry->Status != BOT_QUEST_STATUS_OPEN) continue;
        for (Int32 NpcIndex = 0; NpcIndex < Entry->NpcRefCount; NpcIndex++) {
            BotQuestNpcRef* Npc = &Entry->Npcs[NpcIndex];
            if (Npc->Order <= Entry->NpcOrder || Npc->NpcID == Entry->BeginNpc) continue;
            if (!BotQuestNpcPosition(Quest, Npc->NpcID)) continue;
            if (!BotQuestTry(Entry)) break;
            Step->Type = BOT_QUEST_NPC_ACTION;
            Step->QuestID = Entry->ID;
            Step->QuestSlot = Entry->Slot;
            Step->NpcSetID = Entry->NpcSet;
            Step->ActionIndex = NpcIndex;
            BotQuestSetNpc(Quest, Step, Npc->NpcID);
            return true;
        }
        if (!BotQuestTry(Entry)) continue;
        Step->Type = BOT_QUEST_CLEAR;
        Step->QuestID = Entry->ID;
        Step->QuestSlot = Entry->Slot;
        Step->InventorySlot = Quest->FreeSlotCount > 0 ? Quest->FreeSlots[0] : -1;
        Int32 ClearNpc = Entry->NpcRefCount > 0 ? Entry->Npcs[Entry->NpcRefCount - 1].NpcID : Entry->BeginNpc;
        BotQuestSetNpc(Quest, Step, ClearNpc);
        return true;
    }

    for (Int32 Index = 0; Index < Quest->QuestCount; Index++) {
        BotQuestEntry* Entry = &Quest->Quests[Index];
        if (!Entry->Party || Entry->Status != BOT_QUEST_STATUS_READY) continue;
        if (!BotQuestTry(Entry)) continue;
        Step->Type = Entry->ActionDone ? BOT_QUEST_PARTY_CLOSE : BOT_QUEST_PARTY_ACTION;
        Step->QuestID = Entry->ID;
        BotQuestSetNpc(Quest, Step, BotQuestPartyNpc(Quest, Entry));
        return true;
    }
    return false;
}

Void BotQuestOnEventLine(BotQuest* Quest, const char* Line) {
    if (strstr(Line, "\"type\":\"trigger_fired\"")) {
        Int32 TriggerID = (Int32)BotJsonInt(Line, "trigger", 0);
        for (Int32 Index = 0; Index < Quest->TriggerCount; Index++) {
            if (Quest->Triggers[Index].TriggerID == TriggerID) Quest->Triggers[Index].Fired = true;
        }
        return;
    }
    BotQuestEntry* Entry = BotQuestFind(Quest, (Int32)BotJsonInt(Line, "quest", 0));
    if (!Entry || !Entry->Party) return;
    if (strstr(Line, "\"type\":\"party_quest_open\"") && Entry->Status == BOT_QUEST_STATUS_PENDING) {
        Entry->Status = Entry->MobCount ? BOT_QUEST_STATUS_OPEN : BOT_QUEST_STATUS_READY;
        Entry->Tries = 0;
    } else if (strstr(Line, "\"type\":\"party_quest_progress\"") && BotJsonInt(Line, "completed", 0) == 1 &&
               Entry->Status != BOT_QUEST_STATUS_CLEARED) {
        Entry->Status = BOT_QUEST_STATUS_READY;
        Entry->Tries = 0;
    } else if (strstr(Line, "\"type\":\"party_quest_close\"")) {
        Entry->Status = BOT_QUEST_STATUS_CLEARED;
    }
}

Void BotQuestOnPartyResult(BotQuest* Quest, Int32 QuestID, BotQuestStepType Type, Bool Success) {
    BotQuestEntry* Entry = BotQuestFind(Quest, QuestID);
    if (!Entry || !Success) return;
    if (Type == BOT_QUEST_PARTY_OPEN && Entry->Status == BOT_QUEST_STATUS_PENDING) {
        Entry->Status = Entry->MobCount ? BOT_QUEST_STATUS_OPEN : BOT_QUEST_STATUS_READY;
        Entry->Tries = 0;
    } else if (Type == BOT_QUEST_PARTY_ACTION) {
        Entry->ActionDone = true;
        Entry->Tries = 0;
    } else if (Type == BOT_QUEST_PARTY_CLOSE) {
        Entry->Status = BOT_QUEST_STATUS_CLEARED;
    }
}

Void BotQuestOnBeginResult(BotQuest* Quest, Int32 QuestID, Bool Success) {
    BotQuestEntry* Entry = BotQuestFind(Quest, QuestID);
    if (!Entry || !Success || Quest->FreeQuestSlotCount <= 0) return;
    Entry->Status = BOT_QUEST_STATUS_OPEN;
    Entry->Slot = Quest->FreeQuestSlots[0];
    Entry->Tries = 0;
    for (Int32 Index = 0; Index < Entry->NpcRefCount; Index++) {
        if (Entry->Npcs[Index].NpcID == Entry->BeginNpc) Entry->NpcOrder = Entry->Npcs[Index].Order;
    }
    memmove(Quest->FreeQuestSlots, Quest->FreeQuestSlots + 1, sizeof(Int32) * (size_t)(--Quest->FreeQuestSlotCount));
}

Void BotQuestOnNpcActionResult(BotQuest* Quest, Int32 QuestID, Bool Success) {
    BotQuestEntry* Entry = BotQuestFind(Quest, QuestID);
    if (!Entry || !Success) return;
    Int32 Next = INT32_MAX;
    for (Int32 Index = 0; Index < Entry->NpcRefCount; Index++) {
        if (Entry->Npcs[Index].Order > Entry->NpcOrder && Entry->Npcs[Index].Order < Next) Next = Entry->Npcs[Index].Order;
    }
    if (Next != INT32_MAX) Entry->NpcOrder = Next;
    Entry->Tries = 0;
}

Void BotQuestOnClearResult(BotQuest* Quest, Int32 QuestID, Bool Success) {
    BotQuestEntry* Entry = BotQuestFind(Quest, QuestID);
    if (Entry && Success) Entry->Status = BOT_QUEST_STATUS_CLEARED;
}

Void BotQuestOnTriggerTried(BotQuest* Quest, Int32 NpcID) {
    for (Int32 Index = 0; Index < Quest->TriggerCount; Index++) {
        if (Quest->Triggers[Index].NpcID == NpcID) Quest->Triggers[Index].Exhausted = true;
    }
}

Bool BotQuestWantsItem(const BotQuest* Quest, UInt64 ItemID) {
    UInt32 Base = (UInt32)ItemID & BOT_ITEM_MASK_INDEX;
    for (Int32 Index = 0; Index < Quest->QuestCount; Index++) {
        const BotQuestEntry* Entry = &Quest->Quests[Index];
        if (Entry->Status == BOT_QUEST_STATUS_CLEARED || Entry->Status == BOT_QUEST_STATUS_ALREADY_DONE) continue;
        for (Int32 ItemIndex = 0; ItemIndex < Entry->ItemCount; ItemIndex++) {
            if (Entry->Items[ItemIndex] == Base) return true;
        }
    }
    return false;
}

Int32 BotQuestTakeInventorySlot(BotQuest* Quest) {
    if (Quest->FreeSlotCount <= 0) return -1;
    Int32 Slot = Quest->FreeSlots[0];
    memmove(Quest->FreeSlots, Quest->FreeSlots + 1, sizeof(Int32) * (size_t)(--Quest->FreeSlotCount));
    return Slot;
}

BotQuestStatusType BotQuestStatus(const BotQuest* Quest, Int32 QuestID) {
    for (Int32 Index = 0; Index < Quest->QuestCount; Index++) {
        if (Quest->Quests[Index].ID == QuestID) return Quest->Quests[Index].Status;
    }
    return BOT_QUEST_STATUS_PENDING;
}

CString BotQuestStatusName(BotQuestStatusType Status) {
    switch (Status) {
    case BOT_QUEST_STATUS_PENDING: return "pendente";
    case BOT_QUEST_STATUS_OPEN: return "aberta";
    case BOT_QUEST_STATUS_READY: return "objetivos_completos";
    case BOT_QUEST_STATUS_CLEARED: return "concluida";
    case BOT_QUEST_STATUS_ALREADY_DONE: return "ja_concluida_pelo_personagem";
    case BOT_QUEST_STATUS_BEGIN_OUTSIDE: return "inicio_fora_da_dungeon";
    case BOT_QUEST_STATUS_FAILED: return "falhou";
    }
    return "desconhecido";
}
