#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "Initialize.h"
#include "InitializeProgression.h"
#include "AbilityState.h"
#include "HonorMedalState.h"
#include "StellarState.h"
#include "StellarProtocol.h"
#include "MythInitialize.h"
#include "MercenaryState.h"
#include "MercenaryProtocol.h"
#include "CharacterNation.h"
#include "CharacterPresence.h"
#include "InitializeMapAccess.h"
#include "ChatTabs.h"
#include "QuestTracking.h"
#include "DailyQuest.h"
#include "TemporaryInventory.h"
#include "StackSplit.h"
#include "WarehouseState.h"
#include "PremiumService.h"
#include "BlessingBeadService.h"
#include "WardrobeState.h"
#include "EntryWorldRecovery.h"
#include "TestBot.h"
#include "DungeonTestItems.h"
#include "BotPresence.h"
#include "NationWar.h"
#include "EventBingo.h"
#include "EventPass.h"
#include "SeasonMission.h"
#include "PlatinumBuff.h"
#include "GemServices.h"
#include "GMCommands.h"
#include "SpecialBoxState.h"
#include "MeritState.h"
#include "RequestCraft.h"
#include "Collection.h"
#include "Bm3ComboConfig.h"
#include "Bm3Synergy.h"
#include "AwakenedAuraState.h"
#include "AnimaMasteryState.h"
#include "AltarState.h"
#include "AltarProtocol.h"
#include "DispatchState.h"
#include "DispatchProtocol.h"
#include "CharacterTimers.h"
#include "DungeonHold.h"
#include "GuildTreasureBP.h"
#include "LegacyTicket.h"
#include "GuildState.h"
#include <RuntimeLib/SpecialSkill.h>
#include <stdio.h>
#include <unistd.h>

/* Declarado em OnMail.c: lista os itens nao-claimados do inventario cash */
extern Int32 CashAppendList(Int32 CharacterID);

static EntryWorldRecoveryCandidate LoadEntryRecoveryWarp(RTRuntimeRef Runtime, Int32 WarpIndex) {
    RTWarpIndexRef Warp = RTRuntimeGetWarpIndexByID(Runtime, WarpIndex);
    if (!Warp) return (EntryWorldRecoveryCandidate){ 0 };
    RTWorldRef World = RTRuntimeGetWorldByID(Runtime, Warp->WorldID);
    return (EntryWorldRecoveryCandidate){
        .WarpIndex = WarpIndex,
        .WorldID = Warp->WorldID,
        .WorldType = World ? World->Type : -1,
        .X = Warp->Target[0].X,
        .Y = Warp->Target[0].Y,
    };
}

CLIENT_PROCEDURE_BINDING(INITIALIZE) {
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "World entry requested: account=%d world=%u index=%u flags=%u active=%u loading=%u connection=%d",
        Client->Account.AccountID, (UInt32)Server->Config->WorldSvr.WorldID,
        Packet->CharacterIndex, (UInt32)Client->Flags, Character ? 1U : 0U,
        Client->CharacterLoading ? 1U : 0U, Connection->ID);
    if (Character) goto error;

    // Select Channel: the client enters the picked channel without the AuthSvr verification
    if (!(Client->Flags & CLIENT_FLAGS_VERIFIED) && (Client->Flags & CLIENT_FLAGS_CONNECTED)) {
        if (Client->TransferPending) return;

        IPC_DATA_WORLD_REQTRANSFER* Request = PacketInit(IPC_DATA_WORLD_REQTRANSFER);
        Request->Command = IPC_WORLD_REQTRANSFER;
        Request->ConnectionID = Connection->ID;
        Request->CharacterID = (Packet->CharacterIndex - Packet->CharacterIndex % MAX_CHARACTER_COUNT) / MAX_CHARACTER_COUNT;
        Request->CharacterIndex = Packet->CharacterIndex;
        memcpy(Request->SessionIP, Connection->AddressIP, MAX_ADDRESSIP_LENGTH);
        Client->TransferPending = true;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Channel transfer requested: world=%u character=%d index=%u connection=%d",
            (UInt32)Server->Config->WorldSvr.WorldID, Request->CharacterID, Packet->CharacterIndex, Connection->ID);
        return SocketSendAll(Server->MasterSocket, Request);
    }
	
    if (!(Client->Flags & CLIENT_FLAGS_CHARACTER_INDEX_LOADED) || Client->Account.AccountID < 1) goto error;
    if (Client->CharacterLoading) return;
    Int32 CharacterID = (Packet->CharacterIndex - Packet->CharacterIndex % MAX_CHARACTER_COUNT) / MAX_CHARACTER_COUNT;
    Client->CharacterDatabaseID = CharacterID;
    Client->CharacterLoading = true;

    IPC_DATA_WORLD_REQGETCHARACTER* Request = PacketInit(IPC_DATA_WORLD_REQGETCHARACTER);
    Request->Command = IPC_WORLD_REQGETCHARACTER;
    Request->ConnectionID = Connection->ID;
    Request->AccountID = Client->Account.AccountID;
    Request->CharacterID = (Packet->CharacterIndex - Packet->CharacterIndex % MAX_CHARACTER_COUNT) / MAX_CHARACTER_COUNT;
    Request->CharacterIndex = Packet->CharacterIndex;
    return SocketSendAll(Server->MasterSocket, Request);

error:
    LogMessageFormat(LOG_LEVEL_ERROR, "World entry rejected: account=%d world=%u index=%u flags=%u active=%u",
        Client ? Client->Account.AccountID : 0, (UInt32)Server->Config->WorldSvr.WorldID,
        Packet ? Packet->CharacterIndex : 0, Client ? (UInt32)Client->Flags : 0, Character ? 1U : 0U);
    if (Connection) {
        SocketDisconnect(Socket, Connection);
    }
}

IPC_PROCEDURE_BINDING(OnWorldGetCharacter, IPC_WORLD_ACKGETCHARACTER, IPC_DATA_WORLD_ACKGETCHARACTER) {
    if (!ClientConnection || !Client) goto error;
    if (!Packet->Success) goto error;

    // The loaded data is older than the unconfirmed save of the previous session
    if (ServerGetSavingCharacter(Server, Packet->Character.ID)) {
        LogMessageFormat(LOG_LEVEL_WARNING, "Character %d is still saving from a previous session", Packet->Character.ID);
        goto error;
    }

    if (Packet->Character.CharacterData.Position.WorldID == 67) {
        Packet->Character.CharacterData.Position.WorldID = 2;
        Packet->Character.CharacterData.Position.X = 50;
        Packet->Character.CharacterData.Position.Y = 50;
    }

    struct _RTCharacterPosition* SavedPosition = &Packet->Character.CharacterData.Position;
    if (Client->HasPendingTransferGMTP) {
        Client->HasPendingTransferGMTP = false;
        UInt8 TransferNation = (UInt8)ServerLoadCharacterNation(Client->Account.AccountID, Packet->Character.ID);
        if (TransferNation == 3) {
            if (Client->TransferGMTargetCharacterDatabaseID > 0) {
                ClientContextRef TargetClient = GMFindLocalClientByDatabaseID(Server, Client->TransferGMTargetCharacterDatabaseID);
                RTCharacterRef TargetChar = TargetClient ? RTRuntimeGetCharacter(Runtime, TargetClient->CharacterEntity) : NULL;
                RTWorldRef TargetWorld = TargetChar ? RTRuntimeGetWorldByCharacter(Runtime, TargetChar) : NULL;
                if (TargetChar && TargetWorld) {
                    RTMovementUpdateDeadReckoning(Runtime, &TargetChar->Movement);
                    if (TargetWorld->Type == RUNTIME_WORLD_TYPE_GLOBAL || TargetWorld->WorldIndex == 30) {
                        SavedPosition->WorldID = (UInt8)TargetWorld->WorldIndex;
                        SavedPosition->X = (UInt16)TargetChar->Movement.PositionCurrent.X;
                        SavedPosition->Y = (UInt16)TargetChar->Movement.PositionCurrent.Y;
                    } else {
                        Int32 EntranceWorldID = 0, EntranceX = 0, EntranceY = 0;
                        if (RTRuntimeResolveDungeonEntrancePosition(
                                Runtime, TargetWorld->DungeonID, TargetWorld, TransferNation,
                                &EntranceWorldID, &EntranceX, &EntranceY)) {
                            SavedPosition->WorldID = (UInt8)EntranceWorldID;
                            SavedPosition->X = (UInt16)EntranceX;
                            SavedPosition->Y = (UInt16)EntranceY;
                        }
                        memset(&Client->PendingGMTeleport, 0, sizeof(Client->PendingGMTeleport));
                        Client->PendingGMTeleport.Active = true;
                        Client->PendingGMTeleport.DeferredTrigger = true;
                        Client->PendingGMTeleport.IsDungeonVisitor = true;
                        Client->PendingGMTeleport.TargetWorldID = TargetWorld->WorldIndex;
                        Client->PendingGMTeleport.TargetDungeonID = TargetWorld->DungeonID;
                        Client->PendingGMTeleport.TargetOwnerSerial = TargetWorld->Owner.Serial;
                        Client->PendingGMTeleport.TargetX = TargetChar->Movement.PositionCurrent.X;
                        Client->PendingGMTeleport.TargetY = TargetChar->Movement.PositionCurrent.Y;
                        Client->PendingGMTeleport.Deadline = GetMonotonicMilliseconds() + 15000;
                    }
                }
            } else {
                RTWorldRef ReturnDest = RTRuntimeGetWorldByID(Runtime, Client->TransferGMTargetMapWorldID);
                if (ReturnDest && (ReturnDest->Type == RUNTIME_WORLD_TYPE_GLOBAL || ReturnDest->WorldIndex == 30)) {
                    SavedPosition->WorldID = Client->TransferGMTargetMapWorldID;
                    SavedPosition->X = Client->TransferGMTargetX;
                    SavedPosition->Y = Client->TransferGMTargetY;
                }
            }
        }
        Client->TransferGMTargetCharacterDatabaseID = 0;
    }

    /* Missao de Guerra: entrando num canal de guerra aberto vai para o Tierra Gloriosa, na base da nacao. Salvo no mapa da guerra e
       entrando em outro canal (ou com a guerra fechada): sai pela Central de Teletransporte, senao a entrada era recusada (o mapa
       da guerra nao e global e nao tem warp de recuperacao) e o cliente caia. */
    Int32 WarWorldID = 0, WarX = 0, WarY = 0;
    UInt8 WarNation = (UInt8)ServerLoadCharacterNation(Client->Account.AccountID, Packet->Character.ID);
    Bool WarMapEntry = false;
    if (NationWarEntryPosition(Server, Runtime, WarNation, SavedPosition->WorldID, &WarWorldID, &WarX, &WarY)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR character %d (nation %u) entry moved from world %d to world %d (%d,%d)",
            Packet->Character.ID, (UInt32)WarNation, SavedPosition->WorldID, WarWorldID, WarX, WarY);
        SavedPosition->WorldID = (UInt8)WarWorldID;
        SavedPosition->X = (UInt16)WarX;
        SavedPosition->Y = (UInt16)WarY;
        WarMapEntry = WarWorldID == Server->Config->NationWar.EntryWorldID || WarWorldID == Server->Config->NationWar.LobbyWorldID;
    }
    /* Etapa 2: nivel da faixa, nacao e taxa de entrada (uma vez por guerra). Recusado: Central de Teletransporte e aviso no jogo. */
    Int64 WarCharged = 0;
    if (WarMapEntry && !NationWarChargeEntry(Server, Packet->Character.ID,
            Packet->Character.CharacterData.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level, WarNation,
            &Packet->Character.CharacterData.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ], &WarCharged)) {
        WarMapEntry = false;
        if (NationWarExitPosition(Runtime, WarNation, &WarWorldID, &WarX, &WarY)) {
            SavedPosition->WorldID = (UInt8)WarWorldID;
            SavedPosition->X = (UInt16)WarX;
            SavedPosition->Y = (UInt16)WarY;
        }
    }

    RTWorldRef SavedWorld = RTRuntimeGetWorldByID(Runtime, SavedPosition->WorldID);
    if (!SavedWorld) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Character %d entry rejected: saved world %d is unavailable",
            Packet->Character.ID, SavedPosition->WorldID);
        goto error;
    }

    /* Entrada no mapa da guerra (nao e global): pula a saida de calabouco e a recuperacao de posicao, que recusariam a entrada */
    if (WarMapEntry) goto WarMapEntryReady;

    /* Saiu de dentro de um calabouco: o oficial poe na saida dele (capturas 20261121, a mesma posicao do warp de saida). O mapa
       salvo e o mapa-base, que varios calaboucos dividem; o calabouco vem do registro da saida (DungeonHold.h). */
    if (SavedWorld->Type != RUNTIME_WORLD_TYPE_GLOBAL && SavedWorld->WorldIndex != 30) {
        Int32 LastDungeon = DungeonHoldLastDungeon(Packet->Character.ID);
        RTDungeonDataRef LastData = LastDungeon > 0 ? RTRuntimeGetDungeonDataByID(Runtime, LastDungeon) : NULL;
        Int32 ExitWorld = 0, ExitX = 0, ExitY = 0;
        if (LastData && LastData->WorldID == SavedPosition->WorldID &&
            RTRuntimeResolveDungeonEntrancePosition(Runtime, LastDungeon, SavedWorld,
                (UInt8)ServerLoadCharacterNation(Client->Account.AccountID, Packet->Character.ID), &ExitWorld, &ExitX, &ExitY)) {
            RTWorldRef ExitDestination = RTRuntimeGetWorldByID(Runtime, ExitWorld);
            if (ExitDestination && (ExitDestination->Type == RUNTIME_WORLD_TYPE_GLOBAL || ExitDestination->WorldIndex == 30)) {
                LogMessageFormat(LOG_LEVEL_CONNECTION, "Character %d left dungeon %d: entry at its exit world %d (%d,%d)",
                    Packet->Character.ID, LastDungeon, ExitWorld, ExitX, ExitY);
                SavedPosition->WorldID = (UInt8)ExitWorld;
                SavedPosition->X = (UInt16)ExitX;
                SavedPosition->Y = (UInt16)ExitY;
                SavedWorld = ExitDestination;
            }
        }
    }

    EntryWorldRecoveryCandidate RecoveryCandidates[4];
    EntryWorldRecoveryCandidate CentralExit = { 0 };
    Int32 CandidateCount = 0;
    if (SavedWorld->Type != RUNTIME_WORLD_TYPE_GLOBAL && SavedWorld->WorldIndex != 30) {
        RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, SavedWorld->DungeonID);
        Int32 WarpIndices[] = {
            DungeonData ? DungeonData->FailWarpNpcID : 0,
            DungeonData ? DungeonData->DeadWarpID : 0,
            SavedWorld->DeadWarpIndex,
            SavedWorld->ReturnWarpIndex,
        };
        for (Int32 i = 0; i < sizeof(WarpIndices) / sizeof(WarpIndices[0]); i++) {
            RecoveryCandidates[CandidateCount++] = LoadEntryRecoveryWarp(Runtime, WarpIndices[i]);
        }
        CentralExit = LoadEntryRecoveryWarp(Runtime, ENTRY_WORLD_TELEPORT_CENTER_DESERT_EXIT);
    }

    EntryWorldRecoveryPosition ResolvedPosition = {
        .WorldID = SavedPosition->WorldID,
        .X = SavedPosition->X,
        .Y = SavedPosition->Y,
    };
    Int32 RecoveryResult = EntryWorldRecoveryResolve(
        SavedWorld->Type,
        RUNTIME_WORLD_TYPE_GLOBAL,
        RUNTIME_WORLD_TYPE_DUNGEON,
        RUNTIME_WORLD_TYPE_QUEST_DUNGEON,
        RecoveryCandidates,
        CandidateCount,
        MAX(Runtime->WarpIndexCount, Runtime->ClientGPSPointCount),
        &CentralExit,
        &ResolvedPosition
    );
    if (RecoveryResult == ENTRY_WORLD_RECOVERY_REJECT) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Character %d entry rejected: world %d has no safe global recovery position",
            Packet->Character.ID, SavedPosition->WorldID);
        goto error;
    }
    if (RecoveryResult == ENTRY_WORLD_RECOVERY_WARP) {
        SavedPosition->WorldID = (UInt8)ResolvedPosition.WorldID;
        SavedPosition->X = (UInt16)ResolvedPosition.X;
        SavedPosition->Y = (UInt16)ResolvedPosition.Y;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Character %d recovered from saved dungeon position to world %d (%d,%d)",
            Packet->Character.ID, ResolvedPosition.WorldID, ResolvedPosition.X, ResolvedPosition.Y);
    }

WarMapEntryReady:
    // Arcane Gems are kept on the account: the balance in the database wins over the copy saved in the character
    UInt64 AccountGems = 0;
    if (WalletReadGems(Client->Account.AccountID, &AccountGems)) {
        Packet->Character.CharacterData.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = AccountGems;
    }

    S2C_DATA_INITIALIZE* Response = PacketInitExtended(S2C_DATA_INITIALIZE);
    Response->Command = S2C_INITIALIZE;
    /* Unknown1 = bloco da Missao de Guerra (+8..+66); so preenchido nos canais de lobby/batalha */
    NationWarFillInitialize(Server, Response->Unknown1, (Int32)sizeof(Response->Unknown1));

    /* Server Info */
    Response->Server.ServerID = Master->ServerID;
    Response->Server.WorldID = Server->Config->WorldSvr.WorldID;
    Response->Server.PlayerCount = Server->ClientSocket->Connections.Count;
    Response->Server.MaxPlayerCount = Server->Config->WorldSvr.MaxConnectionCount;
    memcpy(Response->Server.Address.Host, Server->Config->WorldSvr.Host, strlen(Server->Config->WorldSvr.Host));
    Response->Server.Address.Port = Server->Config->WorldSvr.Port;
    Response->Server.WorldType = Server->Config->WorldSvr.WorldType;
    /* O cliente regrava o registro do canal com este bloco (sub_140892004): faixa de nivel e warmap_id. Com o warmap em 0 ele nao
       acha as fortalezas do War.enc e o clique no Nucleo do Legado nao faz nada (31/12, fortes W8, W9 e Centro). */
    Response->Server.MinLevel = Server->ChannelMinLevel;
    Response->Server.LevelRange = Server->ChannelLevelRange;
    Response->Server.WarMapID = Server->ChannelWarMapID;

    /* Character Info */
    Response->MapID = Packet->Character.CharacterData.Position.WorldID;
    Response->Position.X = Packet->Character.CharacterData.Position.X;
    Response->Position.Y = Packet->Character.CharacterData.Position.Y;
    Response->Exp = Packet->Character.CharacterData.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
    Response->Alz = Packet->Character.CharacterData.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    Response->Wexp = Packet->Character.CharacterData.Honor.Exp;
    Response->Level = Packet->Character.CharacterData.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
    Response->STR = Packet->Character.CharacterData.Stat[RUNTIME_CHARACTER_STAT_STR];
    Response->DEX = Packet->Character.CharacterData.Stat[RUNTIME_CHARACTER_STAT_DEX];
    Response->INT = Packet->Character.CharacterData.Stat[RUNTIME_CHARACTER_STAT_INT];
    Response->PNT = Packet->Character.CharacterData.Stat[RUNTIME_CHARACTER_STAT_PNT];
    Response->SkillRank = Packet->Character.CharacterData.Skill.Rank;
    Response->SkillLevel = Packet->Character.CharacterData.Skill.Level;
    Response->SkillExp = Packet->Character.CharacterData.Skill.Exp;
    Response->SkillPoint = Packet->Character.CharacterData.Skill.Point;
    Response->HonorPoint = Packet->Character.CharacterData.Honor.Point;

    /* Server addresses */
    memcpy(Response->ChatServerAddress.Host, Server->Config->ChatSvr.Host, MIN(strlen(Server->Config->ChatSvr.Host), MAX_HOSTNAME_LENGTH));
    Response->ChatServerAddress.Port = Server->Config->ChatSvr.Port;
    CString DummyHost = "127.0.0.1";
    // Auction house (AuctionSvr): [Services] AuctionHost/AuctionPort; AuctionPort 0 keeps the previous 127.0.0.1:0 (no auction)
    const ServerOptions* Services = ServerOptionsGet();
    const Char* AuctionHost = Services->AuctionPort > 0 ? Services->AuctionHost : DummyHost;
    memcpy(Response->AuctionServerAddress.Host, AuctionHost, MIN(strlen(AuctionHost), MAX_HOSTNAME_LENGTH));
    Response->AuctionServerAddress.Port = (UInt16)Services->AuctionPort;
    memcpy(Response->UnknownServerAddress.Host, DummyHost, strlen(DummyHost));
    Response->UnknownServerAddress.Port = 0;

    Response->NationMask = ServerLoadCharacterNation(Client->Account.AccountID, Packet->Character.ID);
    if (!InitializeCharacterMapAccess(Response, Runtime->Context->MapCodeList, Runtime->Context->MapCodeCount,
        Packet->Character.CharacterData.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level)) {
        LogMessage(LOG_LEVEL_ERROR, "Invalid map access configuration");
        goto error;
    }

    Response->CharacterStyle = SwapUInt32(Packet->Character.CharacterData.Style.RawValue);
    Response->CharacterStyleFlags = 0;
    Response->AP = Packet->Character.CharacterData.Ability.Point;
    if (Response->AP > 700) {
        LogMessageFormat(LOG_LEVEL_WARNING, "ABILITY clamped: character=%d AP %u -> 700",
            Packet->Character.ID, Response->AP);
        Response->AP = 700;
    }
    Response->Axp = Packet->Character.CharacterData.Ability.Exp;
    Response->AllAchievementScore = 0;
    Response->NormalAchievementScore = 0;
    Response->QuestAchievementScore = 0;
    Response->DungeonAchievementScore = 0;
    Response->ItemsAchievementScore = 0;
    Response->PvpAchievementScore = 0;
    Response->WarAchievementScore = 0;
    Response->HuntingAchievementScore = 0;
    Response->CraftAchievementScore = 0;
    Response->CommunityAchievementScore = 0;
    Response->SharedAchievementScore = 0;
    Response->SpecialAchievementScore = 0;
    Response->DisplayTitle = 0;
    Response->EventTitle = 0;
    Response->GuildTitle = 0;
    Response->WarTitle = 0;
    Response->CraftEnergy = 0;
    Response->SortingOrderMask = 0;
    Response->BasicCraftExp = 0;
    Response->GoldMeritExp = 0;
    Response->GoldMeritPoint = 0;
    Response->PlatinumMeritCount = 0;
    Response->PlatinumMeritExp = 0;
    Response->PlatinumMeritPoint[0] = 0;
    Response->PlatinumMeritPoint[1] = 0;
    Response->CharacterCreationDate = Packet->Character.CreationDate;
    Response->ForceGem = Packet->Character.CharacterData.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];
    if (!InitializeCharacterProgression(Response, &Packet->Character.CharacterData)) {
        LogMessageFormat(LOG_LEVEL_WARNING, "Character %d has an invalid Overlord/ForceWing level; invalid progression omitted from login", Packet->Character.ID);
    }

    UInt16 TotalEarnedOverlordPoints = RTCharacterGetOverlordEarnedPoints(Runtime, (UInt8)Response->OverlordLevel);
    if (Packet->Character.OverlordData.Point == 0 && Packet->Character.OverlordData.Count == 0 && TotalEarnedOverlordPoints > 0) {
        Response->OverlordPoint = TotalEarnedOverlordPoints;
    } else {
        Response->OverlordPoint = Packet->Character.OverlordData.Point;
    }

    Response->TranscendencePoint = 0;
    Response->NameLength = strlen(Packet->Character.Name) + 1;
    CString Name = PacketAppendMemory(strlen(Packet->Character.Name));
    memcpy(Name, Packet->Character.Name, strlen(Packet->Character.Name));

    for (Int32 i = 0; i < (Int32)Packet->Character.EquipmentData.Count; i++) {
        if (Packet->Character.EquipmentData.Slots[i].ItemDuration.Serial == 31) {
            Packet->Character.EquipmentData.Slots[i].ItemDuration.Serial = 0xF8000000;
        }
    }

    /* Itens do Bau do Legado de quem caiu ou trocou de canal */
    Bool LegacyEquipmentRemoved = false, LegacyInventoryRemoved = false;
    NationWarLegacyPurge(&Packet->Character.EquipmentData, &Packet->Character.InventoryData, Packet->Character.ID,
        &LegacyEquipmentRemoved, &LegacyInventoryRemoved);

    /* Arma sem par gravada na mao errada: corrige antes de o cliente receber o equipamento */
    Bool WeaponHandsNormalized =RTEquipmentNormalizeWeaponHands(Server->Runtime, &Packet->Character.EquipmentData);

    Response->EquipmentSlotCount = Packet->Character.EquipmentData.Count;
    if (Packet->Character.EquipmentData.Count > 0) {
        PacketAppendMemoryCopy(
            Packet->Character.EquipmentData.Slots,
            sizeof(struct _RTItemSlot) * Packet->Character.EquipmentData.Count
        );
    }

    Int32 InventorySlotLimit = (Int32)ServerOptionsGet()->InventoryPages;
    if (InventorySlotLimit <= 0 || InventorySlotLimit > RUNTIME_INVENTORY_PAGE_COUNT) InventorySlotLimit = 2;

    struct _RTCharacterInventoryInfo TemporaryInventory;
    memcpy(&TemporaryInventory, &Packet->Character.TemporaryInventoryData, sizeof(struct _RTCharacterInventoryInfo));
    Int32 TemporaryRestored = TemporaryInventoryRestore(Server->Runtime, &Packet->Character.InventoryData, &TemporaryInventory, InventorySlotLimit * 64);
    if (TemporaryRestored > 0 || TemporaryInventory.Count > 0) {
        LogMessageFormat(LOG_LEVEL_INFO, "INVENTORY temporary restored: character=%d moved=%d kept=%u",
            Packet->Character.ID, TemporaryRestored, TemporaryInventory.Count);
    }

    Int32 SplitStacks = StackSplitOversized(Server->Runtime, Packet->Character.InventoryData.Slots, &Packet->Character.InventoryData.Count, RUNTIME_INVENTORY_TOTAL_SIZE, InventorySlotLimit * 64);
    if (SplitStacks > 0) {
        LogMessageFormat(LOG_LEVEL_INFO, "INVENTORY stacks split: character=%d new_stacks=%d",
            Packet->Character.ID, SplitStacks);
    }

    if (TestBotIsAccount(Client->Account.AccountID)) {
        TestBotRestockInventory(Server->Runtime, &Packet->Character.InventoryData, InventorySlotLimit * 64);
    }
    Bool DungeonTestTicketsGranted = DungeonTestGrantMandaratEntryTickets(
        Server->Runtime, &Packet->Character.InventoryData, InventorySlotLimit * 64, Client->Account.AccountID) > 0;

    Bool InventoryItemsNormalized = DungeonTestTicketsGranted;
    /* Compactacao do array de slots: remove entradas vazias (ID == 0) preservando
       o SlotIndex de grade (aba * 64 + celula) escolhido pelo jogador, reatribuindo
       apenas indices invalidos ou duplicados e ordenando o array por SlotIndex. */
    {
        Int32 MaxSlots = InventorySlotLimit * 64;
        if (MaxSlots <= 0 || MaxSlots > RUNTIME_INVENTORY_TOTAL_SIZE) {
            MaxSlots = RUNTIME_INVENTORY_TOTAL_SIZE;
        }
        Bool UsedSlots[RUNTIME_INVENTORY_TOTAL_SIZE] = { 0 };
        Int32 Write = 0;
        for (Int32 Read = 0; Read < Packet->Character.InventoryData.Count && Read < RUNTIME_INVENTORY_TOTAL_SIZE; Read += 1) {
            struct _RTItemSlot Slot = Packet->Character.InventoryData.Slots[Read];
            if (Slot.Item.ID == 0) continue;
            RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Slot.Item.ID);
            UInt64 Options = RTItemNormalizeOptions(Data, Slot.ItemOptions);
            if (Options != Slot.ItemOptions) {
                Slot.ItemOptions = Options;
                InventoryItemsNormalized = true;
            }
            if (RTItemNormalizeRemoteCardDuration(Data, &Slot)) InventoryItemsNormalized = true;
            if (Slot.ItemDuration.Serial == 31) {
                Slot.ItemDuration.Serial = 0xF8000000;
                InventoryItemsNormalized = true;
            }
            if (Slot.SlotIndex < (UInt16)MaxSlots && !UsedSlots[Slot.SlotIndex]) {
                UsedSlots[Slot.SlotIndex] = true;
            } else {
                Slot.SlotIndex = RUNTIME_INVENTORY_TOTAL_SIZE;
            }
            Packet->Character.InventoryData.Slots[Write] = Slot;
            Write += 1;
        }
        for (Int32 Index = 0; Index < Write; Index += 1) {
            if (Packet->Character.InventoryData.Slots[Index].SlotIndex < (UInt16)MaxSlots) continue;
            UInt16 FreeSlot = 0;
            while (FreeSlot < (UInt16)MaxSlots && UsedSlots[FreeSlot]) FreeSlot += 1;
            if (FreeSlot >= (UInt16)MaxSlots) {
                while (FreeSlot < RUNTIME_INVENTORY_TOTAL_SIZE && UsedSlots[FreeSlot]) FreeSlot += 1;
            }
            if (FreeSlot < RUNTIME_INVENTORY_TOTAL_SIZE) {
                UsedSlots[FreeSlot] = true;
                Packet->Character.InventoryData.Slots[Index].SlotIndex = FreeSlot;
            }
        }
        for (Int32 Outer = 0; Outer < Write; Outer += 1) {
            for (Int32 Inner = Outer + 1; Inner < Write; Inner += 1) {
                if (Packet->Character.InventoryData.Slots[Outer].SlotIndex > Packet->Character.InventoryData.Slots[Inner].SlotIndex) {
                    struct _RTItemSlot Temp = Packet->Character.InventoryData.Slots[Outer];
                    Packet->Character.InventoryData.Slots[Outer] = Packet->Character.InventoryData.Slots[Inner];
                    Packet->Character.InventoryData.Slots[Inner] = Temp;
                }
            }
        }
        Packet->Character.InventoryData.Count = (UInt32)Write;
    }
    Response->InventorySlotCount = Packet->Character.InventoryData.Count;
    if (Packet->Character.InventoryData.Count > 0) {
        PacketAppendMemoryCopy(
            Packet->Character.InventoryData.Slots,
            sizeof(struct _RTItemSlot) * Packet->Character.InventoryData.Count
        );
    }

    /* Combo, Aura, Modos de Batalha, Moto, Prancha e Asa: espaco fixo do EP42 e as que faltam (RuntimeLib/SpecialSkill.h) */
    Bool QuickSlotsRepaired = false;
    const union _RTCharacterStyle SkillStyle = Packet->Character.CharacterData.Style;
    const Int32 SkillsRepaired = RTSpecialSkillRepair(Runtime, SkillStyle.BattleStyle | (SkillStyle.ExtendedBattleStyle << 3), (Int32)SkillStyle.BattleRank,
        Packet->Character.ForceWingData.Info.Grade > 0 || Packet->Character.CharacterData.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level > 0,
        &Packet->Character.SkillSlotData, &Packet->Character.QuickSlotData, &QuickSlotsRepaired);
    if (SkillsRepaired > 0) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "SPECIAL SKILLS repaired: character=%d rank=%d changes=%d quick_slots=%d", Packet->Character.ID,
            (Int32)SkillStyle.BattleRank, SkillsRepaired, QuickSlotsRepaired);
    }

    /* Conserto (30/12): skill de missao guardada nos slots 70-99 enquanto o cliente a tinha posto em outro. O atalho da barra ficou num
       slot sem skill e o jogo caia ao entrar. Volta a skill (sem atalho proprio) para o slot que o atalho usa. */
    for (UInt32 Quick = 0; Quick < Packet->Character.QuickSlotData.Count; Quick++) {
        Int32 WantedSlot = Packet->Character.QuickSlotData.QuickSlots[Quick].SkillIndex;
        if (WantedSlot < 0 || WantedSlot >= 100) continue;
        Bool Filled = false;
        RTSkillSlotRef Misplaced = NULL;
        for (UInt32 Index = 0; Index < Packet->Character.SkillSlotData.Count; Index++) {
            RTSkillSlotRef Skill = &Packet->Character.SkillSlotData.Skills[Index];
            if (Skill->Index == WantedSlot) { Filled = true; break; }
            if (Misplaced || Skill->Index < 70 || Skill->Index >= 100) continue;
            Bool Usable = false;
            for (Int32 QuestIndex = 0; !Usable && QuestIndex < Runtime->QuestDataCount; QuestIndex++) {
                Usable = Runtime->QuestData[QuestIndex].Reward[2] == (Int32)Skill->ID;
            }
            for (UInt32 Other = 0; Usable && Other < Packet->Character.QuickSlotData.Count; Other++) {
                if (Packet->Character.QuickSlotData.QuickSlots[Other].SkillIndex == Skill->Index) Usable = false;
            }
            if (Usable) Misplaced = Skill;
        }
        if (Filled) continue;
        LogMessageFormat(LOG_LEVEL_ERROR, "INITIALIZE quick slot without skill: character=%d skill_slot=%d moved_skill=%d from=%d",
            Packet->Character.ID, WantedSlot, Misplaced ? (Int32)Misplaced->ID : -1, Misplaced ? (Int32)Misplaced->Index : -1);
        if (Misplaced) Misplaced->Index = (UInt16)WantedSlot;
    }

    Response->SkillSlotCount = Packet->Character.SkillSlotData.Count;
    if (Packet->Character.SkillSlotData.Count > 0) {
        PacketAppendMemoryCopy(
            Packet->Character.SkillSlotData.Skills,
            sizeof(struct _RTSkillSlot) * Packet->Character.SkillSlotData.Count
        );
    }

    Response->QuickSlotCount = Packet->Character.QuickSlotData.Count;
    if (Packet->Character.QuickSlotData.Count > 0) {
        PacketAppendMemoryCopy(
            Packet->Character.QuickSlotData.QuickSlots,
            sizeof(struct _RTQuickSlot) * Packet->Character.QuickSlotData.Count
        );
    }

    Response->EssenceAbilityCount = 0;
    Response->BlendedAbilityCount = 0;
    Response->QuestSlotCount = Packet->Character.QuestSlotData.Count;
    DailyQuestClearFlags(Runtime, &Packet->Character.QuestFlagData);
    memcpy(&Response->QuestFlagInfo, &Packet->Character.QuestFlagData, sizeof(struct _RTCharacterQuestFlagInfo));

    /* Quest de escolher a nacao (696, nivel 52, oficial Morison): o cliente so mostra o grupo 44 com a start_quest 3102 feita
       (0x140A59B14). Para quem esta Sem Nacao e ainda nao fez a 696, a 3102 vai como feita so neste pacote; o salvo nao muda, e
       depois da 696 o proximo login volta a mostrar a historia no ponto certo. */
    const Int32 NationQuestID = 696, NationStartQuestID = 3102;
    RTQuestDataRef NationQuest = RTRuntimeGetQuestByIndex(Runtime, NationQuestID);
    if (NationQuest && Response->NationMask == 0 && (Int32)Response->Level >= NationQuest->Condition.Level) {
        UInt8* QuestFlags = (UInt8*)&Response->QuestFlagInfo;
        Bool NationQuestDone = (QuestFlags[NationQuestID / 8] >> (NationQuestID % 8)) & 1;
        Bool InProgress = false;
        for (Int32 Index = 0; Index < Packet->Character.QuestSlotData.Count; Index++) {
            Int32 SlotQuestID = Packet->Character.QuestSlotData.QuestSlot[Index].QuestIndex;
            if (SlotQuestID == NationQuestID || SlotQuestID == NationStartQuestID) InProgress = true;
        }
        if (!NationQuestDone && !InProgress) {
            QuestFlags[NationStartQuestID / 8] |= (UInt8)(1 << (NationStartQuestID % 8));
            LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION quest offered: character=%d level=%d", Packet->Character.ID, (Int32)Response->Level);
        }
    }

    /* Colecao: o cliente so abre a janela com a 3049 feita, o ultimo passo da historia inicial de cada classe. Quem a abriu pela antiga
       3646 (aposentada no EP42, Collection.c) recebe a 3049 como feita so neste pacote; o salvo nao muda. */
    const Int32 CollectionQuestID = 3049, CollectionOldQuestID = 3646;
    UInt8* CollectionFlags = (UInt8*)&Response->QuestFlagInfo;
    if ((CollectionFlags[CollectionOldQuestID / 8] >> (CollectionOldQuestID % 8)) & 1) {
        CollectionFlags[CollectionQuestID / 8] |= (UInt8)(1 << (CollectionQuestID % 8));
    }

    for (Int32 Index = 0; Index < Packet->Character.QuestSlotData.Count; Index++) {
        RTQuestSlotRef QuestSlot = &Packet->Character.QuestSlotData.QuestSlot[Index];
        RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, QuestSlot->QuestIndex);
        /* Quest salva que nao existe nos dados: o assert derrubava o canal inteiro no login (21/11, bots: canais 1, 2 e 4 cairam
           com SIGABRT). Pula o registro (o cliente nao recebe a quest) e avisa no log. */
        if (!Quest) {
            LogMessageFormat(LOG_LEVEL_ERROR, "INITIALIZE quest skipped: character=%d slot=%d quest=%d (not in quest data)",
                Packet->Character.ID, Index, (Int32)QuestSlot->QuestIndex);
            if (Response->QuestSlotCount > 0) Response->QuestSlotCount -= 1;
            continue;
        }

        UInt16 NpcActionFlags = 0;
        for (Int32 ActionIndex = 0; ActionIndex < QuestSlot->NpcActionIndex; ActionIndex++) {
            NpcActionFlags |= 1 << ActionIndex;
        }

        S2C_DATA_INITIALIZE_QUEST_INDEX* QuestResponse = PacketAppendStruct(S2C_DATA_INITIALIZE_QUEST_INDEX);
        QuestResponse->QuestIndex = QuestSlot->QuestIndex;
        QuestResponse->NpcActionFlags = NpcActionFlags;
        // Quick view checkbox (assumed to be this byte): saved per quest, checked when nothing was saved
        QuestResponse->Unknown1 = QuestTrackingGet(Packet->Character.ID, QuestSlot->QuestIndex) ? 1 : 0;
        QuestResponse->Unknown2 = 1;
        QuestResponse->QuestSlotIndex = Index;
        
        Int32 CounterCount = Quest->MissionMobCount + Quest->MissionItemCount;
        for (Int32 CounterIndex = 0; CounterIndex < CounterCount; CounterIndex++) {
            PacketAppendValue(UInt8, QuestSlot->Counter[CounterIndex]);
        }
    }

    /* EP42 mercenary records are read after quests and before request/craft.
       Keep the native initializer's MercenaryCount zero; insert in the translated frame. */
    UInt32 LegacyMercenaryOffset=Response->Signature.Length;

    /* Quests diarias ja entregues hoje: logo depois dos mercenarios (leitor 0x14088D5A8); contador em +0x18D3 */
    if (!DailyQuestLoad(Client, Packet->Character.ID))
        LogMessageFormat(LOG_LEVEL_ERROR, "Daily quest state unavailable: character=%d (migration 0093 required)", Packet->Character.ID);
    UInt32 DailyQuestRecords = Client->ClientVersion == 681 ? DailyQuestAppendInitialize(Client) : 0;

    /* Merito: os registros vem logo depois das quests e antes das maestrias do Overlord (leitor EP42 0x14088f3ce); o bloco fixo de
       78 bytes vai em +0x2156 do quadro EP42 depois da traducao */
    static struct _RTCharacterSoulAbilityInfo SoulAbilityInfo;
    if (!AbilityStateLoad(Packet->Character.ID, &SoulAbilityInfo)) LogMessageFormat(LOG_LEVEL_ERROR, "Soul ability state unavailable for character %d", Packet->Character.ID);
    static struct _RTCharacterHonorMedalInfo HonorMedalInfo;
    if (!HonorMedalStateLoad(Packet->Character.ID, &HonorMedalInfo)) LogMessageFormat(LOG_LEVEL_ERROR, "Honor medal state unavailable for character %d", Packet->Character.ID);
    /* Conquistas e titulos: depois das diarias e antes dos registros do Pedido (leitor 0x14088D5A8) */
    UInt16 TitleSlots[RUNTIME_CHARACTER_TITLE_SLOT_COUNT];
    UInt32 AchievementRecords = 0, TitleRecords = 0;
    if (!AchievementLoad(Client, Packet->Character.ID, TitleSlots))
        LogMessageFormat(LOG_LEVEL_ERROR, "Achievement state unavailable: character=%d (migrations 0102 and 0103 required)", Packet->Character.ID);
    if (Client->ClientVersion == 681) AchievementAppendInitialize(Client, &AchievementRecords, &TitleRecords);
    /* Pedido da Chloe: registros dos slots na area variavel logo antes dos registros do Merito (RequestCraft.h) */
    if (!RequestCraftLoad(Client, Packet->Character.ID)) LogMessageFormat(LOG_LEVEL_ERROR, "Request craft state unavailable for character %d", Packet->Character.ID);
    Int32 RequestCraftRecords = Client->ClientVersion == 681 ? RequestCraftAppendSlots(Client) : 0;
    /* Resfriamentos: leitor 0x140370508 logo depois dos registros do Pedido (+0x193B) e antes dos do Merito; contador em +8516 */
    /* O personagem do runtime so e criado mais abaixo: a linha guardada e lida aqui e aplicada nele depois (CharacterTimersRestore) */
    static UInt8 TimerData[8192];
    Int32 TimerLength = CharacterTimersFetch(Packet->Character.ID, TimerData, sizeof(TimerData));
    Int32 CooldownRecords = Client->ClientVersion == 681 ? CharacterTimersAppendCooldowns(TimerData, TimerLength, GetMonotonicMilliseconds()) : 0;
    static struct _RTCharacterMeritInfo MeritInfo;
    static UInt8 MeritFixed[MERIT_FIXED_SIZE];
    if (!MeritLoad(Packet->Character.ID, &MeritInfo)) LogMessageFormat(LOG_LEVEL_ERROR, "Merit state unavailable for character %d", Packet->Character.ID);
    if (Client->ClientVersion == 681) {
        Int32 MeritBytes = MeritSerialize(&MeritInfo, MeritFixed, NULL, 0);
        if (MeritBytes > 0) MeritSerialize(&MeritInfo, MeritFixed, (UInt8*)PacketAppendMemory(MeritBytes), MeritBytes);
    }
    /* Servicos com Gems ativos: registros {servico, valor, fim} logo depois dos do Merito (leitor 0x14088D5A8); contador em +0x21AC */
    Timestamp GemGPSExpiredAt = 0;
    Int32 GemServiceRecords = 0;
    if (!GemServiceTeleportLoad(Packet->Character.ID, &GemGPSExpiredAt))
        LogMessageFormat(LOG_LEVEL_ERROR, "Gem teleport state unavailable: character=%d (migration 0091 required)", Packet->Character.ID);
    if (Client->ClientVersion == 681 && GemGPSExpiredAt) {
        PacketAppendValue(Int32, GEM_SERVICE_TELEPORT);
        PacketAppendValue(Int32, 0);
        PacketAppendValue(Int32, (Int32)MIN(GemGPSExpiredAt, (Timestamp)INT32_MAX));
        GemServiceRecords = 1;
    }
    RTGemPoint GemPoints[RUNTIME_CHARACTER_MAX_GEM_POINTS];
    Int32 GemPointCount = 0;
    if (!GemServicePointsLoad(Packet->Character.ID, GemPoints, &GemPointCount))
        LogMessageFormat(LOG_LEVEL_ERROR, "Gem points unavailable: character=%d (migration 0092 required)", Packet->Character.ID);
    for (Int32 Index = 0; Client->ClientVersion == 681 && Index < GemPointCount; Index++) {
        PacketAppendValue(Int32, GEM_SERVICE_POINT);
        PacketAppendValue(Int32, GemPoints[Index].Key);
        PacketAppendValue(Int32, (Int32)GemPoints[Index].ClientEnd);
        GemServiceRecords++;
    }

    Response->BlessingBeadCount = 0;
    Response->MercenaryCount = 0;
    Response->EquipmentAppearanceCount = 0;
    Response->InventoryAppearanceCount = 0;
    Response->AchievementCount = 0;
    Response->TitleCount = 0;
    Response->ExtendedTitleCount = 0;
    Response->CraftCount = 0;
    Response->OverlordMasteryCount = Packet->Character.OverlordData.Count;
    for (Int32 OverlordIndex = 0; OverlordIndex < Packet->Character.OverlordData.Count; OverlordIndex++) {
        UInt16 WireSlot = ((UInt16)Packet->Character.OverlordData.Slots[OverlordIndex].Level << 8) | Packet->Character.OverlordData.Slots[OverlordIndex].MasteryIndex;
        PacketAppendValue(UInt16, WireSlot);
    }

    struct _RTCharacterForceWingInfo TempWingInfo = { 0 };
    memcpy(&TempWingInfo, &Packet->Character.ForceWingData, sizeof(struct _RTCharacterForceWingInfo));
    if (TempWingInfo.Info.Grade == 0 && Packet->Character.CharacterData.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level > 0) {
        TempWingInfo.Info.Grade = 1;
        TempWingInfo.Info.Level = (UInt8)Packet->Character.CharacterData.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level;
        TempWingInfo.Info.Exp = (Int64)Packet->Character.CharacterData.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Exp;
        TempWingInfo.Info.PresetEnabled[0] = 1;
        TempWingInfo.Info.PresetTrainingPointCount[0] = TempWingInfo.Info.Level * RUNTIME_CHARACTER_FORCE_WING_LEVEL_TRAINING_POINT_COUNT;
        TempWingInfo.Info.ArrivalSkillRestoreSlot.SlotIndex = UINT8_MAX;
    }
    Bool WingArrivalSlotsUpdated = RTForceWingInitializeArrivalSlots(Runtime->Context, &TempWingInfo.Info);
    Response->ForceWingInfo = TempWingInfo.Info;

    for (Int32 PresetIndex = 0; PresetIndex < TempWingInfo.Info.PresetSlotCount; PresetIndex++) {
        PacketAppendMemoryCopy(&TempWingInfo.PresetSlots[PresetIndex], sizeof(struct _RTForceWingPresetSlot));
    }
    for (Int32 TrainingIndex = 0; TrainingIndex < TempWingInfo.Info.TrainingSlotCount; TrainingIndex++) {
        PacketAppendMemoryCopy(&TempWingInfo.TrainingSlots[TrainingIndex], sizeof(struct _RTForceWingTrainingSlot));
    }

    Response->CollectionCount = 0;
    Response->TransformCount = 0;
    Response->TranscendenceCount = 0;
    // HonorMedalCount
    // ForceWingCount
    // 

    //Response->SpecialGiftboxCount = 5;
    for (Int32 Index = 0; Index < 0; Index++) {
        RTGiftBoxInfoRef GiftBox = PacketAppendStruct(struct _RTGiftBoxInfo);
        GiftBox->Index = Index;
        GiftBox->ReceivedCount = 0;
        GiftBox->ElapsedTime = 0;
        GiftBox->CooldownTime = 1;
        GiftBox->Active = 0;
    }

    Character = RTRuntimeCreateCharacter(Server->Runtime);
    Character->ClientVersion = Client->ClientVersion;
    Character->Nation = (UInt8)Response->NationMask;
    RTCharacterInitialize(
        Runtime,
        Character,
        &Packet->Character.CharacterData,
        &Packet->Character.EquipmentData,
        &Packet->Character.InventoryData,
        &Packet->Character.SkillSlotData,
        &Packet->Character.QuickSlotData,
        &Packet->Character.QuestSlotData,
        &Packet->Character.QuestFlagData
    );
    Character->CharacterIndex = Packet->CharacterIndex;
    if (WarCharged > 0) Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO; /* salva o Alz descontado pela taxa da guerra */
    if (RTCharacterIsGM(Character) && Client->TransferGMFlags) {
        Character->GMFlags = Client->TransferGMFlags;
    }
    Client->ActiveGMFlags = Character->GMFlags;
    Client->TransferGMFlags = 0;
    if (RTCharacterIsGMGod(Character)) {
        RTCharacterInitializeAttributes(Runtime, Character);
    }
    if (RTCharacterIsGMWall(Character)) {
        Character->Movement.CollisionMask = 0;
    }
    if (RTCharacterIsGM(Character) && Client->GMSpeedMultiplier > 0.0f) {
        Character->Movement.Speed = ((Float32)RUNTIME_MOVEMENT_SPEED_BASE / RUNTIME_MOVEMENT_SPEED_SCALE) * Client->GMSpeedMultiplier;
    }
    Client->RemoteAgentShopOpen = false;
    if (WeaponHandsNormalized || LegacyEquipmentRemoved) {
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_EQUIPMENT;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    }
    if (SkillsRepaired > 0) {
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_SKILLSLOT | (QuickSlotsRepaired ? RUNTIME_CHARACTER_SYNC_QUICKSLOT : 0);
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    }
    if (InventoryItemsNormalized || LegacyInventoryRemoved) {
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    }
    memcpy(&Character->OverlordData, &Packet->Character.OverlordData, sizeof(struct _RTCharacterOverlordInfo));
    Character->OverlordData.Point = Response->OverlordPoint;
    memcpy(&Character->ForceWingInfo, &TempWingInfo, sizeof(struct _RTCharacterForceWingInfo));
    if (Character->ForceWingInfo.Info.Grade > 0) {
        if (WingArrivalSlotsUpdated) Character->SyncMask |= RUNTIME_CHARACTER_SYNC_FORCEWING;
        RTCharacterSyncForceWingLevel(Character);
        RTCharacterInitializeAttributes(Runtime, Character);
    }
    memcpy(&Character->MeritInfo, &MeritInfo, sizeof(struct _RTCharacterMeritInfo));
    memcpy(&Character->SoulAbilityInfo, &SoulAbilityInfo, sizeof(struct _RTCharacterSoulAbilityInfo));
    if (SoulAbilityInfo.EssenceCount || SoulAbilityInfo.KarmaCount) RTCharacterInitializeAttributes(Runtime, Character);
    memcpy(&Character->HonorMedalInfo, &HonorMedalInfo, sizeof(struct _RTCharacterHonorMedalInfo));
    if (HonorMedalInfo.SlotCount) RTCharacterInitializeAttributes(Runtime, Character);
    /* Colecao: estado da conta e bonus de completude (Collection.c) */
    if (!CollectionLoad(Client)) LogMessageFormat(LOG_LEVEL_ERROR, "Collection state unavailable for account %d", Client->Account.AccountID);
    if (CollectionApplyForces(Runtime, Client, Character)) RTCharacterInitializeAttributes(Runtime, Character);
    memcpy(Character->TitleSlots, TitleSlots, sizeof(TitleSlots));
    AchievementApplyForces(Client, Character);
    if (Character->TitleForceCount) RTCharacterInitializeAttributes(Runtime, Character);
    /* Tecnica passiva do Passe ja resgatada (o cliente recebe a mesma no S2C 3003, logo depois do login) */
    Character->EventPassEffectSkillID = (Int32)EventPassActiveEffect(Client->CharacterDatabaseID, NULL);
    if (Character->EventPassEffectSkillID) RTCharacterInitializeAttributes(Runtime, Character);
    if (!StellarStateLoad(Runtime, Client->Account.AccountID, Packet->Character.ID, &Character->StellarLinkInfo))
        LogMessageFormat(LOG_LEVEL_ERROR, "Stellar Link state unavailable: character=%d (migration 0049 required)", Packet->Character.ID);
    if (!StellarForceStateLoad(Runtime, Client->Account.AccountID, Packet->Character.ID, &Character->StellarForceInfo))
        LogMessageFormat(LOG_LEVEL_ERROR, "Stellar Force state unavailable: character=%d (migration 0051 required)", Packet->Character.ID);
    if (Character->StellarLinkInfo.Count || Character->StellarForceInfo.Loaded) RTCharacterInitializeAttributes(Runtime, Character);
    if (!MercenaryStateLoad(Runtime,Client->Account.AccountID,Packet->Character.ID,&Character->MercenaryInfo))
        LogMessageFormat(LOG_LEVEL_ERROR,"Mercenary state unavailable: character=%d (migration 0050 required)",Packet->Character.ID);
    if (!AwakenedAuraStateLoad(Client->CharacterDatabaseID, &Character->AwakenedAuraInfo))
        LogMessageFormat(LOG_LEVEL_ERROR, "Awakened Aura state unavailable: character=%d (migration 0052 required)", Client->CharacterDatabaseID);
    if (!AnimaMasteryStateLoad(Client->Account.AccountID, &Character->AnimaMasteryInfo))
        LogMessageFormat(LOG_LEVEL_ERROR, "Anima Mastery state unavailable: account=%d (migration 0053 required)", Client->Account.AccountID);
    if (Character->AwakenedAuraInfo.SlotCount || Character->AnimaMasteryInfo.StorageCount) RTCharacterInitializeAttributes(Runtime, Character);
    if (!AltarStateLoad(Client->Account.AccountID, Packet->Character.ID, &Character->AltarInfo))
        LogMessageFormat(LOG_LEVEL_ERROR, "Altar state unavailable: character=%d (migrations 0082 and 0083 required)", Packet->Character.ID);
    /* Ja com a perda do tempo fora do jogo: o bonus e o bloco do login usam a mesma condicao */
    RTAltarDecay(&Character->AltarInfo, (Int64)time(NULL));
    if (Character->AltarInfo.Loaded) RTCharacterInitializeAttributes(Runtime, Character);
    if (!DispatchPrepareLogin(Client->Account.AccountID, Packet->Character.ID, &Character->DispatchInfo))
        LogMessageFormat(LOG_LEVEL_ERROR, "Dispatch state unavailable: character=%d (migrations 0084 to 0086 required)", Packet->Character.ID);
    if (Character->DispatchInfo.StatBuffActive) RTCharacterInitializeAttributes(Runtime, Character);
    /* O Buff Platinum soma HP: precisa entrar antes de conferir se o personagem esta vivo e do HP base do INITIALIZE */
    if (!PremiumServiceLoad(Client, Character)) LogMessage(LOG_LEVEL_WARNING, "Premium state unavailable on world entry");
    if (!PlatinumBuffLoad(Client, Character))
        LogMessageFormat(LOG_LEVEL_ERROR, "Platinum buff state unavailable: account=%d (migration 0090 required)", Client->Account.AccountID);
    if (Character->PlatinumBuffSkillID) RTCharacterInitializeAttributes(Runtime, Character);
    Character->GemGPSExpiredAt = GemGPSExpiredAt;
    memcpy(Character->GemPoints, GemPoints, sizeof(GemPoints[0]) * GemPointCount);
    Character->GemPointCount = GemPointCount;
    ServerLoadCharacterGuild(Client->CharacterDatabaseID, &Character->GuildID, Character->GuildName, sizeof(Character->GuildName));
    Client->GuildID = Character->GuildID;
    strncpy(Client->GuildName, Character->GuildName, sizeof(Client->GuildName) - 1);
    Client->GuildName[sizeof(Client->GuildName) - 1] = 0;
    /* Tecnica "Combo Extremo" da classe (skill 724 + classe - 1, grupo 47, slot 122 como no login oficial de 17/11). Sem ela a janela
       de Configuracao de Combo do BM3 fecha o cliente. So para quem ja tem os golpes A/B do BM3. O login atual foi montado antes
       daqui: a tecnica aparece a partir do proximo login (fica salva pela sincronizacao). */
    {
        Int32 BattleStyle = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
        Int32 ComboSkill = BattleStyle >= 1 && BattleStyle <= 9 ? 724 + BattleStyle - 1 : 0;
        Bool HasBm3 = false, HasCombo = false, SlotUsed = false;
        for (UInt32 Index = 0; Index < Character->SkillSlotInfo.Count; Index++) {
            const struct _RTSkillSlot* Slot = &Character->SkillSlotInfo.Skills[Index];
            if (Bm3SkillRole(Slot->ID) == BM3_SKILL_COMBO) HasBm3 = true;
            if (Slot->ID == ComboSkill) HasCombo = true;
            if (Slot->Index == 122) SlotUsed = true;
        }
        if (ComboSkill && HasBm3 && !HasCombo && !SlotUsed && RTCharacterAddSkillSlot(Runtime, Character, ComboSkill, 1, 122)) {
            LogMessageFormat(LOG_LEVEL_CONNECTION, "BM3 combo technique granted: character=%d skill=%d slot=122", Client->CharacterDatabaseID, ComboSkill);
        }
    }
    /* Tecnica de Chegada da Asa (698 "Descida: Retribuicao") no espaco 115, como 589/590 nos 116/117: o cliente (0x14097E584 e a
       tabela de espacos do grupo 33) so envia o 175 se a skill estiver no 115. Sem ela o botao da janela da Asa nao faz nada.
       Como o Combo Extremo acima, aparece a partir do proximo login (fica salva pela sincronizacao). */
    if (Character->ForceWingInfo.Info.Grade >= 1) {
        Bool HasDescent = false, SlotUsed = false;
        for (UInt32 Index = 0; Index < Character->SkillSlotInfo.Count; Index++) {
            const struct _RTSkillSlot* Slot = &Character->SkillSlotInfo.Skills[Index];
            if (Slot->ID == WING_INSTANT_SKILL_DESCENT) HasDescent = true;
            if (Slot->Index == 115) SlotUsed = true;
        }
        if (!HasDescent && !SlotUsed && RTCharacterAddSkillSlot(Runtime, Character, WING_INSTANT_SKILL_DESCENT, 1, 115)) {
            Character->SyncMask |= RUNTIME_CHARACTER_SYNC_SKILLSLOT;
            Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
            LogMessageFormat(LOG_LEVEL_CONNECTION, "WING arrival technique granted: character=%d skill=%d slot=115", Client->CharacterDatabaseID, WING_INSTANT_SKILL_DESCENT);
        }
    }
    /* Configuracao de Combo do BM3 (C2S 3155): sinergias do Fatal sem golpes A/B */
    if (!Bm3ComboConfigLoad(Character, Client->CharacterDatabaseID))
        LogMessageFormat(LOG_LEVEL_ERROR, "BM3 combo config unavailable for character %d", Client->CharacterDatabaseID);
    /* Buffs, Aura/BM e resfriamentos guardados na ultima saida (CharacterTimers.h): voltam com o restante da saida */
    if (CharacterTimersRestore(Runtime, Character, Packet->Character.ID, (UInt32)Packet->CharacterIndex, TimerData, TimerLength) > 0) {
        RTCharacterInitializeAttributes(Runtime, Character);
    }
    memcpy(&Character->MythInfo, &Packet->Character.MythData, sizeof(struct _RTCharacterMythInfo));
    RTCharacterNormalizeMythState(Runtime, Character);
    /* Personagens que ja fizeram a 3663 no ONv 100 antes da liberacao correta: MNv 1 ja no INITIALIZE */
    RTCharacterMythActivate(Runtime, Character, false);
    if (Character->MythInfo.Level > 0 || Character->MeritInfo.GoldSlotCount > 0 || Character->MeritInfo.Extended[0].IsEnabled) {
        RTCharacterInitializeAttributes(Runtime, Character);
    }
    if (TemporaryRestored > 0) {
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY | RUNTIME_CHARACTER_SYNC_TEMPORARY_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    }
    if (SplitStacks > 0) {
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    }

    // A character saved dead (it died and left before resurrecting) would be refused by every
    // action and the client offers no resurrection on entry: bring it back at the dead warp
    if (!RTCharacterIsAlive(Runtime, Character) && RTCharacterResurrectAtDeadWarp(Runtime, Character)) {
        Response->MapID = Character->Info.Position.WorldID;
        Response->Position.X = Character->Info.Position.X;
        Response->Position.Y = Character->Info.Position.Y;
        LogMessageFormat(
            LOG_LEVEL_CONNECTION,
            "Character %d entered dead, resurrected at world %d (%d,%d)",
            Packet->Character.ID,
            Character->Info.Position.WorldID,
            Character->Info.Position.X,
            Character->Info.Position.Y
        );
    }

    Client->CharacterDatabaseID = Packet->Character.ID;
    Character->DungeonHoldKey = Packet->Character.ID; /* acha a instancia guardada para ele (DungeonHold.h) */
    Client->CharacterIndex = Packet->CharacterIndex;
    Client->CharacterEntity = Character->ID;
    Client->CharacterLoading = false;
    if (!BlessingBeadServiceLoad(Client,Character)) LogMessage(LOG_LEVEL_WARNING,"Blessing bead state unavailable on world entry");
    // The runtime character has no name, notifications like the shout (394) need it
    memcpy(Client->CharacterName, Packet->Character.Name, MAX_CHARACTER_NAME_LENGTH);
    Client->CharacterName[MAX_CHARACTER_NAME_LENGTH] = '\0';
    CharacterPresenceEnter(Server, Client, ClientConnection);

    Response->Entity = Character->ID;
    Response->CharacterIndex = Packet->CharacterIndex;

    RTWorldRef World = RTRuntimeGetWorldByID(Runtime, Character->Info.Position.WorldID);
    /* Mapa comum, Central de Teletransporte ou o mapa da Missao de Guerra (Tierra Gloriosa, tipo 5) numa entrada de guerra */
    if (!World || (World->Type != RUNTIME_WORLD_TYPE_GLOBAL && World->WorldIndex != 30 && !WarMapEntry)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Character %d entry rejected: world %d type %d is not an entry world",
            Packet->Character.ID, Character->Info.Position.WorldID, World ? (Int32)World->Type : -1);
        goto error;
    }

    GuildTreasureBPLoadCharacter(Runtime, Client, Character);
    UpgradePointsLoadCharacter(Client);
    LegacyTicketLoadCharacter(Client, Character);

    // EP42 adds skill/battle-rank terms locally; these fields carry the base, not the final maximum.
    Response->BaseHP = RTCharacterInitializeResourceBase(Runtime, Character, true);
    Response->MaxMP = RTCharacterInitializeResourceBase(Runtime, Character, false);
    Response->MaxSP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_MAX];
    Response->MaxBP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_MAX];

    Response->CurrentHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
    Response->CurrentMP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
    Response->CurrentSP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT];
    Response->CurrentBP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT];
    Response->CurrentRage = 0;

    if (Client->ClientVersion == 681) {
        /* Receptor EP42 S2C 142 (0x14088d5a8 -> 0x14088e5fd..0x14088e642):
         * +0x112 (u32): CurrentDP
         * +0x11e (u64): DPDuration (timestamp de expiracao)
         * +0x126 (u32): CharacterIndex */
        UInt64 DPDuration = (Character->Info.Resource.DP > 0) ? ((UInt64)GetTimestamp() + 86400ULL) : 0ULL;
        Response->CurrentRage = (UInt32)Character->Info.Resource.DP;
        memcpy(&Response->CharacterIndex, &DPDuration, sizeof(UInt64));
        memcpy(Response->Unknown7, &Character->GuildRepresentativeCharIndex, sizeof(UInt32));

        LogMessageFormat(LOG_LEVEL_INFO, "EP42 ATTRIBUTES: character=%d HP=%d/%d base=%llu MP=%d/%d base=%u STR=%u DEX=%u INT=%u",
            Packet->Character.ID,
            Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT], Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX],
            (unsigned long long)Response->BaseHP,
            Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT], Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX], Response->MaxMP,
            Response->STR, Response->DEX, Response->INT);
        UInt32 LegacyLength=Response->Signature.Length;
        UInt32 Ep42Length=EP42_INITIALIZE_PREFIX_SIZE+LegacyLength-sizeof(*Response);
        if (Ep42Length>65535) goto error;
        UInt8 *Translated=(UInt8*)_PacketInit(65535,true);
        if (!Ep42TranslateInitialize(Response,LegacyLength,Translated,65535)) {
            LogMessage(LOG_LEVEL_ERROR,"EP42 INITIALIZE rejected: unsupported block or invalid bounds");
            goto error;
        }
        UInt32 BeadOffset = EP42_INITIALIZE_PREFIX_SIZE + Response->NameLength - 1 +
            sizeof(struct _RTItemSlot) * (Response->EquipmentSlotCount + Response->InventorySlotCount) +
            sizeof(struct _RTSkillSlot) * Response->SkillSlotCount +
            sizeof(struct _RTQuickSlot) * Response->QuickSlotCount;
        memcpy(Translated + MERIT_FIXED_OFFSET, MeritFixed, MERIT_FIXED_SIZE);
        memcpy(Translated + 0x21AC, &GemServiceRecords, sizeof(GemServiceRecords));
        memcpy(Translated + 0x18D3, &DailyQuestRecords, sizeof(DailyQuestRecords));
        AchievementWriteInitialize(Client, TitleSlots, Translated, AchievementRecords, TitleRecords);
        RequestCraftWriteInitialize(Client, Translated, RequestCraftRecords);
        /* Altar Interior: condicao, objetos e orbes salvos */
        AltarWriteInitialize(Translated, &Character->AltarInfo);
        CharacterTimersWriteCooldownCount(Translated, CooldownRecords);
        /* Configuracao de Combo do BM3 (+0x3469/+0x346D): zerado, o cliente fechava ao abrir a janela (17/11) */
        Bm3ComboConfigWriteInitialize(Character, Translated);
        /* Habilidade da Alma: registros logo depois das quickslots, antes das Contas Bentas (AbilityState.h) */
        UInt32 SoulAbilityBytes = 0;
        UInt32 MercenaryOffset=EP42_INITIALIZE_PREFIX_SIZE+LegacyMercenaryOffset-sizeof(*Response);
        Ep42Length = AbilityStateWriteInitialize(&SoulAbilityInfo, Translated, Ep42Length, 65535, BeadOffset, &SoulAbilityBytes);
        BeadOffset += SoulAbilityBytes;
        MercenaryOffset+=SoulAbilityBytes;
        UInt32 BeforeBeads=Ep42Length;
        Ep42Length = BlessingBeadServiceWriteInitialize(Server, Character, Translated, Ep42Length, 65535, BeadOffset);
        MercenaryOffset+=Ep42Length-BeforeBeads;
        UInt32 WithMercenaries=MercenaryWriteInitialize(Translated,Ep42Length,65535,MercenaryOffset,&Character->MercenaryInfo);
        if (!WithMercenaries) goto error;
        Ep42Length=WithMercenaries;
        /* Medalha de Honra: registros depois dos do Overlord e antes dos presets/treinos da Asa, que sao o fim da area variavel aqui */
        UInt32 WingBytes = (UInt32)sizeof(struct _RTForceWingPresetSlot) * TempWingInfo.Info.PresetSlotCount +
            (UInt32)sizeof(struct _RTForceWingTrainingSlot) * TempWingInfo.Info.TrainingSlotCount;
        if (WingBytes <= Ep42Length) {
            Ep42Length = HonorMedalStateWriteInitialize(Runtime, &HonorMedalInfo, Translated, Ep42Length, 65535, Ep42Length - WingBytes);
        }
        /* Caixa de Presente: o leitor EP42 pega os registros (+0x225b) depois de tudo que ja esta na area variavel e antes do Armario,
           que o ServerRestoreWardrobe acrescenta em seguida */
        Ep42Length = SpecialBoxWriteInitialize(Client, Translated, Ep42Length, 65535);
        /* Colecao: registros depois dos da Caixa de Presente e antes do Armario (leitor 0x1408903D5) */
        Ep42Length = CollectionWriteInitialize(Client, Translated, Ep42Length, 65535);
        Ep42Length = AwakenedAuraWriteInitialize(&Character->AwakenedAuraInfo, Translated, Ep42Length, 65535);
        if (Translated[8834] || StellarRead32(Translated+8903) || Translated[8916]) {
            LogMessage(LOG_LEVEL_ERROR,"Stellar Link login cursor requires preceding feature blocks to be serialized");
            goto error;
        }
        /* 0x14088D5A8 consumes Stellar Link records before wardrobe records.
           The preceding unimplemented transform/extension blocks remain empty. */
        UInt32 StellarLength = StellarWriteInitialize(Translated, Ep42Length, 65535, Ep42Length,
            Character->StellarLinkInfo.Slots, Character->StellarLinkInfo.Count);
        if (!StellarLength) goto error;
        Ep42Length = StellarLength;
        if (Character->StellarForceInfo.Loaded &&
            !StellarForceWriteInitialize(Translated, Ep42Length, &Character->StellarForceInfo)) {
            goto error;
        }
        Ep42Length = MythWriteInitialize(Runtime->Context, &Character->MythInfo, Translated, Ep42Length, 65535);
        if (Character->MythInfo.Level > 0) {
            LogMessageFormat(LOG_LEVEL_CONNECTION, "Myth INITIALIZE: character=%d mlv=%u exp=%llu points=%d rebirths=%u holy_power=%d",
                Character->CharacterIndex, (UInt32)Character->MythInfo.Level, (unsigned long long)Character->MythInfo.Exp,
                Character->MythInfo.Points, Character->MythInfo.RebirthCount, Character->MythInfo.HolyPower);
        }
        Ep42Length = NewbieSupportWriteInitialize(Client->CharacterDatabaseID, Translated, Ep42Length, 65535);
        /* EventPass do EP42: bloco de temporadas/missoes/niveis da S2C 142 antes do Armario (contadores +0x300E/+0x3012/+0x3016) */
        Ep42Length = EventPassWriteInitialize(Client->CharacterDatabaseID, Translated, Ep42Length, 65535);
        Ep42Length=ServerRestoreWardrobe(Client,Character,Translated,Ep42Length,65535);
        Ep42Length = LegacyTicketWriteInitialize(&Character->LegacyTicket, Translated, Ep42Length, 65535);
        Ep42Length = AnimaMasteryWriteInitialize(&Character->AnimaMasteryInfo, Translated, Ep42Length, 65535);
        /* Despacho de pets: registros entre os da Anima e os peregrinos do Altar (0x14011AC6C) */
        Ep42Length = DispatchWriteInitialize(Translated, Ep42Length, 65535, &Character->DispatchInfo);
        /* O cliente le os peregrinos do Altar logo depois do Despacho (0x14088D5A8) */
        Ep42Length = AltarWriteInitializePilgrims(Translated, Ep42Length, 65535, &Character->AltarInfo);
        LogMessageFormat(LOG_LEVEL_INFO,"EP42 INITIALIZE: length=%u equipment=%u inventory=%u skills=%u quickslots=%u quests=%u",
            Ep42Length,(UInt32)Response->EquipmentSlotCount,Response->InventorySlotCount,
            (UInt32)Response->SkillSlotCount,(UInt32)Response->QuickSlotCount,(UInt32)Response->QuestSlotCount);
        /* Diagnostico: com /tmp/cabal-dump-init no container, grava o login EP42 inteiro para comparar com a captura oficial */
        if (access("/tmp/cabal-dump-init", F_OK) == 0) {
            char DumpPath[64];
            snprintf(DumpPath, sizeof DumpPath, "/tmp/cabal-init-%d.bin", Client->CharacterDatabaseID);
            FILE* Dump = fopen(DumpPath, "wb");
            if (Dump) { fwrite(Translated, 1, ((PacketRef)Translated)->Length, Dump); fclose(Dump); }
            LogMessageFormat(LOG_LEVEL_ERROR, "EP42 INITIALIZE dump: %s length=%u", DumpPath, (UInt32)((PacketRef)Translated)->Length);
        }
        UInt32 GuildTreasureDailyPoints = GuildTreasureBPLoadDailyPoints(Client->CharacterDatabaseID);
        memcpy(Translated + 0x2287, &GuildTreasureDailyPoints, sizeof(UInt32));
        SocketSend(Server->ClientSocket,ClientConnection,Translated);
    } else {
        SocketSend(Server->ClientSocket, ClientConnection, Response);
    }

    PremiumServiceSendBenefits(Server,Client,Character);
    PremiumServiceSendState(Server,Client,Character);
    PlatinumBuffSendLogin(Server, Client, Character);
    // Tabela de Gems da Caixa de Presente (o oficial manda no login, S2C 2801 de 550 bytes)
    SpecialBoxSendPrices(Server->ClientSocket, ClientConnection);

    if (Client->UpgradePoint > 0) {
        S2C_DATA_UPDATE_UPGRAGE_POINTS* UpgradePoints = PacketInit(S2C_DATA_UPDATE_UPGRAGE_POINTS);
        UpgradePoints->Command = S2C_UPDATE_UPGRAGE_POINTS;
        UpgradePoints->UpgradePoint = Client->UpgradePoint;
        UpgradePoints->Timestamp = (UInt64)Client->UpgradePointExpiresAt;
        SocketSend(Server->ClientSocket, ClientConnection, UpgradePoints);
    }

    Character->TestBotGM = TestBotIsAccount(Client->Account.AccountID);
    Character->DungeonTelemetryEnabled = TestBotIsTelemetryAccount(Client->Account.AccountID);
    if (Character->TestBotGM) Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;

    // The spawn sends the players and mobs around, the client drops them before INITIALIZE
    RTWorldSpawnCharacter(Runtime, World, Character->ID);
    if (RTCharacterIsGMInvisible(Character)) {
        ServerSendGMInvisibleState(Server, Client, Client->CharacterIndex, 1);
    }
    // The official server sends the chat tabs (S2C 3144) in this entry burst; without them the EP42 client shows no chat
    if (ServerChatTabsEnabled()) ServerSendChatTabs(Server, ClientConnection, Client);

    // Party state: the official burst has S2C 2046 (15 bytes) and S2C 2056 (788 bytes), both all zero for a character without a party.
    // The client receiver of 2056 (0x1408e2d30) marks the party system as ready; without it every invite shows "you cannot invite people now".
    /* S2C 2110 (efeitos ativos: buffs, BM, Aura) vem antes do 2046/2056 no oficial, em todo login */
    if (Client->ClientVersion == 681) CharacterTimersSendBuffList(Server, ClientConnection, Character, GetMonotonicMilliseconds());
    if (Server->OnFieldBossRaidCharacterEnterWorld) Server->OnFieldBossRaidCharacterEnterWorld(Server, Client, Character);
    NationWarOnCharacterEnterWorld(Server, Client, Character); /* S2C 600 nos canais de lobby/batalha */
    EventBingoOnCharacterLogin(Server, Client); /* Bingo e troca da Yul: agenda os S2C 1002 e 1008; nao faz nada com [EventBingo] Enabled = 0 */
    EventPassOnCharacterLogin(Server, Client); /* EventPass EP42: agenda 2999 -> 3002/3005 -> 3001; nao faz nada com [EventPass] Enabled = 0 */
    SeasonMissionOnCharacterLogin(Server, Client); /* Missao de Temporada: agenda o S2C 3126; nao faz nada com [SeasonMission] Enabled = 0 */
    S2C_DATA_PARTY_STATE_2046* PartyFlags = PacketInit(S2C_DATA_PARTY_STATE_2046);
    PartyFlags->Command = S2C_PARTY_STATE_2046;
    SocketSend(Server->ClientSocket, ClientConnection, PartyFlags);
    S2C_DATA_PARTY_INFO* PartyInfo = PacketInit(S2C_DATA_PARTY_INFO);
    PartyInfo->Command = S2C_PARTY_INFO;
    /* Sem grupo: aviso do calabouco guardado (canal, calabouco, prazo) e o "em progresso" do menu */
    if (Client->ClientVersion == 681) DungeonHoldWriteNotice(Server, Character, Client->CharacterDatabaseID, PartyInfo->Data, sizeof(PartyInfo->Data));
    SocketSend(Server->ClientSocket, ClientConnection, PartyInfo);
    // Back to the world while the party still exists: the 2056 above says no party, S2C 2016 brings it back (not captured, see RETOMADA.md)
    ServerSendPartyOnEntry(Server, Client);
    Client->ViewRefreshTimestamp = GetMonotonicMilliseconds() + SERVER_CHARACTER_VIEW_REFRESH_DELAY;

    // Notifica o cliente sobre itens pendentes no inventário cash (exibe "Existem itens no inventário cash")
    if (CashAppendList(Client->CharacterDatabaseID) > 0) {
        S2C_DATA_CASH_INVENTORY_LIST* CashList = PacketInit(S2C_DATA_CASH_INVENTORY_LIST);
        CashList->Command = S2C_CASH_INVENTORY_LIST;
        CashList->Result = 0;
        CashList->Count = (UInt16)CashAppendList(Client->CharacterDatabaseID);
        SocketSend(Server->ClientSocket, ClientConnection, CashList);
        LogMessageFormat(LOG_LEVEL_INFO, "INITIALIZE: sent cash inventory list for character=%d", Character->ID);
    }

    LogMessageFormat(LOG_LEVEL_CONNECTION, "Account %d entered world with character %d connection=%d map=%d",
        Client->Account.AccountID, Client->CharacterDatabaseID, ClientConnection->ID, Character->Info.Position.WorldID);
    return;

error:
    if (ClientConnection) {
        SocketDisconnect(Server->ClientSocket, ClientConnection);
    }
}
