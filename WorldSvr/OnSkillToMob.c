#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "WingDamage.h"
#include "BlendedCombat.h"
#include "PartyExp.h"
#include <RuntimeLib/PremiumBonus.h>
#include "MobSpawn.h"
#include "Bm3Synergy.h"
#include "ComboMode.h"
#include "TestBot.h"
#include "CharacterTimers.h"
#include "EventPass.h"
#include "NationWar.h"
#include <RuntimeLib/MandaratLegacy.h>

// Records why the request is refused before the connection is closed
#define SKILL_TO_MOB_REJECT(__REASON__) { RejectReason = __REASON__; goto error; }
#define SKILL_TO_MOB_MISS(__REASON__) { MissReason = __REASON__; goto miss; }

static Void LogPacketBytes(C2S_DATA_SKILL_TO_MOB* Packet) {
	Int32 Length = MIN(Packet->Signature.Length, 96);
	Char Bytes[3 * 96 + 1] = { 0 };
	for (Int32 Index = 0; Index < Length; Index += 1) {
		sprintf(Bytes + Index * 3, "%02X ", ((UInt8*)Packet)[Index]);
	}

	LogMessageFormat(LOG_LEVEL_WARNING, "SKILL_TO_MOB bytes (length=%d): %s", Packet->Signature.Length, Bytes);
}

static Void WriteSkillToMobCharacterState(S2C_DATA_SKILL_TO_MOB* Response, RTCharacterRef Character) {
	Response->CharacterHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
	Response->CharacterMP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
	Response->CharacterSP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT];
	Response->CharacterMaxHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];
	Response->AccumulatedExp = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
	Response->AccumulatedOxp = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp;
	Response->ReceivedMxp = Character->MythInfo.Exp;
	Response->ReceivedSkillExp = 0;
	// The EP42 receiver updates the soul ability panel even when the technique misses.
	Response->AP = Character->Info.Ability.Point;
	Response->AXP = Character->Info.Ability.Exp;
}

CLIENT_PROCEDURE_BINDING(SKILL_TO_MOB) {
	CString RejectReason = NULL;
	CString MissReason = NULL;
	C2S_DATA_SKILL_TO_MOB_TARGET* Targets = NULL;
    RTWorldRef DebugWorld = NULL;

	if (!Character) SKILL_TO_MOB_REJECT("no character");
	RTCharacterStopSocialAction(Character); // casting ends a dance/sit

	// TODO: Move logic to Runtime!

	if (Packet->Signature.Length < sizeof(*Packet)) return SocketDisconnect(Socket,Connection);
	Targets = Ep42SkillToMobTargets(Packet, Client->ClientVersion);
	if (!Targets || Packet->TargetCount<1) SKILL_TO_MOB_REJECT("invalid target list");
    DebugWorld = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (DebugWorld && RTMandaratLegacyIsDungeon(DebugWorld->DungeonID)) {
        RTMobRef DebugMob = Targets[0].EntityIDType == RUNTIME_ENTITY_TYPE_MOB
            ? RTWorldGetMobByID(Runtime, DebugWorld, Targets[0].Entity) : NULL;
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "MANDARAT SKILL_TO_MOB request: dungeon=%d account=%d char=%d skill=%d target=%u entity_type=%u targets=%u found=%d alive=%d species=%d client=(%d,%d) server=(%d,%d) mob=(%d,%d)",
            DebugWorld->DungeonID, Client->Account.AccountID, Client->CharacterDatabaseID, Packet->SkillIndex,
            (UInt32)Targets[0].Entity.Serial, (UInt32)Targets[0].EntityIDType, Packet->TargetCount,
            DebugMob != NULL, DebugMob ? RTMobIsAlive(DebugMob) : 0, DebugMob ? DebugMob->Spawn.MobSpeciesID : 0,
            Packet->PositionCharacter.X, Packet->PositionCharacter.Y,
            Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y,
            DebugMob ? DebugMob->Movement.PositionCurrent.X : -1, DebugMob ? DebugMob->Movement.PositionCurrent.Y : -1);
    }
	if (!RTCharacterIsAlive(Runtime, Character)) SKILL_TO_MOB_MISS("character dead");

	if (Packet->SlotIndex >= RUNTIME_CHARACTER_MAX_SKILL_SLOT_COUNT) SKILL_TO_MOB_MISS("slot out of range");

	// TODO: Packet could eventually contains SkillIndex but no slotindex
	RTSkillSlotRef SkillSlot = RTCharacterGetSkillSlotByIndex(Runtime, Character, Packet->SlotIndex);
	if (!SkillSlot || SkillSlot->ID!=Packet->SkillIndex) SKILL_TO_MOB_MISS("skill not in that slot");

	RTCharacterSkillDataRef Skill = RTRuntimeGetCharacterSkillDataByID(Runtime, SkillSlot->ID);
	if (!Skill) SKILL_TO_MOB_MISS("skill data missing");

	Bool UseMoveStep = false;
    Bool HasDashTarget = false;
	Bool UseStun = false;
	Bool UseHitCount = false;
	Bool UseDebuff = false;

	// TODO: Add skill cast time and cooldown checks

	// TODO: Calculate timing of combo skill

	if (Packet->TargetCount > 1 && !Skill->Multi) SKILL_TO_MOB_MISS("several targets on a single-target skill");

	Int32 RequiredMP = RTCharacterCalculateRequiredMP(
		Runtime,
		Character,
		Skill->Mp[0],
		Skill->Mp[1],
		SkillSlot->Level
	);

	if (Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] < RequiredMP) {
		SKILL_TO_MOB_MISS("not enough MP");
	}
	if (RequiredMP<0) SKILL_TO_MOB_MISS("negative MP cost");
	/* Posicao do servidor presa (atualizacao de movimento recusada, ex.: moto): ressincroniza se o caminho estiver livre em vez
	   de dar "Miss" em todo golpe ao lado do mob (22/11, B4F: servidor (160,143), cliente (193,106)) */
	if (!RTCharacterPrepareCombatPosition(Runtime, Character, Packet->PositionCharacter.X, Packet->PositionCharacter.Y) &&
		!RTCharacterResyncPosition(Runtime, Character, Packet->PositionCharacter.X, Packet->PositionCharacter.Y)) {
        S2C_DATA_MOVEMENT_END* Correction = PacketInit(S2C_DATA_MOVEMENT_END);
        Correction->Command = S2C_MOVEMENT_END;
        Correction->CharacterIndex = Client->CharacterIndex;
        Correction->Position.X = Character->Movement.PositionCurrent.X;
        Correction->Position.Y = Character->Movement.PositionCurrent.Y;
        SocketSend(Socket, Connection, Correction);
        SKILL_TO_MOB_MISS("client position rejected");
    }

    RTWorldRef CastWorld = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (Bm3IsExtremeSkill(Skill->SkillID, Skill->SkillGroup) && !Bm3IsExtremeComboAllowed(CastWorld)) {
        SKILL_TO_MOB_MISS("extreme combo only in dungeons");
    }
    if (Bm3SkillRole(Skill->SkillID) == BM3_SKILL_FATAL &&
        Character->Bm3Combo.QueuedCount == 0 &&
        !Bm3IsExtremeComboAllowed(CastWorld)) {
        SKILL_TO_MOB_MISS("bm3 fatal requires 4 hits outside dungeons");
    }

    // Keeps DiffMP (saved) and sends the MP update (S2C 287 type 4, as the official server does)
    RTCharacterAddMP(Runtime, Character, -RequiredMP, false);
    CharacterTimersStartCooldown(Character, Skill->SkillID, SkillSlot->Level, GetMonotonicMilliseconds());

	// TODO: Apply dash by skill if needed

	/* BM3 (Bm3Synergy.h): os golpes A/B formam o combo; o Fatal aplica as sinergias acumuladas (em voce e no alvo) antes do dano */
	Timestamp Bm3Now = GetMonotonicMilliseconds();
	struct _Bm3Release Bm3Release;
	Int32 Bm3Role = Bm3SynergyOnSkill(Runtime, Character, Packet->SkillIndex, Bm3Now, &Bm3Release);
	ComboModeHit(Character, Bm3Now); /* golpe durante a Tecnica Combo renova o prazo (ComboMode.h) */
	if (Bm3Role == BM3_SKILL_FATAL) LogMessageFormat(LOG_LEVEL_ERROR, "BM3 fatal: character=%d skill=%u synergies=%d first=%d stacks=%d",
		Character->CharacterIndex, (UInt32)Packet->SkillIndex, Bm3Release.Count, Bm3Release.Count ? Bm3Release.SynergyID[0] : 0,
		Bm3Release.Count ? Bm3Release.Stacks[0] : 0);

	Int32 SkillPositionX = Packet->PositionTarget.X;
	Int32 SkillPositionY = Packet->PositionTarget.Y;

	// The targets are collected here and the response packet is built only after the loop: killing a mob broadcasts
	// other packets (despawn, drops) through the shared packet builder and would split the response in the middle.
	S2C_DATA_SKILL_TO_MOB_TARGET TargetResults[UINT8_MAX + 1];
	memset(TargetResults, 0, sizeof(TargetResults));

	Int32 TargetCount = 0;
	Int32 ReceivedSkillExp = 0;
    Bool WingExpChanged = false;

	// Sent after the response: PacketInit starts a new packet and later PacketAppendStruct
	// calls would go to it instead of the response
	Int32 QuestMobKillCount = 0;
	Int32 QuestMobKills[UINT8_MAX + 1];
	struct {
		UInt16 QuestIndex;
		UInt16 SpeciesIndex;
	} PartyQuestMobKills[UINT8_MAX + 1];
	Int32 PartyQuestMobKillCount = 0;

	RTWorldRef World = DebugWorld ? DebugWorld : RTRuntimeGetWorldByCharacter(Runtime, Character);
    Int32 CastX = Character->Movement.PositionCurrent.X;
    Int32 CastY = Character->Movement.PositionCurrent.Y;
    /* Igual ao tooltip (22/11): "Campo de acao mreach ~ reach" e "Area range" do skill.enc (Abalo Sismico 55: 1 ~ 5, area 5).
       Vale o maximo do campo de acao, mais 1 casa pela diferenca de arredondamento cliente/servidor; o minimo nao e cobrado
       (so geraria "Miss"). Antes a area era range - 1 e os mobs da borda davam "Miss". */
    Int32 Area = Skill->Multi ? MAX(0, Skill->Range) + RUNTIME_SKILL_REACH_TOLERANCE : 0;
    Int32 Reach = (Skill->Reach > 0 ? Skill->Reach : MAX(1, Skill->Range)) + RUNTIME_SKILL_REACH_TOLERANCE;
    RTMobRef Primary = World && Targets[0].EntityIDType == RUNTIME_ENTITY_TYPE_MOB
        ? RTWorldGetMobByID(Runtime, World, Targets[0].Entity) : NULL;
    if (Primary && RTMobIsAlive(Primary)) {
        if (Client) {
            Client->MercenaryTargetEntity = Primary->ID;
            Client->MercenaryTargetTimestamp = GetMonotonicMilliseconds();
        }
    }
    Bool PrimaryInRange = Primary && RTMobIsAlive(Primary) &&
        RTIsMobWithinAttackReach(Reach, CastX, CastY, Primary);
    Int32 PrimaryX = PrimaryInRange ? Primary->Movement.PositionCurrent.X : 0;
    Int32 PrimaryY = PrimaryInRange ? Primary->Movement.PositionCurrent.Y : 0;

	/* Dano de Asa (WingDamage.h): vale para todos os alvos da skill e gasta uma ativacao por uso */
	Int32 WingPercent = RTBuffListWingDamage(&Character->BuffList, false, NULL);
	Bool WingHit = false;
	/* Runa Suprema: uma rolagem por uso da skill, vale para todos os alvos (BlendedCombat.h) */
	struct _RTBlendedActivation Blended;
	Bool BlendedHit = Packet->TargetCount > 0 && BlendedCombatActivate(Runtime, World, Character, RUNTIME_BLENDED_TARGET_MOB, &Blended) > 0;

	// TODO: Add evaluation for each target
	for (Int32 Index = 0; Index < Packet->TargetCount; Index++) {
		C2S_DATA_SKILL_TO_MOB_TARGET* Target = &Targets[Index];
		S2C_DATA_SKILL_TO_MOB_TARGET* TargetResponse = &TargetResults[Index];
		TargetResponse->Entity = Target->Entity;
		TargetResponse->EntityIDType = Target->EntityIDType;
		TargetCount += 1;

		/* Torre Arcana da Missao de Guerra (NationWarTower.c): nao e monstro */
		if (Target->EntityIDType == WAR_TOWER_ENTITY_TYPE) {
			struct _RTBattleResult TowerResult;
			UInt64 TowerHP = 0;
			if (NationWarTowerHit(Server, Client, Character, Target->Entity.Serial, Skill, SkillSlot->Level,
				Index > 0 ? Reach + Area : Reach, &TowerResult, &TowerHP)) {
				TargetResponse->MobAppliedDamage = TowerResult.AppliedDamage;
				TargetResponse->MobTotalDamage = TowerResult.AppliedDamage;
				TargetResponse->Unknown3 = 1;
				if (Skill->MoveMethod > 0) HasDashTarget = true;
			}
			TargetResponse->AttackType = TowerResult.AttackType;
			TargetResponse->MobHP = TowerHP;
			continue;
		}

		RTMobRef Mob = World ? RTWorldGetMobByID(Runtime, World, Target->Entity) : NULL;
		if (!Mob || !RTMobIsAlive(Mob) || Target->EntityIDType != RUNTIME_ENTITY_TYPE_MOB) {
			LogMessageFormat(
				LOG_LEVEL_WARNING,
				"SKILL_TO_MOB target %s: serial=%u entity_type=%u world=%d mobs=%d",
				Mob ? "dead" : "not found",
				(UInt32)Target->Entity.Serial,
				(UInt32)Target->EntityIDType,
				World ? World->WorldIndex : -1,
				World ? World->MobTable.Count : 0
			);
			LogPacketBytes(Packet);
			TargetResponse->AttackType = RUNTIME_ATTACK_TYPE_MISS;
			continue;
		}
        Bool InRange = RTIsMobWithinAttackReach(Reach, CastX, CastY, Mob);
        if (Index > 0 && Area > 0 && PrimaryInRange && Skill->Reach > 0) {
            InRange = RTIsMobWithinAttackReach(Area, PrimaryX, PrimaryY, Mob);
        }
        Bool IsImmune = RTWorldMobIsImmune(Runtime, World, Mob) || RTMobIsWarAlly(Mob, Character->Nation);
        Bool IsChaosBlocked = RTDungeonChaosEntranceBlocksAttack(World->DungeonID, Mob->ID.EntityIndex, CastX);
        if (InRange && (IsImmune || IsChaosBlocked)) {
            if (World && (World->Type == RUNTIME_WORLD_TYPE_DUNGEON || World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON ||
                          World->Type == 5 /* mapa de Missao de Guerra (Tierra Gloriosa) */)) {
                static Timestamp LastSkillRefusedLogAt = 0;
                Timestamp Now = GetMonotonicMilliseconds();
                if (Now >= LastSkillRefusedLogAt + 1000) {
                    LastSkillRefusedLogAt = Now;
                    RTMobRef Guard = IsImmune ? RTWorldMobImmuneGuard(Runtime, World, Mob) : NULL;
                    LogMessageFormat(LOG_LEVEL_CONNECTION,
                        "SKILL_TO_MOB refused: dungeon=%d skill=%d mob=%d species=%d immune=%d chaos=%d caster=(%d,%d) target=(%d,%d) guard=%d guard_species=%d guard_pos=(%d,%d) guard_hp=%d",
                        World->DungeonID, Packet->SkillIndex, Mob->ID.EntityIndex, Mob->Spawn.MobSpeciesID,
                        IsImmune, IsChaosBlocked, CastX, CastY,
                        Mob->Movement.PositionCurrent.X, Mob->Movement.PositionCurrent.Y,
                        Guard ? (Int32)Guard->ID.EntityIndex : -1, Guard ? Guard->Spawn.MobSpeciesID : 0,
                        Guard ? Guard->Movement.PositionCurrent.X : 0, Guard ? Guard->Movement.PositionCurrent.Y : 0,
                        Guard ? (Int32)Guard->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] : 0);
                }
            }
            TargetResponse->AttackType = RUNTIME_ATTACK_TYPE_MISS;
            TargetResponse->MobHP = Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
            continue;
        }
        if (!InRange) {
            TargetResponse->AttackType = RUNTIME_ATTACK_TYPE_MISS;
            TargetResponse->MobHP = Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
            LogMessageFormat(Mob->Spawn.MissionGate > 0 ? LOG_LEVEL_CONNECTION : LOG_LEVEL_INFO,
                "SKILL_TO_MOB out of range: skill=%d mob=%d reach=%d area=%d caster=(%d,%d) target=(%d,%d)",
                Packet->SkillIndex, Mob->ID.EntityIndex, Reach, Area, CastX, CastY,
                Mob->Movement.PositionCurrent.X, Mob->Movement.PositionCurrent.Y);
            continue;
        }
		if (Skill->MoveMethod > 0 && Mob->IsSpawned &&
            RTCalculateDistance(Packet->PositionTarget.X, Packet->PositionTarget.Y,
                Mob->Movement.PositionCurrent.X, Mob->Movement.PositionCurrent.Y) <= 2) HasDashTarget = true;
        if (Bm3Release.Count > 0) Bm3SynergyApplyToMob(&Bm3Release, Mob, Bm3Now);
		struct _RTBattleResult Result = { 0 };
		Int32 MobHPBefore = (Int32)Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
		Result.CannotMiss = (Bm3Role == BM3_SKILL_FATAL); /* Fatais do BM3 nao erram nem sao bloqueados */
		struct _RTBattleAttributes Attacker = RTBattlePveAttacker(&Character->Attributes);
		RTBattleApplyMobKind(&Attacker, Mob->Data->MobKind);
		struct _RTBattleAttributes Defender = Mob->Attributes;
		if (BlendedHit) RTBlendedActivationApply(&Blended, Attacker.Values, Defender.Values);
		RTCalculateSkillAttackResult(
			Runtime,
			SkillSlot->Level,
			Skill,
			Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level,
			&Attacker,
			Mob->Data->Level + Mob->BoostLevel,
			&Defender,
			&Result
		);

		if (WingPercent > 0 && Result.AttackType != RUNTIME_ATTACK_TYPE_MISS && Result.AppliedDamage > 0) {
			Int32 WingBonus = WingDamageBonus(Character, Result.AppliedDamage, WingPercent);
			Result.AppliedDamage += WingBonus;
			Result.TotalDamage += WingBonus;
			WingHit = true;
		}
		Result.AppliedDamage = TestBotMobDamage(Character->TestBotGM, MobHPBefore, Result.AppliedDamage);
		Result.AppliedDamage = CombatDamageActuallyApplied(Result.AppliedDamage, MobHPBefore);
		Result.IsDead = CombatMobKilledByAppliedDamage(MobHPBefore, Result.AppliedDamage);
		RTMobApplyDamage(Runtime, World, Mob, Character->ID, Result.AppliedDamage);
		if (Server->OnFieldBossRaidMobDamage) {
			Server->OnFieldBossRaidMobDamage(Server, Client, Character, World, Mob, Result.AppliedDamage, MobHPBefore > 0);
		}
		/* Efeito de controle da skill (skill.enc bfx_value): atordoar, derrubar, empurrar ou imobilizar o mob vivo; o tipo e a
		   duracao vao no registro do alvo (RTMobApplySkillBfx). Golpes que erraram ou bloqueados nao aplicam. */
		if (Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] > 0 && Result.AttackType != RUNTIME_ATTACK_TYPE_MISS &&
			Result.AttackType != RUNTIME_ATTACK_TYPE_BLOCK && Skill->BfxForceID > 0) {
			struct _RTBfxResult Bfx;
			if (RTMobApplySkillBfx(Runtime, World, Mob, Skill, SkillSlot->Level, Character->Movement.PositionCurrent.X,
				Character->Movement.PositionCurrent.Y, RandomRange(&World->Seed, 0, 99), Bm3Now, &Bfx)) {
				TargetResponse->BfxType = (UInt32)Bfx.Type;
				TargetResponse->BfxDuration = (UInt32)Bfx.Duration;
				if (Bfx.Type == RUNTIME_BFX_TYPE_KNOCK_BACK) {
					TargetResponse->PositionSet.X = Bfx.PositionX;
					TargetResponse->PositionSet.Y = Bfx.PositionY;
				}
				LogMessageFormat(LOG_LEVEL_INFO, "SKILL_TO_MOB bfx: skill=%d effect=%d type=%d duration=%d mob=%u", Packet->SkillIndex,
					Skill->BfxForceID, Bfx.Type, Bfx.Duration, (UInt32)Mob->ID.Serial);
			}
		}
		if (Mob->Data && Mob->Data->Property == 3) {
			Result.Exp = 0;
			Result.BaseExp = 0;
			Int32 BaseSkillExp = (Result.AttackType == RUNTIME_ATTACK_TYPE_NORMAL) ? Skill->SkillExp1 : Skill->SkillExp2;
			Result.SkillExp = BaseSkillExp * Runtime->Config.SkillExpMultiplier;
			if (Runtime->Config.EventSkillExpPercent > 0)
				Result.SkillExp = (Int32)((Int64)Result.SkillExp * (100 + Runtime->Config.EventSkillExpPercent) / 100);
		}
		if ((World->DungeonID == 245 && Mob->Data && Mob->Data->Property == 3) || Mob->Spawn.MissionGate > 0) {
			LogMessageFormat(LOG_LEVEL_CONNECTION,
				"Dungeon object damage: dungeon=%d world=%d mob=%d species=%d property=%d hp=%d/%d damage=%d remaining=%d skill=%d",
				World->DungeonID, World->WorldIndex, Mob->ID.EntityIndex, Mob->Spawn.MobSpeciesID, Mob->Data->Property,
				MobHPBefore, (Int32)Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX], Result.AppliedDamage,
				(Int32)Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT], Packet->SkillIndex);
		}
        Timestamp PremiumNow=GetTimestamp();
        Bool PremiumActive = Character->PremiumExpiredAt > PremiumNow;
        UInt32 TotalSkillExpPercent = (PremiumActive ? Character->PremiumSkillExpPercent : 0) + Character->NationRewardPercent +
                                      RTCharacterGetBlessingBeadBonus(Character, BLESSING_BEAD_EFFECT_SKILL_EXP, PremiumNow) +
                                      RTCharacterSoulAbilityPercent(Runtime, Character, RUNTIME_SOUL_ABILITY_FORCE_SKILL_EXP);

        if (Result.IsDead && Client->PartyID && World && World->DungeonID > 0) {
            LogMessageFormat(LOG_LEVEL_CONNECTION,
                "PARTY_EXP kill: attacker=%d species=%d mob_level=%d property=%d mob_exp=%d hp=%d/%d damage=%d exp=%d base=%lld sacrifice=%s",
                Client->CharacterDatabaseID, Mob->Spawn.MobSpeciesID, Mob->Data->Level + Mob->BoostLevel, Mob->Data->Property,
                (Int32)Mob->Attributes.Values[RUNTIME_ATTRIBUTE_EXP], MobHPBefore, (Int32)Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX],
                Result.AppliedDamage, Result.Exp, (long long)Result.BaseExp,
                PartyOathReceiverState(Server, Client, PARTY_OATH_SACRIFICE));
        }
        ServerDistributeMonsterExp(Server, Client, Character, Result.Exp, Result.BaseExp, Mob->Data->Level + Mob->BoostLevel, true);
        Result.SkillExp=(Int32)PremiumBonusApply((UInt64)MAX(0,Result.SkillExp),TotalSkillExpPercent,
            PremiumNow,PremiumNow,INT32_MAX);

		if (Result.AppliedDamage > 0 && Result.AttackType != RUNTIME_ATTACK_TYPE_MISS &&
            RTCharacterAddCombatWingExp(Runtime, Character, Result.SkillExpHundredths, PremiumNow)) {
            WingExpChanged = true;
        }
        ReceivedSkillExp += RTCharacterAddSkillExp(Runtime, Character, Result.SkillExp);

		TargetResponse->AttackType = Result.AttackType;
		TargetResponse->MobAppliedDamage = Result.AppliedDamage;
		TargetResponse->MobTotalDamage = Result.AppliedDamage;
		TargetResponse->MobAdditionalDamage = 0;
		TargetResponse->MobHP = Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
		TargetResponse->Unknown3 = 1;

		// TODO: This should be calculated globally inside the mob logic when it dies by a bfx effect and no active attack!
		if (Result.IsDead) {
			if (RTCharacterIncrementQuestMobCounter(Runtime, Character, Mob->Spawn.MobSpeciesID)) {
				QuestMobKills[QuestMobKillCount] = Mob->Spawn.MobSpeciesID;
				QuestMobKillCount += 1;
			}

			if (World && (World->Type == RUNTIME_WORLD_TYPE_DUNGEON || World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON)) {
				UInt16 PQIndex = 0;
				Bool JustCompleted = false;
				if (RTWorldIncrementPartyQuestMobCounter(Runtime, World, Mob->Spawn.MobSpeciesID, &PQIndex, &JustCompleted)) {
					PartyQuestMobKills[PartyQuestMobKillCount].QuestIndex = PQIndex;
					PartyQuestMobKills[PartyQuestMobKillCount].SpeciesIndex = (UInt16)Mob->Spawn.MobSpeciesID;
					PartyQuestMobKillCount += 1;
				}
			}

			Mob->DropOwner = Character->ID;
			EventPassCountKill(Server, Client, World, Mob);
		}

	}
	if (WingHit) WingDamageConsume(Server, Runtime, World, Character);

	/* Skill de investida (movemethod > 0, ex.: Carga): o cliente leva o personagem ate o alvo; sem isto o servidor ficava na posicao
	   antiga e recusava todos os golpes seguintes ("Erro", Combo cancelado) - RTCharacterApplyCombatDash */
	if (HasDashTarget) {
		Bool Dashed = RTCharacterApplyCombatDash(Runtime, Character, Packet->PositionTarget.X, Packet->PositionTarget.Y,
            Packet->PositionSet.X, Packet->PositionSet.Y, Skill->Reach);
		LogMessageFormat(LOG_LEVEL_CONNECTION, "SKILL_TO_MOB dash: skill=%d move_method=%d reach=%d target=(%d,%d) landing=(%d,%d) accepted=%d server=(%d,%d)", Packet->SkillIndex,
            Skill->MoveMethod, Skill->Reach, Packet->PositionTarget.X, Packet->PositionTarget.Y,
            Packet->PositionSet.X, Packet->PositionSet.Y, Dashed,
			(Int32)Character->Movement.PositionCurrent.X, (Int32)Character->Movement.PositionCurrent.Y);
	}

	Bool HasCriticalHit = false;
	Bool HasNormalHit = false;
	for (Int32 Index = 0; Index < TargetCount; Index++) {
		if (TargetResults[Index].AttackType == RUNTIME_ATTACK_TYPE_CRITICAL) {
			HasCriticalHit = true;
		} else if (TargetResults[Index].AttackType != RUNTIME_ATTACK_TYPE_MISS) {
			HasNormalHit = true;
		}
	}
	if ((HasCriticalHit || HasNormalHit) && Character->Info.Style.BattleRank >= 2 && !Character->BattleModeTimestamp) {
		Int32 SpGain = HasCriticalHit ? 6 : 5;
		RTCharacterAddSP(Runtime, Character, SpGain);
	}

	S2C_DATA_SKILL_TO_MOB* Response = PacketInit(S2C_DATA_SKILL_TO_MOB);
	Response->Command = S2C_SKILL_TO_MOB;
	Response->SkillIndex = Packet->SkillIndex;
	WriteSkillToMobCharacterState(Response, Character);
	Response->Unknown4 = -1;
	/* BM3: o cliente so mostra a mensagem azul e aplica a sinergia quando o 174 do Fatal traz os ids (Combat.h) */
	Int32 Bm3Ids[BM3_MAX_QUEUED];
	Bm3ReleaseList(&Bm3Release, Bm3Ids);
	Response->Bm3Synergy[0] = Bm3Ids[0];
	Response->Bm3Synergy[1] = Bm3Ids[1];
	Response->Bm3SynergyThird = Bm3Ids[2];
	for (Int32 Index = 0; Index < TargetCount; Index++) {
		S2C_DATA_SKILL_TO_MOB_TARGET* TargetResponse = PacketAppendStruct(S2C_DATA_SKILL_TO_MOB_TARGET);
		memcpy(TargetResponse, &TargetResults[Index], sizeof(S2C_DATA_SKILL_TO_MOB_TARGET));
	}
	Response->ReceivedSkillExp = ReceivedSkillExp;
	Response->TargetCount = TargetCount;
	ServerSendProfiledNotification(Server, Client, Response);
    if (WingExpChanged && Client->ClientVersion == 681) {
        S2C_DATA_NFY_FORCE_WING_EXP* Wing = PacketInit(S2C_DATA_NFY_FORCE_WING_EXP);
        Wing->Command = S2C_NFY_FORCE_WING_EXP;
        Wing->ForceWingExp = Character->ForceWingInfo.Info.Grade >= 1
            ? (UInt64)MAX(0, Character->ForceWingInfo.Info.Exp)
            : Character->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Exp;
        SocketSend(Socket, Connection, Wing);
    }

	for (Int32 Index = 0; Index < QuestMobKillCount; Index += 1) {
		S2C_DATA_NFY_QUEST_MOB_KILL* Notification = PacketInit(S2C_DATA_NFY_QUEST_MOB_KILL);
		Notification->Command = S2C_NFY_QUEST_MOB_KILL;
		Notification->MobSpeciesID = (UInt16)QuestMobKills[Index];
		Notification->SkillIndex = (Int32)Packet->SkillIndex;
		SocketSend(Socket, Connection, Notification);
	}

	for (Int32 Index = 0; Index < PartyQuestMobKillCount; Index += 1) {
		S2C_DATA_NFY_PARTY_QUEST_MOB_KILL* Notification = PacketInit(S2C_DATA_NFY_PARTY_QUEST_MOB_KILL);
		Notification->Command = S2C_NFY_PARTY_QUEST_MOB_KILL;
		Notification->QuestIndex = PartyQuestMobKills[Index].QuestIndex;
		Notification->SpeciesIndex = PartyQuestMobKills[Index].SpeciesIndex;
		BroadcastToWorld(Server, World, kEntityNull, -1, -1, Notification);
	}

	if (ReceivedSkillExp > 0) {
		RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);

		RTRuntimeBroadcastEvent(
			Runtime,
			RUNTIME_EVENT_CHARACTER_UPDATE_SKILL_STATUS,
			World,
			kEntityNull,
			Client->CharacterEntity,
			Character->Movement.PositionCurrent.X,
			Character->Movement.PositionCurrent.Y
		);
	}

	S2C_DATA_NFY_SKILL_TO_MOB* Notification = PacketInit(S2C_DATA_NFY_SKILL_TO_MOB);
	Notification->Command = S2C_NFY_SKILL_TO_MOB;
	Notification->SkillIndex = Response->SkillIndex;
	Notification->TargetCount = Response->TargetCount;
	Notification->CharacterIndex = Client->CharacterIndex;
	// Info.Position only follows the database sync, the real position is in Movement
	Notification->PositionSet.X = Character->Movement.PositionCurrent.X;
	Notification->PositionSet.Y = Character->Movement.PositionCurrent.Y;
	Notification->CharacterHP = Response->CharacterHP;

	for (Int32 Index = 0; Index < Response->TargetCount; Index++) {
		S2C_DATA_SKILL_TO_MOB_TARGET* TargetResponse = &Response->Data[Index];
		S2C_DATA_NFY_SKILL_TO_MOB_TARGET* TargetNotification = PacketAppendStruct(S2C_DATA_NFY_SKILL_TO_MOB_TARGET);
		TargetNotification->Entity = TargetResponse->Entity;
		TargetNotification->EntityIDType = TargetResponse->EntityIDType;
		TargetNotification->AttackType = TargetResponse->AttackType;
		TargetNotification->MobHP = TargetResponse->MobHP;
		TargetNotification->Unknown3 = 1;
	}

	return BroadcastVisibleToWorld(
		Server,
		World,
		kEntityNull,
		Character,
		Character->Movement.PositionCurrent.X,
		Character->Movement.PositionCurrent.Y,
		Notification
	);
	
miss:
	{
		LogMessageFormat(LOG_LEVEL_ERROR, "SKILL_TO_MOB miss (%s): skill=%d client=(%d,%d) server=(%d,%d) moving=%d dead_reckoning=%d", MissReason ? MissReason : "unknown", Packet->SkillIndex, Packet->PositionCharacter.X, Packet->PositionCharacter.Y, (Int32)Character->Movement.PositionCurrent.X, (Int32)Character->Movement.PositionCurrent.Y, (Int32)Character->Movement.IsMoving, (Int32)Character->Movement.IsDeadReckoning);
		/* A well-formed cast must get a response even when the walk, mana or
		 * target changed in transit; otherwise the client's auto loop waits. */
		S2C_DATA_SKILL_TO_MOB* Failed=PacketInit(S2C_DATA_SKILL_TO_MOB);
		Failed->Command=S2C_SKILL_TO_MOB;Failed->SkillIndex=Packet->SkillIndex;
		WriteSkillToMobCharacterState(Failed, Character);
		Failed->Unknown4=-1;Failed->TargetCount=Packet->TargetCount;
		for(Int32 i=0;i<Packet->TargetCount;i++){
			S2C_DATA_SKILL_TO_MOB_TARGET* T=PacketAppendStruct(S2C_DATA_SKILL_TO_MOB_TARGET);
			T->Entity=Targets[i].Entity;T->EntityIDType=Targets[i].EntityIDType;T->AttackType=RUNTIME_ATTACK_TYPE_MISS;
			RTWorldRef W=RTRuntimeGetWorldByCharacter(Runtime,Character);
			RTMobRef M=W && Targets[i].EntityIDType==RUNTIME_ENTITY_TYPE_MOB ? RTWorldGetMobByID(Runtime,W,Targets[i].Entity) : NULL;
			if(M) T->MobHP=M->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
			else if(Targets[i].EntityIDType==WAR_TOWER_ENTITY_TYPE) T->MobHP=NationWarTowerHP(Targets[i].Entity.Serial);
		}
		return ServerSendProfiledNotification(Server,Client,Failed);
	}
error:
	{
		LogMessageFormat(
			LOG_LEVEL_ERROR,
			"SKILL_TO_MOB refused (%s): length=%d skill=%d slot=%d targets=%d client=(%d,%d) target=(%d,%d)",
			RejectReason,
			Packet->Signature.Length,
			Packet->SkillIndex,
			Packet->SlotIndex,
			Packet->TargetCount,
			Packet->PositionCharacter.X,
			Packet->PositionCharacter.Y,
			Packet->PositionTarget.X,
			Packet->PositionTarget.Y
		);

		if (Character) {
			LogMessageFormat(
				LOG_LEVEL_ERROR,
				"SKILL_TO_MOB server movement: begin=(%d,%d) current=(%d,%d) end=(%d,%d) moving=%d dead_reckoning=%d",
				(Int32)Character->Movement.PositionBegin.X,
				(Int32)Character->Movement.PositionBegin.Y,
				(Int32)Character->Movement.PositionCurrent.X,
				(Int32)Character->Movement.PositionCurrent.Y,
				(Int32)Character->Movement.PositionEnd.X,
				(Int32)Character->Movement.PositionEnd.Y,
				(Int32)Character->Movement.IsMoving,
				(Int32)Character->Movement.IsDeadReckoning
			);
		}

		LogPacketBytes(Packet);
	}

	return SocketDisconnect(Socket, Connection);
}
