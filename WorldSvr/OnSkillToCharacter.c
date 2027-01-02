#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "AuraMode.h"
#include "BattleMode.h"
#include "Bm3Synergy.h"
#include "VehicleMode.h"
#include "WingDescent.h"
#include "CharacterTimers.h"
#include "NationWar.h"

static Void CorrectMovementSkillPosition(SocketRef Socket, SocketConnectionRef Connection,
    ClientContextRef Client, RTCharacterRef Character) {
    S2C_DATA_MOVEMENT_END* Correction = PacketInit(S2C_DATA_MOVEMENT_END);
    Correction->Command = S2C_MOVEMENT_END;
    Correction->CharacterIndex = Client->CharacterIndex;
    Correction->Position.X = Character->Movement.PositionCurrent.X;
    Correction->Position.Y = Character->Movement.PositionCurrent.Y;
    SocketSend(Socket, Connection, Correction);
}

/* Tamanhos da captura oficial 20261107-103531 e do envio do cliente (0x1408EC530): C2S 15, S2C 175 14, S2C 221 23 bytes */
_Static_assert(sizeof(C2S_DATA_SKILL_TO_CHARACTER) + sizeof(C2S_DATA_SKILL_GROUP_BATTLE_MODE) == 15, "C2S 175 BM");
_Static_assert(sizeof(S2C_DATA_SKILL_TO_CHARACTER) + sizeof(S2C_DATA_SKILL_GROUP_BATTLE_MODE) == 14, "S2C 175 BM");
_Static_assert(sizeof(S2C_DATA_NFY_SKILL_TO_CHARACTER) + sizeof(S2C_DATA_NFY_SKILL_GROUP_BATTLE_MODE) == 23, "S2C 221 BM");

static Bool IsModeDeactivation(RTCharacterSkillDataRef Skill, C2S_DATA_SKILL_TO_CHARACTER* Packet) {
    if (!Skill || !Packet) return false;
    if (Skill->SkillGroup == RUNTIME_SKILL_GROUP_ASTRAL &&
        Packet->Signature.Length >= sizeof(C2S_DATA_SKILL_TO_CHARACTER) + sizeof(C2S_DATA_SKILL_GROUP_ASTRAL)) {
        C2S_DATA_SKILL_GROUP_ASTRAL* Data = (C2S_DATA_SKILL_GROUP_ASTRAL*)((UInt8*)Packet + sizeof(C2S_DATA_SKILL_TO_CHARACTER));
        return Data->IsActivation == 0;
    }
    if (Skill->SkillGroup == BATTLE_MODE_SKILL_GROUP &&
        Packet->Signature.Length == sizeof(C2S_DATA_SKILL_TO_CHARACTER) + sizeof(C2S_DATA_SKILL_GROUP_BATTLE_MODE)) {
        C2S_DATA_SKILL_GROUP_BATTLE_MODE* Data = (C2S_DATA_SKILL_GROUP_BATTLE_MODE*)((UInt8*)Packet + sizeof(C2S_DATA_SKILL_TO_CHARACTER));
        return Data->IsActivation == 0;
    }
    return false;
}

CLIENT_PROCEDURE_BINDING(SKILL_TO_CHARACTER) {
	Int32 ErrorLine = 0;
	if (!Character || !Packet || Packet->Signature.Length < sizeof(*Packet)) { ErrorLine = __LINE__; goto error; }
	/* Diagnostico (ERROR: os canais escondem INFO) dos pedidos de Aura (333..338) */
	if (BattleModeLevel(Packet->SkillIndex)) LogMessageFormat(LOG_LEVEL_INFO, "BM request: skill=%u slot=%u length=%u sp=%d mp=%d",
		(UInt32)Packet->SkillIndex, (UInt32)Packet->SlotIndex, (UInt32)Packet->Signature.Length,
		(Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT], (Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]);
	if (AuraModeIsAuraSkill(Packet->SkillIndex)) LogMessageFormat(LOG_LEVEL_ERROR, "AURA request: skill=%u slot=%u length=%u moving=%d sp=%d mp=%d",
		(UInt32)Packet->SkillIndex, (UInt32)Packet->SlotIndex, (UInt32)Packet->Signature.Length, Character->Movement.IsMoving ? 1 : 0,
		(Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT], (Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]);

	// TODO: Move logic to Runtime!

	// A skill already in flight can arrive after the character has died.
	if (!RTCharacterIsAlive(Runtime, Character)) return;

	if (Packet->SkillIndex == 715) {
		Character->StellarForceInfo.StarFallUntil = GetMonotonicMilliseconds() + RUNTIME_STELLAR_FORCE_BUFF_DURATION_MS;
		RTCharacterInitializeAttributes(Runtime, Character);
		S2C_DATA_SKILL_TO_CHARACTER* StarFallResponse = PacketInit(S2C_DATA_SKILL_TO_CHARACTER);
		StarFallResponse->Command = S2C_SKILL_TO_CHARACTER;
		StarFallResponse->SkillIndex = Packet->SkillIndex;
		return SocketSend(Socket, Connection, StarFallResponse);
	}

	if (Packet->SlotIndex < 0 || Packet->SlotIndex > RUNTIME_CHARACTER_MAX_SKILL_SLOT_COUNT ||
		Packet->SkillIndex < 0 || Packet->SkillIndex >= Runtime->CharacterSkillDataCount) {
		{ ErrorLine = __LINE__; goto error; }
	}

	// TODO: Packet could eventually contains SkillIndex but no slotindex
	RTSkillSlotRef SkillSlot = RTCharacterGetSkillSlotByIndex(Runtime, Character, Packet->SlotIndex);
	if (!SkillSlot) { ErrorLine = __LINE__; goto error; }

	RTCharacterSkillDataRef Skill = RTRuntimeGetCharacterSkillDataByID(Runtime, SkillSlot->ID);
	if (!Skill || SkillSlot->ID != Packet->SkillIndex) { ErrorLine = __LINE__; goto error; }
	/* Habilidade de ataque com um personagem como alvo: so na Tierra Gloriosa (NationWarCombat.c); fora dela, ignora. Antes caia no erro
	 * do fim e derrubava o jogador (02/01/2027, skill 55). */
	if (Skill->SkillGroup != RUNTIME_SKILL_GROUP_MOVEMENT && Skill->SkillGroup != RUNTIME_SKILL_GROUP_ASTRAL &&
		Skill->SkillGroup != RUNTIME_SKILL_GROUP_WING && Skill->SkillGroup != BATTLE_MODE_SKILL_GROUP) {
		if (Skill->SkillGroup == RUNTIME_SKILL_GROUP_ATTACK &&
			NationWarSkillToCharacter(Server, Client, Character, Skill, SkillSlot->Level, Packet, (Int32)Packet->Signature.Length)) return;
		static Timestamp LastIgnoredLogAt = 0;
		const Timestamp IgnoredAt = GetMonotonicMilliseconds();
		if (IgnoredAt >= LastIgnoredLogAt + 1000) {
			LastIgnoredLogAt = IgnoredAt;
			LogMessageFormat(LOG_LEVEL_CONNECTION, "SKILL_TO_CHARACTER attack on a character ignored: character=%d skill=%u group=%d length=%u",
				Client->CharacterDatabaseID, (UInt32)Packet->SkillIndex, (Int32)Skill->SkillGroup, (UInt32)Packet->Signature.Length);
		}
		return;
	}
	if (Bm3IsExtremeSkill(Skill->SkillID, Skill->SkillGroup) &&
		!Bm3IsExtremeComboAllowed(RTRuntimeGetWorldByCharacter(Runtime, Character))) {
		return;
	}
	Bool IsMode = AuraModeIsAuraSkill(Skill->SkillID) || BattleModeLevel(Skill->SkillID);
	Bool IsVehicle = VehicleModeIsSkill(Skill->SkillID) && Skill->SkillGroup == RUNTIME_SKILL_GROUP_ASTRAL;
	Bool IsDeactivation = IsModeDeactivation(Skill, Packet);
	Timestamp Now = GetMonotonicMilliseconds();
	if (IsMode) ServerExpireCharacterModes(Server, Client, Character, Now);
	Bool OnCooldown = !IsDeactivation && CharacterTimersIsOnCooldown(Character, Skill->SkillID, Now);
	Bool AlreadyActive = IsMode &&
		(Skill->SkillID == AuraModeActiveSkill(Character) || Skill->SkillID == BattleModeActiveSkill(Character));

	/* Asa instantanea (698) nao exige estar parado */
	if (Skill->SkillGroup != RUNTIME_SKILL_GROUP_MOVEMENT && Skill->SkillGroup != RUNTIME_SKILL_GROUP_WING &&
		!IsDeactivation && !AlreadyActive &&
		(Character->Movement.IsMoving || Character->Movement.IsDeadReckoning ||
		 Character->Movement.PositionBegin.X != Character->Movement.PositionCurrent.X ||
		 Character->Movement.PositionBegin.Y != Character->Movement.PositionCurrent.Y ||
		 Character->Movement.PositionBegin.X != Character->Movement.PositionEnd.X ||
		 Character->Movement.PositionBegin.Y != Character->Movement.PositionEnd.Y)) {
		ErrorLine = __LINE__;
		goto error;
	}

	// TODO: Add skill cast time and cooldown checks

	Int32 RequiredMP = RTCharacterCalculateRequiredMP(
		Runtime,
		Character,
		Skill->Mp[0],
		Skill->Mp[1],
		SkillSlot->Level
	);

	if (RequiredMP < 0) { ErrorLine = __LINE__; goto error; }
	if (!((IsMode || IsVehicle) && IsDeactivation) && !AlreadyActive &&
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] < RequiredMP) {
		// TODO: Send error notification
		return;
	}

	S2C_DATA_SKILL_TO_CHARACTER* Response;

	if (Skill->SkillGroup == RUNTIME_SKILL_GROUP_MOVEMENT) {
		Int32 PacketLength = sizeof(C2S_DATA_SKILL_TO_CHARACTER) + sizeof(C2S_DATA_SKILL_GROUP_MOVEMENT);
		if (Packet->Signature.Length != PacketLength) { ErrorLine = __LINE__; goto error; }
		
		C2S_DATA_SKILL_GROUP_MOVEMENT* PacketData = (C2S_DATA_SKILL_GROUP_MOVEMENT*)&Packet->Data[0];
		if (RTCharacterIsUnmovable(Runtime, Character)) return;

		RTMovementUpdateDeadReckoning(Runtime, &Character->Movement);
		Int32 CurrentX = Character->Movement.PositionCurrent.X;
		Int32 CurrentY = Character->Movement.PositionCurrent.Y;
		if (CurrentX < 0 || CurrentY < 0 || CurrentX >= RUNTIME_WORLD_SIZE || CurrentY >= RUNTIME_WORLD_SIZE ||
			PacketData->PositionBegin.X >= RUNTIME_WORLD_SIZE || PacketData->PositionBegin.Y >= RUNTIME_WORLD_SIZE ||
			PacketData->PositionEnd.X >= RUNTIME_WORLD_SIZE || PacketData->PositionEnd.Y >= RUNTIME_WORLD_SIZE) return;

		// Use the same drift limits as combat. The cast still starts at the server position.
		Int32 DeltaX = (Int32)PacketData->PositionBegin.X - CurrentX;
		Int32 DeltaY = (Int32)PacketData->PositionBegin.Y - CurrentY;
		Bool Walking = Character->Movement.IsMoving || Character->Movement.IsDeadReckoning;
		Bool OriginTooFar = Walking ? (DeltaX * DeltaX + DeltaY * DeltaY > 36) :
			(DeltaX * DeltaX + DeltaY * DeltaY > 4);
		if (OriginTooFar &&
            ((Character->CombatDashTolerance > 0 &&
              RTCharacterPrepareCombatPosition(Runtime, Character, PacketData->PositionBegin.X, PacketData->PositionBegin.Y)) ||
             RTCharacterResyncPosition(Runtime, Character, PacketData->PositionBegin.X, PacketData->PositionBegin.Y))) {
            CurrentX = Character->Movement.PositionCurrent.X;
            CurrentY = Character->Movement.PositionCurrent.Y;
            OriginTooFar = false;
        }
        if (OriginTooFar) {
			LogMessageFormat(LOG_LEVEL_CONNECTION,
				"Movement skill refused: skill=%u server=(%d,%d) client=(%u,%u) walking=%d",
				(UInt32)Packet->SkillIndex, CurrentX, CurrentY, (UInt32)PacketData->PositionBegin.X,
				(UInt32)PacketData->PositionBegin.Y, (Int32)Walking);
			return CorrectMovementSkillPosition(Socket, Connection, Client, Character);
		}

		Bool IsValidRange = RTCheckSkillTargetDistance(
			Skill,
			1,
			1,
			CurrentX,
			CurrentY,
			PacketData->PositionEnd.X,
			PacketData->PositionEnd.Y
		);
		if (!IsValidRange) return CorrectMovementSkillPosition(Socket, Connection, Client, Character);

		RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
		if (!World || !World->Tiles) return;
        if (RTDungeonChaosEntranceBlocksExit(World->DungeonID, CurrentX, PacketData->PositionEnd.X)) {
            return CorrectMovementSkillPosition(Socket, Connection, Client, Character);
        }

		Bool IsValidMovement = RTWorldTraceMovement(
			Runtime,
			World,
			CurrentX,
			CurrentY,
			PacketData->PositionEnd.X,
			PacketData->PositionEnd.Y,
			NULL,
			NULL,
            Character->Movement.CollisionMask,
			0
		);
		if (!IsValidMovement) return CorrectMovementSkillPosition(Socket, Connection, Client, Character);

        // Charge only after the complete request and destination have passed validation.
        RTCharacterAddMP(Runtime, Character, -RequiredMP, false);
        CharacterTimersStartCooldown(Character, Skill->SkillID, SkillSlot->Level, GetMonotonicMilliseconds());
        Response = PacketInit(S2C_DATA_SKILL_TO_CHARACTER);
        Response->Command = S2C_SKILL_TO_CHARACTER;
        Response->SkillIndex = Packet->SkillIndex;
        S2C_DATA_SKILL_GROUP_MOVEMENT* ResponseData = PacketAppendStruct(S2C_DATA_SKILL_GROUP_MOVEMENT);
        ResponseData->CharacterMP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];

		RTMovementEndDeadReckoning(Runtime, &Character->Movement);

		Int32 OldChunkX = Character->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
		Int32 OldChunkY = Character->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
		Int32 NewChunkX = PacketData->PositionEnd.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
		Int32 NewChunkY = PacketData->PositionEnd.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;

		Character->Movement.PositionCurrent.X = PacketData->PositionEnd.X;
		Character->Movement.PositionCurrent.Y = PacketData->PositionEnd.Y;
		Character->Movement.PositionBegin.X = PacketData->PositionEnd.X;
		Character->Movement.PositionBegin.Y = PacketData->PositionEnd.Y;
		Character->Movement.PositionEnd.X = PacketData->PositionEnd.X;
		Character->Movement.PositionEnd.Y = PacketData->PositionEnd.Y;
        Character->CombatDashTolerance = 4;

		Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
		Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

		SocketSend(Socket, Connection, Response);

		// Without this the players around keep the character at the old position. The official server also sends it to the caster.
		S2C_DATA_NFY_SKILL_TO_CHARACTER* Notification = PacketInit(S2C_DATA_NFY_SKILL_TO_CHARACTER);
		Notification->Command = S2C_NFY_SKILL_TO_CHARACTER;
		Notification->SkillIndex = Packet->SkillIndex;

		S2C_DATA_NFY_SKILL_GROUP_MOVEMENT* NotificationData = PacketAppendStruct(S2C_DATA_NFY_SKILL_GROUP_MOVEMENT);
		NotificationData->CharacterIndex = Client->CharacterIndex;
		NotificationData->Entity = Character->ID;
		NotificationData->PositionEnd.X = PacketData->PositionEnd.X;
		NotificationData->PositionEnd.Y = PacketData->PositionEnd.Y;

		BroadcastVisibleToWorld(
			Server,
			World,
			kEntityNull,
			Character,
			Character->Movement.PositionCurrent.X,
			Character->Movement.PositionCurrent.Y,
			Notification
		);

		if (OldChunkX != NewChunkX || OldChunkY != NewChunkY) {
			RTRuntimeBroadcastEvent(
				Runtime,
				RUNTIME_EVENT_CHARACTER_CHUNK_UPDATE,
				World,
				kEntityNull,
				Character->ID,
				Character->Movement.PositionCurrent.X,
				Character->Movement.PositionCurrent.Y
			);
		}

		return;
	}
	else if (Skill->SkillGroup == RUNTIME_SKILL_GROUP_ASTRAL) {
		Int32 PacketLength = sizeof(C2S_DATA_SKILL_TO_CHARACTER) + sizeof(C2S_DATA_SKILL_GROUP_ASTRAL);
		if (Packet->Signature.Length < PacketLength) { ErrorLine = __LINE__; goto error; }

		C2S_DATA_SKILL_GROUP_ASTRAL* PacketData = (C2S_DATA_SKILL_GROUP_ASTRAL*)&Packet->Data[0];
		if (PacketData->InventorySlotCount < 0 ||
			PacketData->InventorySlotCount > RUNTIME_INVENTORY_PAGE_SIZE * RUNTIME_INVENTORY_PAGE_COUNT) {
			{ ErrorLine = __LINE__; goto error; }
		}

		PacketLength += sizeof(UInt16) * PacketData->InventorySlotCount;
		if (Packet->Signature.Length != PacketLength) { ErrorLine = __LINE__; goto error; }

		// The class special skill slot holds the astral weapon (Arco Astral 331 for the archer)
		Bool IsAura = AuraModeIsAuraSkill(Packet->SkillIndex);
		Bool IsAstralWeapon = !IsAura && !IsVehicle && Packet->SlotIndex == RUNTIME_SPECIAL_SKILL_SLOT_ASTRAL_WEAPON;
		RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
		if (IsAstralWeapon && !World) { ErrorLine = __LINE__; goto error; }
		Bool VehicleMounted = false;
		if (IsVehicle) {
			RTItemSlotRef VehicleSlot = RTEquipmentGetSlot(Runtime, &Character->EquipmentInfo, RUNTIME_EQUIPMENT_SLOT_INDEX_VEHICLE);
			Bool HasVehicle = VehicleSlot && VehicleSlot->Item.Serial;
			Bool InDungeon = World && World->DungeonID > 0;
			Int32 VehicleResult = VehicleModeRequest(Character, Skill->SkillID, PacketData->IsActivation ? true : false, HasVehicle, InDungeon);
			VehicleMounted = VehicleResult == VEHICLE_MODE_MOUNTED;
			LogMessageFormat(LOG_LEVEL_CONNECTION, "VEHICLE request: character=%d skill=%u activation=%u result=%d slot=%u",
				Character->CharacterIndex, (UInt32)Skill->SkillID, (UInt32)PacketData->IsActivation, VehicleResult, (UInt32)Packet->SlotIndex);
		}
		Bool AuraActive = false;
		Bool AuraStarted = false;
		if (IsAura) {
			if (!PacketData->IsActivation) return ServerCancelCharacterMode(Server, Client, Character, Skill->SkillID, Now);
			Int32 PreviousAura = AuraModeActiveSkill(Character);
			if (!OnCooldown) {
				Int32 AuraResult = AuraModeActivate(Runtime, Character, Skill, ModeSkillLevel(Character, Skill->SkillID), Now);
				AuraStarted = AuraResult == AURA_MODE_OK;
				AuraActive = AuraStarted || AuraResult == AURA_MODE_ALREADY_ACTIVE;
				if (AuraStarted && PreviousAura) ServerSendAuraModeEnd(Server, Client, Character, PreviousAura);
				LogMessageFormat(LOG_LEVEL_INFO, "Aura activation: character=%d skill=%u result=%d",
					Character->CharacterIndex, (UInt32)Skill->SkillID, AuraResult);
			} else {
				AuraActive = PreviousAura == Skill->SkillID;
			}
		}
        /* Veiculo: so montar cobra MP (captura oficial: 20 ao montar, nada ao desmontar) */
        if (IsVehicle ? VehicleMounted : (!IsAura || AuraStarted)) {
            RTCharacterAddMP(Runtime, Character, -RequiredMP, false);
            CharacterTimersStartCooldown(Character, Skill->SkillID, SkillSlot->Level, GetMonotonicMilliseconds());
        }
        Response = PacketInit(S2C_DATA_SKILL_TO_CHARACTER);
        Response->Command = S2C_SKILL_TO_CHARACTER;
        Response->SkillIndex = Packet->SkillIndex;
		if (IsAstralWeapon) {
			Character->IsAstralWeaponActive = PacketData->IsActivation ? true : false;
		}

		S2C_DATA_SKILL_GROUP_ASTRAL* ResponseData = PacketAppendStruct(S2C_DATA_SKILL_GROUP_ASTRAL);
		ResponseData->CurrentMP = (UInt32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
		ResponseData->IsActivation = IsAura ? (AuraActive ? 1 : 0) : IsVehicle ? (VehicleMounted ? 1 : 0) : PacketData->IsActivation;
		ResponseData->Unknown2 = PacketData->Unknown2;

		SocketSend(Socket, Connection, Response);
		/* Recusa de montar (sem veiculo ou em dungeon): so o 175 com IsActivation 0, nada para a area */
		if (IsVehicle && PacketData->IsActivation && !VehicleMounted) return;
		if (!IsAstralWeapon && !AuraStarted && !IsVehicle) return;
		if (!World) return;

		S2C_DATA_NFY_SKILL_TO_CHARACTER* Notification = PacketInit(S2C_DATA_NFY_SKILL_TO_CHARACTER);
		Notification->Command = S2C_NFY_SKILL_TO_CHARACTER;
		Notification->SkillIndex = Packet->SkillIndex;

		S2C_DATA_NFY_SKILL_GROUP_ASTRAL_WEAPON* NotificationData = PacketAppendStruct(S2C_DATA_NFY_SKILL_GROUP_ASTRAL_WEAPON);
		NotificationData->CharacterIndex = Client->CharacterIndex;
		// Same byte order as CharacterStyle in INITIALIZE
		NotificationData->CharacterStyle = SwapUInt32(Character->Info.Style.RawValue);
		NotificationData->CharacterLiveStyle = 0;
		/* Arma astral 0x02, Aura 0x08 e BM 0x10/0x20/0x40 juntos (Aura em BM2 = 0x28 na captura 20261107-103531) */
		NotificationData->CharacterExtendedStyle = CharacterExtendedStyle(Character);
		NotificationData->IsActivation = IsAura ? (AuraActive ? 1 : 0) : IsVehicle ? (VehicleMounted ? 1 : 0) :
			(Character->IsAstralWeaponActive ? 1 : 0);
		NotificationData->Unknown2 = PacketData->Unknown2;
		if (IsAura) LogMessageFormat(LOG_LEVEL_ERROR, "AURA nfy: character_index=%u skill=%u extended_style=0x%02x activation=%u world_characters=%d",
			(UInt32)NotificationData->CharacterIndex, (UInt32)Packet->SkillIndex, (UInt32)NotificationData->CharacterExtendedStyle, (UInt32)NotificationData->IsActivation, (Int32)World->CharacterCount);

		return BroadcastVisibleToWorld(
			Server,
			World,
			kEntityNull,
			Character,
			Character->Movement.PositionCurrent.X,
			Character->Movement.PositionCurrent.Y,
			Notification
		);
	}
	else if (Skill->SkillGroup == RUNTIME_SKILL_GROUP_WING) {
		/* Asa pelo 175 (698 Descida: Retribuicao): WingDescent.h */
		return ServerUseWingDescent(Server, Client, Character, Skill, SkillSlot);
	}
	else if (Skill->SkillGroup == BATTLE_MODE_SKILL_GROUP) {
		if (Packet->Signature.Length != sizeof(C2S_DATA_SKILL_TO_CHARACTER) + sizeof(C2S_DATA_SKILL_GROUP_BATTLE_MODE)) { ErrorLine = __LINE__; goto error; }

		C2S_DATA_SKILL_GROUP_BATTLE_MODE* PacketData = (C2S_DATA_SKILL_GROUP_BATTLE_MODE*)&Packet->Data[0];
		RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
		if (!PacketData->IsActivation) return ServerCancelCharacterMode(Server, Client, Character, Skill->SkillID, Now);
		Int32 PreviousBattle = BattleModeActiveSkill(Character);
		Int32 Result = BATTLE_MODE_FAILED;
		Bool Started = false;
		Bool Active = false;
		if (!OnCooldown) {
			Result = BattleModeActivate(Runtime, Character, Skill, ModeSkillLevel(Character, Skill->SkillID), Now);
			Started = Result == BATTLE_MODE_OK;
			Active = Started || Result == BATTLE_MODE_ALREADY_ACTIVE;
		} else {
			Active = PreviousBattle == Skill->SkillID;
		}
		if (Started) {
			RTCharacterAddMP(Runtime, Character, -RequiredMP, false);
			CharacterTimersStartCooldown(Character, Skill->SkillID, SkillSlot->Level, Now);
			if (PreviousBattle) ServerSendBattleModeEnd(Server, Client, Character, PreviousBattle);
		}
		LogMessageFormat(LOG_LEVEL_INFO, "BM activation: character=%d skill=%u result=%d",
			Character->CharacterIndex, (UInt32)Skill->SkillID, Result);

		Response = PacketInit(S2C_DATA_SKILL_TO_CHARACTER);
		Response->Command = S2C_SKILL_TO_CHARACTER;
		Response->SkillIndex = Packet->SkillIndex;
		S2C_DATA_SKILL_GROUP_BATTLE_MODE* ResponseData = PacketAppendStruct(S2C_DATA_SKILL_GROUP_BATTLE_MODE);
		ResponseData->CurrentMP = (UInt32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
		ResponseData->IsActivation = Active ? 1 : 0;
		SocketSend(Socket, Connection, Response);
		if (!World || !Started) return;

		S2C_DATA_NFY_SKILL_TO_CHARACTER* Notification = PacketInit(S2C_DATA_NFY_SKILL_TO_CHARACTER);
		Notification->Command = S2C_NFY_SKILL_TO_CHARACTER;
		Notification->SkillIndex = Packet->SkillIndex;
		S2C_DATA_NFY_SKILL_GROUP_BATTLE_MODE* NotificationData = PacketAppendStruct(S2C_DATA_NFY_SKILL_GROUP_BATTLE_MODE);
		NotificationData->CharacterIndex = Client->CharacterIndex;
		NotificationData->CharacterStyle = SwapUInt32(Character->Info.Style.RawValue);
		NotificationData->CharacterLiveStyle = 0;
		NotificationData->CharacterExtendedStyle = CharacterExtendedStyle(Character);
		NotificationData->IsActivation = Active ? 1 : 0;
		return BroadcastVisibleToWorld(
			Server,
			World,
			kEntityNull,
			Character,
			Character->Movement.PositionCurrent.X,
			Character->Movement.PositionCurrent.Y,
			Notification
		);
	}
	else {
		{ ErrorLine = __LINE__; goto error; }
	}

	// TODO: Apply dash by attack skill if needed

	SocketSend(Socket, Connection, Response);

	/* TODO: Send notification S2C_DATA_SKILL_TO_CHARACTER_UPDATE
	
	S2C_DATA_SKILL_TO_MOB_UPDATE* Notification = PacketInit(S2C_DATA_SKILL_TO_MOB_UPDATE);
	Notification->Command = S2C_SKILL_TO_MOB_UPDATE;
	Notification->SkillIndex = Response->SkillIndex;
	Notification->TargetCount = Response->TargetCount;
	Notification->CharacterID = Character->ID;
	Notification->SetPositionX = Character->Info.Position.X;
	Notification->SetPositionY = Character->Info.Position.Y;
	Notification->CharacterHP = Response->CharacterHP;

	for (Int32 Index = 0; Index < Response->TargetCount; Index++) {
		S2C_DATA_SKILL_TO_MOB_TARGET* TargetResponse = &Response->Data[Index];
		S2C_DATA_SKILL_TO_MOB_TARGET_UPDATE* TargetNotification = PacketAppendStruct(S2C_DATA_SKILL_TO_MOB_TARGET_UPDATE);
		TargetNotification->EntityID = TargetResponse->EntityID;
		TargetNotification->WorldID = TargetResponse->WorldID;
		TargetNotification->EntityType = TargetResponse->EntityType;
		TargetNotification->AttackType = TargetResponse->AttackType;
		TargetNotification->MobHP = TargetResponse->MobHP;
		TargetNotification->Unknown3 = 1;
	}

	return BroadcastToWorld(
		Server,
		World,
		Character->ID,
		Character->Info.Position.X,
		Character->Info.Position.Y,
		Notification
	);
	*/
	/* Diagnostico 17/11: tecnica de grupo sem tratamento aqui (ex.: Asa, grupo 33) sai sem resposta e sem log */
	if (Skill->SkillGroup != RUNTIME_SKILL_GROUP_MOVEMENT && Skill->SkillGroup != RUNTIME_SKILL_GROUP_ASTRAL &&
		Skill->SkillGroup != BATTLE_MODE_SKILL_GROUP && Skill->SkillGroup != RUNTIME_SKILL_GROUP_WING) {
		LogMessageFormat(LOG_LEVEL_ERROR, "SKILL_TO_CHARACTER group sem tratamento: skill=%u group=%d slot=%u length=%u",
			(UInt32)Packet->SkillIndex, (Int32)Skill->SkillGroup, (UInt32)Packet->SlotIndex, (UInt32)Packet->Signature.Length);
	}
	return;

error:
	LogMessageFormat(LOG_LEVEL_ERROR, "SKILL_TO_CHARACTER error (desconecta): skill=%u slot=%u length=%u line=%d",
		Packet ? (UInt32)Packet->SkillIndex : 0, Packet ? (UInt32)Packet->SlotIndex : 0, Packet ? (UInt32)Packet->Signature.Length : 0, ErrorLine);
	return SocketDisconnect(Socket, Connection);
}

