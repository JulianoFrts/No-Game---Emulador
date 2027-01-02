#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "BattleMode.h"
#include "Bm3Synergy.h"
#include "WingDescent.h"
#include "CharacterTimers.h"

// Targeted skills of the buff, debuff and heal groups (S2C 703 to the caster, 704 to the nearby players)
#define SKILL_TO_TARGET_TAIL_RESPONSE 26
#define SKILL_TO_TARGET_TAIL_NOTIFICATION 100

// The player cancels a buff on the character, whoever cast it. Debuffs ("overs") cannot be cancelled.
CLIENT_PROCEDURE_BINDING(REMOVE_BUFF) {
	if (!Character) return SocketDisconnect(Socket, Connection);

	Int32 SkillID = Packet->SkillIndex;
	struct _RTBuff* Buff = RTBuffListFind(&Character->BuffList, SkillID);
	Bool Removable = Buff && Buff->SkillGroup != RUNTIME_SKILL_GROUP_DEBUFF;
	Bool IsMode = AuraModeIsAuraSkill(SkillID) || BattleModeLevel(SkillID);
	LogMessageFormat(LOG_LEVEL_ERROR, "REMOVE_BUFF skill=%d active=%d removable=%d", SkillID, Buff ? 1 : 0, Removable ? 1 : 0);

	if (Removable && !IsMode) {
		RTBuffListRemove(&Character->BuffList, SkillID);
		RTCharacterInitializeAttributes(Runtime, Character);
		Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	}

	S2C_DATA_REMOVE_BUFF_RESULT* Response = PacketInit(S2C_DATA_REMOVE_BUFF_RESULT);
	Response->Command = S2C_REMOVE_BUFF_RESULT;
	Response->SkillIndex = (Int16)SkillID;
	Response->Result = Removable ? 0 : 1;
	SocketSend(Socket, Connection, Response);

	if (!Removable) return;
	if (IsMode) return ServerCancelCharacterMode(Server, Client, Character, SkillID, GetMonotonicMilliseconds());

	RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
	if (!World) return;
	S2C_DATA_REMOVE_BUFF* Removed = PacketInit(S2C_DATA_REMOVE_BUFF);
	Removed->Command = S2C_REMOVE_BUFF;
	Removed->Result = 1;
	Removed->CharacterIndex = (UInt32)Character->CharacterIndex;
	Removed->SkillIndex = (UInt32)SkillID;
	BroadcastToWorld(Server, World, kEntityNull, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Removed);
}

CLIENT_PROCEDURE_BINDING(SKILL_TO_TARGET) {
	if (!Character) return SocketDisconnect(Socket, Connection);
	if (!RTCharacterIsAlive(Runtime, Character)) return;
	RTCharacterStopSocialAction(Character);

	/* Descida: Retribuicao (698) chega aqui com o espaco em 1 byte (0x73 = 115, depois 0x02): WingDescent.h */
	if (Packet->SkillIndex == WING_INSTANT_SKILL_DESCENT) {
		Int32 DataLength = (Int32)Packet->Signature.Length - (Int32)sizeof(C2S_DATA_SKILL_TO_TARGET);
		UInt8 SlotByte = DataLength > 0 ? Packet->Data[0] : 0;
		RTSkillSlotRef DescentSlot = RTCharacterGetSkillSlotBySkillID(Runtime, Character, WING_INSTANT_SKILL_DESCENT);
		RTCharacterSkillDataRef DescentSkill = DescentSlot ? RTRuntimeGetCharacterSkillDataByID(Runtime, DescentSlot->ID) : NULL;
		LogMessageFormat(LOG_LEVEL_CONNECTION, "SKILL_TO_TARGET 698: length=%d slot_byte=%u slot=%d data=%02x %02x %02x %02x",
			(Int32)Packet->Signature.Length, (UInt32)SlotByte, DescentSlot ? (Int32)DescentSlot->Index : -1,
			DataLength > 0 ? Packet->Data[0] : 0, DataLength > 1 ? Packet->Data[1] : 0,
			DataLength > 2 ? Packet->Data[2] : 0, DataLength > 3 ? Packet->Data[3] : 0);
		if (!DescentSlot || !DescentSkill || DescentSlot->Index != SlotByte) return;
		return ServerUseWingDescent(Server, Client, Character, DescentSkill, DescentSlot);
	}

	Int32 Prefix = (Int32)sizeof(C2S_DATA_SKILL_TO_TARGET) + (Int32)sizeof(C2S_DATA_SKILL_TO_TARGET_BUFF);
	/* Forma curta (17/11, rastreio no canal 5): as tecnicas da Asa (Ataque 589 / Protecao 590) chegam com 14 bytes, so
	   {u16 tecnica, u16 slot}, sem lista de alvos; antes caiam no "too short" (WARNING, escondido) e nada acontecia.
	   Vira um pedido no proprio personagem. */
	struct { C2S_DATA_SKILL_TO_TARGET_BUFF Buff; C2S_DATA_SKILL_TO_TARGET_BUFF_TARGET Target; } SelfCast;
	Bool ShortForm = Packet->Signature.Length == (Int32)sizeof(C2S_DATA_SKILL_TO_TARGET) + 2;
	if (ShortForm) {
		UInt16 ShortSlot = 0;
		memcpy(&ShortSlot, &Packet->Data[0], sizeof(ShortSlot));
		memset(&SelfCast, 0, sizeof(SelfCast));
		SelfCast.Buff.SlotIndex = ShortSlot;
		SelfCast.Buff.TargetCount = 1;
		SelfCast.Target.Entity = Character->ID;
		SelfCast.Target.EntityIDType = RUNTIME_ENTITY_TYPE_CHARACTER;
	} else if (Packet->Signature.Length < Prefix) {
		LogMessageFormat(LOG_LEVEL_ERROR, "SKILL_TO_TARGET too short: skill=%d length=%d", (Int32)Packet->SkillIndex, (Int32)Packet->Signature.Length);
		return;
	}

	C2S_DATA_SKILL_TO_TARGET_BUFF* Data = ShortForm ? &SelfCast.Buff : (C2S_DATA_SKILL_TO_TARGET_BUFF*)&Packet->Data[0];
	Int32 TargetCount = Data->TargetCount;
	Int32 Needed = Prefix + (Int32)sizeof(C2S_DATA_SKILL_TO_TARGET_BUFF_TARGET) * TargetCount;
	if (!ShortForm && Packet->Signature.Length < Needed) {
		LogMessageFormat(LOG_LEVEL_WARNING, "SKILL_TO_TARGET target list truncated: length=%d targets=%d", (Int32)Packet->Signature.Length, TargetCount);
		return;
	}

	RTSkillSlotRef SkillSlot = RTCharacterGetSkillSlotByIndex(Runtime, Character, Data->SlotIndex);
	if (!SkillSlot || SkillSlot->ID != Packet->SkillIndex) {
		LogMessageFormat(LOG_LEVEL_ERROR, "SKILL_TO_TARGET skill %d is not in slot %d", (Int32)Packet->SkillIndex, Data->SlotIndex);
		return;
	}

	RTCharacterSkillDataRef Skill = RTRuntimeGetCharacterSkillDataByID(Runtime, SkillSlot->ID);
	if (!Skill) return;
	if (Bm3IsExtremeSkill(Skill->SkillID, Skill->SkillGroup) &&
		!Bm3IsExtremeComboAllowed(RTRuntimeGetWorldByCharacter(Runtime, Character))) {
		return;
	}
	if (Skill->SkillGroup == RUNTIME_SKILL_GROUP_WING) {
		LogMessageFormat(LOG_LEVEL_ERROR, "SKILL_TO_TARGET asa: skill=%d targets=%d mp=%d sp=%d", Skill->SkillID, TargetCount,
			(Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT], (Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT]);
	}
	/* Grupo 33 = skills da Asa (Ataque de Asa 589, Protecao de Asa 590): buff no proprio personagem como os do grupo 24 (15/11: eram
	   recusadas aqui e nao davam nada) */
	if (Skill->SkillGroup != RUNTIME_SKILL_GROUP_BUFF &&
		Skill->SkillGroup != RUNTIME_SKILL_GROUP_WING &&
		Skill->SkillGroup != RUNTIME_SKILL_GROUP_DEBUFF &&
		Skill->SkillGroup != RUNTIME_SKILL_GROUP_HEAL) {
		LogMessageFormat(LOG_LEVEL_WARNING, "SKILL_TO_TARGET skill %d has unsupported group %d", Skill->SkillID, Skill->SkillGroup);
		return;
	}

	Timestamp Now = GetMonotonicMilliseconds();
	if (CharacterTimersCooldownMs(Skill->SkillID, SkillSlot->Level) >= 5000 &&
		CharacterTimersIsOnCooldown(Character, Skill->SkillID, Now)) {
		LogMessageFormat(LOG_LEVEL_ERROR, "SKILL_TO_TARGET refused: skill=%d reason=cooldown", Skill->SkillID);
		return;
	}

	Int32 RequiredMP = RTCharacterCalculateRequiredMP(Runtime, Character, Skill->Mp[0], Skill->Mp[1], SkillSlot->Level);
	if (RequiredMP < 0 || Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] < RequiredMP) {
		LogMessageFormat(LOG_LEVEL_ERROR, "SKILL_TO_TARGET refused: skill=%d reason=mp need=%d", Skill->SkillID, RequiredMP);
		return;
	}
	/* Tecnicas da Asa gastam SP (tooltip: "Uso SP 500") */
	Int32 RequiredSP = Skill->SkillGroup == RUNTIME_SKILL_GROUP_WING ? MAX(0, Skill->Sp) : 0;
	if (RequiredSP > 0 && Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] < RequiredSP) {
		LogMessageFormat(LOG_LEVEL_ERROR, "SKILL_TO_TARGET refused: skill=%d reason=sp need=%d", Skill->SkillID, RequiredSP);
		return;
	}
	RTCharacterAddMP(Runtime, Character, -RequiredMP, false);
	if (RequiredSP > 0) RTCharacterAddSP(Runtime, Character, -RequiredSP);
	CharacterTimersStartCooldown(Character, Skill->SkillID, SkillSlot->Level, Now);

	if (TargetCount > UINT8_MAX) TargetCount = UINT8_MAX;
	C2S_DATA_SKILL_TO_TARGET_BUFF_TARGET* Targets = ShortForm ? &SelfCast.Target :
		(C2S_DATA_SKILL_TO_TARGET_BUFF_TARGET*)((UInt8*)Data + sizeof(C2S_DATA_SKILL_TO_TARGET_BUFF));
	Int32 Duration = RTBuffCalculateDuration(Skill, SkillSlot->Level);
	Int32 MaxTargets = Skill->MaxTarget > 0 ? Skill->MaxTarget : 1;

	struct { UInt32 Index; UInt8 Type; UInt32 Result; Bool Refreshed; } Results[UINT8_MAX + 1];
	memset(Results, 0, sizeof(Results));
	Int32 ResultCount = 0;

	for (Int32 Index = 0; Index < TargetCount && ResultCount < MaxTargets; Index += 1) {
		RTEntity Entity = Targets[Index].Entity;
		UInt8 Type = Targets[Index].EntityIDType;
		RTCharacterRef Target = NULL;
		if (Entity.Serial == Character->ID.Serial) {
			Target = Character;
		}
		else if (Type == RUNTIME_ENTITY_TYPE_CHARACTER &&
			Entity.EntityType == RUNTIME_ENTITY_TYPE_CHARACTER &&
			Entity.EntityIndex > 0 && Entity.EntityIndex <= RUNTIME_MEMORY_MAX_ENTITY_COUNT &&
			Runtime->Entities[Entity.EntityIndex - 1].Serial == Entity.Serial &&
			Runtime->EntityToCharacter[Entity.EntityIndex - 1] >= 0 &&
			Runtime->EntityToCharacter[Entity.EntityIndex - 1] < Runtime->CharacterCount) {
			Target = RTRuntimeGetCharacter(Runtime, Entity);
		}
		else if (Type != RUNTIME_ENTITY_TYPE_MOB && Skill->SkillGroup != RUNTIME_SKILL_GROUP_DEBUFF) {
			// Unknown friendly target: the skill is applied to the caster
			LogMessageFormat(LOG_LEVEL_WARNING, "SKILL_TO_TARGET unknown target serial=%u type=%u, using the caster", (UInt32)Entity.Serial, (UInt32)Type);
			Target = Character;
		}

		Results[ResultCount].Index = Target ? (UInt32)Target->CharacterIndex : Entity.Serial;
		Results[ResultCount].Type = Type;
		Results[ResultCount].Result = 1;
		ResultCount += 1;

		if (!Target) {
			if (Type == RUNTIME_ENTITY_TYPE_MOB && Skill->SkillGroup == RUNTIME_SKILL_GROUP_DEBUFF) {
				RTWorldRef MobWorld = RTRuntimeGetWorldByCharacter(Runtime, Character);
				RTMobRef Mob = MobWorld ? RTWorldGetMobByID(Runtime, MobWorld, Entity) : NULL;
				if (Mob && !Mob->IsDead && RTMobDebuffApply(Mob, Skill, SkillSlot->Level, Now)) {
					LogMessageFormat(LOG_LEVEL_INFO, "Debuff applied: skill=%d mob=%u effects=%d", Skill->SkillID, (UInt32)Entity.Serial, Skill->ValueCount);
				}
			}
			continue;
		}

		if (Skill->SkillGroup == RUNTIME_SKILL_GROUP_DEBUFF && RTCharacterIsGMGod(Target)) {
			Results[ResultCount - 1].Result = RUNTIME_SKILL_RESULT_MISS;
			continue;
		}

		if (Skill->SkillGroup == RUNTIME_SKILL_GROUP_HEAL) {
			const Int64 HPBefore = Target->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
			for (Int32 Value = 0; Value < Skill->ValueCount; Value += 1) {
				Int32 Code = RTCanonicalForceCode(Skill->Values[Value].ForceID);
				if (Code != 1 && Code != 60) continue;
				Int64 Amount = ((Int64)Skill->Values[Value].Value[0] * SkillSlot->Level + Skill->Values[Value].Value[1]) / 10;
				if (Amount > 0) RTCharacterAddHP(Runtime, Target, (Int32)MIN(Amount, (Int64)INT32_MAX), false);
			}
			/* So a vida que faltava: curar quem esta cheio nao conta (Pontuacao de Cura da Missao de Guerra, NationWarRoster.c) */
			const Int64 Healed = Target->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] - HPBefore;
			if (Healed > 0 && Target->Nation == Character->Nation) Character->WarCounters.Healed += Healed;
			continue;
		}

		// Casting again while the buff is active only renews its duration (the list replaces the entry)
		Results[ResultCount - 1].Refreshed = RTBuffListHas(&Target->BuffList, Skill->SkillID);
		if (RTBuffListAdd(&Target->BuffList, Skill, SkillSlot->Level, Now)) {
			RTBuffListFind(&Target->BuffList, Skill->SkillID)->CasterIndex = (UInt32)Character->CharacterIndex;
			RTCharacterInitializeAttributes(Runtime, Target);
			Target->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
		}
	}

	// The client adds an icon for every 704: the previous one is removed first so the buff is replaced, not stacked
	RTWorldRef RefreshWorld = RTRuntimeGetWorldByCharacter(Runtime, Character);
	for (Int32 Index = 0; Index < ResultCount && RefreshWorld; Index += 1) {
		if (!Results[Index].Refreshed) continue;
		S2C_DATA_REMOVE_BUFF* Removed = PacketInit(S2C_DATA_REMOVE_BUFF);
		Removed->Command = S2C_REMOVE_BUFF;
		Removed->Result = 1;
		Removed->CharacterIndex = Results[Index].Index;
		Removed->SkillIndex = (UInt32)Skill->SkillID;
		BroadcastVisibleToWorld(Server, RefreshWorld, kEntityNull, Character, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Removed);
	}

	S2C_DATA_SKILL_TO_TARGET_BUFF* Response = PacketInit(S2C_DATA_SKILL_TO_TARGET_BUFF);
	Response->Command = S2C_SKILL_TO_TARGET_BUFF;
	Response->SkillIndex = Skill->SkillID;
	Response->SkillLevel = SkillSlot->Level;
	Response->BuffType = 0;
	Response->TargetCount = (Int8)ResultCount;
	Response->CurrentHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
	Response->CurrentMP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
	Response->CurrentSP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT];
	for (Int32 Index = 0; Index < ResultCount; Index += 1) {
		S2C_DATA_SKILL_TO_TARGET_BUFF_TARGET* Item = PacketAppendStruct(S2C_DATA_SKILL_TO_TARGET_BUFF_TARGET);
		Item->TargetIndex = Results[Index].Index;
		Item->TargetType = Results[Index].Type;
		Item->Result = Results[Index].Result;
		Item->Duration = (UInt64)Duration;
	}
	PacketAppendMemory(SKILL_TO_TARGET_TAIL_RESPONSE);
	SocketSend(Socket, Connection, Response);

	RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
	if (!World) return;

	S2C_DATA_NFY_SKILL_TO_TARGET_BUFF* Notification = PacketInit(S2C_DATA_NFY_SKILL_TO_TARGET_BUFF);
	Notification->Command = S2C_NFY_SKILL_TO_TARGET_BUFF;
	Notification->CharacterIndex = (UInt32)Character->CharacterIndex;
	Notification->SkillIndex = Skill->SkillID;
	Notification->SkillLevel = SkillSlot->Level;
	Notification->Unknown1 = (Skill->SkillGroup == RUNTIME_SKILL_GROUP_DEBUFF) ? 1 : 0;
	Notification->TargetCount = (Int8)ResultCount;
	for (Int32 Index = 0; Index < ResultCount; Index += 1) {
		S2C_DATA_SKILL_TO_TARGET_BUFF_TARGET* Item = PacketAppendStruct(S2C_DATA_SKILL_TO_TARGET_BUFF_TARGET);
		Item->TargetIndex = Results[Index].Index;
		Item->TargetType = Results[Index].Type;
		Item->Result = Results[Index].Result;
		Item->Duration = (UInt64)Duration;
	}
	PacketAppendMemory(SKILL_TO_TARGET_TAIL_NOTIFICATION);

	LogMessageFormat(
		LOG_LEVEL_INFO,
		"SKILL_TO_TARGET skill=%d level=%d group=%d targets=%d duration=%d effects=%d",
		Skill->SkillID, (Int32)SkillSlot->Level, Skill->SkillGroup, ResultCount, Duration, Skill->ValueCount
	);

	// The caster receives it too: the 704 notification is what shows the buff effect on the targets (the caster included)
	BroadcastVisibleToWorld(Server, World, kEntityNull, Character, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Notification);
}
