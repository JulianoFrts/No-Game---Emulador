#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "WingDamage.h"
#include "BlendedCombat.h"
#include "PartyExp.h"
#include "TestBot.h"
#include "Combat.h"
#include "EventPass.h"
#include "NationWar.h"
#include <RuntimeLib/PremiumBonus.h>
#include <RuntimeLib/MandaratLegacy.h>

CLIENT_PROCEDURE_BINDING(ATTACK_TO_MOB) {
	CString RejectReason = "no character";
	if (!Character) goto error;
	RejectReason = "target is not a mob";
	Bool IsTower = Packet->EntityIDType == WAR_TOWER_ENTITY_TYPE; /* Torre Arcana da Missao de Guerra (NationWarTower.c) */
	if (Packet->EntityIDType == RUNTIME_ENTITY_TYPE_CHARACTER) return; /* sem combate entre personagens ainda: ignora, nao derruba */
	if (Packet->EntityIDType != RUNTIME_ENTITY_TYPE_MOB && !IsTower) goto error;
	RTCharacterStopSocialAction(Character); // attacking ends a dance/sit

	// TODO: Check if attack cooldown is ok (auto miss target)

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
	RejectReason = "character has no world";
	if (!World) goto error;
	RTMobRef Mob = IsTower ? NULL : RTWorldGetMobByID(Runtime, World, Packet->Entity);
    if (RTMandaratLegacyIsDungeon(World->DungeonID)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "MANDARAT ATTACK_TO_MOB request: dungeon=%d account=%d char=%d target=%u entity_type=%u found=%d alive=%d species=%d miss=%d player=(%d,%d) mob=(%d,%d)",
            World->DungeonID, Client->Account.AccountID, Client->CharacterDatabaseID,
            (UInt32)Packet->Entity.Serial, (UInt32)Packet->EntityIDType, Mob != NULL,
            Mob ? RTMobIsAlive(Mob) : 0, Mob ? Mob->Spawn.MobSpeciesID : 0, Packet->MissMob,
            Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y,
            Mob ? Mob->Movement.PositionCurrent.X : -1, Mob ? Mob->Movement.PositionCurrent.Y : -1);
    }
	RTMovementUpdateDeadReckoning(Runtime,&Character->Movement);

	struct _RTBattleResult Result = { 0 };
	Result.AttackType=RUNTIME_ATTACK_TYPE_MISS;
	UInt64 TowerHP = 0;
	if (IsTower) {
		TowerHP = NationWarTowerHP(Packet->Entity.Serial);
		if (!Packet->MissMob) NationWarTowerHit(Server, Client, Character, Packet->Entity.Serial, NULL, 0, 1, &Result, &TowerHP);
		Result.IsDead = false; /* a morte do alvo abaixo e so de monstro */
	}
	/* The target can die/despawn between selecting it and the attack arriving. */
	if (Mob && RTMobIsAlive(Mob)) {
		if (Client) {
            Client->MercenaryTargetEntity = Mob->ID;
            Client->MercenaryTargetTimestamp = GetMonotonicMilliseconds();
        }
	}
	if (Mob && RTMobIsAlive(Mob) && RTCharacterIsAlive(Runtime, Character) && !Packet->MissMob &&
        !RTDungeonChaosEntranceBlocksAttack(World->DungeonID, Mob->ID.EntityIndex, Character->Movement.PositionCurrent.X) &&
        !RTWorldMobIsImmune(Runtime, World, Mob) &&
        !RTMobIsWarAlly(Mob, Character->Nation) &&
        RTIsMobWithinAttackReach(1, Character->Movement.PositionCurrent.X,
            Character->Movement.PositionCurrent.Y, Mob)) {
	struct _RTBattleAttributes Attacker = RTBattlePveAttacker(&Character->Attributes);
	RTBattleApplyMobKind(&Attacker, Mob->Data->MobKind);
	struct _RTBattleAttributes Defender = Mob->Attributes;
	struct _RTBlendedActivation Blended;
	if (BlendedCombatActivate(Runtime, World, Character, RUNTIME_BLENDED_TARGET_MOB, &Blended))
		RTBlendedActivationApply(&Blended, Attacker.Values, Defender.Values);
	RTCalculateNormalAttackResult(
		Runtime,
		RUNTIME_BATTLE_SKILL_TYPE_SWORD,
		Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level,
		&Attacker,
		Mob->Data->Level + Mob->BoostLevel,
		&Defender,
		&Result
	);
	Int32 WingPercent = RTBuffListWingDamage(&Character->BuffList, false, NULL);
	if (WingPercent > 0 && Result.AttackType != RUNTIME_ATTACK_TYPE_MISS && Result.AppliedDamage > 0) {
		Int32 WingBonus = WingDamageBonus(Character, Result.AppliedDamage, WingPercent);
		Result.AppliedDamage += WingBonus;
		Result.TotalDamage += WingBonus;
		WingDamageConsume(Server, Runtime, World, Character);
	}

	Int32 MobHPBefore = (Int32)Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
	Result.AppliedDamage = TestBotMobDamage(Character->TestBotGM, MobHPBefore, Result.AppliedDamage);
	Result.AppliedDamage = CombatDamageActuallyApplied(Result.AppliedDamage, MobHPBefore);
	Result.IsDead = CombatMobKilledByAppliedDamage(MobHPBefore, Result.AppliedDamage);
	RTMobApplyDamage(Runtime, World, Mob, Character->ID, Result.AppliedDamage);
	if (Server->OnFieldBossRaidMobDamage) {
		Server->OnFieldBossRaidMobDamage(Server, Client, Character, World, Mob, Result.AppliedDamage, MobHPBefore > 0);
	}
	if (Mob->Data && Mob->Data->Property == 3) {
		Result.Exp = 0;
		Result.BaseExp = 0;
	}
	if ((World->DungeonID == 245 && Mob->Data && Mob->Data->Property == 3) || Mob->Spawn.MissionGate > 0) {
		LogMessageFormat(LOG_LEVEL_CONNECTION,
			"Dungeon object damage: dungeon=%d world=%d mob=%d species=%d property=%d hp=%d/%d damage=%d remaining=%d",
			World->DungeonID, World->WorldIndex, Mob->ID.EntityIndex, Mob->Spawn.MobSpeciesID, Mob->Data->Property,
			MobHPBefore, (Int32)Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX], Result.AppliedDamage,
			(Int32)Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
	}

		ServerDistributeMonsterExp(Server, Client, Character, Result.Exp, Result.BaseExp, Mob->Data->Level + Mob->BoostLevel, true);

		if (Result.AttackType != RUNTIME_ATTACK_TYPE_MISS && Character->Info.Style.BattleRank >= 2 && !Character->BattleModeTimestamp) {
			Int32 SpGain = (Result.AttackType == RUNTIME_ATTACK_TYPE_CRITICAL) ? 60 : 35;
			RTCharacterAddSP(Runtime, Character, SpGain);
		}
	} else if (Mob && (Mob->Spawn.MissionGate > 0 ||
		(World && (World->Type == RUNTIME_WORLD_TYPE_DUNGEON || World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON)))) {
		static Timestamp LastMobRefusedLogAt = 0;
		Bool IsGate = Mob->Spawn.MissionGate > 0;
		Timestamp Now = GetMonotonicMilliseconds();
		if (IsGate || Now >= LastMobRefusedLogAt + 1000) {
			if (!IsGate) LastMobRefusedLogAt = Now;
			Bool Immune = RTWorldMobIsImmune(Runtime, World, Mob);
			Bool Chaos = RTDungeonChaosEntranceBlocksAttack(World->DungeonID, Mob->ID.EntityIndex, Character->Movement.PositionCurrent.X);
			Bool Reach = RTIsMobWithinAttackReach(1, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Mob);
			LogMessageFormat(LOG_LEVEL_CONNECTION,
				IsGate
					? "Dungeon gate attack missed: dungeon=%d mob=%d species=%d alive=%d miss=%d immune=%d chaos=%d reach=%d character=(%d,%d) mob=(%d,%d)"
					: "Dungeon mob attack missed: dungeon=%d mob=%d species=%d alive=%d miss=%d immune=%d chaos=%d reach=%d character=(%d,%d) mob=(%d,%d)",
				World->DungeonID, Mob->ID.EntityIndex, Mob->Spawn.MobSpeciesID, RTMobIsAlive(Mob), Packet->MissMob,
				Immune, Chaos, Reach,
				Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y,
				Mob->Movement.PositionCurrent.X, Mob->Movement.PositionCurrent.Y);
		}
	}

	S2C_DATA_ATTACK_TO_MOB* Response = PacketInit(S2C_DATA_ATTACK_TO_MOB);
	Response->Command = S2C_ATTACK_TO_MOB;
	Response->Entity = Packet->Entity;
	Response->EntityIDType = Packet->EntityIDType;
	Response->AttackType = Result.AttackType;
	Response->MobAppliedDamage = Result.AppliedDamage;
	Response->MobTotalDamage = Result.AppliedDamage;
	Response->MobAdditionalDamage = 0;
	Response->AccumulatedExp = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
	Response->AccumulatedOxp = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp;
	Response->AP = Character->Info.Ability.Point;
	Response->AXP = Character->Info.Ability.Exp;
	Response->CharacterHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
	Response->CharacterMP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
	Response->CharacterSP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT];
	Response->MobHP = Mob ? (UInt64)Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] : TowerHP;
	SocketSend(Socket, Connection, Response);

	// TODO: This should be calculated globally inside the mob logic when it dies by a bfx effect and no active attack!
	if (Result.IsDead) {
		if (RTCharacterIncrementQuestMobCounter(Runtime, Character, Mob->Spawn.MobSpeciesID)) {
			S2C_DATA_NFY_QUEST_MOB_KILL* Notification = PacketInit(S2C_DATA_NFY_QUEST_MOB_KILL);
			Notification->Command = S2C_NFY_QUEST_MOB_KILL;
			Notification->MobSpeciesID = (UInt16)Mob->Spawn.MobSpeciesID;
			Notification->SkillIndex = 0;
			SocketSend(Socket, Connection, Notification);
		}

		if (World && (World->Type == RUNTIME_WORLD_TYPE_DUNGEON || World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON)) {
			UInt16 PQIndex = 0;
			Bool JustCompleted = false;
			if (RTWorldIncrementPartyQuestMobCounter(Runtime, World, Mob->Spawn.MobSpeciesID, &PQIndex, &JustCompleted)) {
				S2C_DATA_NFY_PARTY_QUEST_MOB_KILL* Notification = PacketInit(S2C_DATA_NFY_PARTY_QUEST_MOB_KILL);
				Notification->Command = S2C_NFY_PARTY_QUEST_MOB_KILL;
				Notification->QuestIndex = PQIndex;
				Notification->SpeciesIndex = (UInt16)Mob->Spawn.MobSpeciesID;
				BroadcastToWorld(Server, World, kEntityNull, -1, -1, Notification);
			}
		}

		Mob->DropOwner = Character->ID;
		EventPassCountKill(Server, Client, World, Mob);
	}

	S2C_DATA_NFY_ATTACK_TO_MOB* Notification = PacketInit(S2C_DATA_NFY_ATTACK_TO_MOB);
	Notification->Command = S2C_NFY_ATTACK_TO_MOB;
	Notification->CharacterIndex = Client->CharacterIndex,
	Notification->Mob = Response->Entity;
	Notification->MobIDType = Response->EntityIDType;
	Notification->AttackType = Response->AttackType;
	Notification->MobHP = Response->MobHP;
	Notification->CharacterHP = Response->CharacterHP;

	return BroadcastVisibleToWorld(
		Server,
		World,
		kEntityNull,
		Character,
		Character->Movement.PositionCurrent.X,
		Character->Movement.PositionCurrent.Y,
		Notification
	);
	
error:
	{
		Char Hex[64 * 3 + 1] = { 0 };
		UInt32 Length = Packet->Signature.Length <= 64 ? (UInt32)Packet->Signature.Length : 64;
		for (UInt32 Index = 0; Index < Length; Index++) snprintf(Hex + Index * 3, 4, "%02x ", ((UInt8*)Packet)[Index]);
		LogMessageFormat(LOG_LEVEL_ERROR, "ATTACK_TO_MOB refused (%s): world=%d bytes: %s", RejectReason,
			Character ? (Int32)Character->Info.Position.WorldID : -1, Hex);
	}
	return SocketDisconnect(Socket, Connection);
}
