#include "Mob.h"
#include "PremiumBonus.h"
#include "World.h"
#include "Runtime.h"

Void RTWorldUpdate(
    RTRuntimeRef Runtime,
    RTWorldRef World
) {
    Timestamp Now = GetMonotonicMilliseconds();
    for (Int32 Index = World->ItemCount - 1; Index >= 0; Index--) {
        RTWorldItemRef Item = &World->Items[Index];
        if (Item->Timestamp <= Now && Now - Item->Timestamp >= RUNTIME_DROP_LIFETIME_MS) {
            RTWorldDespawnItem(Runtime, World, Item);
        }
    }
    for (Int32 Index = 0; Index < World->MobTable.Count; Index++) {
        RTMobRef Mob = &World->MobTable.Mobs[Index];
        RTMobUpdate(Runtime, World, Mob);
    }
}

static RTWorldItemRef SpawnWorldItem(
    RTRuntimeRef Runtime, RTWorldRef World, RTEntity SourceID, RTEntity DropSource,
    RTItem ItemID, UInt64 ItemOptions, Int32 X, Int32 Y, Bool IsQuestDrop
);

Void RTWorldSpawnCharacter(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTEntity Entity
) {
    assert(Entity.EntityType == RUNTIME_ENTITY_TYPE_CHARACTER);
    assert(World->CharacterCount < RUNTIME_MEMORY_MAX_CHARACTER_COUNT);

    World->Characters[World->CharacterCount] = Entity;
    World->CharacterCount += 1;

    RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Entity);
    assert(Character);

    /* Saiu da dungeon: descarta a missao de bau que sobrou. So a ultima da lista, para nao deslocar os slots das outras. */
    if (World->Type == RUNTIME_WORLD_TYPE_GLOBAL && Character->QuestSlotInfo.Count > 0) {
        Int32 LastSlot = Character->QuestSlotInfo.Count - 1;
        Int32 LastQuest = Character->QuestSlotInfo.QuestSlot[LastSlot].QuestIndex;
        if (RTQuestIsDungeonTreasure(LastQuest)) RTCharacterQuestCancel(Runtime, Character, LastQuest, LastSlot);
    }

    RTRuntimeBroadcastEvent(
        Runtime,
        RUNTIME_EVENT_CHARACTER_SPAWN,
        World,
        Entity,
        kEntityNull,
        Character->Movement.PositionCurrent.X,
        Character->Movement.PositionCurrent.Y
    );

    RTRuntimeBroadcastEvent(
        Runtime,
        RUNTIME_EVENT_CHARACTER_CHUNK_UPDATE,
        World,
        kEntityNull,
        Entity,
        Character->Movement.PositionCurrent.X,
        Character->Movement.PositionCurrent.Y
    );
}

Int32 _RTWorldGetCharacterIndex(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTEntity Entity
) {
    Int32 CharacterIndex = -1;

    for (Int32 Index = 0; Index < World->CharacterCount; Index++) {
        if (Entity.Serial == World->Characters[Index].Serial) {
            CharacterIndex = Index;
            break;
        }
    }

    return CharacterIndex;
}

Void RTWorldDespawnCharacter(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTEntity Entity
) {
    assert(Entity.EntityType == RUNTIME_ENTITY_TYPE_CHARACTER);

    Int32 CharacterIndex = World ? _RTWorldGetCharacterIndex(Runtime, World, Entity) : -1;
    if (CharacterIndex < 0) {
        Int32 ExpectedWorld = World ? World->WorldIndex : -1;
        for (Int32 Index = 0; Index < Runtime->WorldCount && CharacterIndex < 0; Index++) {
            World = &Runtime->Worlds[Index];
            CharacterIndex = _RTWorldGetCharacterIndex(Runtime, World, Entity);
        }
        for (Int32 Index = 0; Index < Runtime->DungeonInstanceCount && CharacterIndex < 0; Index++) {
            World = &Runtime->Dungeons[Index];
            CharacterIndex = _RTWorldGetCharacterIndex(Runtime, World, Entity);
        }
        LogMessageFormat(LOG_LEVEL_ERROR, "World despawn reconciled: entity=%u world=%d target=%d reason=%s",
            (UInt32)Entity.Serial, ExpectedWorld, CharacterIndex < 0 ? -1 : World->WorldIndex,
            CharacterIndex < 0 ? "entity_absent" : "wrong_world");
        if (CharacterIndex < 0) return;
    }
    /* Sair do calabouco pausado (logout, troca de canal, saida) retoma: no oficial a instancia guardada segue com o tempo correndo */
    /* Guardada (logout/troca de canal solo) a pausa continua ate a volta (RTDungeonTakeHeld) */
    if (World->DungeonPaused && !World->HoldKey) RTDungeonResume(Runtime, World, GetMonotonicMilliseconds());

    Int32 TailLength = World->CharacterCount - CharacterIndex - 1;
    if (TailLength > 0) {
        memmove(
            &World->Characters[CharacterIndex], 
            &World->Characters[CharacterIndex + 1], 
            TailLength * sizeof(RTEntity)
        );
    }

    World->CharacterCount -= 1;

    RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Entity);
    RTRuntimeBroadcastEvent(
        Runtime,
        RUNTIME_EVENT_CHARACTER_DESPAWN,
        World,
        kEntityNull,
        Character->ID,
        Character->Movement.PositionCurrent.X,
        Character->Movement.PositionCurrent.Y
    );
    Character->GMDungeonVisitor = false;
}

Void RTWorldSpawnMob(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobRef Mob
) {
    assert(World->WorldIndex == Mob->ID.WorldIndex);
    /* Nascer zera a agenda do mob: o NextTimestamp da morte anterior (+SpwnInterval) congelava a IA e a morte do renascido */
    Mob->NextTimestamp = GetMonotonicMilliseconds();
    RTDungeonEmitEvent(Runtime, World, "mob_spawn", "\"mob\":%u,\"species\":%d,\"boss\":%d,\"boost\":%d",
        (UInt32)Mob->ID.EntityIndex, Mob->Spawn.MobSpeciesID, Mob->Data ? Mob->Data->Boss : 0, World->DungeonBoostStep);

    /* The area covers Width x Height tiles from PosX/PosY: an official 1x1 spawn (gates) is exactly at PosX/PosY. */
    Int32 AreaMaxX = Mob->Spawn.AreaX + MAX(1, Mob->Spawn.AreaWidth) - 1;
    Int32 AreaMaxY = Mob->Spawn.AreaY + MAX(1, Mob->Spawn.AreaHeight) - 1;
    Int32 X = RandomRange(&World->Seed, Mob->Spawn.AreaX, AreaMaxX);
    Int32 Y = RandomRange(&World->Seed, Mob->Spawn.AreaY, AreaMaxY);

    UInt32 CollisionMask = RUNTIME_WORLD_TILE_WALL | RUNTIME_WORLD_TILE_TOWN;
    RTDungeonDataRef SpawnDungeonData = (World->DungeonID > 0) ? RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID) : NULL;
    if (SpawnDungeonData && SpawnDungeonData->HasSpawnRotation && Mob->Data && Mob->Data->CanMove && AreaMaxX == Mob->Spawn.AreaX && AreaMaxY == Mob->Spawn.AreaY) {
        Int32 DX = RandomRange(&World->Seed, -1, 1);
        Int32 DY = RandomRange(&World->Seed, -1, 1);
        Int32 TryX = X + DX;
        Int32 TryY = Y + DY;
        if (!RTWorldIsTileColliding(Runtime, World, TryX, TryY, CollisionMask)) {
            X = TryX;
            Y = TryY;
        }
    }
    if (World->Tiles && Mob->Data->CanMove && RTWorldIsTileColliding(Runtime, World, X, Y, CollisionMask)) {
        Int32 BestDistance = INT32_MAX;
        Int32 OriginX = X, OriginY = Y;
        for (Int32 CandidateY = MAX(0, Mob->Spawn.AreaY); CandidateY <= MIN(RUNTIME_WORLD_SIZE - 1, AreaMaxY); CandidateY++) {
            for (Int32 CandidateX = MAX(0, Mob->Spawn.AreaX); CandidateX <= MIN(RUNTIME_WORLD_SIZE - 1, AreaMaxX); CandidateX++) {
                Int32 Distance = ABS(CandidateX - OriginX) + ABS(CandidateY - OriginY);
                if (Distance >= BestDistance || RTWorldIsTileColliding(Runtime, World, CandidateX, CandidateY, CollisionMask)) continue;
                BestDistance = Distance;
                X = CandidateX;
                Y = CandidateY;
            }
        }
        if (BestDistance == INT32_MAX) {
            for (Int32 DY = -8; DY <= 8; DY++) {
                for (Int32 DX = -8; DX <= 8; DX++) {
                    Int32 Distance = ABS(DX) + ABS(DY);
                    if (Distance >= BestDistance || RTWorldIsTileColliding(Runtime, World, OriginX + DX, OriginY + DY, CollisionMask)) continue;
                    BestDistance = Distance;
                    X = OriginX + DX;
                    Y = OriginY + DY;
                }
            }
        }
        if (BestDistance == INT32_MAX) {
            Mob->IsSpawned = false;
            Mob->IsDead = true;
            Mob->NextTimestamp = GetMonotonicMilliseconds() + MAX(10000, Mob->Spawn.SpawnInterval);
            LogMessageFormat(LOG_LEVEL_ERROR, "Mob spawn blocked: world=%d dungeon=%d mob=%d species=%d position=(%d,%d)",
                World->WorldIndex, World->DungeonID, Mob->ID.EntityIndex, Mob->Spawn.MobSpeciesID, OriginX, OriginY);
            return;
        }
    }

    Mob->Home.X = X;
    Mob->Home.Y = Y;
    Mob->IsChasing = false;
    Mob->IsReturning = false;
    RTMovementInitialize(
        Runtime,
        &Mob->Movement,
        X,
        Y,
        (Int32)(Mob->Data->MoveSpeed * RUNTIME_MOVEMENT_SPEED_SCALE),
        CollisionMask
    );

    RTMobInit(Runtime, Mob);
    if (World->DungeonBoostStep > 0) {
        RTMobApplyDungeonBoost(Runtime, Mob, World->DungeonBoostStep);
        Mob->HPTriggerThreshold = ((Int64)Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] * 300) / 1000;
    }
    Mob->ActiveSkill = &Mob->Data->DefaultSkill;
    Mob->IsDead = false;
    Mob->IsSpawned = true;

    RTEventData EventData = { 0 };
    EventData.MobSpawnOrUpdate.Level = Mob->Data->Level + Mob->BoostLevel;
    EventData.MobSpawnOrUpdate.Nation = Mob->WarNation;
    EventData.MobSpawnOrUpdate.CurrentHP = Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
    EventData.MobSpawnOrUpdate.MaxHP = Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];
    EventData.MobSpawnOrUpdate.MobSpeciesID = Mob->Spawn.MobSpeciesID;
    EventData.MobSpawnOrUpdate.PositionBeginX = Mob->Movement.PositionBegin.X;
    EventData.MobSpawnOrUpdate.PositionBeginY = Mob->Movement.PositionBegin.Y;
    EventData.MobSpawnOrUpdate.PositionEndX = Mob->Movement.PositionEnd.X;
    EventData.MobSpawnOrUpdate.PositionEndY = Mob->Movement.PositionEnd.Y;

    RTRuntimeBroadcastEventData(
        Runtime,
        RUNTIME_EVENT_MOB_SPAWN,
        World,
        kEntityNull,
        Mob->ID,
        Mob->Movement.PositionCurrent.X,
        Mob->Movement.PositionCurrent.Y,
        EventData
    );

    RTDungeonApplyTimeControl(Runtime, World, Mob, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_SPAWN);
    RTDungeonTimerOnMobEvent(Runtime, World, Mob, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_SPAWN);
    RTDungeonApplyGateCollision(Runtime, World, Mob, true);

    if (Mob->Spawn.SpawnTriggerID) {
        RTDungeonTriggerEvent(Runtime, World, Mob->Spawn.SpawnTriggerID);
    }
}

RTMobRef RTWorldGetMobByID(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTEntity Entity
) {
    for (Int32 Index = 0; Index < World->MobTable.Count; Index += 1) {
        if (World->MobTable.Mobs[Index].ID.Serial == Entity.Serial) {
            return &World->MobTable.Mobs[Index];
        }
    }

    return NULL;
}

RTMobRef RTWorldMobImmuneGuard(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob) {
    if (!World || !Mob) return NULL;
    for (Int32 Index = 0; Index < World->ImmuneLinkCount; Index++) {
        if (World->ImmuneLinks[Index].TargetIndex != Mob->ID.EntityIndex) continue;
        RTMobRef Guard = RTWorldGetMob(Runtime, World, World->ImmuneLinks[Index].GuardIndex);
        if (Guard && Guard->IsSpawned && !Guard->IsDead && RTMobIsAlive(Guard)) return Guard;
    }
    return NULL;
}

Bool RTWorldMobIsImmune(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob) {
    if (!World || !Mob) return false;
    if (RTMandaratLegacyIsPortalMarker(World, Mob) ||
        RTMandaratLegacyIsVisualPortal(World, Mob) ||
        RTMandaratLegacyIsHazardMob(World, Mob) ||
        RTMandaratLegacyIsPoisonTrap(World, Mob)) return true;
    for (Int32 Index = 0; Index < World->ImmuneLinkCount; Index++) {
        if (World->ImmuneLinks[Index].TargetIndex != Mob->ID.EntityIndex) continue;
        RTMobRef Guard = RTWorldGetMob(Runtime, World, World->ImmuneLinks[Index].GuardIndex);
        if (Guard && Guard->IsSpawned && !Guard->IsDead && RTMobIsAlive(Guard)) return true;
    }
    return false;
}

RTMobRef RTWorldGetMob(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    UInt32 MobIndex
) {
    for (Int32 Index = 0; Index < World->MobTable.Count; Index += 1) {
        if (World->MobTable.Mobs[Index].ID.EntityIndex == MobIndex) {
            return &World->MobTable.Mobs[Index];
        }
    }

    return NULL;
}

static const Char* RTWorldMobEventName(Int32 EventType) {
    switch (EventType) {
    case RUNTIME_MOB_EVENT_SPAWN: return "spawn";
    case RUNTIME_MOB_EVENT_KILL: return "kill";
    case RUNTIME_MOB_EVENT_DELETE: return "delete";
    case RUNTIME_MOB_EVENT_REVIVE: return "revive";
    default: return "unknown";
    }
}

static Void RTWorldScheduleMobEvent(
    RTWorldRef World,
    RTMobRef Source,
    RTMobRef Target,
    Int32 EventType,
    Int32 Delay
) {
    const Char* Result = "unsupported_event";
    Bool ScheduleSpawn = false;
    Bool ScheduleDespawn = false;

    switch (EventType) {
    case RUNTIME_MOB_EVENT_SPAWN:
        if (Target->IsPermanentDeath) Result = "target_permanent_death";
        else if (RTMobIsAlive(Target)) Result = "target_already_alive";
        else { ScheduleSpawn = true; Result = "scheduled"; }
        break;
    case RUNTIME_MOB_EVENT_KILL:
        if (!RTMobIsAlive(Target)) Result = "target_not_alive";
        else { ScheduleDespawn = true; Result = "scheduled"; }
        break;
    case RUNTIME_MOB_EVENT_DELETE:
        Target->IsPermanentDeath = true;
        if (!Target->IsSpawned) Result = "target_deleted_while_absent";
        else { ScheduleDespawn = true; Result = "scheduled"; }
        break;
    case RUNTIME_MOB_EVENT_REVIVE:
        if (Target->IsPermanentDeath) Result = "target_permanent_death";
        else if (RTMobIsAlive(Target)) Result = "target_already_alive";
        else { ScheduleSpawn = true; Result = "scheduled"; }
        break;
    }

    if (ScheduleSpawn || ScheduleDespawn) {
        Timestamp Now = GetMonotonicMilliseconds();
        Timestamp DelayMs = (Timestamp)MAX(0, Delay);
        Target->EventSpawnTimestamp = 0;
        Target->EventDespawnTimestamp = 0;
        Target->EventSourceMobIndex = Source->ID.EntityIndex;
        Target->EventActionType = EventType;
        if (ScheduleSpawn) Target->EventSpawnTimestamp = Now + DelayMs;
        else Target->EventDespawnTimestamp = Now + DelayMs;
    }

    if (World->DungeonID > 0) {
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "Dungeon mob event scheduled: dungeon=%d world=%d source_mob=%d source_species=%d target_mob=%d target_species=%d event=%s delay_ms=%d result=%s",
            World->DungeonID, World->WorldIndex, Source->ID.EntityIndex, Source->Spawn.MobSpeciesID,
            Target->ID.EntityIndex, Target->Spawn.MobSpeciesID, RTWorldMobEventName(EventType), Delay, Result);
    }
}

Void RTWorldDespawnMob(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobRef Mob
) {
    assert(World->WorldIndex == Mob->ID.WorldIndex);
    /*
    assert(Mob->State != RUNTIME_MOB_STATE_DEAD);
    assert(!Mob->IsDead);
    
    Mob->DespawnTimestamp = GetMonotonicMilliseconds();
    Mob->State = RUNTIME_MOB_STATE_DEAD;
    Mob->IsDead = true;
    */
    Mob->IsSpawned = false;
    Mob->IsDead = true;
    Mob->NextTimestamp = GetMonotonicMilliseconds() + MAX(0, Mob->Spawn.SpawnInterval);
    Bool IsChaosEntrance = RTDungeonIsChaosEntranceGate(World->DungeonID, Mob->ID.EntityIndex);
    if (Mob->Spawn.MissionGate > 0 && !IsChaosEntrance) {
        Mob->IsPermanentDeath = true;
    }

    RTDungeonEmitEvent(Runtime, World, "mob_kill", "\"mob\":%u,\"species\":%d,\"boss\":%d",
        (UInt32)Mob->ID.EntityIndex, Mob->Spawn.MobSpeciesID, Mob->Data ? Mob->Data->Boss : 0);
    RTDungeonApplyGateCollision(Runtime, World, Mob, false);
    RTDungeonApplyTimeControl(Runtime, World, Mob, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN);
    RTDungeonTimerOnMobEvent(Runtime, World, Mob, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN);

    RTRuntimeBroadcastEvent(
        Runtime,
        RUNTIME_EVENT_MOB_DESPAWN,
        World,
        kEntityNull,
        Mob->ID,
        Mob->Movement.PositionCurrent.X,
        Mob->Movement.PositionCurrent.Y
    );

    // Drops evaluated upon mob death
    if (Mob->DropOwner.Serial > 0 && !Mob->NoDrop) {
        RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Mob->DropOwner);
        Int32 ChaosChestSpecies = RTDungeonChaosArenaChestSpecies(World->DungeonID);
        /* Todo drop (mob, chefe, bau) cai na posicao de quem matou (DropOwner); se ele saiu do mapa, cai onde o mob morreu */
        Int32 DropX = Mob->Movement.PositionCurrent.X;
        Int32 DropY = Mob->Movement.PositionCurrent.Y;
        if (Character && Character->Info.Position.WorldID == World->WorldIndex) {
            DropX = Character->Movement.PositionCurrent.X;
            DropY = Character->Movement.PositionCurrent.Y;
        }
        if (Character && ChaosChestSpecies && Mob->Spawn.MobSpeciesID == ChaosChestSpecies) {
            Int32 SpawnedCount = 0;
            for (; SpawnedCount < 20; SpawnedCount++) {
                struct _RTDropResult Result = { 0 };
                if (!RTCalculateGuaranteedDungeonDrop(Runtime, World, Mob, &Result)) break;
                RTWorldItemRef Item = SpawnWorldItem(Runtime, World, Character->ID, Mob->ID, Result.ItemID,
                    Result.ItemOptions, DropX, DropY, false);
                if (!Item) break;
                Item->DurationIndex = (Int32)Result.Duration.DurationIndex;
            }
            LogMessageFormat(LOG_LEVEL_CONNECTION, "Chaos Arena chest loot: dungeon=%d species=%d count=%d/20",
                World->DungeonID, ChaosChestSpecies, SpawnedCount);
        } else if (Character) {
            if (World->DungeonID == 245 && (Mob->Data->Property == 3 || Mob->Spawn.MobSpeciesID == 681)) {
                LogMessageFormat(LOG_LEVEL_CONNECTION,
                    "Dungeon mob defeated: dungeon=%d world=%d character=%d mob=%d species=%d property=%d kill_trigger=%d hp_max=%d",
                    World->DungeonID, World->WorldIndex, Character->CharacterIndex, Mob->ID.EntityIndex,
                    Mob->Spawn.MobSpeciesID, Mob->Data->Property, Mob->Spawn.KillTriggerID,
                    (Int32)Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX]);
            }
            Int32 SpawnX = DropX;
            Int32 SpawnY = DropY;

            // 1. Quest Drop (evaluated independently so quest progression is not blocked by Alz/item rolls)
            struct _RTDropResult QuestResult = { 0 };
            if (RTCalculateQuestDrop(Runtime, World, Mob, Character, &QuestResult)) {
                SpawnWorldItem(
                    Runtime,
                    World,
                    Character->ID, Mob->ID,
                    QuestResult.ItemID,
                    QuestResult.ItemOptions,
                    SpawnX,
                    SpawnY,
                    true
                );
            }

            Timestamp Now = GetTimestamp();
            RTDungeonDataRef Dungeon = World->DungeonID > 0
                ? RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID) : NULL;
            if (!Dungeon || !Dungeon->SuppressCurrencyDrops) {
                if (World->Mandarat.Enabled && RTMandaratLegacyIsGoldRoomMob(World, Mob)) {
                    RTItem CurrencyItem = { .ID = RUNTIME_ITEM_ID_CURRENCY };
                    for (Int32 Index = 0; Index < 5; Index++) {
                        if (!SpawnWorldItem(Runtime, World, Character->ID, Mob->ID, CurrencyItem, 2000, SpawnX, SpawnY, false)) break;
                    }
                } else {
                    UInt32 BombBonus = RTCharacterGetBlessingBeadBonus(Character, BLESSING_BEAD_EFFECT_ALZ_BOMB, Now);
                    // Breaklee uses a base bomb rate of 100 per 10,000 and ten stacks.
                    /* Runas de Essencia (Ability.h): 110 soma na taxa da bomba so quando ela existe (Conta de Bencao), 109 na chance de
                       Alz e 43 na quantia, como % sobre o valor base */
                    UInt32 BombChance = BombBonus ? (UInt32)PremiumBonusApply(100, BombBonus +
                        RTCharacterSoulAbilityPercent(Runtime, Character, RUNTIME_SOUL_ABILITY_FORCE_ALZ_BOMB) +
                        (UInt32)RTCharacterAltarForce(Character, RUNTIME_SOUL_ABILITY_FORCE_ALZ_BOMB), Now, Now, 10000) : 0;
                    Bool CurrencyBomb = BombChance && !Mob->Data->IsLootChest &&
                        RandomRange(&World->Seed, 0, 9999) < BombChance;
                    /* Mesma chance de antes (rolagem 0..100 < chance, 101 valores) em centesimos, para a runa de +1% contar */
                    Int64 CurrencyRoll = RandomRange(&World->Seed, 0, 10099);
                    Int64 CurrencyChance = (Int64)ServerOptionsGet()->CurrencyDropChance *
                        (100 + (Int64)RTCharacterSoulAbilityPercent(Runtime, Character, RUNTIME_SOUL_ABILITY_FORCE_ALZ_RATE));
                    if (CurrencyBomb) {
                        Int32 Base = MAX(1, Mob->Data->Level) * 5;
                        RTItem CurrencyItem = { .ID = RUNTIME_ITEM_ID_CURRENCY };
                        for (Int32 Index = 0; Index < 10; Index++) {
                            UInt64 Amount = Base + RandomRange(&World->Seed, 1, Base);
                            if (!SpawnWorldItem(Runtime, World, Character->ID, Mob->ID, CurrencyItem, Amount, SpawnX, SpawnY, false)) break;
                        }
                    } else if (CurrencyRoll < CurrencyChance) {
                        UInt64 BaseAlz = MAX(ServerOptionsGet()->DropBaseAlzMin, Mob->Data->Level * ServerOptionsGet()->DropAlzPerMobLevel);
                        UInt64 Amount = BaseAlz * (ServerOptionsGet()->DropAlzScaleMin + RandomRange(&World->Seed, 0, (Int32)ServerOptionsGet()->DropAlzScaleRange)) / 100;
                        Amount = PremiumBonusApply(Amount, RTCharacterSoulAbilityPercent(Runtime, Character, RUNTIME_SOUL_ABILITY_FORCE_ALZ_AMOUNT) +
                            (UInt32)RTCharacterAltarForce(Character, RUNTIME_SOUL_ABILITY_FORCE_ALZ_AMOUNT), Now, Now, UINT32_MAX);
                        RTItem CurrencyItem = { .ID = RUNTIME_ITEM_ID_CURRENCY };
                        SpawnWorldItem(
                            Runtime,
                            World,
                            Character->ID, Mob->ID,
                            CurrencyItem,
                            Amount,
                            SpawnX,
                            SpawnY,
                            false
                        );
                    }
                }
            }

            // Dungeon tables carry absolute rates, so do not apply the generic 50% roll twice.
            UInt32 DropBonus = RTCharacterGetBlessingBeadBonus(Character,
                Mob->Data->IsLootChest ? BLESSING_BEAD_EFFECT_BOX_DROP : BLESSING_BEAD_EFFECT_DROP_RATE, Now);
            /* Evento Queima: Drop (mob) ou Drop de Caixa (bau), somado como a perola */
            Int32 EventDrop = Mob->Data->IsLootChest ? Runtime->Config.EventBoxDropPercent : Runtime->Config.EventDropPercent;
            if (EventDrop > 0) DropBonus += (UInt32)EventDrop;
            if (!Mob->Data->IsLootChest) DropBonus += Character->NationRewardPercent;
            /* Altar Interior, codigo 49 "Aumento da Taxa de Drop" (word 362); a taxa de caixa tem outro codigo */
            if (!Mob->Data->IsLootChest) DropBonus += (UInt32)RTCharacterAltarForce(Character, RUNTIME_ALTAR_FORCE_DROP_RATE);
            /* Chance oficial do mob (milionesimos) x [Loot] ItemDropMultiplier (decisao do usuario 15/11: oficial x5); a perola de drop
               soma por cima. Antes era um ItemChancePercent fixo (35%) para todo mob, ~17x o oficial de um mob comum. */
            Int64 OfficialChance = RTCalculateItemDropChance(World, Mob) * (Int64)ServerOptionsGet()->ItemDropMultiplier;
            if (OfficialChance > 1000000) OfficialChance = 1000000;
            UInt64 ItemChance = PremiumBonusApply((UInt64)OfficialChance, DropBonus, Now, Now, 1000000);
            Bool HasDungeonPool = RTDungeonHasDropPoolForMob(Runtime, World, Mob);
            Bool ShouldRollItem = HasDungeonPool ||
                (Mob->Spawn.PerfectDrop > 0) ||
                (UInt64)RandomRange(&World->Seed, 0, 999999) < ItemChance;
            Int32 MandaratRolls = RTMandaratLegacyChestRollCount(World, Mob);
            Int32 MaxRolls = MandaratRolls > 0
                ? MandaratRolls
                : ((Mob->Data->IsLootChest || Mob->Spawn.Type == 1) ? 3 : 1);
            for (Int32 Roll = 0; Roll < MaxRolls; Roll++) {
                struct _RTDropResult ItemResult = { 0 };
                Bool HasDrop = HasDungeonPool
                    ? RTCalculateDungeonDrop(Runtime, World, Mob, DropBonus, &ItemResult)
                    : (ShouldRollItem && RTCalculateDrop(Runtime, World, Mob, Character, &ItemResult));
                if (HasDrop && ItemResult.DropCount > 1) {
                    /* Varios itens iguais e separados (chefe da Arena: 15 a 30 Fragmentos x1), em espiral em volta do chefe */
                    Int32 Spawns = 0;
                    for (Int32 Copy = 0; Copy < ItemResult.DropCount; Copy++) {
                        Int32 Ring = 1 + Copy / 8, Side = Copy % 8;
                        static const Int8 kDX[8] = { 1, 1, 0, -1, -1, -1, 0, 1 }, kDY[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
                        RTWorldItemRef Spawned = SpawnWorldItem(Runtime, World, Character->ID, Mob->ID, ItemResult.ItemID,
                            ItemResult.ItemOptions, SpawnX + kDX[Side] * Ring, SpawnY + kDY[Side] * Ring, false);
                        if (!Spawned) break;
                        Spawned->DurationIndex = (Int32)ItemResult.Duration.DurationIndex;
                        Spawns += 1;
                    }
                    LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon multi drop: dungeon=%d world=%d species=%d item=%u count=%d/%d",
                        World->DungeonID, World->WorldIndex, Mob->Spawn.MobSpeciesID, ItemResult.ItemID.ID, Spawns, ItemResult.DropCount);
                    break; // a quantidade ja vem do DropCount; sem as rolagens extras de chefe
                } else if (HasDrop) {
                    Int32 OffsetX = (Roll == 0) ? 0 : ((Roll == 1) ? 1 : -1);
                    Int32 OffsetY = (Roll >= 2) ? 1 : 0;
                    RTWorldItemRef Spawned = SpawnWorldItem(
                        Runtime,
                        World,
                        Character->ID, Mob->ID,
                        ItemResult.ItemID,
                        ItemResult.ItemOptions,
                        SpawnX + OffsetX,
                        SpawnY + OffsetY,
                        false
                    );
                    if (Spawned) Spawned->DurationIndex = (Int32)ItemResult.Duration.DurationIndex;
                    if (Mob->Data->IsLootChest) {
                        LogMessageFormat(LOG_LEVEL_CONNECTION,
                            "Dungeon chest loot (roll %d/%d): dungeon=%d world=%d mob=%d item=%u result=%s",
                            Roll + 1, MaxRolls, World->DungeonID, World->WorldIndex, Mob->ID.EntityIndex, ItemResult.ItemID.ID,
                            Spawned ? "spawned" : "world_item_capacity");
                    }
                }
            }
        }
    }

    if (Mob->Spawn.KillTriggerID && !Mob->SuppressKillTrigger) {
        if (Mob->Spawn.KillTriggerID == 13 && RTDungeonChaosArenaChestSpecies(World->DungeonID)) {
            RTDungeonFinishChaosArenaWaves(Runtime, World, Mob);
        }
        Bool Triggered = RTDungeonTriggerEvent(Runtime, World, Mob->Spawn.KillTriggerID);
        // Breaking the respawned gate admits late arrivals without resetting the waves.
        if (Triggered && IsChaosEntrance) Mob->Spawn.KillTriggerID = 0;
        if (World->DungeonID > 0) {
            LogMessageFormat(LOG_LEVEL_CONNECTION,
                "Dungeon kill trigger: dungeon=%d world=%d mob=%d species=%d trigger=%d result=%s",
                World->DungeonID, World->WorldIndex, Mob->ID.EntityIndex, Mob->Spawn.MobSpeciesID,
                Mob->Spawn.KillTriggerID, Triggered ? "matched" : "no_match");
        }
    }

    for (Int32 EventIndex = 0; EventIndex < RUNTIME_MOB_MAX_EVENT_COUNT; EventIndex++) {
        Int32 EventType = Mob->Spawn.EventProperty[EventIndex];
        if (EventType == RUNTIME_MOB_EVENT_NONE) continue;

        RTMobRef EventMob = RTWorldGetMob(Runtime, World,
            (UInt32)Mob->Spawn.EventMobs[EventIndex]);
        if (!EventMob) {
            LogMessageFormat(LOG_LEVEL_WARNING,
                "Dungeon mob event skipped: dungeon=%d world=%d source_mob=%d target_mob=%d event=%s reason=target_missing",
                World->DungeonID, World->WorldIndex, Mob->ID.EntityIndex,
                Mob->Spawn.EventMobs[EventIndex], RTWorldMobEventName(EventType));
            continue;
        }
        RTWorldScheduleMobEvent(World, Mob, EventMob, EventType,
            Mob->Spawn.EventInterval[EventIndex]);
    }

    RTWorldIncrementQuestMobCounter(Runtime, World, Mob->Spawn.MobSpeciesID);
}

RTWorldItemRef RTWorldGetItem(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTEntity Entity,
    UInt32 EntityKey
) {
    for (Int32 Index = 0; Index < World->ItemCount; Index += 1) {
        if (World->Items[Index].ID.EntityIndex == Entity.EntityIndex &&
            World->Items[Index].EntityKey == EntityKey) {
            return &World->Items[Index];
        }
    }

    return NULL;
}

RTWorldItemRef RTWorldGetItemByEntity(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTEntity Entity
) {
    assert(Entity.WorldIndex == World->WorldIndex);
    assert(Entity.EntityType == RUNTIME_ENTITY_TYPE_ITEM);

    for (Int32 Index = 0; Index < World->ItemCount; Index += 1) {
        if (World->Items[Index].ID.EntityIndex == Entity.EntityIndex) {
            return &World->Items[Index];
        }
    }

    return NULL;
}

RTWorldItemRef RTWorldSpawnItem(
    RTRuntimeRef Runtime, RTWorldRef World, RTEntity Owner, RTItem ItemID, UInt64 ItemOptions, Int32 X, Int32 Y
) {
    return SpawnWorldItem(Runtime, World, Owner, kEntityNull, ItemID, ItemOptions, X, Y, false);
}

static RTWorldItemRef SpawnWorldItem(
    RTRuntimeRef Runtime, RTWorldRef World, RTEntity SourceID, RTEntity DropSource,
    RTItem ItemID, UInt64 ItemOptions, Int32 X, Int32 Y, Bool IsQuestDrop
) {
    if (World->ItemCount >= RUNTIME_MEMORY_MAX_ITEM_COUNT) {
        RTWorldDespawnItem(
            Runtime,
            World,
            &World->Items[0]
        );
    }

    RTWorldItemRef Item = &World->Items[World->ItemCount];
    memset(Item, 0, sizeof(struct _RTWorldItem));

    Item->ID = RTRuntimeCreateEntity(
        Runtime,
        World->WorldIndex,
        RUNTIME_ENTITY_TYPE_ITEM
    );
    Item->EntityKey = RandomRange(&World->Seed, 0, UINT16_MAX);
    Item->Index = World->ItemCount;
    Item->Item = ItemID;
    Item->ItemOptions = ItemOptions;
    Item->X = X;
    Item->Y = Y;
    Item->Timestamp = GetMonotonicMilliseconds();
    Item->Owner = SourceID;
    Item->IsQuestDrop = IsQuestDrop;
    if (SourceID.EntityType == RUNTIME_ENTITY_TYPE_CHARACTER) {
        RTCharacterRef Char = RTRuntimeGetCharacter(Runtime, SourceID);
        if (Char) {
            Item->CharacterIndex = Char->CharacterIndex;
            Item->PartyID = Char->PartyID;
        }
    }
    Item->OwnershipExpiration = Item->Timestamp + RUNTIME_DROP_OWNERSHIP_TIMEOUT;
    World->ItemCount += 1;

    RTEventData EventData = { 0 };
    EventData.ItemSpawn.Entity = Item->ID;
    EventData.ItemSpawn.ItemOptions = Item->ItemOptions;
    EventData.ItemSpawn.ItemID = Item->Item.Serial;
    EventData.ItemSpawn.X = Item->X;
    EventData.ItemSpawn.Y = Item->Y;
    EventData.ItemSpawn.UniqueKey = Item->EntityKey;
    EventData.ItemSpawn.DropSource = DropSource;

    RTRuntimeBroadcastEventData(
        Runtime,
        RUNTIME_EVENT_ITEM_SPAWN,
        World,
        SourceID,
        Item->ID,
        Item->X,
        Item->Y,
        EventData
    );

    return Item;
}

Void RTWorldDespawnLootedItem(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTWorldItemRef Item,
    RTEntity Collector
) {
    assert(World->WorldIndex == Item->ID.WorldIndex);

    /* Painel de ondas: item coletado (nao o que some sozinho) soma no contador, ex. Fragmento do Caos na Arena do Caos Eterno */
    if (Collector.Serial && World->DungeonID > 0) {
        RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Item->Item.ID);
        Int32 Count = ItemData && ItemData->MaxStackSize > 1 ? (Int32)MIN(UINT16_MAX, MAX(1, Item->ItemOptions)) : 1;
        RTDungeonTimerAddItem(Runtime, World, (UInt32)Item->Item.ID, Count);
    }

    for (Int32 Index = 0; Index < World->ItemCount; Index++) {
        if (World->Items[Index].ID.EntityIndex == Item->ID.EntityIndex &&
            World->Items[Index].EntityKey == Item->EntityKey) {
            RTRuntimeBroadcastEvent(
                Runtime,
                RUNTIME_EVENT_ITEM_DESPAWN,
                World,
                Collector,
                Item->ID,
                Item->X,
                Item->Y
            );

            RTRuntimeDeleteEntity(Runtime, Item->ID);
            Int32 TailLength = World->ItemCount - Index - 1;
            if (TailLength > 0) {
                memmove(&World->Items[Index], &World->Items[Index + 1], sizeof(struct _RTWorldItem) * TailLength);
            }

            World->ItemCount -= 1;
            break;
        }
    }
}

Void RTWorldDespawnItem(RTRuntimeRef Runtime, RTWorldRef World, RTWorldItemRef Item) {
    RTWorldDespawnLootedItem(Runtime, World, Item, kEntityNull);
}

Bool RTWorldIsTileColliding(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    Int32 X,
    Int32 Y,
    UInt32 CollisionMask
) {
    if (X < 0 || X >= RUNTIME_WORLD_SIZE || Y < 0 || Y >= RUNTIME_WORLD_SIZE) {
        return true;
    }

    return (World->Tiles[X + Y * RUNTIME_WORLD_SIZE] & CollisionMask) > 0;
}

Bool RTWorldIsTownTile(
    RTWorldRef World,
    Int32 X,
    Int32 Y
) {
    if (!World || !World->TownTiles) return false;
    if (X < 0 || X >= RUNTIME_WORLD_SIZE || Y < 0 || Y >= RUNTIME_WORLD_SIZE) return false;
    return (World->TownTiles[X + Y * RUNTIME_WORLD_SIZE] & RUNTIME_WORLD_TILE_TOWN) != 0;
}

Bool RTWorldTraceMovement(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    Int32 StartX,
    Int32 StartY,
    Int32 EndX,
    Int32 EndY,
    Int32* ResultX,
    Int32* ResultY,
    UInt32 CollisionMask,
    UInt32 IgnoreMask
) {
    if (ResultX) *ResultX = StartX;
    if (ResultY) *ResultY = StartY;
    if (!World || !World->Tiles || StartX < 0 || StartY < 0 || EndX < 0 || EndY < 0 ||
        StartX >= RUNTIME_WORLD_SIZE || StartY >= RUNTIME_WORLD_SIZE ||
        EndX >= RUNTIME_WORLD_SIZE || EndY >= RUNTIME_WORLD_SIZE) return false;

    // Traverse the segment between tile centers, including the actual destination.
    Int32 DX = ABS(EndX - StartX), DY = ABS(EndY - StartY);
    Int32 StepX = EndX > StartX ? 1 : -1, StepY = EndY > StartY ? 1 : -1;
    Int32 X = StartX, Y = StartY, IX = 0, IY = 0;
    while (IX < DX || IY < DY) {
        Int32 CrossX = (2 * IX + 1) * DY;
        Int32 CrossY = (2 * IY + 1) * DX;
        if (CrossX <= CrossY) { X += StepX; IX++; }
        if (CrossY <= CrossX) { Y += StepY; IY++; }
        if (CrossX == CrossY &&
            RTWorldIsTileColliding(Runtime, World, X - StepX, Y, CollisionMask) &&
            RTWorldIsTileColliding(Runtime, World, X, Y - StepY, CollisionMask)) return false;
        if (RTWorldIsTileColliding(Runtime, World, X, Y, CollisionMask) &&
            (!IgnoreMask || !RTWorldIsTileColliding(Runtime, World, X, Y, IgnoreMask))) return false;
        if (ResultX) *ResultX = X;
        if (ResultY) *ResultY = Y;
    }

    return true;
}

Void RTWorldIncrementQuestMobCounter(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    UInt32 MobSpeciesID
) {
    if (World->Type != RUNTIME_WORLD_TYPE_DUNGEON && World->Type != RUNTIME_WORLD_TYPE_QUEST_DUNGEON) return;

    Bool Advanced = false;
    for (Int32 Index = 0; Index < World->MissionMobCount; Index++) {
        if (World->MissionMobs[Index].MobID != MobSpeciesID) continue;
        if (World->MissionMobs[Index].Count >= World->MissionMobs[Index].MaxCount) continue;
        World->MissionMobs[Index].Count += 1;
        Advanced = true;

        RTEventData EventData = { 0 };
        EventData.QuestDungeonMissionStatus.CountType = 1; // QCNT_MOBS
        EventData.QuestDungeonMissionStatus.Count = (UInt8)World->MissionMobs[Index].Count;
        EventData.QuestDungeonMissionStatus.MobSpeciesID = (UInt16)MobSpeciesID;

        RTRuntimeBroadcastEventData(
            Runtime,
            RUNTIME_EVENT_QUEST_DUNGEON_MISSION_MOB_STATUS,
            World,
            kEntityNull,
            kEntityNull,
            -1,
            -1,
            EventData
        );
    }

    // An unrelated kill must not advance an empty, dialogue, or item-driven pattern.
    if (Advanced && RTDungeonIsPatternPartCompleted(Runtime, World)) {
        RTDungeonStartNextPatternPart(Runtime, World);
    }
}

Void RTWorldOpenPartyQuest(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    UInt16 QuestIndex,
    UInt8 QuestSlotIndex
) {
    if (!World || (World->Type != RUNTIME_WORLD_TYPE_DUNGEON && World->Type != RUNTIME_WORLD_TYPE_QUEST_DUNGEON)) return;

    for (Int32 i = 0; i < World->PartyQuestCount; i++) {
        if (World->PartyQuests[i].Active && World->PartyQuests[i].QuestIndex == QuestIndex) {
            return;
        }
    }

    Int32 Slot = -1;
    for (Int32 i = 0; i < World->PartyQuestCount; i++) {
        if (!World->PartyQuests[i].Active) {
            Slot = i;
            break;
        }
    }
    if (Slot == -1) {
        if (World->PartyQuestCount < RUNTIME_DUNGEON_MAX_PARTY_QUESTS) {
            Slot = World->PartyQuestCount++;
        } else {
            Slot = 0;
        }
    }

    World->PartyQuests[Slot].QuestIndex = QuestIndex;
    World->PartyQuests[Slot].QuestSlotIndex = QuestSlotIndex;
    World->PartyQuests[Slot].Active = true;
    World->PartyQuests[Slot].Completed = false;
    RTDungeonEmitEvent(Runtime, World, "party_quest_open", "\"quest\":%u", (UInt32)QuestIndex);

    RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, QuestIndex);
    if (Quest) {
        World->PartyQuests[Slot].ObjectiveCount = (UInt8)MIN(Quest->MissionMobCount, RUNTIME_MAX_QUEST_COUNTER_COUNT);
        for (Int32 i = 0; i < World->PartyQuests[Slot].ObjectiveCount; i++) {
            World->PartyQuests[Slot].Objectives[i].MobSpeciesID = (UInt16)Quest->MissionMobs[i].Value[0];
            World->PartyQuests[Slot].Objectives[i].MaxCount = (UInt16)Quest->MissionMobs[i].Value[1];
            World->PartyQuests[Slot].Objectives[i].Count = 0;
        }
        if (World->PartyQuests[Slot].ObjectiveCount == 0) {
            World->PartyQuests[Slot].Completed = true;
        }
    } else {
        World->PartyQuests[Slot].ObjectiveCount = 0;
    }
}

Bool RTWorldIncrementPartyQuestMobCounter(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    UInt32 MobSpeciesID,
    UInt16* OutQuestIndex,
    Bool* OutJustCompleted
) {
    if (!World || (World->Type != RUNTIME_WORLD_TYPE_DUNGEON && World->Type != RUNTIME_WORLD_TYPE_QUEST_DUNGEON)) return false;

    // 1. Try active party quests in this world instance
    for (Int32 i = 0; i < World->PartyQuestCount; i++) {
        if (!World->PartyQuests[i].Active) continue;

        for (Int32 obj = 0; obj < World->PartyQuests[i].ObjectiveCount; obj++) {
            if (World->PartyQuests[i].Objectives[obj].MobSpeciesID == (UInt16)MobSpeciesID) {
                if (World->PartyQuests[i].Objectives[obj].Count < World->PartyQuests[i].Objectives[obj].MaxCount) {
                    World->PartyQuests[i].Objectives[obj].Count++;

                    Bool AllDone = true;
                    for (Int32 k = 0; k < World->PartyQuests[i].ObjectiveCount; k++) {
                        if (World->PartyQuests[i].Objectives[k].Count < World->PartyQuests[i].Objectives[k].MaxCount) {
                            AllDone = false;
                            break;
                        }
                    }
                    if (AllDone && !World->PartyQuests[i].Completed) {
                        World->PartyQuests[i].Completed = true;
                        if (OutJustCompleted) *OutJustCompleted = true;
                    }

                    RTDungeonEmitEvent(Runtime, World, "party_quest_progress",
                        "\"quest\":%u,\"species\":%u,\"count\":%u,\"max\":%u,\"completed\":%d",
                        (UInt32)World->PartyQuests[i].QuestIndex, MobSpeciesID,
                        (UInt32)World->PartyQuests[i].Objectives[obj].Count,
                        (UInt32)World->PartyQuests[i].Objectives[obj].MaxCount, World->PartyQuests[i].Completed ? 1 : 0);
                    if (OutQuestIndex) *OutQuestIndex = World->PartyQuests[i].QuestIndex;
                    return true;
                }
            }
        }
    }

    // 2. Fallback: Search all loaded Party Quests for this mob species in this dungeon
    for (Int32 q = 0; q < Runtime->QuestDataCount; q++) {
        RTQuestDataRef Quest = &Runtime->QuestData[q];
        if (Quest->Party != 1) continue;

        for (Int32 m = 0; m < Quest->MissionMobCount; m++) {
            if (Quest->MissionMobs[m].Value[0] == (Int32)MobSpeciesID) {
                /* A quest already in this instance (objective done, or closed) must not be reopened: that recursed
                   forever once the kill objective was full (SIGSEGV in world2/world4). */
                Bool Known = false;
                for (Int32 i = 0; i < World->PartyQuestCount; i++) {
                    if (World->PartyQuests[i].QuestIndex == (UInt16)Quest->ID) { Known = true; break; }
                }
                if (Known) break;
                // Auto-register party quest in this world instance
                RTWorldOpenPartyQuest(Runtime, World, (UInt16)Quest->ID, 0);
                // Now increment it
                return RTWorldIncrementPartyQuestMobCounter(Runtime, World, MobSpeciesID, OutQuestIndex, OutJustCompleted);
            }
        }
    }

    return false;
}

Void RTWorldClosePartyQuest(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    UInt16 QuestIndex
) {
    if (!World) return;
    for (Int32 i = 0; i < World->PartyQuestCount; i++) {
        if (World->PartyQuests[i].QuestIndex == QuestIndex) {
            if (World->PartyQuests[i].Active) {
                RTDungeonEmitEvent(Runtime, World, "party_quest_close", "\"quest\":%u", (UInt32)QuestIndex);
            }
            World->PartyQuests[i].Active = false;
        }
    }
}

Void RTWorldSetMobTable(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobTableRef MobTable
) {
    for (Int32 Index = 0; Index < World->MobTable.Count; Index += 1) {
        RTMobRef Mob = &World->MobTable.Mobs[Index];
        if (!Mob->IsDead) {
            Mob->IsDead = true;

            RTRuntimeBroadcastEvent(
                Runtime,
                RUNTIME_EVENT_MOB_DESPAWN,
                World,
                kEntityNull,
                Mob->ID,
                Mob->Movement.PositionCurrent.X,
                Mob->Movement.PositionCurrent.Y
            );
        }
    }

    RTMobTableCopy(&World->MobTable, MobTable);

    for (Int32 Index = 0; Index < World->MobTable.Count; Index += 1) {
        World->MobTable.Mobs[Index].ID.WorldIndex = World->WorldIndex;
    }
}
