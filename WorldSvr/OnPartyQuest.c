#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "RuntimeLib/Dungeon.h"
#include "RuntimeLib/World.h"
#include <stddef.h>
#include <time.h>

CLIENT_PROCEDURE_BINDING(PARTY_QUEST_OPEN) {
    if (!Character) return SocketDisconnect(Socket, Connection);
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "PARTY_QUEST_OPEN: account=%d character=%d quest=%u quest_slot=%u slot=%u dungeon=%d world=%d",
        Client->Account.AccountID, Client->CharacterDatabaseID,
        (UInt32)Packet->QuestIndex, (UInt32)Packet->QuestSlotIndex, (UInt32)Packet->SlotIndex,
        World ? World->DungeonID : 0, World ? World->WorldIndex : 0);

    S2C_DATA_PARTY_QUEST_OPEN* Response = PacketInit(S2C_DATA_PARTY_QUEST_OPEN);
    Response->Command = S2C_PARTY_QUEST_OPEN;
    Response->Result = 0; // PQOR_OK = 0
    /* Quest que nao existe nos dados (bots mandaram quest=0 milhares de vezes, 21/11): recusa sem abrir nada no mundo */
    if (!RTRuntimeGetQuestByIndex(Runtime, (Int32)Packet->QuestIndex)) {
        Response->Result = 1; // EP7 PQOR_ALEADY_OPENED: unica recusa generica da lista
        LogMessageFormat(LOG_LEVEL_ERROR, "PARTY_QUEST_OPEN refused: character=%d quest=%u (not in quest data)",
            Client->CharacterDatabaseID, (UInt32)Packet->QuestIndex);
        SocketSend(Socket, Connection, Response);
        return;
    }
    SocketSend(Socket, Connection, Response);

    S2C_DATA_NFY_PARTY_QUEST_OPEN* Notify = PacketInit(S2C_DATA_NFY_PARTY_QUEST_OPEN);
    Notify->Command = S2C_NFY_PARTY_QUEST_OPEN;
    Notify->QuestSlotIndex = Packet->QuestSlotIndex;
    Notify->QuestIndex = Packet->QuestIndex;
    if (World) {
        BroadcastToWorld(Server, World, kEntityNull, -1, -1, Notify);
    } else {
        SocketSend(Socket, Connection, Notify);
    }

    if (World && (World->Type == RUNTIME_WORLD_TYPE_DUNGEON || World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON)) {
        RTWorldOpenPartyQuest(Runtime, World, Packet->QuestIndex, Packet->QuestSlotIndex);
        /* Opening only registers the quest. SlotIndex is the party quest item slot of the open item, not an NPC or an
           action group: using it fired unrelated 4096 groups (1133 opened with slot 5 → group 5). NPC triggers run on
           the NPC action (373). */
        RTWorldUpdate(Runtime, World);
    }
}

CLIENT_PROCEDURE_BINDING(PARTY_QUEST_ACTION) {
    if (!Character) return SocketDisconnect(Socket, Connection);
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "PARTY_QUEST_ACTION: account=%d character=%d quest=%u quest_slot=%u set=%d dungeon=%d",
        Client->Account.AccountID, Client->CharacterDatabaseID,
        (UInt32)Packet->QuestIndex, (UInt32)Packet->QuestSlotIndex, Packet->NpcSetIndex,
        World ? World->DungeonID : 0);

    S2C_DATA_PARTY_QUEST_ACTION* Response = PacketInit(S2C_DATA_PARTY_QUEST_ACTION);
    Response->Command = S2C_PARTY_QUEST_ACTION;
    Response->Result = 0;
    Response->QuestIndex = Packet->QuestIndex;
    Response->FlagNPC = 1;
    Response->NpcSetIndex = Packet->NpcSetIndex;
    SocketSend(Socket, Connection, Response);

    S2C_DATA_NFY_PARTY_QUEST_ACTION* Notify = PacketInit(S2C_DATA_NFY_PARTY_QUEST_ACTION);
    Notify->Command = S2C_NFY_PARTY_QUEST_ACTION;
    Notify->QuestSlotIndex = Packet->QuestSlotIndex;
    Notify->QuestIndex = Packet->QuestIndex;
    Notify->FlagNPC = 1;
    Notify->NpcSetIndex = Packet->NpcSetIndex;
    if (World) {
        BroadcastToWorld(Server, World, kEntityNull, -1, -1, Notify);
    } else {
        SocketSend(Socket, Connection, Notify);
    }

    if (World && (World->Type == RUNTIME_WORLD_TYPE_DUNGEON || World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON)) {
        /* Official NPC triggers (TrgType 3, TrgNpcIdx) fire on the action at the quest's action NPC: e.g. 4096 quest 1131
           action at NPC 32,7 → trigger 1 → group 4 (spawns Ariadney). The old fixed "4096 → group 4" fallback also
           fired on every quest close and revived Ariadney after she died. */
        Bool Triggered = false;
        RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, Packet->QuestIndex);
        Int32 ActionCount = MIN((Int32)Packet->ActionCount,
            (Int32)(Packet->Signature.Length > sizeof(*Packet) ? Packet->Signature.Length - sizeof(*Packet) : 0));
        Int32 FiredNpcs[RUNTIME_MEMORY_MAX_QUEST_NPC_COUNT];
        Int32 FiredCount = 0;
        for (Int32 Index = 0; Quest && Index < Quest->NpcSet.Count && Index < RUNTIME_MEMORY_MAX_QUEST_NPC_COUNT; Index++) {
            RTQuestNpcDataRef Npc = &Quest->NpcSet.Npcs[Index];
            /* Only the NPC steps the client reports (NpcActionSet ActIdx), so later steps do not fire early. */
            Bool Requested = (ActionCount == 0);
            for (Int32 Action = 0; Action < ActionCount; Action++) {
                if (Packet->Actions[Action] == (UInt8)Npc->Index) Requested = true;
            }
            Bool Seen = false;
            for (Int32 Previous = 0; Previous < FiredCount; Previous++) {
                if (FiredNpcs[Previous] == Npc->NpcID) Seen = true;
            }
            if (!Requested || Seen) continue;
            FiredNpcs[FiredCount++] = Npc->NpcID;
            if (RTDungeonTriggerNpc(Runtime, World, Npc->NpcID)) Triggered = true;
        }
        LogMessageFormat(LOG_LEVEL_CONNECTION, "PARTY_QUEST_ACTION trigger: quest=%u actions=%d first_action=%d npcs=%d fired=%d result=%s",
            (UInt32)Packet->QuestIndex, ActionCount, ActionCount > 0 ? (Int32)Packet->Actions[0] : -1,
            Quest ? Quest->NpcSet.Count : -1, FiredCount, Triggered ? "success" : "none");
        RTWorldUpdate(Runtime, World);
    }
}

CLIENT_PROCEDURE_BINDING(PARTY_QUEST_CLOSE) {
    if (!Character) return SocketDisconnect(Socket, Connection);
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "PARTY_QUEST_CLOSE: account=%d character=%d quest=%u quest_slot=%u slots=%u first=%d dungeon=%d",
        Client->Account.AccountID, Client->CharacterDatabaseID,
        (UInt32)Packet->QuestIndex, (UInt32)Packet->QuestSlotIndex, (UInt32)Packet->SlotCount,
        (Packet->SlotCount > 0 && Packet->Signature.Length >= sizeof(*Packet) + sizeof(UInt16)) ? (Int32)Packet->Slots[0] : -1,
        World ? World->DungeonID : 0);

    S2C_DATA_PARTY_QUEST_CLOSE* Response = PacketInit(S2C_DATA_PARTY_QUEST_CLOSE);
    Response->Command = S2C_PARTY_QUEST_CLOSE;
    Response->Result = 0;
    SocketSend(Socket, Connection, Response);

    /* The quest hands in the listed party quest item slots; its reward item (e.g. 1128 → Tocha Queimada 34236,
       1129 → Chama da Formiga 34240, both used by 1130 at the brazier) goes to a free slot that the client is told in
       376 (receiver 0x1408E5B9C reads quest +6, quest slot +8, reward slot +9). */
    UInt16 RewardSlotIndex = 0;
    if (World && (World->Type == RUNTIME_WORLD_TYPE_DUNGEON || World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON)) {
        /* The slot list layout of C2S 372 is not confirmed (1129 arrived as count 1, first 512), so the handed-in items
           are freed by kind: the quest's mission items and the items its NPC steps take (NpcActionSet ItemKind). */
        RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, Packet->QuestIndex);
        for (Int32 ItemSlot = 0; Quest && ItemSlot < RUNTIME_DUNGEON_MAX_PARTY_QUEST_ITEMS; ItemSlot++) {
            if (!World->PartyQuestItems[ItemSlot].Used) continue;
            UInt32 BaseID = ((UInt32)World->PartyQuestItems[ItemSlot].Item.ID & (UInt32)RUNTIME_ITEM_MASK_INDEX) & 0x7FFF;
            Bool HandedIn = false;
            for (Int32 Index = 0; Index < Quest->MissionItemCount && Index < RUNTIME_MAX_QUEST_COUNTER_COUNT; Index++) {
                if ((((UInt32)Quest->MissionItems[Index].Value[0]) & 0x7FFF) == BaseID) HandedIn = true;
            }
            for (Int32 Index = 0; Index < Quest->NpcSet.Count && Index < RUNTIME_MEMORY_MAX_QUEST_NPC_COUNT; Index++) {
                if (Quest->NpcSet.Npcs[Index].Value > 0 && (((UInt32)Quest->NpcSet.Npcs[Index].Value) & 0x7FFF) == BaseID) HandedIn = true;
            }
            if (HandedIn) World->PartyQuestItems[ItemSlot].Used = false;
        }
        RTQuestRewardItemSetDataRef RewardSet = Quest ? RTRuntimeGetQuestRewardItemSetByIndex(Runtime, Quest->Reward[3]) : NULL;
        if (RewardSet && RewardSet->Count > 0) {
            Int32 FreeSlot = -1;
            for (Int32 Index = 0; Index < RUNTIME_DUNGEON_MAX_PARTY_QUEST_ITEMS; Index++) {
                if (!World->PartyQuestItems[Index].Used) { FreeSlot = Index; break; }
            }
            if (FreeSlot >= 0) {
                World->PartyQuestItems[FreeSlot].Item.Serial = 0;
                World->PartyQuestItems[FreeSlot].Item.ID = RewardSet->Items[0].ItemID[0];
                World->PartyQuestItems[FreeSlot].ItemOptions = RewardSet->Items[0].ItemID[1];
                World->PartyQuestItems[FreeSlot].Used = true;
                RewardSlotIndex = (UInt16)FreeSlot;
            }
            LogMessageFormat(LOG_LEVEL_CONNECTION, "PARTY_QUEST_CLOSE reward: quest=%u item=%u options=%u slot=%d",
                (UInt32)Packet->QuestIndex, RewardSet->Items[0].ItemID[0], RewardSet->Items[0].ItemID[1], FreeSlot);
        }
    }

    S2C_DATA_NFY_PARTY_QUEST_CLOSE* Notify = PacketInit(S2C_DATA_NFY_PARTY_QUEST_CLOSE);
    Notify->Command = S2C_NFY_PARTY_QUEST_CLOSE;
    Notify->QuestIndex = Packet->QuestIndex;
    Notify->QuestSlotIndex = Packet->QuestSlotIndex;
    Notify->RewardSlotIndex = RewardSlotIndex;
    if (World) {
        BroadcastToWorld(Server, World, kEntityNull, -1, -1, Notify);
    } else {
        SocketSend(Socket, Connection, Notify);
    }

    if (World && (World->Type == RUNTIME_WORLD_TYPE_DUNGEON || World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON)) {
        RTWorldClosePartyQuest(Runtime, World, Packet->QuestIndex);
        RTWorldUpdate(Runtime, World);
    }
}

/* EP36 WorldSvr OnCSCPartyQuestItemLooting (0x8dd550): validates key, kind and distance (10 cells), stores the item in
   the party quest item inventory slot the client picked, answers 374 with 0x60 and notifies the party with 378. */
#define PARTY_QUEST_LOOT_RESULT_SUCCESS 0x60
#define PARTY_QUEST_LOOT_RESULT_OWNERSHIP 0x61
#define PARTY_QUEST_LOOT_RESULT_NOT_FOUND 0x62
#define PARTY_QUEST_LOOT_RESULT_SLOT 0x63
#define PARTY_QUEST_LOOT_RESULT_DISTANCE 0x65

CLIENT_PROCEDURE_BINDING(PARTY_QUEST_LOOT) {
    if (!Character) return SocketDisconnect(Socket, Connection);

    S2C_DATA_PARTY_QUEST_LOOT* Response = PacketInit(S2C_DATA_PARTY_QUEST_LOOT);
    Response->Command = S2C_PARTY_QUEST_LOOT;
    Response->Result = PARTY_QUEST_LOOT_RESULT_NOT_FOUND;

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    RTEntity ItemEntity = { 0 };
    ItemEntity.Serial = Packet->ItemIndex;
    RTWorldItemRef Item = World ? RTWorldGetItem(Runtime, World, ItemEntity, Packet->UniqueKey) : NULL;
    UInt16 SlotIndex = Packet->SlotIndex;
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "PARTY_QUEST_LOOT: character=%d length=%u entity=%u key=%u kind=%llu slot=%u found=%d dungeon=%d",
        Character->CharacterIndex, (UInt32)Packet->Signature.Length, (UInt32)Packet->ItemIndex,
        (UInt32)Packet->UniqueKey, (unsigned long long)Packet->ItemKind, (UInt32)SlotIndex, Item != NULL,
        World ? World->DungeonID : 0);
    if (!Item) return SocketSend(Socket, Connection, Response);

    if ((UInt64)Item->Item.Serial != Packet->ItemKind) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "PARTY_QUEST_LOOT refused: kind mismatch ground=%llu",
            (unsigned long long)Item->Item.Serial);
        return SocketSend(Socket, Connection, Response);
    }
    if (Character->Movement.PositionCurrent.X + 10 < Item->X || Item->X + 10 < Character->Movement.PositionCurrent.X ||
        Character->Movement.PositionCurrent.Y + 10 < Item->Y || Item->Y + 10 < Character->Movement.PositionCurrent.Y) {
        Response->Result = PARTY_QUEST_LOOT_RESULT_DISTANCE;
        return SocketSend(Socket, Connection, Response);
    }
    /* The client stacks the same quest item in the slot that already holds it (it keeps asking for that slot). */
    Bool Stacked = false;
    if (SlotIndex < RUNTIME_DUNGEON_MAX_PARTY_QUEST_ITEMS && World->PartyQuestItems[SlotIndex].Used &&
        (World->PartyQuestItems[SlotIndex].Item.ID & RUNTIME_ITEM_MASK_INDEX) == (Item->Item.ID & RUNTIME_ITEM_MASK_INDEX)) {
        UInt64 Current = MAX(1, RTQuestItemGetCount(World->PartyQuestItems[SlotIndex].ItemOptions));
        UInt64 Added = MAX(1, RTQuestItemGetCount(Item->ItemOptions));
        World->PartyQuestItems[SlotIndex].ItemOptions =
            (World->PartyQuestItems[SlotIndex].ItemOptions & ~(UInt64)RUNTIME_QUEST_ITEM_COUNT_MASK) |
            ((Current + Added) & RUNTIME_QUEST_ITEM_COUNT_MASK);
        Stacked = true;
    } else if (SlotIndex >= RUNTIME_DUNGEON_MAX_PARTY_QUEST_ITEMS || World->PartyQuestItems[SlotIndex].Used) {
        Int32 FreeSlot = -1;
        for (Int32 Index = 0; Index < RUNTIME_DUNGEON_MAX_PARTY_QUEST_ITEMS; Index++) {
            if (!World->PartyQuestItems[Index].Used) { FreeSlot = Index; break; }
        }
        if (FreeSlot < 0) {
            Response->Result = PARTY_QUEST_LOOT_RESULT_SLOT;
            return SocketSend(Socket, Connection, Response);
        }
        SlotIndex = (UInt16)FreeSlot;
    }

    if (!Stacked) {
        World->PartyQuestItems[SlotIndex].Item = Item->Item;
        World->PartyQuestItems[SlotIndex].ItemOptions = Item->ItemOptions;
        World->PartyQuestItems[SlotIndex].Used = true;
    }

    Response->Result = PARTY_QUEST_LOOT_RESULT_SUCCESS;
    Response->ItemKind = World->PartyQuestItems[SlotIndex].Item.Serial;
    Response->ItemOptions = World->PartyQuestItems[SlotIndex].ItemOptions;
    Response->SlotIndex = SlotIndex;

    S2C_DATA_NFY_PARTY_QUEST_LOOT* Notify = PacketInit(S2C_DATA_NFY_PARTY_QUEST_LOOT);
    Notify->Command = S2C_NFY_PARTY_QUEST_LOOT;
    Notify->ItemKind = World->PartyQuestItems[SlotIndex].Item.Serial;
    Notify->ItemOptions = World->PartyQuestItems[SlotIndex].ItemOptions;
    Notify->SlotIndex = SlotIndex;

    RTItem LootedItem = Item->Item;
    UInt64 LootedOptions = Item->ItemOptions;
    RTWorldDespawnLootedItem(Runtime, World, Item, Character->ID);
    SocketSend(Socket, Connection, Response);
    /* EP42 client receiver 0x1408E6310 is what puts the item in the party quest slots (374 only shows errors), so the
       looter gets the 378 too. */
    BroadcastToWorld(Server, World, kEntityNull, -1, -1, Notify);

    UInt16 QuestIndex = 0;
    Int32 Held = 0, Goal = 0;
    if (RTWorldPartyQuestItemProgress(Runtime, World, LootedItem, LootedOptions, &QuestIndex, &Held, &Goal)) {
        RTDungeonEmitEvent(Runtime, World, "quest_item_loot", "\"item\":%u,\"quest\":%u,\"count\":%d,\"goal\":%d,\"slot\":%u",
            (UInt32)LootedItem.ID, (UInt32)QuestIndex, Held, Goal, (UInt32)SlotIndex);
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "PARTY_QUEST_LOOT ok: item=%u options=%llu slot=%u stacked=%d quest=%u held=%d goal=%d",
        (UInt32)LootedItem.ID, (unsigned long long)World->PartyQuestItems[SlotIndex].ItemOptions, (UInt32)SlotIndex,
        Stacked, (UInt32)QuestIndex, Held, Goal);
}

CLIENT_PROCEDURE_BINDING(DUNGEON_RANKING) {
    if (!Character) return SocketDisconnect(Socket, Connection);

    S2C_DATA_DUNGEON_RANKING* Response = PacketInit(S2C_DATA_DUNGEON_RANKING);
    Response->Command = S2C_DUNGEON_RANKING;
    Response->DungeonID = (Int32)Packet->DungeonID;

    time_t Now = time(NULL);
    struct tm* Tm = localtime(&Now);
    UInt32 Year = (Tm && Tm->tm_year >= 100) ? (UInt32)(Tm->tm_year - 100) : (Tm ? (UInt32)Tm->tm_year : 0);
    UInt32 Month = Tm ? (UInt32)(Tm->tm_mon + 1) : 0;
    UInt32 Day = Tm ? (UInt32)Tm->tm_mday : 0;
    UInt32 Hour = Tm ? (UInt32)Tm->tm_hour : 0;
    Response->CurrentRankingDate = (Year & 0x7F) | ((Month & 0x0F) << 7) | ((Day & 0x1F) << 11) | ((Hour & 0x1F) << 16);

    // Note: PacketInit zeroes the entire buffer, so all ranking slots (MySingleRank,
    // SingleData, PartyData) are cleanly initialized to 0 (no records), preventing client crash.

    SocketSend(Socket, Connection, Response);
}
