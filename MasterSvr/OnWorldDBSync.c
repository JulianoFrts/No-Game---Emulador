#include "Server.h"
#include "IPCProcs.h"
#include "MasterDB.h"
#include "Notification.h"

static Int32 kDBSyncBlockLengths[] = {
	sizeof(struct _RTCharacterInfo),
	sizeof(struct _RTCharacterEquipmentInfo),
	sizeof(struct _RTCharacterInventoryInfo),
	sizeof(struct _RTCharacterSkillSlotInfo),
	sizeof(struct _RTCharacterQuickSlotInfo),
	sizeof(struct _RTCharacterQuestSlotInfo),
	sizeof(struct _RTCharacterQuestFlagInfo),
	sizeof(struct _RTCharacterInventoryInfo), // RUNTIME_CHARACTER_SYNC_TEMPORARY_INVENTORY
	sizeof(struct _RTCharacterOverlordInfo),  // RUNTIME_CHARACTER_SYNC_OVERLORD
	sizeof(struct _RTCharacterForceWingInfo), // RUNTIME_CHARACTER_SYNC_FORCEWING
	sizeof(struct _RTCharacterMythInfo),      // RUNTIME_CHARACTER_SYNC_MYTH
};

IPC_PROCEDURE_BINDING(OnWorldDBSync, IPC_WORLD_REQDBSYNC, IPC_DATA_WORLD_REQDBSYNC) {
	IPC_DATA_WORLD_ACKDBSYNC* Response = PacketInit(IPC_DATA_WORLD_ACKDBSYNC);
	Response->Command = IPC_WORLD_ACKDBSYNC;
	Response->ConnectionID = Packet->ConnectionID;
	Response->AccountID = Packet->AccountID;
	Response->CharacterID = Packet->CharacterID;
	Response->DBSyncSequence = Packet->DBSyncSequence;
	Response->DBSyncMaskFailure = Packet->DBSyncMask;
	Response->DBSyncPriority = Packet->DBSyncPriority;

	// Blocks are written all or nothing, any failure reports the whole mask back to the WorldSvr
	Int32 ExpectedLength = 0;
	Int32 DataLength = (Int32)Packet->Signature.Length - (Int32)sizeof(IPC_DATA_WORLD_REQDBSYNC);
	if (!DBSyncGetDataLength(Packet->DBSyncMask, kDBSyncBlockLengths, sizeof(kDBSyncBlockLengths) / sizeof(Int32), &ExpectedLength) ||
		DataLength != ExpectedLength) {
		LogMessageFormat(
			LOG_LEVEL_ERROR,
			"Invalid database sync for character %d: mask %u, length %d, expected %d",
			Packet->CharacterID,
			Packet->DBSyncMask,
			DataLength,
			ExpectedLength
		);
		return SocketSend(Socket, Connection, Response);
	}

	if (!DatabaseBeginTransaction(Server->Database)) return SocketSend(Socket, Connection, Response);

	Int32 DataOffset = 0;

	if (Packet->DBSyncMask & RUNTIME_CHARACTER_SYNC_INFO) {
		RTCharacterInfoRef CharacterInfo = (RTCharacterInfoRef)&Packet->Data[DataOffset];
		DataOffset += sizeof(struct _RTCharacterInfo);

		if (!MasterDBUpdateCharacterInfo(Server->Database, Packet->AccountID, Packet->CharacterID, CharacterInfo)) goto error;
	}

	if (Packet->DBSyncMask & RUNTIME_CHARACTER_SYNC_EQUIPMENT) {
		RTCharacterEquipmentInfoRef EquipmentInfo = (RTCharacterEquipmentInfoRef)&Packet->Data[DataOffset];
		DataOffset += sizeof(struct _RTCharacterEquipmentInfo);

		if (!MasterDBUpdateCharacterEquipmentData(Server->Database, Packet->AccountID, Packet->CharacterID, EquipmentInfo)) goto error;
	}

	if (Packet->DBSyncMask & RUNTIME_CHARACTER_SYNC_INVENTORY) {
		RTCharacterInventoryInfoRef InventoryInfo = (RTCharacterInventoryInfoRef)&Packet->Data[DataOffset];
		DataOffset += sizeof(struct _RTCharacterInventoryInfo);

		if (!MasterDBUpdateCharacterInventoryData(Server->Database, Packet->AccountID, Packet->CharacterID, InventoryInfo)) goto error;
	}

	if (Packet->DBSyncMask & RUNTIME_CHARACTER_SYNC_SKILLSLOT) {
		RTCharacterSkillSlotInfoRef SkillSlotInfo = (RTCharacterSkillSlotInfoRef)&Packet->Data[DataOffset];
		DataOffset += sizeof(struct _RTCharacterSkillSlotInfo);

		if (!MasterDBUpdateCharacterSkillSlotData(Server->Database, Packet->AccountID, Packet->CharacterID, SkillSlotInfo)) goto error;
	}

	if (Packet->DBSyncMask & RUNTIME_CHARACTER_SYNC_QUICKSLOT) {
		RTCharacterQuickSlotInfoRef QuickSlotInfo = (RTCharacterQuickSlotInfoRef)&Packet->Data[DataOffset];
		DataOffset += sizeof(struct _RTCharacterQuickSlotInfo);

		if (!MasterDBUpdateCharacterQuickSlotData(Server->Database, Packet->AccountID, Packet->CharacterID, QuickSlotInfo)) goto error;
	}

	if (Packet->DBSyncMask & RUNTIME_CHARACTER_SYNC_QUESTSLOT) {
		RTCharacterQuestSlotInfoRef QuestSlotInfo = (RTCharacterQuestSlotInfoRef)&Packet->Data[DataOffset];
		DataOffset += sizeof(struct _RTCharacterQuestSlotInfo);

		if (!MasterDBUpdateCharacterQuestSlotData(Server->Database, Packet->AccountID, Packet->CharacterID, QuestSlotInfo)) goto error;
	}

	if (Packet->DBSyncMask & RUNTIME_CHARACTER_SYNC_QUESTFLAG) {
		RTCharacterQuestFlagInfoRef QuestFlagInfo = (RTCharacterQuestFlagInfoRef)&Packet->Data[DataOffset];
		DataOffset += sizeof(struct _RTCharacterQuestFlagInfo);

		if (!MasterDBUpdateCharacterQuestFlagData(Server->Database, Packet->AccountID, Packet->CharacterID, QuestFlagInfo)) goto error;
	}

	if (Packet->DBSyncMask & RUNTIME_CHARACTER_SYNC_TEMPORARY_INVENTORY) {
		RTCharacterInventoryInfoRef TemporaryInventoryInfo = (RTCharacterInventoryInfoRef)&Packet->Data[DataOffset];
		DataOffset += sizeof(struct _RTCharacterInventoryInfo);

		if (!MasterDBUpdateCharacterTemporaryInventoryData(Server->Database, Packet->AccountID, Packet->CharacterID, TemporaryInventoryInfo)) goto error;
	}

	if (Packet->DBSyncMask & RUNTIME_CHARACTER_SYNC_OVERLORD) {
		RTCharacterOverlordInfoRef OverlordInfo = (RTCharacterOverlordInfoRef)&Packet->Data[DataOffset];
		DataOffset += sizeof(struct _RTCharacterOverlordInfo);

		MASTERDB_DATA_CHARACTER TempCharacter = { 0 };
		TempCharacter.CharacterID = Packet->CharacterID;
		memcpy(&TempCharacter.OverlordData, OverlordInfo, sizeof(struct _RTCharacterOverlordInfo));
		if (!MasterDBUpdateCharacterOverlordData(Server->Database, &TempCharacter)) goto error;
	}

	if (Packet->DBSyncMask & RUNTIME_CHARACTER_SYNC_FORCEWING) {
		RTCharacterForceWingInfoRef ForceWingInfo = (RTCharacterForceWingInfoRef)&Packet->Data[DataOffset];
		DataOffset += sizeof(struct _RTCharacterForceWingInfo);

		MASTERDB_DATA_CHARACTER TempCharacter = { 0 };
		TempCharacter.CharacterID = Packet->CharacterID;
		memcpy(&TempCharacter.ForceWingData, ForceWingInfo, sizeof(struct _RTCharacterForceWingInfo));
		if (!MasterDBUpdateCharacterForceWingData(Server->Database, &TempCharacter)) goto error;
	}

	if (Packet->DBSyncMask & RUNTIME_CHARACTER_SYNC_MYTH) {
		struct _RTCharacterMythInfo* MythInfo = (struct _RTCharacterMythInfo*)&Packet->Data[DataOffset];
		DataOffset += sizeof(struct _RTCharacterMythInfo);

		MASTERDB_DATA_CHARACTER TempCharacter = { 0 };
		TempCharacter.CharacterID = Packet->CharacterID;
		memcpy(&TempCharacter.MythData, MythInfo, sizeof(struct _RTCharacterMythInfo));
		if (!MasterDBUpdateCharacterMythData(Server->Database, &TempCharacter)) goto error;
	}

	if (!DatabaseCommitTransaction(Server->Database)) goto error;

	Response->DBSyncMaskFailure = 0;
	return SocketSend(Socket, Connection, Response);

error:
	LogMessageFormat(LOG_LEVEL_ERROR, "Database sync failed for character %d, rolling back", Packet->CharacterID);
	DatabaseRollbackTransaction(Server->Database);
	return SocketSend(Socket, Connection, Response);
}
