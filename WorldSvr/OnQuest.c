#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "QuestTracking.h"
#include "EventPass.h"
#include "DailyQuest.h"
#include <stddef.h>

CLIENT_PROCEDURE_BINDING(QUEST_BEGIN) {
	S2C_DATA_QUEST_BEGIN* Response = PacketInit(S2C_DATA_QUEST_BEGIN);
	Response->Command = S2C_QUEST_BEGIN;
	Response->Result = 0;

	if (!Character) goto error;

	Bool Begun = DailyQuestCanBegin(Runtime, Client, Character, Packet->QuestID) &&
		RTCharacterQuestBegin(Runtime, Character, Packet->QuestID, Packet->SlotID);
	LogMessageFormat(LOG_LEVEL_CONNECTION, "QUEST_BEGIN: account=%d character=%d connection=%d quest=%u slot=%u result=%d",
		Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID, (UInt32)Packet->QuestID, (UInt32)Packet->SlotID, Begun ? 1 : 0);
	if (Begun) {
		Response->Result = 1;
		if (Packet->QuestID == 3662) {
			UInt32 BaseID = (33557334u & (UInt32)RUNTIME_ITEM_MASK_INDEX) & ~0x8000u;
			Bool HasGrinder = false;
			for (Int32 Index = 0; Index < Character->InventoryInfo.Count; Index++) {
				RTItemSlotRef Slot = &Character->InventoryInfo.Slots[Index];
				if (((Slot->Item.ID & (UInt32)RUNTIME_ITEM_MASK_INDEX) & ~0x8000u) == BaseID &&
					(Slot->ItemOptions == 2202 || RTQuestItemGetOptions(Slot->ItemOptions) == 2202)) {
					HasGrinder = true;
					break;
				}
			}
			if (!HasGrinder) {
				for (Int32 Slot = 0; Slot < RUNTIME_INVENTORY_PAGE_SIZE * RUNTIME_INVENTORY_PAGE_COUNT; Slot++) {
					if (!RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Slot)) {
						struct _RTItemSlot ItemSlot = { 0 };
						ItemSlot.SlotIndex = (UInt16)Slot;
						ItemSlot.Item.ID = 34081622u;
						ItemSlot.ItemOptions = RTQuestItemOptions(2202, 1);
						if (RTInventorySetSlot(Runtime, &Character->InventoryInfo, &ItemSlot)) {
							Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
							Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
							S2C_DATA_NFY_CREATE_ITEM* ItemNfy = PacketInit(S2C_DATA_NFY_CREATE_ITEM);
							ItemNfy->Command = S2C_NFY_CREATE_ITEM;
							ItemNfy->ItemType = 0;
							ItemNfy->ItemCount = 1;
							S2C_NFY_CREATE_ITEM_SLOT* Created = PacketAppendStruct(S2C_NFY_CREATE_ITEM_SLOT);
							Created->ItemID = ItemSlot.Item.Serial;
							Created->ItemOptions = ItemSlot.ItemOptions;
							Created->InventorySlotIndex = ItemSlot.SlotIndex;
							Created->ItemDuration = ItemSlot.ItemDuration.Serial;
							SocketSend(Socket, Connection, ItemNfy);
						}
						break;
					}
				}
			}
		}
	}

	return SocketSend(Socket, Connection, Response);

error:
	Response->Result = 0;
	return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(QUEST_CLEAR) {
	/* Emissor EP42 0x1408e7d30: QuestID, SlotID e N valores u16 (tamanho 14 + 2N): ate 4 slots dos itens entregues (ja sem o 0x33), depois
	   o item de recompensa escolhido e o slot dele quando a missao da item. Antes so 14/18 eram aceitos e a entrega com 1 pilha de itens
	   de quest (16 bytes) era recusada (15/11). */
	const UInt16 HeaderLength = offsetof(C2S_DATA_QUEST_CLEAR, RewardItemIndex);
	Int32 ValueCount = Packet->Signature.Length >= HeaderLength ? (Packet->Signature.Length - HeaderLength) / 2 : -1;
	if (ValueCount < 0 || ValueCount > 8 || (Packet->Signature.Length - HeaderLength) % 2 != 0 ||
		(Client->ClientVersion != 681 && ValueCount < 2)) {
		LogMessageFormat(LOG_LEVEL_ERROR, "QUEST_CLEAR failed: account=%d character=%d connection=%d length=%u reason=packet_length",
			Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID, (UInt32)Packet->Signature.Length);
		return;
	}
	const UInt16* Values = &Packet->RewardItemIndex;
	LogMessageFormat(LOG_LEVEL_CONNECTION, "QUEST_CLEAR request: account=%d character=%d connection=%d quest=%u slot=%u values=%d",
		Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID, (UInt32)Packet->QuestID, (UInt32)Packet->SlotID, ValueCount);
	S2C_DATA_QUEST_CLEAR* Response = PacketInit(S2C_DATA_QUEST_CLEAR);
	Response->Command = S2C_QUEST_CLEAR;
	Response->Result = 0;

	if (!Character) goto error;
	RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, Packet->QuestID);
	Bool HasRewardItem = Quest && Quest->Reward[3] > 0;
	if (!Quest || (HasRewardItem && ValueCount < 2)) {
		LogMessageFormat(LOG_LEVEL_ERROR,
			"QUEST_CLEAR failed: account=%d character=%d connection=%d quest=%u slot=%u values=%d reason=missing_reward_selection",
			Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID, (UInt32)Packet->QuestID, (UInt32)Packet->SlotID, ValueCount);
		goto error;
	}
	/* Missao que ensina skill: o ultimo valor e o slot onde o cliente poe a skill (0x1408E7D30, dword_141501644) */
	Bool HasSkillSlot = Quest->Reward[2] > 0 && ValueCount >= (HasRewardItem ? 3 : 1);
	Int32 SkillSlotIndex = HasSkillSlot ? Values[ValueCount - 1] : -1;
	Int32 ItemValueCount = ValueCount - (HasSkillSlot ? 1 : 0);
	Int32 RewardItemIndex = HasRewardItem ? Values[ItemValueCount - 2] : 0;
	Int32 InventorySlotIndex = HasRewardItem ? Values[ItemValueCount - 1] : -1;

	UInt64 RewardExp = 0;
	UInt32 RewardSkillExp = 0;
	/* A lista do servidor e compacta, entao o slot do cliente pode ser outro: acha a missao pelo ID (30/12, 1265 recusada) */
	Int32 ClearSlot = Packet->SlotID;
	for (Int32 Index = 0; Index < Character->QuestSlotInfo.Count; Index++) {
		if (Character->QuestSlotInfo.QuestSlot[Index].QuestIndex == Packet->QuestID) { ClearSlot = Index; break; }
	}
	if (RTCharacterQuestClear(Runtime, Character, Packet->QuestID, ClearSlot, RewardItemIndex, InventorySlotIndex, SkillSlotIndex, &RewardExp, &RewardSkillExp)) {
		Response->Result = 1;
		Response->ResultType = S2C_DATA_QUEST_CLEAR_RESULT_TYPE_SUCCESS;
		Response->RewardExp = RewardExp;
		EventPassCount(Server, Client, EVENT_PASS_MISSION_QUEST, 0, 1);
		if (RTQuestIsDaily(Quest)) EventPassCount(Server, Client, EVENT_PASS_MISSION_DAILY_QUEST, 0, 1);
		/* Conquistas: a missao em si, todas (0) e as diarias (3) */
		AchievementCount(Server, Client, ACHIEVEMENT_ACTION_QUEST, ACHIEVEMENT_TARGET_QUEST, 1, Packet->QuestID, 1);
		AchievementCount(Server, Client, ACHIEVEMENT_ACTION_QUEST, ACHIEVEMENT_TARGET_QUEST, 2, 0, 1);
		if (RTQuestIsDaily(Quest)) AchievementCount(Server, Client, ACHIEVEMENT_ACTION_QUEST, ACHIEVEMENT_TARGET_QUEST, 2, 3, 1);
		DailyQuestOnClear(Client, Quest);

		LogMessageFormat(LOG_LEVEL_CONNECTION,
			"QUEST_CLEAR completed: account=%d character=%d connection=%d quest=%u slot=%u exp_requested=%d exp_awarded=%llu",
			Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID, (UInt32)Packet->QuestID,
			(UInt32)Packet->SlotID, Quest ? Quest->Reward[0] : 0, (unsigned long long)RewardExp);
		if (Quest && Quest->Reward[3] > 0) {
			Int32 BattleStyleIndex = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
			RTQuestRewardItemDataRef RewardItem = RTRuntimeGetQuestRewardItemByIndex(Runtime, Quest->Reward[3], RewardItemIndex, BattleStyleIndex);
			if (RewardItem) {
				for (Int32 Slot = 0; Slot < RUNTIME_INVENTORY_PAGE_SIZE * RUNTIME_INVENTORY_PAGE_COUNT; Slot++) {
					RTItemSlotRef InvSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Slot);
					if (InvSlot && (InvSlot->Item.ID & RUNTIME_ITEM_MASK_INDEX) == (RewardItem->ItemID[0] & RUNTIME_ITEM_MASK_INDEX)) {
						S2C_DATA_NFY_CREATE_ITEM* ItemNfy = PacketInit(S2C_DATA_NFY_CREATE_ITEM);
						ItemNfy->Command = S2C_NFY_CREATE_ITEM;
						ItemNfy->ItemType = 0;
						ItemNfy->ItemCount = 1;
						S2C_NFY_CREATE_ITEM_SLOT* Created = PacketAppendStruct(S2C_NFY_CREATE_ITEM_SLOT);
						Created->ItemID = InvSlot->Item.Serial;
						Created->ItemOptions = InvSlot->ItemOptions;
						Created->InventorySlotIndex = InvSlot->SlotIndex;
						Created->ItemDuration = InvSlot->ItemDuration.Serial;
						SocketSend(Socket, Connection, ItemNfy);
						break;
					}
				}
			}
		}
	} else {
		LogMessageFormat(LOG_LEVEL_ERROR, "QUEST_CLEAR failed: account=%d character=%d connection=%d quest=%u slot=%u map=%u",
			Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID, (UInt32)Packet->QuestID,
			(UInt32)Packet->SlotID, (UInt32)Character->Info.Position.WorldID);
	}

	SocketSend(Socket, Connection, Response);
	return;

error:
	Response->Result = 0;
	return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(QUEST_CANCEL) {
	if (!Character) return SocketDisconnect(Socket, Connection);

	S2C_DATA_QUEST_CANCEL* Response = PacketInit(S2C_DATA_QUEST_CANCEL);
	Response->Command = S2C_QUEST_CANCEL;
	LogMessageFormat(LOG_LEVEL_CONNECTION, "QUEST_CANCEL request: account=%d character=%d connection=%d quest=%u slot=%u",
		Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID, (UInt32)Packet->QuestID, (UInt32)Packet->SlotID);

	// The client's slot can lag behind the server's after earlier cancels compact the list: find the quest by its id when the
	// slot does not match. A request that matches nothing is only logged; kicking the player for it made "Desistir" a disconnect.
	Int32 SlotID = Packet->SlotID;
	if (SlotID >= RUNTIME_CHARACTER_MAX_QUEST_SLOT_COUNT || Character->QuestSlotInfo.QuestSlot[SlotID].QuestIndex != Packet->QuestID) {
		SlotID = -1;
		for (Int32 Index = 0; Index < Character->QuestSlotInfo.Count; Index++) {
			if (Character->QuestSlotInfo.QuestSlot[Index].QuestIndex == Packet->QuestID) { SlotID = Index; break; }
		}
	}

	if (SlotID < 0 || !RTCharacterQuestCancel(Runtime, Character, Packet->QuestID, SlotID)) {
		LogMessageFormat(LOG_LEVEL_ERROR, "QUEST_CANCEL refused: quest=%u slot=%u (slots=%u)", (UInt32)Packet->QuestID, (UInt32)Packet->SlotID, (UInt32)Character->QuestSlotInfo.Count);
	}

	return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(QUEST_ACTION) {
	if (!Character) return SocketDisconnect(Socket, Connection);

	LogMessageFormat(LOG_LEVEL_CONNECTION, "QUEST_ACTION request: account=%d character=%d connection=%d quest=%u npcset=%u slot=%u actions=%u first_action=%d first_item_slot=%d",
		Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID, (UInt32)Packet->QuestID, (UInt32)Packet->NpcSetID,
		(UInt32)Packet->SlotIndex, (UInt32)Packet->ActionCount,
		Packet->ActionCount > 0 ? (Int32)Packet->Actions[0].ActionIndex : -1, Packet->ActionCount > 0 ? (Int32)Packet->Actions[0].SlotIndex : -1);

	Int32 SlotIndex = Packet->SlotIndex;
	if (SlotIndex < 0 || SlotIndex >= RUNTIME_CHARACTER_MAX_QUEST_SLOT_COUNT ||
		Character->QuestSlotInfo.QuestSlot[SlotIndex].QuestIndex != Packet->QuestID) {
		SlotIndex = -1;
		for (Int32 Index = 0; Index < Character->QuestSlotInfo.Count; Index++) {
			if (Character->QuestSlotInfo.QuestSlot[Index].QuestIndex == Packet->QuestID) { SlotIndex = Index; break; }
		}
	}
	if (SlotIndex < 0) {
		LogMessageFormat(LOG_LEVEL_ERROR, "QUEST_ACTION failed: account=%d character=%d connection=%d quest=%u slot=%u actions=%u",
			Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID,
			(UInt32)Packet->QuestID, (UInt32)Packet->SlotIndex, (UInt32)Packet->ActionCount);
		return;
	}

	Bool Success = true;
	for (Int32 Index = 0; Index < Packet->ActionCount; Index++) {
		Success &= RTCharacterQuestAction(
			Runtime,
			Character,
			Packet->QuestID,
			Packet->NpcSetID,
			(UInt8)SlotIndex,
			Packet->Actions[Index].ActionIndex,
			Packet->Actions[Index].SlotIndex
		);
	}

	if (!Success) {
		LogMessageFormat(LOG_LEVEL_ERROR, "QUEST_ACTION failed: account=%d character=%d connection=%d quest=%u slot=%u actions=%u",
			Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID,
			(UInt32)Packet->QuestID, (UInt32)Packet->SlotIndex, (UInt32)Packet->ActionCount);
		return;
	}

	// TODO: Do not access the data directly!
	RTQuestSlotRef QuestSlot = &Character->QuestSlotInfo.QuestSlot[SlotIndex];
	LogMessageFormat(LOG_LEVEL_CONNECTION, "QUEST_ACTION done: character=%d quest=%u slot=%d next_action=%u",
		Client->CharacterDatabaseID, (UInt32)Packet->QuestID, SlotIndex, (UInt32)QuestSlot->NpcActionIndex);

	S2C_DATA_QUEST_ACTION* Response = PacketInit(S2C_DATA_QUEST_ACTION);
	Response->Command = S2C_QUEST_ACTION;
	Response->QuestID = Packet->QuestID;
	Response->NpcFlags = 0;

	for (Int32 Index = 0; Index < QuestSlot->NpcActionIndex; Index++) {
		Response->NpcFlags |= 1 << Index;
	}
    
	// TODO: Set correct npc set id
	Response->NpcSetID = Packet->NpcSetID;

	return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(UPDATE_QUEST_LIST) {
    // The client sends only the quest and its slot in the list (seen 16 bytes: index, slot): the byte after the quest is the new state (0 = unchecked, 1 = checked; the slot byte earlier in the packet is the list position). Each request sets
    // the quick view checkbox of that quest.
    if (!Client || Client->CharacterDatabaseID < 1) return;
    UInt16 QuestIndex = (UInt16)Packet->QuestID;
    LogMessageFormat(LOG_LEVEL_INFO, "UPDATE_QUEST_LIST quest=%u slot=%u", (UInt32)QuestIndex, (UInt32)Packet->UnknownIndex1);
    QuestTrackingSet(Client->CharacterDatabaseID, QuestIndex, Packet->UnknownIndex1 != 0);
}
