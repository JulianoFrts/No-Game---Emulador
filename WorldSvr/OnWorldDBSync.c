#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "WarehouseState.h"
#include "PremiumService.h"
#include "BlessingBeadService.h"
#include "SpecialBoxState.h"
#include "AwakenedAuraState.h"
#include "CharacterTimers.h"
#include "DungeonHold.h"
#include "GuildTreasureBP.h"

static Void ServerSyncCharacter(
    ServerContextRef Server,
    RTCharacterRef Character,
    UInt16 ConnectionID,
    Int32 AccountID,
    Int32 CharacterID,
    Timestamp Timestamp,
    Int32 Index,
    Bool Force,
    Bool MasterConnected
) {
    if (DBSyncUpdate(&Character->SyncState, &Character->SyncMask, &Character->SyncPriority, Timestamp, SERVER_DBSYNC_TIMEOUT_ACK, MasterConnected)) {
        LogMessageFormat(LOG_LEVEL_WARNING, "Database sync not acknowledged for character %d, retrying...", CharacterID);
    }

    // Only one request per character is in flight, changes made meanwhile stay in SyncMask
    if (!MasterConnected || Character->SyncState.PendingMask) return;

    Bool PerformSync = Character->SyncMask && (
        Force ||
        (
            ((Character->SyncPriority & RUNTIME_CHARACTER_SYNC_PRIORITY_LOW) && (Timestamp - Character->SyncTimestamp) >= SERVER_DBSYNC_TIMEOUT_PRIORITY_LOW) ||
            ((Character->SyncPriority & RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH) && (Timestamp - Character->SyncTimestamp) >= SERVER_DBSYNC_TIMEOUT_PRIORITY_HIGH) ||
            (Character->SyncPriority & RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT)
        )
    );

    if (!PerformSync) return;

    // We add up index here to potentially balance sync calls to multiple frames per client
    Character->SyncTimestamp = Timestamp + Index;

    IPC_DATA_WORLD_REQDBSYNC* Request = PacketInit(IPC_DATA_WORLD_REQDBSYNC);
    Request->Command = IPC_WORLD_REQDBSYNC;
    Request->ConnectionID = ConnectionID;
    Request->AccountID = AccountID;
    Request->CharacterID = CharacterID;
    Request->DBSyncMask = Character->SyncMask;
    Request->DBSyncPriority = Character->SyncPriority;

    if (Character->SyncMask & RUNTIME_CHARACTER_SYNC_INFO) {
        RTMovementUpdateDeadReckoning(Server->Runtime, &Character->Movement);
        Character->Info.Position.X = Character->Movement.PositionCurrent.X;
        Character->Info.Position.Y = Character->Movement.PositionCurrent.Y;

        PacketAppendMemoryCopy(&Character->Info, sizeof(struct _RTCharacterInfo));
    }

    if (Character->SyncMask & RUNTIME_CHARACTER_SYNC_EQUIPMENT) {
        PacketAppendMemoryCopy(&Character->EquipmentInfo, sizeof(struct _RTCharacterEquipmentInfo));
    }

    if (Character->SyncMask & RUNTIME_CHARACTER_SYNC_INVENTORY) {
        PacketAppendMemoryCopy(&Character->InventoryInfo, sizeof(struct _RTCharacterInventoryInfo));
    }

    if (Character->SyncMask & RUNTIME_CHARACTER_SYNC_SKILLSLOT) {
        PacketAppendMemoryCopy(&Character->SkillSlotInfo, sizeof(struct _RTCharacterSkillSlotInfo));
    }

    if (Character->SyncMask & RUNTIME_CHARACTER_SYNC_QUICKSLOT) {
        PacketAppendMemoryCopy(&Character->QuickSlotInfo, sizeof(struct _RTCharacterQuickSlotInfo));
    }

    if (Character->SyncMask & RUNTIME_CHARACTER_SYNC_QUESTSLOT) {
        PacketAppendMemoryCopy(&Character->QuestSlotInfo, sizeof(struct _RTCharacterQuestSlotInfo));
    }

    if (Character->SyncMask & RUNTIME_CHARACTER_SYNC_QUESTFLAG) {
        PacketAppendMemoryCopy(&Character->QuestFlagInfo, sizeof(struct _RTCharacterQuestFlagInfo));
    }

    if (Character->SyncMask & RUNTIME_CHARACTER_SYNC_TEMPORARY_INVENTORY) {
        PacketAppendMemoryCopy(&Character->TemporaryInventoryInfo, sizeof(struct _RTCharacterInventoryInfo));
    }

    if (Character->SyncMask & RUNTIME_CHARACTER_SYNC_OVERLORD) {
        PacketAppendMemoryCopy(&Character->OverlordData, sizeof(struct _RTCharacterOverlordInfo));
    }

    if (Character->SyncMask & RUNTIME_CHARACTER_SYNC_FORCEWING) {
        PacketAppendMemoryCopy(&Character->ForceWingInfo, sizeof(struct _RTCharacterForceWingInfo));
    }

    if (Character->SyncMask & RUNTIME_CHARACTER_SYNC_MYTH) {
        PacketAppendMemoryCopy(&Character->MythInfo, sizeof(struct _RTCharacterMythInfo));
    }

    Request->DBSyncSequence = DBSyncSend(&Character->SyncState, &Character->SyncMask, &Character->SyncPriority, Timestamp);
    SocketSendAll(Server->MasterSocket, Request);
}

Void ServerSyncDB(
    ServerContextRef Server,
    Bool Force
) {
    Timestamp Timestamp = GetMonotonicMilliseconds();
    Bool MasterConnected = (Server->Flags & SERVER_FLAGS_MASTER_CONNECTED) ? true : false;

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
            &Server->ClientSocket->Connections,
            Index
        );
        ClientContextRef Client = (ClientContextRef)Connection->Userdata;
        if (!Client) continue;

        // Answer the pending leave request once the final save of the character was confirmed
        if (Client->ReturnToSelectionPending) {
            ServerCompleteWorldLeave(Server, Server->ClientSocket, Client, Connection);
            continue;
        }

        if (Client->CharacterEntity.Serial < 1) continue;

        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
        assert(Character);

        PremiumServiceProcess(Server,Client,Character);
        if (Connection->Userdata==Client && Client->PremiumCatalogPending) PremiumServiceSendBenefits(Server,Client,Character);
        /* A database response may have required a reconnect. Disconnect callback
           frees Client; do not touch it again in this iteration. */
        if (Connection->Userdata!=Client) continue;
        BlessingBeadServiceProcess(Server, Client, Character);
        if (Connection->Userdata!=Client) continue;
        ServerSyncCharacter(
            Server,
            Character,
            Connection->ID,
            Client->Account.AccountID,
            Client->CharacterDatabaseID,
            Timestamp,
            Index,
            Force,
            MasterConnected
        );
    }

    // Characters of disconnected clients stay here until everything is confirmed by the MasterSvr
    for (Int32 Index = Server->CharacterSaveCount - 1; Index >= 0; Index--) {
        struct _ServerCharacterSave* Save = &Server->CharacterSaves[Index];
        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Save->CharacterEntity);
        assert(Character);

        ServerSyncCharacter(
            Server,
            Character,
            0,
            Save->AccountID,
            Save->CharacterID,
            Timestamp,
            Index,
            Force,
            MasterConnected
        );

        if (!Character->SyncMask && !Character->SyncState.PendingMask) {
            LogMessageFormat(LOG_LEVEL_INFO, "Character %d saved after disconnect", Save->CharacterID);
            Server->CharacterSaveCount -= 1;
            Server->CharacterSaves[Index] = Server->CharacterSaves[Server->CharacterSaveCount];
        }
    }
}

Void ServerSaveCharacterOnExit(
    ServerContextRef Server,
    ClientContextRef Client
) {
    if (Client->CharacterEntity.Serial < 1) return;

    // The player leaves the game (selection screen or disconnect): the web editor waits 30 seconds from now before it writes the warehouse
    WarehouseTouch(Client->Account.AccountID);
    // Caixa de Presente: guarda o tempo online das caixas
    SpecialBoxSaveAll(Client);

    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    assert(Character);
    AwakenedAuraOnExit(Client, Character, GetMonotonicMilliseconds());
    /* Buffs, Aura/BM e resfriamentos: restante guardado agora, nao corre deslogado (CharacterTimers.h) */
    CharacterTimersSave(Server->Runtime, Character, Client->CharacterDatabaseID, (UInt32)Client->CharacterIndex);
    /* Calabouco solo em andamento: fica guardado 10 min para a volta, com o aviso nos outros canais (DungeonHold.h) */
    DungeonHoldOnExit(Server, Client, Character);
    GuildTreasureBPSaveCharacter(Client, Character);

    // Always store the last position, everything else only if it changed
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;

    assert(Server->CharacterSaveCount < RUNTIME_MEMORY_MAX_CHARACTER_COUNT);
    struct _ServerCharacterSave* Save = &Server->CharacterSaves[Server->CharacterSaveCount];
    Save->CharacterEntity = Client->CharacterEntity;
    Save->AccountID = Client->Account.AccountID;
    Save->CharacterID = Client->CharacterDatabaseID;
    Server->CharacterSaveCount += 1;
}

RTCharacterRef ServerGetSavingCharacter(
    ServerContextRef Server,
    Int32 CharacterID
) {
    for (Int32 Index = 0; Index < Server->CharacterSaveCount; Index++) {
        struct _ServerCharacterSave* Save = &Server->CharacterSaves[Index];
        if (Save->CharacterID == CharacterID) {
            return RTRuntimeGetCharacter(Server->Runtime, Save->CharacterEntity);
        }
    }

    return NULL;
}

IPC_PROCEDURE_BINDING(OnWorldDBSync, IPC_WORLD_ACKDBSYNC, IPC_DATA_WORLD_ACKDBSYNC) {
    // The client may already be gone or the connection id reused, then the character is waiting in CharacterSaves
    if (!Client || !Character || Packet->CharacterID != Client->CharacterDatabaseID) {
        Character = ServerGetSavingCharacter(Server, Packet->CharacterID);
        if (!Character) return;
    }

    Bool Acknowledged = DBSyncAcknowledge(
        &Character->SyncState,
        &Character->SyncMask,
        &Character->SyncPriority,
        Packet->DBSyncSequence,
        Packet->DBSyncMaskFailure
    );
    if (!Acknowledged) {
        LogMessageFormat(LOG_LEVEL_WARNING, "Ignored stale database sync acknowledgement: %u", Packet->DBSyncSequence);
        return;
    }

    if (Packet->DBSyncMaskFailure) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Database sync failed for character %d with mask %u", Packet->CharacterID, Packet->DBSyncMaskFailure);
    }
}
