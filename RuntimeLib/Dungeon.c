#include "Runtime.h"
#include "Dungeon.h"
#include "World.h"
#include "Mob.h"
#include "EventLog.h"
#include "DungeonPlanDump.h"
#include <stdarg.h>

/* All seven arenas share the same entrance wall and the same approach from the east. The EP42 client gate (world52.xml and the
   other six) covers x=110..111, so x=112 is the first cell outside: it is where the client stops to hit the gate. */
static const Int32 ChaosEntranceOutsideX = 112;

Int32 RTDungeonChaosArenaChestSpecies(Int32 DungeonID) {
    if (DungeonID >= 4111 && DungeonID <= 4116) return 4384 + (DungeonID - 4111);
    return DungeonID == 4348 ? 4390 : 0;
}

Bool RTDungeonIsChaosEntranceGate(Int32 DungeonID, Int32 MobIndex) {
    return MobIndex == 0 && RTDungeonChaosArenaChestSpecies(DungeonID) != 0;
}

Bool RTDungeonChaosEntranceBlocksExit(Int32 DungeonID, Int32 FromX, Int32 ToX) {
    return FromX < ChaosEntranceOutsideX && ToX >= ChaosEntranceOutsideX &&
        RTDungeonIsChaosEntranceGate(DungeonID, 0);
}

Bool RTDungeonChaosEntranceBlocksAttack(Int32 DungeonID, Int32 MobIndex, Int32 AttackerX) {
    return AttackerX < ChaosEntranceOutsideX && RTDungeonIsChaosEntranceGate(DungeonID, MobIndex);
}

Int32 RTDungeonInstanceIndex(RTRuntimeRef Runtime, RTWorldRef World) {
    if (!Runtime || !World) return -1;
    if (World < Runtime->Dungeons || World >= Runtime->Dungeons + RUNTIME_MEMORY_MAX_WORLD_COUNT) return -1;
    return (Int32)(World - Runtime->Dungeons);
}

Void RTDungeonEmitEvent(RTRuntimeRef Runtime, RTWorldRef World, CString Type, CString Format, ...) {
    if (!RTEventLogEnabled() || !World || !World->TelemetryEnabled) return;
    if (World->Type != RUNTIME_WORLD_TYPE_DUNGEON && World->Type != RUNTIME_WORLD_TYPE_QUEST_DUNGEON) return;

    Int32 Instance = RTDungeonInstanceIndex(Runtime, World);
    Char Fields[2048] = "";
    if (Format) {
        va_list Arguments;
        va_start(Arguments, Format);
        vsnprintf(Fields, sizeof(Fields), Format, Arguments);
        va_end(Arguments);
    }
    RTEventLogWrite(Type, World->DungeonID, Instance, Fields);
}

Bool RTLocomotivaPilotEnabled(Void) {
    const char* Enabled = getenv("CABAL_LOCOMOTIVA_PILOT");
    return Enabled && strcmp(Enabled, "1") == 0;
}

// The 4104 pilot is opt-in while its completion and reentry are under test.
static Bool RTDungeonUsesPilotRuntime(RTWorldRef World) {
    return World->DungeonID == 4103 ||
           (World->DungeonID == 4104 && RTLocomotivaPilotEnabled());
}

static Void RTDungeonClearActions(RTWorldRef World) {
    free(World->DungeonActions);
    World->DungeonActions = NULL;
    World->DungeonActionCount = 0;
}

static Bool RTDungeonScheduleAction(RTWorldRef World, Int32 ActionIndex, Timestamp DueAt) {
    for (Int32 Index = 0; Index < World->DungeonActionCount; Index++) {
        if (World->DungeonActions[Index].ActionIndex == ActionIndex) return true;
    }
    if (World->DungeonActionCount >= RUNTIME_MEMORY_DUNGEON_TRIGGER_ACTION_DATA_COUNT) return false;
    if (!World->DungeonActions) {
        World->DungeonActions = calloc(
            RUNTIME_MEMORY_DUNGEON_TRIGGER_ACTION_DATA_COUNT, sizeof(*World->DungeonActions));
        if (!World->DungeonActions) return false;
    }

    // Equal timestamps preserve the order of the action rows in ServerData.
    Int32 Index = World->DungeonActionCount;
    while (Index > 0 && World->DungeonActions[Index - 1].DueAt > DueAt) {
        World->DungeonActions[Index] = World->DungeonActions[Index - 1];
        Index--;
    }
    World->DungeonActions[Index] = (struct _RTDungeonPendingAction){ DueAt, ActionIndex };
    World->DungeonActionCount++;
    return true;
}

static Void RTDungeonAddSpawnCapacity(Int32* AvailableSpawns, RTMobRef Mob) {
    if (*AvailableSpawns >= INT32_MAX || Mob->IsInfiniteSpawn) {
        *AvailableSpawns = INT32_MAX;
        return;
    }

    Int32 RespawnCount = MAX(0, Mob->RemainingSpawnCount);
    if (RespawnCount >= INT32_MAX - *AvailableSpawns - 1) {
        *AvailableSpawns = INT32_MAX;
        return;
    }
    *AvailableSpawns += RespawnCount + 1;
}

static Bool RTDungeonHasMobEventSpawnPath(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    Int32 SpeciesID
) {
    if (!World || World->MobTable.Count <= 0) return false;

    Bool* Reachable = calloc((size_t)World->MobTable.Count, sizeof(*Reachable));
    if (!Reachable) return false;

    for (Int32 MobIndex = 0; MobIndex < World->MobTable.Count; MobIndex++) {
        Reachable[MobIndex] = World->MobTable.Mobs[MobIndex].Spawn.SpawnDefault != 0;
    }

    Bool Changed;
    do {
        Changed = false;
        for (Int32 MobIndex = 0; MobIndex < World->MobTable.Count; MobIndex++) {
            if (!Reachable[MobIndex]) continue;
            RTMobRef Source = &World->MobTable.Mobs[MobIndex];
            for (Int32 EventIndex = 0; EventIndex < RUNTIME_MOB_MAX_EVENT_COUNT; EventIndex++) {
                Int32 Type = Source->Spawn.EventProperty[EventIndex];
                if (Type != RUNTIME_MOB_EVENT_SPAWN && Type != RUNTIME_MOB_EVENT_REVIVE) continue;

                RTMobRef Target = RTWorldGetMob(Runtime, World,
                    (UInt32)Source->Spawn.EventMobs[EventIndex]);
                if (!Target) continue;
                if (Target->Spawn.MobSpeciesID == SpeciesID) {
                    free(Reachable);
                    return true;
                }

                Int32 TargetIndex = (Int32)(Target - World->MobTable.Mobs);
                if (!Reachable[TargetIndex]) {
                    Reachable[TargetIndex] = true;
                    Changed = true;
                }
            }
        }
    } while (Changed);

    free(Reachable);
    return false;
}

static Void RTDungeonEnsureObjectiveSpawnsAreReachable(
    RTRuntimeRef Runtime,
    RTDungeonDataRef DungeonData,
    RTWorldRef World
) {
    // Legacy quest dungeons can have objective mobs marked SpawnDefault=0 but
    // carry no trigger/action table capable of activating them. Preserve those
    // flags whenever a scripted path exists; otherwise the objective is
    // impossible to complete even though its mob definitions are present.
    if (DungeonData->TriggerCount || DungeonData->TriggerActionCount || DungeonData->StartKillMobCount) return;

    for (Int32 ObjectiveIndex = 0; ObjectiveIndex < World->MissionMobCount; ObjectiveIndex++) {
        struct _RTQuestUnitMobData* Objective = &World->MissionMobs[ObjectiveIndex];
        if (World->DungeonID == 245) {
            LogMessageFormat(LOG_LEVEL_CONNECTION,
                "Dungeon objective mapping: dungeon=%d world=%d objective=%d species=%d required=%d",
                World->DungeonID, World->WorldIndex, ObjectiveIndex, Objective->MobID, Objective->MaxCount);
        }
        if (Objective->MaxCount <= 0) continue;

        Int32 AvailableSpawns = 0;
        Int32 ActiveSpawnCount = 0;
        Int32 ActivatedSpawnCount = 0;
        RTMobRef FallbackMob = NULL;

        for (Int32 MobIndex = 0; MobIndex < World->MobTable.Count; MobIndex++) {
            RTMobRef Mob = &World->MobTable.Mobs[MobIndex];
            if (Mob->Spawn.MobSpeciesID != Objective->MobID) continue;
            if (!Mob->Spawn.SpawnDefault) continue;

            ActiveSpawnCount++;
            if (!FallbackMob) FallbackMob = Mob;
            RTDungeonAddSpawnCapacity(&AvailableSpawns, Mob);
        }

        if (AvailableSpawns >= Objective->MaxCount) continue;

        if (RTDungeonHasMobEventSpawnPath(Runtime, World, Objective->MobID)) {
            LogMessageFormat(LOG_LEVEL_CONNECTION,
                "Dungeon objective spawn deferred: dungeon=%d world=%d pattern=%d species=%d required=%d reason=mob_event_path",
                DungeonData->DungeonID, World->WorldIndex,
                World->MobTable.Count ? World->MobTable.Mobs[0].Spawn.PatternPartID : 0,
                Objective->MobID, Objective->MaxCount);
            continue;
        }

        // Prefer distinct existing spawn definitions for multi-kill objectives.
        // Only add repeat spawns after every available objective definition that
        // can satisfy the required number of distinct initial spawns is enabled.
        for (Int32 MobIndex = 0;
             MobIndex < World->MobTable.Count && ActiveSpawnCount < Objective->MaxCount;
             MobIndex++) {
            RTMobRef Mob = &World->MobTable.Mobs[MobIndex];
            if (Mob->Spawn.MobSpeciesID != Objective->MobID || Mob->Spawn.SpawnDefault) continue;

            Mob->Spawn.SpawnDefault = 1;
            ActiveSpawnCount++;
            ActivatedSpawnCount++;
            if (!FallbackMob) FallbackMob = Mob;
            RTDungeonAddSpawnCapacity(&AvailableSpawns, Mob);
        }

        if (!FallbackMob) {
            LogMessageFormat(LOG_LEVEL_WARNING,
                "Dungeon objective spawn unavailable: dungeon=%d world=%d objective=%d species=%d required=%d reason=no_spawn_definition",
                World->DungeonID, World->WorldIndex, ObjectiveIndex, Objective->MobID, Objective->MaxCount);
            continue;
        }

        if (AvailableSpawns < Objective->MaxCount && !FallbackMob->IsInfiniteSpawn) {
            Int32 AdditionalRespawns = Objective->MaxCount - AvailableSpawns;
            Int32 RemainingSpawnCount = MAX(0, FallbackMob->RemainingSpawnCount);
            if (RemainingSpawnCount >= INT32_MAX - AdditionalRespawns) {
                FallbackMob->RemainingSpawnCount = INT32_MAX;
            } else {
                FallbackMob->RemainingSpawnCount = RemainingSpawnCount + AdditionalRespawns;
            }
            AvailableSpawns = Objective->MaxCount;
        }
        LogMessageFormat(LOG_LEVEL_WARNING,
            "Dungeon objective spawn fallback: dungeon=%d world=%d pattern=%d species=%d mob=%d required=%d available=%d activated=%d reason=no_trigger_actions",
            DungeonData->DungeonID, World->WorldIndex, FallbackMob->Spawn.PatternPartID,
            Objective->MobID, FallbackMob->ID.EntityIndex, Objective->MaxCount, AvailableSpawns, ActivatedSpawnCount);
    }
}

static Void RTDungeonCancelMobSpawnActions(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob) {
    if (!Runtime || !World || !Mob || !World->DungeonActions || World->DungeonActionCount <= 0) return;
    RTDungeonDataRef Data = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    if (!Data || !Data->TriggerActionData) return;

    Int32 EntityIndex = (Int32)Mob->ID.EntityIndex;
    Int32 Kept = 0;
    for (Int32 Index = 0; Index < World->DungeonActionCount; Index++) {
        Int32 ActionIndex = World->DungeonActions[Index].ActionIndex;
        Bool MatchesMobSpawn = false;
        if (ActionIndex >= 0 && ActionIndex < Data->TriggerActionCount) {
            struct _RTDungeonTriggerActionData* Action = &Data->TriggerActionData[ActionIndex];
            MatchesMobSpawn = Action->TargetID == EntityIndex &&
                (Action->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN ||
                 Action->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_REVIVE);
        }
        if (!MatchesMobSpawn) {
            World->DungeonActions[Kept++] = World->DungeonActions[Index];
        }
    }
    World->DungeonActionCount = Kept;
}

/* DELETE (action 4) removes the mob for good without its kill trigger: 4096 group 51 deletes the Ispita timers
   (123, 124, 142-144...) to end the alternation; firing their TrgIdxKill restarted groups 37/42 and spawned both
   Ispitas at once. */
static Void RTDungeonDeleteMob(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob) {
    Mob->IsPermanentDeath = true;
    Mob->EventSpawnTimestamp = 0;
    RTDungeonCancelMobSpawnActions(Runtime, World, Mob);
    if (!Mob->IsSpawned || Mob->IsDead) return;
    Mob->SuppressKillTrigger = true;
    RTWorldDespawnMob(Runtime, World, Mob);
    Mob->SuppressKillTrigger = false;
}

Void RTDungeonFinishChaosArenaWaves(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Boss) {
    Int32 ChestSpecies = RTDungeonChaosArenaChestSpecies(World->DungeonID);
    World->WaveFinished = true;
    for (Int32 Index = 0; Index < World->MobTable.Count; Index++) {
        RTMobRef Mob = &World->MobTable.Mobs[Index];
        if (Mob == Boss || Mob->Spawn.MissionGate || Mob->Spawn.MobSpeciesID == ChestSpecies) continue;
        Mob->DropOwner = kEntityNull;
        Mob->EventSpawnTimestamp = 0;
        Mob->EventDespawnTimestamp = 0;
        memset(Mob->Spawn.EventProperty, 0, sizeof(Mob->Spawn.EventProperty));
        RTDungeonDeleteMob(Runtime, World, Mob);
    }
    // The boss's kill trigger queues the reward chest after this cleanup.
    RTDungeonClearActions(World);
}

static Void RTDungeonRunTimedAction(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTDungeonTriggerActionDataRef Action
) {
    RTDungeonEmitEvent(Runtime, World, "action_run", "\"group\":%d,\"target\":%d,\"action\":%d",
        Action->ActionGroupID, Action->TargetID, Action->ActionType);
    if (Action->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_EVENT_CALL) {
        RTDungeonTriggerEvent(Runtime, World, Action->TargetID);
        return;
    }
    RTMobRef Mob = RTWorldGetMob(Runtime, World, Action->TargetID);
    if (!Mob) return;

    switch (Action->ActionType) {
    case RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN:
    case RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_REVIVE:
        if (Mob->Data && !Mob->IsSpawned) {
            Mob->IsPermanentDeath = false;
            Mob->IsKilled = false;
            RTWorldSpawnMob(Runtime, World, Mob);
        }
        break;
    case RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_KILL:
    case RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_KILL_BY_LINK_MOB:
        /* Official KILL: the mob dies and respawns by its own spawn data (SpawnDefault/SpwnInterval); gates stay down. */
        if (RTMobIsAlive(Mob)) RTWorldDespawnMob(Runtime, World, Mob);
        break;
    case RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_DELETE:
        RTDungeonDeleteMob(Runtime, World, Mob);
        break;
    case RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SOFT_DELETE:
        Mob->IsPermanentDeath = true;
        break;
    }
}

Void RTDungeonFail(RTRuntimeRef Runtime, RTWorldRef World) {
    if (!World->Active || World->Closed) return;
    RTDungeonTimerStop(Runtime, World);
    World->Closed = true;
    RTDungeonClearActions(World);
}

Void RTDungeonUpdate(RTRuntimeRef Runtime, RTWorldRef World, Timestamp Now) {
    if (!World->Active || World->Closed || World->DungeonPaused) return;
    if (World->DungeonDeadline && Now >= World->DungeonDeadline) {
        RTDungeonFail(Runtime, World);
        return;
    }

    RTMandaratLegacyUpdate(Runtime, World);

    RTDungeonDataRef Data = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    assert(Data);
    Int32 WaveMobIndex = RTDungeonWaveNextSpawn(Runtime, World, Data, Now);
    RTMobRef WaveMob = WaveMobIndex >= 0 ? RTWorldGetMob(Runtime, World, WaveMobIndex) : NULL;
    if (WaveMob && WaveMob->Data && !WaveMob->IsSpawned) {
        RTDungeonEmitEvent(Runtime, World, "wave_spawn", "\"mob\":%d,\"wave\":%d", WaveMobIndex, World->WaveNext);
        WaveMob->IsPermanentDeath = false;
        WaveMob->IsKilled = false;
        RTWorldSpawnMob(Runtime, World, WaveMob);
    }
    if (!World->DungeonActionCount) return;
    Int32 Budget = World->DungeonActionCount;
    while (Budget-- > 0 && World->DungeonActionCount && World->DungeonActions[0].DueAt <= Now) {
        Int32 ActionIndex = World->DungeonActions[0].ActionIndex;
        World->DungeonActionCount--;
        memmove(World->DungeonActions, World->DungeonActions + 1,
                World->DungeonActionCount * sizeof(*World->DungeonActions));
        RTDungeonRunTimedAction(Runtime, World, &Data->TriggerActionData[ActionIndex]);
    }
}

Int32 RTDungeonPause(RTRuntimeRef Runtime, RTWorldRef World, Timestamp Now) {
    (void)Runtime;
    if (!World || !World->Active || World->Closed || World->DungeonPaused || !World->DungeonStartedAt ||
        World->CharacterCount != 1 || (World->DungeonDeadline && Now >= World->DungeonDeadline)) return RUNTIME_DUNGEON_PAUSE_FAILED;
    if (World->DungeonResumedAt && Now < World->DungeonResumedAt + RUNTIME_DUNGEON_PAUSE_COOLDOWN_MS) return RUNTIME_DUNGEON_PAUSE_COOLDOWN;
    World->DungeonPaused = true;
    World->DungeonPausedAt = Now;
    return RUNTIME_DUNGEON_PAUSE_OK;
}

static Void RTDungeonShift(Timestamp* Value, Timestamp Delta) {
    if (*Value && *Value != UINT64_MAX) *Value = *Value > UINT64_MAX - 1 - Delta ? UINT64_MAX - 1 : *Value + Delta;
}

Bool RTDungeonResume(RTRuntimeRef Runtime, RTWorldRef World, Timestamp Now) {
    (void)Runtime;
    if (!World || !World->DungeonPaused) return false;
    Timestamp Delta = Now > World->DungeonPausedAt ? Now - World->DungeonPausedAt : 0;
    World->DungeonPaused = false;
    World->DungeonPausedAt = 0;
    World->DungeonResumedAt = Now;
    if (!Delta) return true;
    RTDungeonShift(&World->DungeonDeadline, Delta);
    RTDungeonShift(&World->DungeonStartedAt, Delta);
    RTDungeonShift(&World->WaveStartedAt, Delta);
    for (Int32 Index = 0; Index < World->DungeonActionCount; Index++) RTDungeonShift(&World->DungeonActions[Index].DueAt, Delta);
    for (Int32 Index = 0; Index < World->ItemCount; Index++) RTDungeonShift(&World->Items[Index].Timestamp, Delta);
    for (Int32 Index = 0; Index < World->MobTable.Count; Index++) {
        RTMobRef Mob = &World->MobTable.Mobs[Index];
        RTDungeonShift(&Mob->SpawnTimestamp, Delta);
        RTDungeonShift(&Mob->DespawnTimestamp, Delta);
        RTDungeonShift(&Mob->EscapeTimestamp, Delta);
        RTDungeonShift(&Mob->PhaseTimeout, Delta);
        RTDungeonShift(&Mob->NextTimestamp, Delta);
        RTDungeonShift(&Mob->EventSpawnTimestamp, Delta);
        RTDungeonShift(&Mob->EventDespawnTimestamp, Delta);
        RTDungeonShift(&Mob->ControlUntil, Delta);
        for (Int32 Effect = 0; Effect < 4; Effect++) RTDungeonShift(&Mob->ControlEffectUntil[Effect], Delta);
        RTDungeonShift(&Mob->NextPhaseTimestamp, Delta);
        if (Mob->Movement.TickCount) Mob->Movement.TickCount += (UInt32)Delta;
    }
    /* Captura oficial 20261121-201804: a pausa congela tambem os resfriamentos (e buffs/Aura/BM) de quem esta dentro */
    for (Int32 Index = 0; Runtime && Index < World->CharacterCount; Index++) {
        RTEntity Entity = World->Characters[Index];
        if (Entity.EntityType != RUNTIME_ENTITY_TYPE_CHARACTER || Entity.EntityIndex == 0) continue;
        RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Entity);
        if (!Character) continue;
        for (Int32 Buff = 0; Buff < Character->BuffList.Count; Buff++) RTDungeonShift(&Character->BuffList.Buffs[Buff].ExpireTimestamp, Delta);
        RTSkillCooldownShift(&Character->SkillCooldowns, Delta);
        RTDungeonShift(&Character->BattleModeTimestamp, Delta);
        RTDungeonShift(&Character->MercenaryActive.FamiliarityLastAt, Delta);
        RTDungeonShift(&Character->MercenaryActive.SummonReadyAt, Delta);
        for (UInt32 Slot = 0; Slot < Character->MercenaryActive.Count && Slot < RUNTIME_MERCENARY_MAX_ACTIVE; Slot++) {
            struct _RTMercenaryActiveSlot* Merc = &Character->MercenaryActive.Slots[Slot];
            RTDungeonShift(&Merc->SummonedAt, Delta);
            RTDungeonShift(&Merc->ExpiresAt, Delta);
            RTDungeonShift(&Merc->NextAttackAt, Delta);
            RTDungeonShift(&Merc->NextThinkAt, Delta);
            if (Merc->MovementReady && Merc->Movement.TickCount) Merc->Movement.TickCount += (UInt32)Delta;
            for (UInt32 Eff = 0; Eff < 4; Eff++) {
                RTDungeonShift(&Merc->Effects[Eff].ExpiresAt, Delta);
                RTDungeonShift(&Merc->Effects[Eff].NextPulseAt, Delta);
            }
        }
        for (UInt32 Eff = 0; Eff < RUNTIME_MERCENARY_MAX_RECEIVED; Eff++) {
            RTDungeonShift(&Character->MercenaryReceived.Effects[Eff].ExpiresAt, Delta);
        }
    }
    return true;
}

Bool RTDungeonHold(RTWorldRef World, Int32 Key, Int32 X, Int32 Y, Timestamp Now) {
    if (!World || Key <= 0 || !World->Active || World->Closed || World->DungeonID <= 0 || World->CharacterCount != 1 ||
        (World->DungeonDeadline && !World->DungeonPaused && Now >= World->DungeonDeadline)) return false;
    World->HoldKey = Key;
    World->HoldUntil = Now + RUNTIME_DUNGEON_HOLD_MS;
    World->HoldX = X;
    World->HoldY = Y;
    /* Regra do usuario (22/11): sozinho, sair pausa o calabouco (tempo, mobs, itens no chao) ate ele voltar */
    if (!World->DungeonPaused) {
        World->DungeonPaused = true;
        World->DungeonPausedAt = Now;
    }
    return true;
}

Timestamp RTDungeonHoldDeadline(RTWorldRef World) {
    if (!World || !World->HoldKey || !World->HoldUntil) return 0;
    /* Pausada, o tempo da missao nao corre: so o prazo da guarda conta */
    if (World->DungeonPaused) return World->HoldUntil;
    return World->DungeonDeadline && World->DungeonDeadline != UINT64_MAX && World->DungeonDeadline < World->HoldUntil
        ? World->DungeonDeadline : World->HoldUntil;
}

static Bool RTDungeonBelongsToParty(RTRuntimeRef Runtime, RTWorldRef World, UInt32 PartyID) {
    if (World->PartyID == PartyID) return true;
    /* Aberta antes de o grupo existir: vale se um membro do grupo esta dentro */
    for (Int32 Index = 0; Index < World->CharacterCount; Index++) {
        RTCharacterRef Inside = RTRuntimeGetCharacter(Runtime, World->Characters[Index]);
        if (Inside && Inside->PartyID == PartyID && !Inside->GMDungeonVisitor) return true;
    }
    return false;
}

RTWorldRef RTRuntimeFindPartyDungeon(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 DungeonID, Timestamp Now) {
    if (!Runtime || !Character || !Character->PartyID || DungeonID <= 0) return NULL;
    RTDungeonDataRef Dungeon = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
    if (!Dungeon || Dungeon->MaxPlayerCount <= 1) return NULL;
    RTWorldRef Current = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!Current || Current->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON) return NULL;
    for (Int32 Index = 0; Index < Runtime->DungeonInstanceCount; Index++) {
        RTWorldRef World = &Runtime->Dungeons[Index];
        if (World->DungeonID != DungeonID || World->Closed) continue;
        /* A guardada para o proprio personagem volta por RTRuntimeFindHeldDungeon, no lugar de onde ele saiu */
        if (World->HoldKey && World->HoldKey == Character->DungeonHoldKey) continue;
        if (!World->Active && !World->CharacterCount) continue;
        if (World->HoldKey && Now >= RTDungeonHoldDeadline(World)) continue;
        if (World->Active && !World->DungeonPaused && World->DungeonDeadline && Now >= World->DungeonDeadline) continue;
        if (World->CharacterCount >= Dungeon->MaxPlayerCount) continue;
        if (RTDungeonBelongsToParty(Runtime, World, Character->PartyID)) return World;
    }
    return NULL;
}

Void RTDungeonPrepareJoin(RTRuntimeRef Runtime, RTWorldRef World) {
    if (!World) return;
    World->HoldKey = 0;
    World->HoldUntil = 0;
    if (World->DungeonPaused) {
        RTDungeonResume(Runtime, World, GetMonotonicMilliseconds());
        World->DungeonResumedAt = 0;
    }
}

struct _RTDungeonMember* RTDungeonGetMember(RTWorldRef World, UInt32 CharacterIndex, Bool Add) {
    if (!World || !CharacterIndex) return NULL;
    for (Int32 Index = 0; Index < World->DungeonMemberCount; Index++) {
        if (World->DungeonMembers[Index].CharacterIndex == CharacterIndex) return &World->DungeonMembers[Index];
    }
    if (!Add || World->DungeonMemberCount >= RUNTIME_DUNGEON_MAX_MEMBER_COUNT) return NULL;
    struct _RTDungeonMember* Member = &World->DungeonMembers[World->DungeonMemberCount++];
    memset(Member, 0, sizeof(*Member));
    Member->CharacterIndex = CharacterIndex;
    return Member;
}

RTWorldRef RTRuntimeFindHeldDungeon(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 DungeonID, Timestamp Now) {
    if (!Runtime || !Character || Character->DungeonHoldKey <= 0) return NULL;
    for (Int32 Index = 0; Index < Runtime->DungeonInstanceCount; Index++) {
        RTWorldRef World = &Runtime->Dungeons[Index];
        if (World->HoldKey != Character->DungeonHoldKey || World->DungeonID != DungeonID) continue;
        if (!World->Active || World->Closed || World->CharacterCount || Now >= RTDungeonHoldDeadline(World)) continue;
        return World;
    }
    return NULL;
}

Void RTDungeonTakeHeld(RTRuntimeRef Runtime, RTWorldRef World, RTCharacterRef Character) {
    if (!World || !Character) return;
    World->Owner = Character->ID;
    World->TelemetryEnabled = Character->DungeonTelemetryEnabled;
    World->HoldKey = 0;
    World->HoldUntil = 0;
    /* Voltou: a pausa da saida acaba e os prazos andam o tempo que ficou fora */
    if (World->DungeonPaused) {
        RTDungeonResume(Runtime, World, GetMonotonicMilliseconds());
        World->DungeonResumedAt = 0; /* a volta nao conta como retomada manual: o botao de pausar fica livre */
    }
}

Bool RTDungeonExpireHold(RTRuntimeRef Runtime, RTWorldRef World, Timestamp Now) {
    if (!World || !World->HoldKey) return false;
    if (World->CharacterCount) {
        World->HoldKey = 0;
        World->HoldUntil = 0;
        return false;
    }
    if (World->Active && !World->Closed && Now < RTDungeonHoldDeadline(World)) return false;
    World->HoldKey = 0;
    World->HoldUntil = 0;
    if (World->Active && !World->Closed) {
        RTDungeonTimerStop(Runtime, World);
        World->Closed = true;
        RTDungeonClearActions(World);
        return true;
    }
    return false;
}

Bool RTDungeonIsPatternPartCompleted(
    RTRuntimeRef Runtime,
    RTWorldRef World
) {
    if (World->PatternPartIndex == -1) return true;

    // TODO: Check mission items
    // The EP42 solo DX has no mission_mobs criterion in its pattern part: an empty counter awards a clear only
    // when the official [ClearCondition] is loaded (4104: mobs 0 and 1 dead), checked by RTDungeonCanEnd.
    RTDungeonDataRef PilotData = RTDungeonUsesPilotRuntime(World) ? RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID) : NULL;
    if (PilotData && World->MissionMobCount == 0 && PilotData->ClearConditionMobCount == 0) return false;

    for (Int32 Index = 0; Index < World->MissionMobCount; Index++) {
        if (World->MissionMobs[Index].Count < World->MissionMobs[Index].MaxCount) {
            return false;
        }
    }

    return true;
}

Void RTDungeonApplyPatternPartMesh(RTRuntimeRef Runtime, RTWorldRef World, RTMissionDungeonPatternPartDataRef Part) {
    if (!Part || !Part->HasMesh || !World || !World->Tiles) return;
    // Estação Ruína uses absolute spawn and portal coordinates across world 14.
    // Its legacy mesh="0:0" is not a 32x32 room selector.
    if (World->DungeonID == 245 && Part->ID == 1497) return;
    RTWorldRef Template = NULL;
    for (Int32 Index = 0; Index < Runtime->WorldCount; Index++) {
        if (Runtime->Worlds[Index].WorldIndex == World->WorldIndex) Template = &Runtime->Worlds[Index];
    }
    if (!Template || !Template->Tiles || Template == World) return;
    for (Int32 Index = 0; Index < RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE; Index++) World->Tiles[Index] = RUNTIME_WORLD_TILE_WALL;
    for (Int32 Y = 0; Y < RUNTIME_DUNGEON_ROOM_SIZE; Y++) {
        for (Int32 X = 0; X < RUNTIME_DUNGEON_ROOM_SIZE; X++) {
            Int32 SourceX = Part->MeshX + X, SourceY = Part->MeshY + Y;
            if (SourceX < 0 || SourceY < 0 || SourceX >= RUNTIME_WORLD_SIZE || SourceY >= RUNTIME_WORLD_SIZE) continue;
            World->Tiles[X + Y * RUNTIME_WORLD_SIZE] = Template->Tiles[SourceX + SourceY * RUNTIME_WORLD_SIZE];
        }
    }
}

Bool RTDungeonStartNextPatternPart(
    RTRuntimeRef Runtime,
    RTWorldRef World
) {
    if (RTDungeonUsesPilotRuntime(World) && (!World->Active || World->Closed)) return false;
    if (!RTDungeonIsPatternPartCompleted(Runtime, World)) return false;

    RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    if (!DungeonData) return false;

    if (World->PatternPartIndex >= 0) {
        RTRuntimeBroadcastEvent(
            Runtime,
            RUNTIME_EVENT_QUEST_DUNGEON_PATTERN_PART_COMPLETED,
            World,
            kEntityNull,
            kEntityNull,
            -1,
            -1
        );
    }

    Int32 PatternPartIndex = World->PatternPartIndex + 1;
    if (PatternPartIndex >= DungeonData->PatternPartCount) {
        // The client sends QUEST_DUNGEON_END after completing the last
        // objective. Keep the instance addressable until that request is
        // handled; otherwise the end packet is rejected and quest progress
        // is never credited.
        RTDungeonClearActions(World);
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "Dungeon objectives complete: dungeon=%d world=%d awaiting_client_end=1",
            World->DungeonID, World->WorldIndex);
        return true;
    }

    RTMissionDungeonPatternPartDataRef PatternPartData = RTRuntimeGetPatternPartByID(
        Runtime,
        DungeonData->PatternPartIndices[PatternPartIndex]
    );
    if (!PatternPartData) return false;

    World->DungeonActionCount = 0;
    RTDungeonApplyPatternPartMesh(Runtime, World, PatternPartData);
    if (PatternPartData->HasMesh) {
        RTDungeonRefreshTiles(Runtime, World);
        RTDungeonEmitEvent(Runtime, World, "room_change", "\"pattern\":%d,\"mesh_x\":%d,\"mesh_y\":%d",
            PatternPartData->ID, PatternPartData->MeshX, PatternPartData->MeshY);
    }
    RTWorldSetMobTable(Runtime, World, &PatternPartData->MobTable);

    World->MissionItemCount = 0;
    memset(World->MissionItems, 0, sizeof(struct _RTQuestUnitItemData) * RUNTIME_MAX_QUEST_COUNTER_COUNT);

    World->MissionMobCount = PatternPartData->MissionMobCount;
    memcpy(World->MissionMobs, PatternPartData->MissionMobs, sizeof(struct _RTQuestUnitMobData) * RUNTIME_MAX_QUEST_COUNTER_COUNT);

    for (Int32 Index = 0; Index < World->MissionMobCount; Index++) {
        // cont.enc quest dungeons use the legacy `species:required` form;
        // cont2/cont3 use `species:current:required`. The shared parser reads
        // both positionally, so move the legacy second field into MaxCount.
        if (World->MissionMobs[Index].MaxCount <= 0 && World->MissionMobs[Index].Count > 0) {
            World->MissionMobs[Index].MaxCount = World->MissionMobs[Index].Count;
        }
        World->MissionMobs[Index].Count = 0;
    }

    RTDungeonEnsureObjectiveSpawnsAreReachable(Runtime, DungeonData, World);

    for (Int32 Index = 0; Index < World->MissionMobCount; Index++) {
        Bool HasSpawnDefinition = false;
        for (Int32 MobIndex = 0; MobIndex < World->MobTable.Count; MobIndex++) {
            if (World->MobTable.Mobs[MobIndex].Spawn.MobSpeciesID == World->MissionMobs[Index].MobID) {
                HasSpawnDefinition = true;
                break;
            }
        }
        if (!HasSpawnDefinition) {
            LogMessageFormat(LOG_LEVEL_ERROR,
                "Dungeon objective mob missing: dungeon=%d world=%d pattern=%d species=%d required=%d",
                World->DungeonID, World->WorldIndex, PatternPartData->ID,
                World->MissionMobs[Index].MobID, World->MissionMobs[Index].MaxCount);
        }
    }
    
    World->PatternPartIndex += 1;
    if (!PatternPartData->MobTable.Count && PatternPartData->MissionMobCount > 0) {
        LogMessageFormat(LOG_LEVEL_ERROR,
            "Dungeon spawn definitions missing: dungeon=%d world=%d pattern=%d objectives=%d npc=%d; entry kept available",
            World->DungeonID, World->WorldIndex, PatternPartData->ID,
            PatternPartData->MissionMobCount, PatternPartData->MissionNpcID);
    } else if (!PatternPartData->MobTable.Count && PatternPartData->MissionNpcID > 0) {
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "Dungeon dialogue stage: dungeon=%d world=%d pattern=%d npc=%d",
            World->DungeonID, World->WorldIndex, PatternPartData->ID, PatternPartData->MissionNpcID);
    } else if (!PatternPartData->MobTable.Count) {
        LogMessageFormat(LOG_LEVEL_ERROR,
            "Dungeon pattern has no mobs or mission NPC: dungeon=%d world=%d pattern=%d; entry kept available",
            World->DungeonID, World->WorldIndex, PatternPartData->ID);
    } else {
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "Dungeon pattern: dungeon=%d world=%d pattern=%d mobs=%d objectives=%d npc=%d",
            World->DungeonID, World->WorldIndex, PatternPartData->ID, PatternPartData->MobTable.Count,
            PatternPartData->MissionMobCount, PatternPartData->MissionNpcID);
    }

    return true;
}

Bool RTDungeonStart(
	RTRuntimeRef Runtime,
	RTWorldRef World
) {
    if (World->Closed) return false;
    if (World->Active) return true;

    RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    if (!DungeonData) return false;

    World->PatternPartIndex = -1;
    memset(World->DungeonAppliedTimeControls, 0, sizeof(World->DungeonAppliedTimeControls));

    Bool Pilot = RTDungeonUsesPilotRuntime(World);
    if (Pilot && (DungeonData->MissionTimeout <= 0 || DungeonData->PatternPartCount <= 0)) return false;
    World->DungeonStartedAt = GetMonotonicMilliseconds();
    if (DungeonData->MissionTimeout > 0) {
        World->DungeonDeadline = World->DungeonStartedAt + (Timestamp)DungeonData->MissionTimeout * 1000;
    } else if (Pilot || DungeonData->ImportedTriggers || DungeonData->TimeControlCount > 0) {
        World->DungeonDeadline = UINT64_MAX;
    }
    World->Active = true;
    if (DungeonData->PatternPartCount <= 0 || !RTDungeonStartNextPatternPart(Runtime, World)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dungeon pattern unavailable: dungeon=%d world=%d reason=missing_pattern",
            World->DungeonID, World->WorldIndex);
        if (Pilot) {
            World->Active = false;
            World->DungeonDeadline = 0;
            World->DungeonStartedAt = 0;
            return false;
        }
        return true;
    }

    RTMandaratLegacyOnStart(Runtime, World);

    // These hidden event mobs start dead; only run their trigger, without awarding a kill.
    for (Int32 Index = 0; Index < DungeonData->StartKillMobCount; Index++) {
        RTMobRef Mob = RTWorldGetMob(Runtime, World, DungeonData->StartKillMobIndices[Index]);
        if (!Mob) continue;
        Mob->IsDead = true;
        Mob->IsPermanentDeath = true;
        if (Mob->Spawn.KillTriggerID) RTDungeonTriggerEvent(Runtime, World, Mob->Spawn.KillTriggerID);
    }
    RTDungeonDumpPlan(Runtime, World);
    RTDungeonTimerStart(Runtime, World);
    RTDungeonEmitEvent(Runtime, World, "dungeon_start", "\"world\":%d,\"owner\":%u,\"patterns\":%d",
        World->WorldIndex, (UInt32)World->Owner.Serial, DungeonData->PatternPartCount);
    return true;
}

Void RTDungeonWaveReset(RTWorldRef World) {
    World->WaveNext = 0;
    World->WaveGroup = 0;
    World->WaveSeenAlive = false;
    World->WaveFinished = false;
    World->WaveStartedAt = 0;
}

static Bool RTDungeonWaveHasAliveMob(RTRuntimeRef Runtime, RTWorldRef World, RTDungeonDataRef DungeonData) {
    for (Int32 Index = 0; Index < DungeonData->TriggerActionCount; Index++) {
        RTDungeonTriggerActionDataRef Action = &DungeonData->TriggerActionData[Index];
        if (Action->ActionGroupID != World->WaveGroup || Action->ActionType != RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN) continue;
        RTMobRef Mob = RTWorldGetMob(Runtime, World, Action->TargetID);
        if (Mob && Mob->IsSpawned && !Mob->IsDead) return true;
    }
    return false;
}

Int32 RTDungeonWaveNextSpawn(RTRuntimeRef Runtime, RTWorldRef World, RTDungeonDataRef DungeonData, Timestamp Now) {
    if (!DungeonData || DungeonData->WaveMarkerCount <= 0 || World->WaveFinished) return -1;
    if (World->WaveNext > 0) {
        if (RTDungeonWaveHasAliveMob(Runtime, World, DungeonData)) {
            World->WaveSeenAlive = true;
            return -1;
        }
        if (!World->WaveSeenAlive && Now - World->WaveStartedAt < RUNTIME_DUNGEON_WAVE_SPAWN_TIMEOUT_MS) return -1;
    }
    if (World->WaveNext >= DungeonData->WaveMarkerCount) {
        World->WaveFinished = true;
        return DungeonData->WaveFinalMob;
    }
    Int32 Wave = World->WaveNext++;
    World->WaveGroup = DungeonData->WaveGroups[Wave];
    World->WaveSeenAlive = false;
    World->WaveStartedAt = Now;
    return DungeonData->WaveMarkers[Wave];
}

UInt64 RTDungeonRandomSpawnMask(Int32* Seed, Int32 CandidateCount, Int32 Min, Int32 Max) {
    CandidateCount = MAX(0, MIN(CandidateCount, 64));
    if (CandidateCount == 0) return 0;
    Min = MAX(0, MIN(Min, CandidateCount));
    Max = MAX(Min, MIN(Max, CandidateCount));
    Int32 Count = RandomRange(Seed, Min, Max);
    Int32 Order[64];
    for (Int32 Index = 0; Index < CandidateCount; Index++) Order[Index] = Index;
    UInt64 Mask = 0;
    for (Int32 Index = 0; Index < Count; Index++) {
        Int32 Pick = RandomRange(Seed, Index, CandidateCount - 1);
        Int32 Value = Order[Pick];
        Order[Pick] = Order[Index];
        Order[Index] = Value;
        Mask |= 1ULL << Value;
    }
    return Mask;
}

Int32 RTDungeonBoostStep(RTRuntimeRef Runtime, RTDungeonDataRef DungeonData, Int32 Requested) {
    if (!DungeonData) return 0;
    Int32 Limit = 0;
    for (Int32 Index = 0; Index < Runtime->DungeonBoost.LimitCount; Index++) {
        if (Runtime->DungeonBoost.Limits[Index].DungeonID == DungeonData->DungeonID) Limit = Runtime->DungeonBoost.Limits[Index].Limit;
    }
    Int32 Base = DungeonData->IsElite ? MAX(0, DungeonData->EliteDungeonBoost) : 0;
    return Base + MAX(0, MIN(Requested, Limit));
}

Void RTMobApplyDungeonBoost(RTRuntimeRef Runtime, RTMobRef Mob, Int32 Step) {
    struct _RTDungeonBoostData* Boost = &Runtime->DungeonBoost;
    if (Step <= 0 || Boost->LevelCount <= 0) return;
    Int32 Level = Boost->Levels[MIN(Step, Boost->LevelCount - 1)];
    for (Int32 Index = 0; Index < Boost->FormulaCount; Index++) {
        struct _RTDungeonBoostFormula* Formula = &Boost->Formulas[Index];
        Int64 Amount = (Int64)Formula->Value * Level;
        Int32 Attribute = -1;
        switch (Formula->Param) {
        case RUNTIME_DUNGEON_BOOST_PARAM_LEVEL: Mob->BoostLevel += (Int32)Amount; continue;
        case RUNTIME_DUNGEON_BOOST_PARAM_ATTACK: Mob->BoostAttackPercent += (Int32)Amount; continue;
        case RUNTIME_DUNGEON_BOOST_PARAM_HP: Attribute = RUNTIME_ATTRIBUTE_HP_MAX; break;
        case RUNTIME_DUNGEON_BOOST_PARAM_ATTACK_RATE: Attribute = RUNTIME_ATTRIBUTE_ATTACK_RATE; break;
        case RUNTIME_DUNGEON_BOOST_PARAM_DEFENSE_RATE: Attribute = RUNTIME_ATTRIBUTE_DEFENSE_RATE; break;
        case RUNTIME_DUNGEON_BOOST_PARAM_DEFENSE: Attribute = RUNTIME_ATTRIBUTE_DEFENSE; break;
        case RUNTIME_DUNGEON_BOOST_PARAM_EXP: Attribute = RUNTIME_ATTRIBUTE_EXP; break;
        case RUNTIME_DUNGEON_BOOST_PARAM_EVASION: Attribute = RUNTIME_ATTRIBUTE_EVASION; break;
        case RUNTIME_DUNGEON_BOOST_PARAM_DAMAGE_REDUCTION: Attribute = RUNTIME_ATTRIBUTE_DAMAGE_REDUCTION; break;
        case RUNTIME_DUNGEON_BOOST_PARAM_ACCURACY: Attribute = RUNTIME_ATTRIBUTE_ACCURACY; break;
        case RUNTIME_DUNGEON_BOOST_PARAM_PENETRATION: Attribute = RUNTIME_ATTRIBUTE_PENETRATION; break;
        default: continue;
        }
        Int64 Base = Mob->Attributes.Values[Attribute];
        /* Percent of a zero base (damage reduction) is taken as percent points. */
        Int64 Delta = (Formula->ValueType == 2 && Base > 0) ? Base * Amount / 100 : Amount;
        Mob->Attributes.Values[Attribute] += Delta;
        if (Attribute == RUNTIME_ATTRIBUTE_HP_MAX) Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] += Delta;
    }
}

Bool RTDungeonClearConditionMet(RTRuntimeRef Runtime, RTWorldRef World, RTDungeonDataRef DungeonData) {
    for (Int32 Index = 0; Index < DungeonData->ClearConditionMobCount; Index++) {
        Int32 TargetMobIdx = DungeonData->ClearConditionMobIndices[Index];
        RTMobRef Mob = NULL;
        if (World->Mandarat.Enabled && TargetMobIdx == 1 &&
            World->Mandarat.ChestMobIndex >= 0 && World->Mandarat.ChestMobIndex < World->MobTable.Count) {
            Mob = &World->MobTable.Mobs[World->Mandarat.ChestMobIndex];
        } else {
            Mob = RTWorldGetMob(Runtime, World, TargetMobIdx);
        }
        if (DungeonData->ClearConditionRequiresKill && (!Mob || !Mob->IsDead || !Mob->IsKilled)) return false;
        if (!Mob || Mob->IsDead) continue;
        if (Mob->IsSpawned || Mob->Spawn.SpawnDefault) return false;
    }
    return true;
}

Bool RTDungeonCanEnd(RTRuntimeRef Runtime, RTWorldRef World) {
    if (!World->Active || World->Closed || World->PatternPartIndex < 0) return false;
    if (World->DungeonDeadline) {
        Timestamp Now = GetMonotonicMilliseconds();
        if (Now >= World->DungeonDeadline) {
            RTDungeonUpdate(Runtime, World, Now);
            return false;
        }
    }

    RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    assert(DungeonData);

    if (!RTDungeonIsPatternPartCompleted(Runtime, World)) return false;
    if (World->PatternPartIndex + 1 < DungeonData->PatternPartCount) return false;
    if (!RTDungeonClearConditionMet(Runtime, World, DungeonData)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon end blocked: dungeon=%d world=%d reason=clear_condition",
            World->DungeonID, World->WorldIndex);
        return false;
    }
    return true;
}

Void RTDungeonComplete(RTRuntimeRef Runtime, RTWorldRef World) {
    (void)Runtime;
    RTDungeonClearActions(World);
    RTDungeonTimerStop(Runtime, World);
    World->Closed = true;
    World->DungeonCompleted = true;
    World->DungeonCompletedAt = GetMonotonicMilliseconds();
    RTDungeonEmitEvent(Runtime, World, "dungeon_end", "\"result\":1");
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon completed: dungeon=%d world=%d reason=client_end",
        World->DungeonID, World->WorldIndex);
}

Bool RTDungeonEnd(RTRuntimeRef Runtime, RTWorldRef World) {
    if (!RTDungeonCanEnd(Runtime, World)) return false;
    RTDungeonComplete(Runtime, World);
    return true;
}

Bool RTDungeonTriggerEvent(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    Int32 TriggerID
) {
    assert(World->Type == RUNTIME_WORLD_TYPE_DUNGEON || World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON);

    Bool AnyTriggered = false;
    Bool Timed = RTDungeonUsesPilotRuntime(World) || World->DungeonDeadline > 0;
    Timestamp Now = GetMonotonicMilliseconds();
    if (Timed && (!World->Active || World->Closed ||
                  (World->DungeonDeadline && Now >= World->DungeonDeadline))) return false;
    RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    if (!DungeonData) return false;
    if (World->DungeonTriggerDepth >= 64) {
        LogMessageFormat(LOG_LEVEL_ERROR,
            "Dungeon trigger recursion stopped: dungeon=%d world=%d trigger=%d depth=%d",
            World->DungeonID, World->WorldIndex, TriggerID, World->DungeonTriggerDepth);
        return false;
    }

    World->DungeonTriggerDepth++;
    for (Int32 Index = 0; Index < DungeonData->TriggerCount; Index++) {
        RTDungeonTriggerDataRef TriggerData = &DungeonData->TriggerData[Index];
        if (TriggerData->TriggerID != TriggerID) continue;

        Bool StateMatches = true;
        for (Int32 Index = 0; Index < TriggerData->LiveMobCount; Index++) {
            RTMobRef Mob = RTWorldGetMob(Runtime, World, TriggerData->LiveMobs[Index]);
            if (!Mob || Mob->IsDead) {
                StateMatches = false;
                break;
            }
        }
        if (!StateMatches) continue;

        for (Int32 Index = 0; Index < TriggerData->DeadMobCount; Index++) {
            RTMobRef Mob = RTWorldGetMob(Runtime, World, TriggerData->DeadMobs[Index]);
            if (!Mob || !Mob->IsDead) {
                StateMatches = false;
                break;
            }
        }
        if (!StateMatches) continue;

        Bool Triggered = false;
        UInt64 RandomMask = UINT64_MAX;
        Int32 RandomOrdinal = 0;
        for (Int32 Rule = 0; Rule < DungeonData->RandomSpawnRuleCount; Rule++) {
            if (DungeonData->RandomSpawnRules[Rule].ActionGroupID != TriggerData->ActionGroupID) continue;
            Int32 Candidates = 0;
            for (Int32 Index = 0; Index < DungeonData->TriggerActionCount; Index++) {
                RTDungeonTriggerActionDataRef ActionData = &DungeonData->TriggerActionData[Index];
                if (ActionData->ActionGroupID == TriggerData->ActionGroupID && ActionData->RandomSpawn) Candidates++;
            }
            RandomMask = RTDungeonRandomSpawnMask(&World->Seed, Candidates,
                DungeonData->RandomSpawnRules[Rule].Min, DungeonData->RandomSpawnRules[Rule].Max);
            break;
        }

        for (Int32 Index = 0; Index < DungeonData->TriggerActionCount; Index++) {
            RTDungeonTriggerActionDataRef ActionData = &DungeonData->TriggerActionData[Index];
            if (ActionData->ActionGroupID != TriggerData->ActionGroupID) continue;
            if (ActionData->RandomSpawn) {
                Bool Chosen = RandomOrdinal >= 64 || ((RandomMask >> RandomOrdinal) & 1);
                RandomOrdinal++;
                if (!Chosen) {
                    /* Not drawn: counts as already dead, so the wave's dead-state trigger can still fire. */
                    RTMobRef Skipped = RTWorldGetMob(Runtime, World, ActionData->TargetID);
                    if (Skipped && !Skipped->IsSpawned) Skipped->IsDead = true;
                    continue;
                }
            }

            if (Timed || ActionData->Delay > 0) {
                if ((ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN ||
                     ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_KILL ||
                     ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_REVIVE ||
                     ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_DELETE ||
                     ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SOFT_DELETE ||
                     ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_KILL_BY_LINK_MOB ||
                     ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_EVENT_CALL) &&
                    ActionData->Delay <= UINT64_MAX - Now &&
                    (!World->DungeonDeadline || ActionData->Delay < World->DungeonDeadline - Now) &&
                    RTDungeonScheduleAction(World, Index, Now + ActionData->Delay)) {
                    Triggered = true;
                }
                continue;
            }

            if (ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_EVENT_CALL) {
                RTDungeonTriggerEvent(Runtime, World, ActionData->TargetID);
                Triggered = true;
                continue;
            }

            RTMobRef Mob = RTWorldGetMob(Runtime, World, ActionData->TargetID);
            if (!Mob) continue;
            
            if (ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN) {
                if (Mob->IsPermanentDeath) continue;
                if (RTMobIsAlive(Mob)) continue;

                Mob->IsPermanentDeath = false;
                Mob->IsKilled = false;
                RTWorldSpawnMob(Runtime, World, Mob);
                Triggered = true;
            }

            if (ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_KILL) {
                /* Official KILL: the mob dies and respawns by its own spawn data (SpawnDefault/SpwnInterval); gates stay down. */
                if (!RTMobIsAlive(Mob)) continue;
                
                RTWorldDespawnMob(Runtime, World, Mob);
                Triggered = true;
            }

            if (ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_REVIVE) {
                if (!Mob->Data || RTMobIsAlive(Mob)) continue;

                Mob->IsPermanentDeath = false;
                Mob->IsKilled = false;
                RTWorldSpawnMob(Runtime, World, Mob);
                Triggered = true;
            }

            if (ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_DELETE) {
                RTDungeonDeleteMob(Runtime, World, Mob);
                Triggered = true;
            }

            if (ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SOFT_DELETE) {
                Mob->IsPermanentDeath = true;
                Triggered = true;
            }

            if (ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_KILL_BY_LINK_MOB) {
                /* Official KILL: the mob dies and respawns by its own spawn data (SpawnDefault/SpwnInterval); gates stay down. */
                if (!RTMobIsAlive(Mob)) continue;
                RTWorldDespawnMob(Runtime, World, Mob);
                Triggered = true;
            }
        }

        if (Triggered) {
            RTDungeonEmitEvent(Runtime, World, "trigger_fired", "\"trigger\":%d,\"group\":%d",
                TriggerID, TriggerData->ActionGroupID);
            AnyTriggered = true;
        }
    }

    World->DungeonTriggerDepth--;
    return AnyTriggered;
}

Bool RTDungeonTriggerActionGroup(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    Int32 ActionGroupID
) {
    assert(World->Type == RUNTIME_WORLD_TYPE_DUNGEON || World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON);

    Bool Triggered = false;
    Bool Timed = RTDungeonUsesPilotRuntime(World) || World->DungeonDeadline > 0;
    Timestamp Now = GetMonotonicMilliseconds();
    if (Timed && (!World->Active || World->Closed ||
                  (World->DungeonDeadline && Now >= World->DungeonDeadline))) return false;
    RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    if (!DungeonData) return false;

    for (Int32 Index = 0; Index < DungeonData->TriggerActionCount; Index++) {
        RTDungeonTriggerActionDataRef ActionData = &DungeonData->TriggerActionData[Index];
        if (ActionData->ActionGroupID != ActionGroupID) continue;

        if (Timed || ActionData->Delay > 0) {
            if ((ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN ||
                 ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_KILL ||
                 ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_REVIVE ||
                 ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_DELETE ||
                 ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SOFT_DELETE ||
                 ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_KILL_BY_LINK_MOB ||
                 ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_EVENT_CALL) &&
                ActionData->Delay <= UINT64_MAX - Now &&
                (!World->DungeonDeadline || ActionData->Delay < World->DungeonDeadline - Now) &&
                RTDungeonScheduleAction(World, Index, Now + ActionData->Delay)) {
                Triggered = true;
            }
            continue;
        }

        if (ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_EVENT_CALL) {
            RTDungeonTriggerEvent(Runtime, World, ActionData->TargetID);
            Triggered = true;
            continue;
        }

        RTMobRef Mob = RTWorldGetMob(Runtime, World, ActionData->TargetID);
        if (!Mob) continue;
        
        if (ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN) {
            if (RTMobIsAlive(Mob)) continue;

            Mob->IsPermanentDeath = false;
            Mob->IsKilled = false;
            RTWorldSpawnMob(Runtime, World, Mob);
            Triggered = true;
        }

        if (ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_KILL) {
            /* Official KILL: the mob dies and respawns by its own spawn data (SpawnDefault/SpwnInterval); gates stay down. */
            if (!RTMobIsAlive(Mob)) continue;
            
            RTWorldDespawnMob(Runtime, World, Mob);
            Triggered = true;
        }

        if (ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_REVIVE) {
            if (!Mob->Data || RTMobIsAlive(Mob)) continue;

            Mob->IsPermanentDeath = false;
            Mob->IsKilled = false;
            RTWorldSpawnMob(Runtime, World, Mob);
            Triggered = true;
        }

        if (ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_DELETE) {
            RTDungeonDeleteMob(Runtime, World, Mob);
            Triggered = true;
        }

        if (ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SOFT_DELETE) {
            Mob->IsPermanentDeath = true;
            Triggered = true;
        }

        if (ActionData->ActionType == RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_KILL_BY_LINK_MOB) {
            /* Official KILL: the mob dies and respawns by its own spawn data (SpawnDefault/SpwnInterval); gates stay down. */
            RTWorldDespawnMob(Runtime, World, Mob);
            Triggered = true;
        }
    }

    if (Triggered) RTDungeonEmitEvent(Runtime, World, "action_group", "\"group\":%d", ActionGroupID);
    return Triggered;
}

Bool RTDungeonTriggerNpc(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    Int32 NpcID
) {
    if (!World || (World->Type != RUNTIME_WORLD_TYPE_DUNGEON && World->Type != RUNTIME_WORLD_TYPE_QUEST_DUNGEON)) return false;

    RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    if (!DungeonData) return false;

    Bool Triggered = false;
    for (Int32 Index = 0; Index < DungeonData->TriggerCount; Index++) {
        RTDungeonTriggerDataRef TriggerData = &DungeonData->TriggerData[Index];
        /* NPC triggers match TrgNpcIdx only: matching TrgIdx too made NPC 2 fire 4096 trigger 2 (altar NPC 17 → Ispita). */
        if (TriggerData->TriggerType == 3 && TriggerData->TriggerNpcID == NpcID) {
            if (RTDungeonTriggerActionGroup(Runtime, World, TriggerData->ActionGroupID)) {
                Triggered = true;
            }
        }
    }
    return Triggered;
}

Bool RTDungeonApplyTimeControl(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobRef Mob,
    Int32 Event
) {
    if (!Runtime || !World || !Mob || World->DungeonID <= 0 || !World->Active || World->Closed) return false;
    RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    if (!DungeonData || !DungeonData->TimeControlCount) return false;

    Timestamp Now = GetMonotonicMilliseconds();
    if (World->DungeonDeadline && Now >= World->DungeonDeadline) return false;
    for (Int32 Index = 0; Index < DungeonData->TimeControlCount; Index++) {
        struct _RTDungeonTimeControl* Control = &DungeonData->TimeControls[Index];
        if (Control->MobIndex != (Int32)Mob->ID.EntityIndex || Control->Event != Event) continue;

        if (Control->Once) {
            const UInt64 Mask = 1ULL << (Index % 64);
            UInt64* Applied = &World->DungeonAppliedTimeControls[Index / 64];
            if (*Applied & Mask) return false;
            *Applied |= Mask;
        }
        if (!World->DungeonDeadline) {
            World->DungeonDeadline = DungeonData->MissionTimeout > 0
                ? Now + (Timestamp)DungeonData->MissionTimeout * 1000 : UINT64_MAX;
        }
        if (Control->TimeValue >= 0) {
            UInt64 Addition = (UInt32)Control->TimeValue;
            World->DungeonDeadline = World->DungeonDeadline > UINT64_MAX - Addition
                ? UINT64_MAX : World->DungeonDeadline + Addition;
        }
        else {
            UInt64 Reduction = (UInt64)(-(Int64)Control->TimeValue);
            World->DungeonDeadline = World->DungeonDeadline <= Now + Reduction
                ? Now : World->DungeonDeadline - Reduction;
        }

        Runtime->Event.Type = RUNTIME_EVENT_DUNGEON_TIME_CONTROL;
        Runtime->Event.World = World;
        Runtime->Event.SourceID = kEntityNull;
        Runtime->Event.TargetID = Mob->ID;
        Runtime->Event.X = Mob->Movement.PositionCurrent.X;
        Runtime->Event.Y = Mob->Movement.PositionCurrent.Y;
        Runtime->Event.Data.DungeonTimeControl.TimeAddition = Control->TimeValue;
        if (Runtime->Callback) Runtime->Callback(Runtime, &Runtime->Event, Runtime->UserData);

        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "Dungeon time control: dungeon=%d world=%d mob=%u event=%d addition_ms=%d deadline=%llu",
            World->DungeonID, World->WorldIndex, Mob->ID.EntityIndex, Event, Control->TimeValue,
            (unsigned long long)World->DungeonDeadline);
        return true;
    }

    return false;
}

static Void RTDungeonTimerEmit(RTRuntimeRef Runtime, RTWorldRef World, Int32 Type, Int32 Interval) {
    Runtime->Event.Type = RUNTIME_EVENT_DUNGEON_TIMER;
    Runtime->Event.World = World;
    Runtime->Event.SourceID = kEntityNull;
    Runtime->Event.TargetID = kEntityNull;
    Runtime->Event.X = 0;
    Runtime->Event.Y = 0;
    Runtime->Event.Data.DungeonTimer.Type = Type;
    Runtime->Event.Data.DungeonTimer.Interval = Interval;
    if (Runtime->Callback) Runtime->Callback(Runtime, &Runtime->Event, Runtime->UserData);
}

static Void RTDungeonTimerEmitItem(RTRuntimeRef Runtime, RTWorldRef World, UInt32 ItemID, Int32 Count) {
    Runtime->Event.Type = RUNTIME_EVENT_DUNGEON_TIMER_ITEM;
    Runtime->Event.World = World;
    Runtime->Event.SourceID = kEntityNull;
    Runtime->Event.TargetID = kEntityNull;
    Runtime->Event.X = 0;
    Runtime->Event.Y = 0;
    Runtime->Event.Data.DungeonTimerItem.ItemID = ItemID;
    Runtime->Event.Data.DungeonTimerItem.Count = Count;
    if (Runtime->Callback) Runtime->Callback(Runtime, &Runtime->Event, Runtime->UserData);
}

static RTDungeonDataRef RTDungeonTimerData(RTRuntimeRef Runtime, RTWorldRef World) {
    if (!Runtime || !World || World->DungeonID <= 0) return NULL;
    RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    return DungeonData && (DungeonData->TimerCount > 0 || DungeonData->TimerItemID > 0) ? DungeonData : NULL;
}

Void RTDungeonTimerStart(RTRuntimeRef Runtime, RTWorldRef World) {
    RTDungeonDataRef DungeonData = RTDungeonTimerData(Runtime, World);
    if (!DungeonData) return;
    World->TimerIndex = -1;
    World->TimerItemCount = 0;
    if (DungeonData->TimerItemID > 0) RTDungeonTimerEmitItem(Runtime, World, DungeonData->TimerItemID, 0);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon timer start: dungeon=%d world=%d steps=%d item=%u",
        World->DungeonID, World->WorldIndex, DungeonData->TimerCount, DungeonData->TimerItemID);
}

Void RTDungeonTimerOnMobEvent(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob, Int32 Event) {
    if (!Mob || !World || !World->Active || World->Closed) return;
    RTDungeonDataRef DungeonData = RTDungeonTimerData(Runtime, World);
    if (!DungeonData) return;
    /* Procura a partir da proxima etapa: um marcador perdido nao trava o painel */
    for (Int32 Index = MAX(0, World->TimerIndex + 1); Index < DungeonData->TimerCount; Index++) {
        struct _RTDungeonTimer* Timer = &DungeonData->Timers[Index];
        /* Event 0 = spawn ou despawn: o que vier primeiro (a etapa so anda para frente) */
        if (Timer->MobIndex != (Int32)Mob->ID.EntityIndex || (Timer->Event != 0 && Timer->Event != Event)) continue;
        Int32 Skipped = Index - (World->TimerIndex + 1);
        World->TimerIndex = Index;
        RTDungeonTimerEmit(Runtime, World, Timer->Type, Timer->Interval);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon timer step: dungeon=%d world=%d step=%d mob=%d type=%d interval_ms=%d skipped=%d",
            World->DungeonID, World->WorldIndex, Index, Timer->MobIndex, Timer->Type, Timer->Interval, Skipped);
        return;
    }
}

Void RTDungeonTimerStop(RTRuntimeRef Runtime, RTWorldRef World) {
    RTDungeonDataRef DungeonData = RTDungeonTimerData(Runtime, World);
    if (!DungeonData || DungeonData->TimerCount <= 0) return;
    RTDungeonTimerEmit(Runtime, World, RUNTIME_DUNGEON_TIMER_TYPE_HIDE, 0);
}

Bool RTDungeonTimerAddItem(RTRuntimeRef Runtime, RTWorldRef World, UInt32 ItemID, Int32 Count) {
    RTDungeonDataRef DungeonData = RTDungeonTimerData(Runtime, World);
    if (!DungeonData || DungeonData->TimerItemID == 0 || Count <= 0) return false;
    if ((ItemID & RUNTIME_ITEM_MASK_INDEX) != DungeonData->TimerItemID) return false;
    World->TimerItemCount = MIN(UINT16_MAX, World->TimerItemCount + Count);
    RTDungeonTimerEmitItem(Runtime, World, DungeonData->TimerItemID, World->TimerItemCount);
    return true;
}

struct _RTDungeonGateControl* RTDungeonGetGateControl(
    RTDungeonDataRef DungeonData,
    Int32 MobIndex
) {
    if (!DungeonData || !DungeonData->GateControls) return NULL;
    for (Int32 Index = 0; Index < DungeonData->GateControlCount; Index++) {
        if (DungeonData->GateControls[Index].MobIndex == MobIndex) {
            return &DungeonData->GateControls[Index];
        }
    }
    return NULL;
}

Void RTDungeonApplyGateCollision(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobRef Mob,
    Bool Block
) {
    if (!Runtime || !World || !Mob || !World->Tiles) return;
    if (World->Type != RUNTIME_WORLD_TYPE_QUEST_DUNGEON && World->Type != RUNTIME_WORLD_TYPE_DUNGEON) return;

    RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    if (!DungeonData) return;

    struct _RTDungeonGateControl* Gate = RTDungeonGetGateControl(DungeonData, Mob->ID.EntityIndex);
    if (Gate && Gate->CellCount > 0) {
        for (Int32 Index = 0; Index < Gate->CellCount; Index++) {
            Int32 X = Gate->Cells[Index].X;
            Int32 Y = Gate->Cells[Index].Y;
            if (X >= 0 && X < RUNTIME_WORLD_SIZE && Y >= 0 && Y < RUNTIME_WORLD_SIZE && !(X == 255 && Y == 255)) {
                if (Block) {
                    World->Tiles[X + Y * RUNTIME_WORLD_SIZE] |= RUNTIME_WORLD_TILE_WALL;
                } else {
                    World->Tiles[X + Y * RUNTIME_WORLD_SIZE] &= ~RUNTIME_WORLD_TILE_WALL;
                }
            }
        }
        RTDungeonRefreshTiles(Runtime, World);
        RTDungeonEmitEvent(Runtime, World, Block ? "gate_close" : "gate_open", "\"mob\":%u,\"cells\":%d",
            (UInt32)Mob->ID.EntityIndex, Gate->CellCount);
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "Dungeon gate %s: dungeon=%d world=%d mob=%u cells=%d position=(%d,%d)",
            Block ? "closed" : "opened", World->DungeonID, World->WorldIndex,
            (UInt32)Mob->ID.EntityIndex, Gate->CellCount, Mob->Movement.PositionCurrent.X, Mob->Movement.PositionCurrent.Y);
    } else if (Mob->Spawn.MissionGate > 0) {
        Int32 X = Mob->Movement.PositionCurrent.X;
        Int32 Y = Mob->Movement.PositionCurrent.Y;
        if (X >= 0 && X < RUNTIME_WORLD_SIZE && Y >= 0 && Y < RUNTIME_WORLD_SIZE) {
            if (Block) {
                World->Tiles[X + Y * RUNTIME_WORLD_SIZE] |= RUNTIME_WORLD_TILE_WALL;
            } else {
                World->Tiles[X + Y * RUNTIME_WORLD_SIZE] &= ~RUNTIME_WORLD_TILE_WALL;
            }
        }
        RTDungeonRefreshTiles(Runtime, World);
        RTDungeonEmitEvent(Runtime, World, Block ? "gate_close" : "gate_open", "\"mob\":%u,\"cells\":1",
            (UInt32)Mob->ID.EntityIndex);
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "Dungeon mission gate %s at position: dungeon=%d world=%d mob=%u pos=(%d,%d)",
            Block ? "closed" : "opened", World->DungeonID, World->WorldIndex,
            (UInt32)Mob->ID.EntityIndex, X, Y);
    }
}

