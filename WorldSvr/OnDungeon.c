#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "DailyDungeon.h"
#include "GuildTreasureBP.h"
#include "DungeonHold.h"
#include "DungeonRanking.h"
#include "AuraMode.h"
#include "BattleMode.h"
#include "CharacterTimers.h"
#include "SpecialDungeon.h"
#include "EventPass.h"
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

/* EventPass "Entrar Calabouco": uma vez por instancia para cada jogador */
static Void CountDungeonEntry(ServerContextRef Server, ClientContextRef Client, RTWorldRef World) {
    if (!World->DungeonStartedAt || Client->EventPassDungeonStartedAt == World->DungeonStartedAt) return;
    Client->EventPassDungeonStartedAt = World->DungeonStartedAt;
    EventPassCount(Server, Client, EVENT_PASS_MISSION_DUNGEON_ENTER, (UInt32)World->DungeonID, 1);
    EventPassCount(Server, Client, EVENT_PASS_MISSION_DUNGEON_LIST, (UInt32)World->DungeonID, 1);
}

/* Inicio (Completed = false) ou conclusao da instancia para todos os jogadores que estao nela: no grupo so um pede ao servidor */
static Void CountDungeonForPlayers(ServerContextRef Server, RTRuntimeRef Runtime, RTWorldRef World, Bool Completed) {
    if (!Server || !Server->OnEventPassMission || !Server->ClientSocket) return;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Player = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Player || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) || Player->CharacterEntity.Serial < 1) continue;
        RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Player->CharacterEntity);
        if (!Character || RTRuntimeGetWorldByCharacter(Runtime, Character) != World) continue;
        if (Completed) EventPassCount(Server, Player, EVENT_PASS_MISSION_DUNGEON_COMPLETE, (UInt32)World->DungeonID, 1);
        else CountDungeonEntry(Server, Player, World);
    }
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

static Bool DungeonRequiresEntryItem(RTDungeonDataRef Dungeon, RTCharacterRef Character) {
    return Dungeon && Dungeon->RemoveItem && Dungeon->EntryItem.ID && !Character->TestBotGM;
}

/* Mesma regra do warp (FindDungeonEntryItem). Liberar o portao sem o item deixava o cliente "dentro", pedindo para sair sem parar:
   o warp recusava a entrada depois (30/12, milhares de pedidos por minuto). */
static Bool DungeonHasEntryItem(RTCharacterRef Character, RTDungeonDataRef Dungeon) {
    if (!DungeonRequiresEntryItem(Dungeon, Character)) return true;
    for (UInt32 Index = 0; Index < Character->InventoryInfo.Count; Index++) {
        const struct _RTItemSlot* Slot = &Character->InventoryInfo.Slots[Index];
        if ((Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX) == (Dungeon->EntryItem.ID & RUNTIME_ITEM_MASK_INDEX) &&
            (!Dungeon->EntryItemOption || Slot->ItemOptions == Dungeon->EntryItemOption) &&
            !RTItemDurationIsExpired(Slot->ItemDuration, GetTimestamp())) return true;
    }
    return false;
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
    RTWorldRef PartyWorld = Character
        ? RTRuntimeFindPartyDungeon(Runtime, Character, Packet->DungeonID, GetMonotonicMilliseconds())
        : NULL;
    RTWorldRef HeldWorld = Character && !PartyWorld
        ? RTRuntimeFindHeldDungeon(Runtime, Character, Packet->DungeonID, GetMonotonicMilliseconds())
        : NULL;
    /* Membro do grupo que ja pagou a entrada desta instancia: volta como na guardada */
    if (PartyWorld && RTDungeonGetMember(PartyWorld, Character->CharacterIndex, false)) HeldWorld = PartyWorld;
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
             DungeonHasEntryItem(Character, DungeonData) &&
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
        "Dungeon gate: account=%d character=%d connection=%d dungeon=%u world=%u npc=%u result=%u party=%u party_instance=%d returning=%d",
        Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID, (UInt32)Packet->DungeonID,
        (UInt32)Packet->WorldID, (UInt32)Packet->NpcID, (UInt32)Response->Result, Client->PartyID,
        PartyWorld != NULL, HeldWorld != NULL);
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

/* Item de entrada reservado no warp, se ainda for o mesmo */
static RTItemSlotRef DungeonReservedEntryItem(RTRuntimeRef Runtime, RTCharacterRef Character) {
    Int32 SlotIndex = Character->DungeonEntryItemSlotIndex;
    if (SlotIndex < 0 || SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) return NULL;
    RTItemSlotRef Entry = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex);
    if (!Entry || Entry->Item.Serial != Character->DungeonEntryItemSerial ||
        Entry->ItemOptions != Character->DungeonEntryItemOptions ||
        Entry->ItemDuration.Serial != Character->DungeonEntryItemDurationSerial ||
        RTItemDurationIsExpired(Entry->ItemDuration, GetTimestamp())) return NULL;
    return Entry;
}

static Void DungeonConsumeEntryItem(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character, RTWorldRef World,
    RTItemSlotRef Entry) {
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

/* Cobra a entrada de quem chega a uma instancia ja iniciada pelo grupo e o inclui nela. Falso = item sumiu depois do warp. */
static Bool DungeonAdmitLateMember(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character, RTWorldRef World) {
    if (Character->GMDungeonVisitor || RTDungeonGetMember(World, Character->CharacterIndex, false)) return true;
    if (DungeonRequiresEntryItem(RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID), Character)) {
        RTItemSlotRef Entry = DungeonReservedEntryItem(Runtime, Character);
        if (!Entry) {
            LogDungeonPhase(Client, "join", World, "entry_item_changed");
            return false;
        }
        DungeonConsumeEntryItem(Runtime, Client, Character, World, Entry);
    }
    RTDungeonGetMember(World, Character->CharacterIndex, true);
    LogDungeonPhase(Client, "join", World, "accepted");
    return true;
}

/* Quem chega com a instancia andando recebe o que ja aconteceu: portoes quebrados (o cliente os desenha fechados), contagem da
   missao, missoes de grupo abertas e os itens delas. */
static Void DungeonSendProgress(ServerContextRef Server, ClientContextRef Client, RTWorldRef World) {
    if (Client->ClientVersion != 681) return;
    SocketRef Socket = Server->ClientSocket;
    SocketConnectionRef Connection = Client->Connection;
    RTEntity Dead[UINT8_MAX];
    Int32 DeadCount = 0;
    for (Int32 Index = 0; Index < World->MobTable.Count && DeadCount < UINT8_MAX; Index++) {
        RTMobRef Mob = &World->MobTable.Mobs[Index];
        if (Mob->Spawn.MissionGate > 0 && !Mob->IsSpawned && (Mob->IsKilled || Mob->IsPermanentDeath)) Dead[DeadCount++] = Mob->ID;
    }
    if (DeadCount > 0) {
        S2C_DATA_DUNGEON_MOB_DEATHS* Deaths = PacketInit(S2C_DATA_DUNGEON_MOB_DEATHS);
        Deaths->Command = S2C_DUNGEON_MOB_DEATHS;
        Deaths->Count = (UInt8)DeadCount;
        memcpy(PacketAppendMemory(sizeof(RTEntity) * DeadCount), Dead, sizeof(RTEntity) * DeadCount);
        SocketSend(Socket, Connection, Deaths);
    }
    for (Int32 Index = 0; Index < World->MissionMobCount; Index++) {
        if (World->MissionMobs[Index].Count <= 0) continue;
        S2C_DATA_QUEST_DUNGEON_MISSION_STATUS* Status = PacketInit(S2C_DATA_QUEST_DUNGEON_MISSION_STATUS);
        Status->Command = S2C_QUEST_DUNGEON_MISSION_STATUS;
        Status->CountType = 1; /* QCNT_MOBS */
        Status->Count = (UInt8)World->MissionMobs[Index].Count;
        Status->KindIdx = (UInt16)World->MissionMobs[Index].MobID;
        SocketSend(Socket, Connection, Status);
    }
    for (Int32 Index = 0; Index < World->PartyQuestCount; Index++) {
        if (!World->PartyQuests[Index].Active) continue;
        S2C_DATA_NFY_PARTY_QUEST_OPEN* Open = PacketInit(S2C_DATA_NFY_PARTY_QUEST_OPEN);
        Open->Command = S2C_NFY_PARTY_QUEST_OPEN;
        Open->QuestSlotIndex = World->PartyQuests[Index].QuestSlotIndex;
        Open->QuestIndex = World->PartyQuests[Index].QuestIndex;
        SocketSend(Socket, Connection, Open);
        for (Int32 Objective = 0; Objective < World->PartyQuests[Index].ObjectiveCount; Objective++) {
            for (Int32 Kill = 0; Kill < World->PartyQuests[Index].Objectives[Objective].Count; Kill++) {
                S2C_DATA_NFY_PARTY_QUEST_MOB_KILL* Killed = PacketInit(S2C_DATA_NFY_PARTY_QUEST_MOB_KILL);
                Killed->Command = S2C_NFY_PARTY_QUEST_MOB_KILL;
                Killed->QuestIndex = World->PartyQuests[Index].QuestIndex;
                Killed->SpeciesIndex = World->PartyQuests[Index].Objectives[Objective].MobSpeciesID;
                SocketSend(Socket, Connection, Killed);
            }
        }
    }
    for (Int32 Index = 0; Index < RUNTIME_DUNGEON_MAX_PARTY_QUEST_ITEMS; Index++) {
        if (!World->PartyQuestItems[Index].Used) continue;
        S2C_DATA_NFY_PARTY_QUEST_LOOT* Loot = PacketInit(S2C_DATA_NFY_PARTY_QUEST_LOOT);
        Loot->Command = S2C_NFY_PARTY_QUEST_LOOT;
        Loot->ItemKind = World->PartyQuestItems[Index].Item.Serial;
        Loot->ItemOptions = World->PartyQuestItems[Index].ItemOptions;
        Loot->SlotIndex = (UInt16)Index;
        SocketSend(Socket, Connection, Loot);
    }
}

CLIENT_PROCEDURE_BINDING(QUEST_DUNGEON_START) {
    if (!(Client->Flags & CLIENT_FLAGS_CHARACTER_INDEX_LOADED) || Client->Account.AccountID < 1) return;
    RTWorldRef World = GetQuestDungeon(Runtime, Character);
    LogDungeonPhase(Client, "start", World, World ? "accepted" : "no_instance");
    if (!World) return;

    Bool Resume = World->Active && !World->Closed && DungeonAdmitLateMember(Runtime, Client, Character, World);
    if (Resume) {
        DungeonHoldClear(Client->CharacterDatabaseID); /* voltou para a instancia guardada: some o aviso */
        Timestamp Now = GetMonotonicMilliseconds();
        Int32 ActiveMode = AuraModeActiveSkill(Character);
        if (!ActiveMode) ActiveMode = BattleModeActiveSkill(Character);
        if (ActiveMode) ServerCancelCharacterMode(Server, Client, Character, ActiveMode, Now);
        CharacterTimersApplyDungeonReentryCooldowns(Runtime, Character, Now);
        if (Client->ClientVersion == 681) CharacterTimersSendBuffList(Server, Connection, Character, Now);
    }
    /* Montada so agora: os envios acima usam o mesmo buffer de pacote */
    S2C_DATA_QUEST_DUNGEON_START* Response = PacketInit(S2C_DATA_QUEST_DUNGEON_START);
    Response->Command = S2C_QUEST_DUNGEON_START;
    Response->Unknown1 = Resume;
    SocketSend(Socket, Connection, Response);
    if (Resume) {
        /* Membro do grupo que chegou depois do inicio; sozinho e a volta para a instancia guardada, que ja contou */
        if (Client->PartyID) CountDungeonEntry(Server, Client, World);
        RTDungeonDataRef Dungeon = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
        if (Dungeon) SendDungeonTimer(Socket, Connection, World, Dungeon);
        ServerBroadcastMobListToClient(Server, Client);
        DungeonSendProgress(Server, Client, World);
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
    Bool ConsumeEntry = !World->Active && DungeonRequiresEntryItem(DungeonData, Character);
    if (!Packet->IsActive && (World->Active || ConsumeEntry)) return;
    if (World->Active) {
        /* Entrou com o grupo antes do inicio e outro membro iniciou primeiro: paga a propria entrada e entra na mesma partida */
        if (World->Closed) return LogDungeonPhase(Client, "spawn", World, "closed");
        if (!DungeonAdmitLateMember(Runtime, Client, Character, World)) return;
        if (Client->PartyID) CountDungeonEntry(Server, Client, World);
        SendDungeonTimer(Socket, Connection, World, DungeonData);
        ServerBroadcastMobListToClient(Server, Client);
        DungeonSendProgress(Server, Client, World);
        return LogDungeonPhase(Client, "spawn", World, "joined");
    }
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
        Entry = DungeonReservedEntryItem(Runtime, Character);
        if (!Entry) return LogDungeonPhase(Client, "spawn", World, "entry_item_changed");
    }
    Bool FirstStart = !World->Active;
    if (!RTDungeonStart(Runtime, World)) return LogDungeonPhase(Client, "spawn", World, "start_refused");
    if (FirstStart) CountDungeonForPlayers(Server, Runtime, World, false);
    if (Entry) DungeonConsumeEntryItem(Runtime, Client, Character, World, Entry);
    RTDungeonGetMember(World, Character->CharacterIndex, true);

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
    /* No grupo cada cliente pede a propria conclusao: o primeiro encerra a instancia e os outros recebem a deles depois disso */
    struct _RTDungeonMember* Member = World ? RTDungeonGetMember(World, Character->CharacterIndex, false) : NULL;
    Bool First = World && !World->DungeonCompleted && Member && RTDungeonCanEnd(Runtime, World);
    Bool Following = World && World->DungeonCompleted && Member && !Member->Finished;
    if (World && !Member) Reason = "not_member";
    if (First || Following) {
        Timestamp Now = Following ? World->DungeonCompletedAt : GetMonotonicMilliseconds();
        if (World->DungeonStartedAt && Now >= World->DungeonStartedAt) {
            ElapsedSeconds = (Int32)MIN((Now - World->DungeonStartedAt) / 1000, INT32_MAX);
        }
        Completed = DungeonDailyFinish(Member, World->DungeonID, Client->CharacterDatabaseID, ElapsedSeconds);
        Reason = Completed >= 0 ? "completed" :
            (Completed == DUNGEON_DAILY_LIMIT_REACHED ? "daily_limit" : "daily_count_unavailable");
        if (Completed >= 0) {
            Character->DungeonDiceAvailable = true;
            Member->Finished = true;
            if (First) {
                RTDungeonComplete(Runtime, World);
                CountDungeonForPlayers(Server, Runtime, World, true);
                DungeonRankingOnComplete(Server, Client, World, ElapsedSeconds);
            }
            RTCharacterIncrementQuestDungeonCounter(Runtime, Character, World->DungeonID);
            if (Server->OnAchievement) {
                AchievementEvent Cleared = { ACHIEVEMENT_ACTION_DUNGEON_COMPLETE, ACHIEVEMENT_TARGET_DUNGEON, 1, World->DungeonID, 1, ElapsedSeconds };
                Server->OnAchievement(Server, Client, &Cleared);
            }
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
            TodayDungeonOnComplete(Server, Client, World->DungeonID);
        }
        extern Void LegacyTicketOnDungeonComplete(RTCharacterRef Character, Int32 DungeonID);
        LegacyTicketOnDungeonComplete(Character, World->DungeonID);
        GuildTreasureBPOnDungeonComplete(Server, Socket, Connection, Client, Character, World->DungeonID, Member->CompletionID);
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
