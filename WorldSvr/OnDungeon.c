#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "DailyDungeon.h"
#include "GuildTreasureBP.h"
#include "DungeonHold.h"
#include "AuraMode.h"
#include "BattleMode.h"
#include "CharacterTimers.h"
#include "SpecialDungeon.h"
#include "RuntimeLib/Mob.h"
#include "RuntimeLib/Inventory.h"

static RTWorldRef GetQuestDungeon(RTRuntimeRef Runtime, RTCharacterRef Character) {
    if (!Character) return NULL;
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!World || World->DungeonID <= 0 || (World->Type != RUNTIME_WORLD_TYPE_DUNGEON &&
        World->Type != RUNTIME_WORLD_TYPE_QUEST_DUNGEON)) return NULL;
    return World;
}

static Void LogDungeonPhase(ClientContextRef Client, CString Phase, RTWorldRef World, CString Reason) {
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Dungeon phase: account=%d character=%d phase=%s dungeon=%d world=%d reason=%s",
        Client->Account.AccountID, Client->CharacterDatabaseID, Phase,
        World ? World->DungeonID : 0, World ? World->WorldIndex : 0, Reason);
}

static Void LogDungeonSpawnSnapshot(ClientContextRef Client, RTWorldRef World, RTCharacterRef Character) {
    if (!World || World->DungeonID != 245) return;

    Int32 DefaultCount = 0;
    Int32 SpawnedCount = 0;
    Int32 AliveCount = 0;
    Int32 BossDefinitionCount = 0;
    Int32 BossDefaultCount = 0;
    Int32 BossSpawnedCount = 0;
    Int32 BossAliveCount = 0;
    Int32 ObjectiveSpecies = World->MissionMobCount > 0 ? World->MissionMobs[0].MobID : 0;
    Int32 ObjectiveDefinitionCount = 0;
    Int32 ObjectiveSpawnedCount = 0;
    Int32 ObjectiveAliveCount = 0;

    for (Int32 Index = 0; Index < World->MobTable.Count; Index++) {
        RTMobRef Mob = &World->MobTable.Mobs[Index];
        Bool Alive = RTMobIsAlive(Mob);
        if (Mob->Spawn.SpawnDefault) DefaultCount++;
        if (Mob->IsSpawned) SpawnedCount++;
        if (Alive) AliveCount++;

        if (Mob->Spawn.MobSpeciesID == 646) {
            BossDefinitionCount++;
            if (Mob->Spawn.SpawnDefault) BossDefaultCount++;
            if (Mob->IsSpawned) BossSpawnedCount++;
            if (Alive) BossAliveCount++;
        }

        if (ObjectiveSpecies > 0 && Mob->Spawn.MobSpeciesID == ObjectiveSpecies) {
            ObjectiveDefinitionCount++;
            if (Mob->IsSpawned) ObjectiveSpawnedCount++;
            if (Alive) ObjectiveAliveCount++;
        }
    }

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Dungeon spawn snapshot: account=%d character=%d dungeon=%d world=%d pattern_part=%d characters=%d mob_defs=%d defaults=%d spawned=%d alive=%d objective_species=%d objective_defs=%d objective_spawned=%d objective_alive=%d boss_species=646 boss_defs=%d boss_defaults=%d boss_spawned=%d boss_alive=%d position=(%d,%d)",
        Client->Account.AccountID, Client->CharacterDatabaseID, World->DungeonID, World->WorldIndex,
        World->PatternPartIndex, World->CharacterCount, World->MobTable.Count, DefaultCount,
        SpawnedCount, AliveCount, ObjectiveSpecies, ObjectiveDefinitionCount, ObjectiveSpawnedCount,
        ObjectiveAliveCount, BossDefinitionCount, BossDefaultCount, BossSpawnedCount, BossAliveCount,
        (Int32)Character->Movement.PositionCurrent.X, (Int32)Character->Movement.PositionCurrent.Y);
}

CLIENT_PROCEDURE_BINDING(ENTER_DUNGEON_GATE) {
    if (Packet->Signature.Length < sizeof(*Packet) ||
        !(Client->Flags & CLIENT_FLAGS_CHARACTER_INDEX_LOADED) || Client->Account.AccountID < 1) return;
    Client->LocomotivaGateDeadline = 0;

    S2C_DATA_ENTER_DUNGEON_GATE* Response = PacketInit(S2C_DATA_ENTER_DUNGEON_GATE);
    Response->Command = S2C_ENTER_DUNGEON_GATE;
    Response->DungeonID = Packet->DungeonID;
    Response->Unknown1 = Packet->Unknown1;
    Response->NpcID = Packet->NpcID;
    Response->Unknown3 = Packet->Unknown3;
    Response->Unknown4 = Packet->Unknown4;
    Response->WorldID = Packet->WorldID;
    Response->Unknown5 = Packet->Unknown5;
    Response->DungeonBoostLevel = Packet->DungeonBoostLevel;

    RTWorldRef World = RTRuntimeGetWorldByID(Runtime, Packet->WorldID);
    RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, Packet->DungeonID);
    RTWorldRef HeldWorld = Character
        ? RTRuntimeFindHeldDungeon(Runtime, Character, Packet->DungeonID, GetMonotonicMilliseconds())
        : NULL;
    Int32 Completed = Character && DungeonData
        ? DungeonDailyCompleted(Client->CharacterDatabaseID, Packet->DungeonID) : DUNGEON_DAILY_UNAVAILABLE;
    if (HeldWorld) {
        Response->Result = World && DungeonData && Character ? 1 : 0;
        if (Response->Result) {
            /* Calabouco em andamento: nao consome nem cobra nova entrada ao reentrar */
            Character->DungeonEntryItemSlotIndex = -1;
            Response->Unknown4 = (UInt32)-1;
        }
    } else {
        Int32 DailyLimit = SpecialDungeonGetDailyLimit(Packet->DungeonID);
        Response->Result = World && DungeonData && Character &&
            (Character->TestBotGM || (RTDungeonMeetsEntryRequirements(Character, DungeonData) &&
             Completed >= 0 && Completed < DailyLimit &&
             DungeonDailyRemainingPlaytime(Runtime, Character, Client->CharacterDatabaseID, Packet->DungeonID) != 0));
    }
    if (Response->Result && Character) Character->DungeonBoostRequest = Packet->DungeonBoostLevel;
    if (Response->Result && Client->ClientVersion == 681 && Character &&
        Character->Info.Position.WorldID == LOCOMOTIVA_PILOT_PORTAL_WORLD_ID &&
        Packet->DungeonID == LOCOMOTIVA_PILOT_DUNGEON_ID &&
        Packet->WorldID == LOCOMOTIVA_PILOT_WORLD_ID &&
        Packet->NpcID == LOCOMOTIVA_PILOT_PORTAL_NPC_ID &&
        Packet->DungeonBoostLevel == 0 && Packet->Unknown4 >= 0 &&
        RTLocomotivaPilotEnabled()) {
        Client->LocomotivaGateDeadline = GetMonotonicMilliseconds() + 10000;
    }

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Dungeon gate: account=%d character=%d connection=%d dungeon=%u world=%u npc=%u result=%u",
        Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID, (UInt32)Packet->DungeonID,
        (UInt32)Packet->WorldID, (UInt32)Packet->NpcID, (UInt32)Response->Result);
    return SocketSend(Socket, Connection, Response);
}

static Void SendDungeonTimer(SocketRef Socket, SocketConnectionRef Connection, RTWorldRef World, RTDungeonDataRef Dungeon) {
    UInt64 Duration = (UInt64)MAX(0, Dungeon->MissionTimeout) * 1000;
    Timestamp Now = GetMonotonicMilliseconds();
    Timestamp Deadline = World->DungeonDeadline;
    if (!Deadline && World->DungeonStartedAt) Deadline = World->DungeonStartedAt + Duration;
    UInt64 Remaining = Deadline && Deadline != UINT64_MAX ? (Deadline > Now ? Deadline - Now : 0) : Duration;
    S2C_DATA_QUEST_DUNGEON_SPAWN* Response = PacketInit(S2C_DATA_QUEST_DUNGEON_SPAWN);
    Response->Command = S2C_QUEST_DUNGEON_SPAWN;
    Response->DungeonTimeout1 = (UInt32)MIN(Duration, UINT32_MAX);
    Response->DungeonTimeout2 = (UInt32)MIN(Remaining, UINT32_MAX);
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(QUEST_DUNGEON_START) {
    if (!(Client->Flags & CLIENT_FLAGS_CHARACTER_INDEX_LOADED) || Client->Account.AccountID < 1) return;
    RTWorldRef World = GetQuestDungeon(Runtime, Character);
    LogDungeonPhase(Client, "start", World, World ? "accepted" : "no_instance");
    if (!World) return;

    S2C_DATA_QUEST_DUNGEON_START* Response = PacketInit(S2C_DATA_QUEST_DUNGEON_START);
    Response->Command = S2C_QUEST_DUNGEON_START;
    Bool Resume = World->Active && !World->Closed;
    if (Resume) {
        DungeonHoldClear(Client->CharacterDatabaseID); /* voltou para a instancia guardada: some o aviso */
        Timestamp Now = GetMonotonicMilliseconds();
        Int32 ActiveMode = AuraModeActiveSkill(Character);
        if (!ActiveMode) ActiveMode = BattleModeActiveSkill(Character);
        if (ActiveMode) ServerCancelCharacterMode(Server, Client, Character, ActiveMode, Now);
        CharacterTimersApplyDungeonReentryCooldowns(Runtime, Character, Now);
        if (Client->ClientVersion == 681) CharacterTimersSendBuffList(Server, Connection, Character, Now);
    }
    Response->Unknown1 = Resume;
    SocketSend(Socket, Connection, Response);
    if (Resume) {
        RTDungeonDataRef Dungeon = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
        if (Dungeon) SendDungeonTimer(Socket, Connection, World, Dungeon);
        ServerBroadcastMobListToClient(Server, Client);
    }
}

/* Pausar Calabouco: so solo (msg 1524) e sem Tecnica Combo (msg 1523); o cliente ja barra esses casos, o servidor responde 1.
   A retomada nao reenvia o temporizador (o oficial nao reenvia: o cliente para o proprio relogio enquanto a janela esta aberta). */
CLIENT_PROCEDURE_BINDING(DUNGEON_PAUSE) {
    if (!(Client->Flags & CLIENT_FLAGS_CHARACTER_INDEX_LOADED) || Client->Account.AccountID < 1) return;
    RTWorldRef World = GetQuestDungeon(Runtime, Character);
    Int32 Result = RUNTIME_DUNGEON_PAUSE_FAILED;
    if (World && !Client->PartyID && !Character->ComboLastActionTimestamp) {
        Result = RTDungeonPause(Runtime, World, GetMonotonicMilliseconds());
    }
    S2C_DATA_DUNGEON_PAUSE* Response = PacketInit(S2C_DATA_DUNGEON_PAUSE);
    Response->Command = S2C_DUNGEON_PAUSE;
    Response->Result = (UInt32)Result;
    SocketSend(Socket, Connection, Response);
    LogDungeonPhase(Client, "pause", World, Result == RUNTIME_DUNGEON_PAUSE_OK ? "paused" :
        Result == RUNTIME_DUNGEON_PAUSE_COOLDOWN ? "cooldown" : "refused");
}

CLIENT_PROCEDURE_BINDING(DUNGEON_RESUME) {
    if (!(Client->Flags & CLIENT_FLAGS_CHARACTER_INDEX_LOADED) || Client->Account.AccountID < 1) return;
    RTWorldRef World = GetQuestDungeon(Runtime, Character);
    Bool Resumed = World && RTDungeonResume(Runtime, World, GetMonotonicMilliseconds());
    S2C_DATA_DUNGEON_RESUME* Response = PacketInit(S2C_DATA_DUNGEON_RESUME);
    Response->Command = S2C_DUNGEON_RESUME;
    SocketSend(Socket, Connection, Response);
    LogDungeonPhase(Client, "resume", World, Resumed ? "resumed" : "not_paused");
}

CLIENT_PROCEDURE_BINDING(QUEST_DUNGEON_SPAWN) {
    if (Packet->Signature.Length < sizeof(*Packet) ||
        !(Client->Flags & CLIENT_FLAGS_CHARACTER_INDEX_LOADED) || Client->Account.AccountID < 1) return;
    RTWorldRef World = GetQuestDungeon(Runtime, Character);
    if (!World) return LogDungeonPhase(Client, "spawn", NULL, "no_instance");
    RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    if (!DungeonData) return LogDungeonPhase(Client, "spawn", World, "missing_definition");
    Bool ConsumeEntry = !World->Active && DungeonData->RemoveItem && DungeonData->EntryItem.ID && !Character->TestBotGM;
    if (!Packet->IsActive && (World->Active || ConsumeEntry)) return;
    if (!World->Active && !Character->TestBotGM) {
        Int32 Completed = DungeonDailyCompleted(Client->CharacterDatabaseID, World->DungeonID);
        Int32 DailyLimit = SpecialDungeonGetDailyLimit(World->DungeonID);
        if (Completed < 0 || Completed >= DailyLimit) {
            return LogDungeonPhase(Client, "spawn", World, Completed < 0 ? "daily_count_unavailable" : "daily_limit");
        }
        if (DungeonDailyRemainingPlaytime(Runtime, Character, Client->CharacterDatabaseID, World->DungeonID) == 0) {
            return LogDungeonPhase(Client, "spawn", World, "daily_playtime_unavailable");
        }
    }
    RTItemSlotRef Entry = NULL;
    if (ConsumeEntry) {
        Int32 SlotIndex = Character->DungeonEntryItemSlotIndex;
        if (SlotIndex >= 0 && SlotIndex < RUNTIME_INVENTORY_TOTAL_SIZE) {
            Entry = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex);
        }
        if (!Entry || Entry->Item.Serial != Character->DungeonEntryItemSerial ||
            Entry->ItemOptions != Character->DungeonEntryItemOptions ||
            Entry->ItemDuration.Serial != Character->DungeonEntryItemDurationSerial ||
            RTItemDurationIsExpired(Entry->ItemDuration, GetTimestamp())) {
            return LogDungeonPhase(Client, "spawn", World, "entry_item_changed");
        }
    }
    if (!RTDungeonStart(Runtime, World)) return LogDungeonPhase(Client, "spawn", World, "start_refused");
    if (Entry) {
        Int32 SlotIndex = Entry->SlotIndex;
        RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Entry->Item.ID);
        if (ItemData && ItemData->MaxStackSize > 1 &&
            Entry->ItemOptions > 1 && Entry->ItemOptions <= (UInt64)ItemData->MaxStackSize) {
            Entry->ItemOptions -= 1;
        } else {
            RTInventoryClearSlot(Runtime, &Character->InventoryInfo, SlotIndex);
        }
        Character->DungeonEntryItemSlotIndex = -1;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "Dungeon entry item consumed: account=%d character=%d dungeon=%d slot=%d count=1",
            Client->Account.AccountID, Client->CharacterDatabaseID, World->DungeonID, SlotIndex);
    }

    LogDungeonPhase(Client, "spawn", World, "accepted");
    SendDungeonTimer(Socket, Connection, World, DungeonData);

    // Acknowledge the dungeon spawn before emitting the initial mob packets.
    // Some EP42 clients discard mob notifications that arrive before this response.
    RTWorldUpdate(Runtime, World);
    LogDungeonSpawnSnapshot(Client, World, Character);
    return;
}

CLIENT_PROCEDURE_BINDING(QUEST_DUNGEON_END) {
    if (!(Client->Flags & CLIENT_FLAGS_CHARACTER_INDEX_LOADED) || Client->Account.AccountID < 1) return;
    RTWorldRef World = GetQuestDungeon(Runtime, Character);
    Int32 ElapsedSeconds = 0;
    Int32 Completed = DUNGEON_DAILY_UNAVAILABLE;
    CString Reason = World ? "objectives_pending" : "no_instance";
    if (World && RTDungeonCanEnd(Runtime, World)) {
        Timestamp Now = GetMonotonicMilliseconds();
        if (World->DungeonStartedAt && Now >= World->DungeonStartedAt) {
            ElapsedSeconds = (Int32)MIN((Now - World->DungeonStartedAt) / 1000, INT32_MAX);
        }
        Completed = DungeonDailyFinish(World, Client->CharacterDatabaseID, ElapsedSeconds);
        Reason = Completed >= 0 ? "completed" :
            (Completed == DUNGEON_DAILY_LIMIT_REACHED ? "daily_limit" : "daily_count_unavailable");
        if (Completed >= 0) {
            Character->DungeonDiceAvailable = true;
            RTDungeonComplete(Runtime, World);
            RTCharacterIncrementQuestDungeonCounter(Runtime, Character, World->DungeonID);
            RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
            if (DungeonData && DungeonData->RewardDP > 0) {
                Character->Info.Resource.DP = MIN(10000, Character->Info.Resource.DP + DungeonData->RewardDP);
                Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
                Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;

                S2C_DATA_NFY_CHANGE_DP* Notification = PacketInit(S2C_DATA_NFY_CHANGE_DP);
                Notification->Command = S2C_NFY_CHANGE_DP;
                Notification->DP = Character->Info.Resource.DP;
                Notification->DPDuration = (Character->Info.Resource.DP > 0) ? ((UInt64)GetTimestamp() + 86400ULL) : 0ULL;
                SocketSend(Socket, Connection, Notification);
            }
            LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon daily completed: character=%d dungeon=%d count=%d elapsed_seconds=%d dp=%d",
                Client->CharacterDatabaseID, World->DungeonID, Completed, ElapsedSeconds, DungeonData ? DungeonData->RewardDP : 0);
        }
    }
    Bool Success = Completed >= 0;
    LogDungeonPhase(Client, "end", World, Reason);
    if (Success && Client->ClientVersion == 681) {
        SendDungeonRewardProgress(Socket, Connection, Runtime, World->DungeonID, Completed);
        if (Completed >= 1) {
            DungeonDailyRewardOnComplete(Server, Client, Character, World->DungeonID, Completed);
        }
        extern Void LegacyTicketOnDungeonComplete(RTCharacterRef Character, Int32 DungeonID);
        LegacyTicketOnDungeonComplete(Character, World->DungeonID);
        GuildTreasureBPOnDungeonComplete(Server, Socket, Connection, Client, Character, World->DungeonID, World->DungeonCompletionID);
        SpecialDungeonOnComplete(Server, Socket, Connection, Client, Character, World, ElapsedSeconds);
    }

    if (Success && Client->ClientVersion == 681) {
        /* Official EP42 end (capture 08/11, 4104): 2521 arrives before 291/294 with a 23 byte body
           (11, completed today, 0, 0x0308, 0, 0 0 0); with it the client asks the SP dice (2169) on its own and
           shows the dice together with Leave/Stay. Only the completed-today field is ours. */
        S2C_DATA_NFY_DUNGEON_COMPLETE_INFO* Complete = PacketInit(S2C_DATA_NFY_DUNGEON_COMPLETE_INFO);
        Complete->Command = S2C_NFY_DUNGEON_COMPLETE_INFO;
        static const UInt8 OfficialBody[23] = { 0x0b, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0x08, 0x03, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
        if (sizeof(*Complete) < 6 + sizeof(OfficialBody)) PacketAppendMemory(6 + sizeof(OfficialBody) - sizeof(*Complete));
        UInt8* Body = (UInt8*)Complete + 6;
        memcpy(Body, OfficialBody, sizeof(OfficialBody));
        UInt32 Today = (UInt32)MAX(Completed, 0);
        memcpy(Body + 4, &Today, sizeof(Today));
        SocketSend(Socket, Connection, Complete);
    }

    S2C_DATA_QUEST_DUNGEON_END* Response = PacketInit(S2C_DATA_QUEST_DUNGEON_END);
    Response->Command = S2C_QUEST_DUNGEON_END;
    Response->Unknown1 = Success;
    Response->Result = Success;
    SocketSend(Socket, Connection, Response);
    if (!World) return;

    S2C_DATA_NFY_QUEST_DUNGEON_END* Notification = PacketInit(S2C_DATA_NFY_QUEST_DUNGEON_END);
    Notification->Command = S2C_NFY_QUEST_DUNGEON_END;
    Notification->CharacterIndex = Client->CharacterIndex;
    Notification->Result = Success ? 1 : 0;
    Notification->Cause = 0;
    if (Client->ClientVersion == 681) {
        UInt32 Time = (UInt32)ElapsedSeconds;
        PacketAppendMemoryCopy(&Time, sizeof(Time));
    }
    BroadcastToWorld(Server, World, kEntityNull, -1, -1, Notification);

    if (Success && Client->ClientVersion != 681) {
        S2C_DATA_NFY_DUNGEON_COMPLETE_INFO* Complete = PacketInit(S2C_DATA_NFY_DUNGEON_COMPLETE_INFO);
        Complete->Command = S2C_NFY_DUNGEON_COMPLETE_INFO;
        SocketSend(Socket, Connection, Complete);
    }
}

CLIENT_PROCEDURE_BINDING(ATTACK_BOSS_MOB) {
    if (!Character) goto error;

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!World) goto error;

    RTMobRef Mob = RTWorldGetMobByID(Runtime, World, Packet->Entity);
    if (World->Mandarat.Enabled) {
        RTMandaratLegacyOnTriggerEntity(Runtime, World, Packet->Entity);
    } else if (Mob && ((Mob->Data && Mob->Data->Boss == 2) || Mob->Spawn.MobSpeciesID == 646) && RTMobIsAlive(Mob)) {
        RTWorldDespawnMob(Runtime, World, Mob);
    }

    S2C_DATA_ATTACK_BOSS_MOB* Response = PacketInit(S2C_DATA_ATTACK_BOSS_MOB);
    Response->Command = S2C_ATTACK_BOSS_MOB;
    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}

enum { DUNGEON_DICE_MAX_BARS = 7, DUNGEON_DICE_SP_PER_BAR = 5000 };

CLIENT_PROCEDURE_BINDING(DUNGEON_DICE_ROLL) {
    if (!Character) return;
    S2C_DATA_DUNGEON_DICE_ROLL* Response = PacketInit(S2C_DATA_DUNGEON_DICE_ROLL);
    Response->Command = S2C_DUNGEON_DICE_ROLL;
    if (Character->DungeonDiceAvailable) {
        Character->DungeonDiceAvailable = false;
        /* Only one official sample (7 bars); the distribution is our assumption. */
        Int32 Seed = (Int32)GetMonotonicMilliseconds();
        Response->Bars = (UInt32)RandomRange(&Seed, 0, DUNGEON_DICE_MAX_BARS);
        Response->SkillPoints = Response->Bars * DUNGEON_DICE_SP_PER_BAR;
        RTCharacterAddSP(Runtime, Character, (Int32)Response->SkillPoints);
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon dice: account=%d character=%d bars=%u sp=%u",
        Client->Account.AccountID, Client->CharacterDatabaseID, Response->Bars, Response->SkillPoints);
    SocketSend(Socket, Connection, Response);
}
