#include "CharacterTimers.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "GemServices.h"
#include "GPSWarpRequest.h"
#include "MercenaryService.h"
#include "NationWar.h"
#include "NationReward.h"
#include <stddef.h>

// EP42 S2C 244 receiver (0x1408fbe94): the destination world is a UInt32 at +0x34 and the dungeon field at +0x38; the
// EP35 layout of S2C_DATA_WARP puts WorldID at +55. With garbage at +0x34 the client takes the "same world" branch and
// only applies the new coordinates inside the current map. Write the EP42 field for version 681 clients.
#define WARP_EP42_WORLD_OFFSET 0x34
static Void WarpFillEp42World(RTCharacterRef Character, S2C_DATA_WARP* Response) {
    if (Character->ClientVersion != 681) return;
    UInt32 WorldID = (UInt32)Character->Info.Position.WorldID;
    memcpy((UInt8*)Response + WARP_EP42_WORLD_OFFSET, &WorldID, sizeof(WorldID));
}

Void WarpFormatEp42Response(
    RTCharacterRef Character,
    RTWorldRef DestinationWorld,
    S2C_DATA_WARP* Response,
    Bool Success
) {
    if (!Character || Character->ClientVersion != 681) return;

    UInt32 WorldID = (UInt32)Character->Info.Position.WorldID;
    UInt32 DungeonID = 0;
    if (Success && DestinationWorld &&
        (DestinationWorld->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON ||
         DestinationWorld->Type == RUNTIME_WORLD_TYPE_DUNGEON) &&
        DestinationWorld->DungeonID > 0) {
        DungeonID = (UInt32)DestinationWorld->DungeonID;
        Response->WorldType = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    }

    PacketAppendMemory(68 - sizeof(*Response));
    UInt8* Wire = (UInt8*)Response;
    memset(Wire + 0x32, 0, 68 - 0x32);
    Wire[0x32] = Success ? 0 : 1;
    memcpy(Wire + 0x34, &WorldID, sizeof(WorldID));
    memcpy(Wire + 0x38, &DungeonID, sizeof(DungeonID));
}

// EP42 "Teletransporte para Calabouço": using a dungeon entry item and confirming sends WARP with NpcID 206 and the
// dungeon index (QDungeonIdx, UInt32) at +17. The destination is the dungeon entrance in the open world: the warp point
// closest to the NPC that offers the dungeon (e.g. 4103 -> NPC 41 in Forte Ruína -> warp 318 at (40,175)).
#define WARP_NPC_ID_DUNGEON_ENTRY_ITEM 206
#define WARP_DUNGEON_ENTRY_ITEM_OFFSET 17

static Bool WarpToDungeonEntrance(RTRuntimeRef Runtime, RTEntity Entity, RTCharacterRef Character, Int32 DungeonID) {
    if (!RTCharacterIsAlive(Runtime, Character) || RTCharacterIsUnmovable(Runtime, Character)) return false;
    if (Character->Movement.IsMoving || Character->Movement.IsDeadReckoning) return false;

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!World || World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON) return false;

    RTDungeonDataRef Requested = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
    if (!Requested) return false;
    if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < Requested->EntryConditionLevel) return false;

    Int32 TargetWorldID = 0, TargetX = 0, TargetY = 0;

    // FailWarpNpcID in official Cabal data is the warp_point index for the entrance portal outside the dungeon
    if (Requested->FailWarpNpcID > 0) {
        RTWarpIndexRef WarpIndex = RTRuntimeGetWarpIndexByID(Runtime, Requested->FailWarpNpcID);
        RTPositionRef Pos = WarpIndex ? RTWarpResolveTargetPosition(WarpIndex, Character->Nation) : NULL;
        if (Pos) {
            TargetWorldID = WarpIndex->WorldID;
            TargetX = Pos->X;
            TargetY = Pos->Y;
        }
    }

    if (TargetWorldID <= 0) {
        RTWarpRef Offer = RTRuntimeFindDungeonEntrance(Runtime, DungeonID);
        if (!Offer) return false;
        if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < Offer->Level) return false;

        RTNpcRef Npc = RTRuntimeGetNpcByWorldNpcID(Runtime, Offer->WorldID, Offer->NpcID);
        if (!Npc) return false;

        TargetWorldID = Offer->WorldID;
        TargetX = Npc->X;
        TargetY = Npc->Y;
        Int32 BestDistance = 0x7fffffff;
        for (Int32 Index = 0; Index < Runtime->WarpIndexCount; Index++) {
            RTWarpIndexRef Candidate = &Runtime->WarpIndices[Index];
            if (Candidate->WorldID != Offer->WorldID) continue;
            RTPositionRef Pos = RTWarpResolveTargetPosition(Candidate, Character->Nation);
            if (!Pos) continue;
            Int32 DX = Pos->X - Npc->X, DY = Pos->Y - Npc->Y;
            Int32 Distance = DX * DX + DY * DY;
            if (Distance < BestDistance) { BestDistance = Distance; TargetX = Pos->X; TargetY = Pos->Y; }
        }
    }

    RTWorldRef NewWorld = RTRuntimeGetWorldByID(Runtime, TargetWorldID);
    if (!NewWorld) return false;

    RTWorldDespawnCharacter(Runtime, World, Entity);
    Character->Info.Position.X = TargetX;
    Character->Info.Position.Y = TargetY;
    Character->Info.Position.WorldID = TargetWorldID;
    Float32 OldSpeed = Character->Movement.Speed;
    UInt32 CollisionMask = RTCharacterIsGMWall(Character) ? 0 : RUNTIME_WORLD_TILE_WALL;
    RTMovementInitialize(Runtime, &Character->Movement, TargetX, TargetY, RUNTIME_MOVEMENT_SPEED_BASE, CollisionMask);
    if (OldSpeed > 0.0f) {
        Character->Movement.Speed = OldSpeed;
    }
    RTWorldSpawnCharacter(Runtime, NewWorld, Entity);
    return true;
}

/* Depois do Talisma ou da ressurreicao com Gems, o cliente so levanta o personagem com o sucesso do S2C 244 (0x1408FBE94). Pede com o
   NpcID 203 ao receber o S2C 2095 (GemServiceReviveStandUp); o 63 (voltar) de quem o servidor ja reviveu tem a mesma resposta, para a tela de morte nao ficar presa. */
static Void WarpAnswerReviveInPlace(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const C2S_DATA_WARP* Packet) {
    RTRuntimeRef Runtime = Server->Runtime;
    const Bool Alive = RTCharacterIsAlive(Runtime, Character);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "WARP revive in place: character=%d npc=%d alive=%d pending=%d world=%d position=(%d,%d)",
        Client->CharacterDatabaseID, Packet->NpcID, Alive, Character->RevivedInPlace, Character->Info.Position.WorldID,
        Character->Info.Position.X, Character->Info.Position.Y);
    S2C_DATA_WARP* Response = PacketInit(S2C_DATA_WARP);
    Response->Command = S2C_WARP;
    Response->AccumulatedExp = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
    Response->AccumulatedOxp = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp;
    Response->AccumulatedMxp = Character->MythInfo.Exp;
    Response->Currency = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    Response->Position.X = Character->Info.Position.X;
    Response->Position.Y = Character->Info.Position.Y;
    Response->Entity = Client->CharacterEntity;
    WarpFormatEp42Response(Character, RTRuntimeGetWorldByCharacter(Runtime, Character), Response, Alive);
    SocketSend(Server->ClientSocket, Client->Connection, Response);
    if (!Alive) return;
    Character->RevivedInPlace = false;
    RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_HP);
    RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_MP);
    /* Ao levantar, o cliente apaga os proprios buffs (0x140508E50). Quem reviveu mantendo os buffs recebe a lista de novo (S2C 2110),
       sempre depois do 244; um buff que o cliente ainda tenha so e atualizado. */
    const Bool ResendBuffs = !Character->DeathBuffsEnded && Character->BuffList.Count > 0;
    if (ResendBuffs) CharacterTimersSendBuffList(Server, Client->Connection, Character, GetMonotonicMilliseconds());
    LogMessageFormat(LOG_LEVEL_CONNECTION, "REVIVE buffs: character=%d resent=%d count=%d",
        Client->CharacterDatabaseID, ResendBuffs, Character->BuffList.Count);
}

CLIENT_PROCEDURE_BINDING(WARP) {
    if (!Character) goto error;

    if (Character->ClientVersion == 681 && (Packet->NpcID == RUNTIME_NPC_ID_REVIVE_IN_PLACE ||
        (Packet->NpcID == RUNTIME_NPC_ID_DEAD && Character->RevivedInPlace && RTCharacterIsAlive(Runtime, Character)))) {
        return WarpAnswerReviveInPlace(Server, Client, Character, Packet);
    }

    RTWorldRef Origin = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (Origin && Origin->Mandarat.Enabled) {
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "Mandarat portal request: dungeon=%d room=%d npc=%d warp=%d position=(%d,%d)",
            Origin->DungeonID, Origin->Mandarat.CurrentRoom, Packet->NpcID, Packet->WarpIndex,
            Character->Info.Position.X, Character->Info.Position.Y);
    }

    Bool ViaLocomotivaGate = Client->LocomotivaGateDeadline > GetMonotonicMilliseconds() &&
        Character->Info.Position.WorldID == LOCOMOTIVA_PILOT_PORTAL_WORLD_ID &&
        Packet->NpcID == LOCOMOTIVA_PILOT_PORTAL_NPC_ID &&
        (Packet->WarpIndex == 0 || Packet->WarpIndex == LOCOMOTIVA_PILOT_PORTAL_ORDER);
    Client->LocomotivaGateDeadline = 0;

    Bool Warped = false, ViaDungeonItem = false, ViaGPS = false, ViaGM = false, ViaGem = false, ViaWar = false, ConsumedPendingGM = false;
    Bool DungeonRespawn = false;
    const Int32 FromX = Character->Movement.PositionCurrent.X, FromY = Character->Movement.PositionCurrent.Y;
    if (Client->PendingGMTeleport.Active) {
        if (Client->PendingGMTeleport.Deadline >= GetMonotonicMilliseconds() && RTCharacterIsGM(Character)) {
            ConsumedPendingGM = true;
            ViaGM = true;
            RTWorldRef Dest = NULL;
            if (Client->PendingGMTeleport.TargetDungeonID > 0) {
                for (Int32 Index = 0; Index < Runtime->DungeonInstanceCount; Index++) {
                    RTWorldRef Candidate = &Runtime->Dungeons[Index];
                    if (Candidate->WorldIndex != Client->PendingGMTeleport.TargetWorldID ||
                        Candidate->DungeonID != Client->PendingGMTeleport.TargetDungeonID ||
                        Candidate->CharacterCount <= 0) continue;
                    if (Client->PendingGMTeleport.TargetOwnerSerial &&
                        Candidate->Owner.Serial != Client->PendingGMTeleport.TargetOwnerSerial) continue;
                    Dest = Candidate;
                    break;
                }
            } else {
                Dest = RTRuntimeGetWorldByID(Runtime, Client->PendingGMTeleport.TargetWorldID);
                if (Dest && Dest->Type != RUNTIME_WORLD_TYPE_GLOBAL && Dest->WorldIndex != 30) Dest = NULL;
            }
            if (Dest) {
                Client->DeferDungeonRespawnMobs = (Dest != Origin);
                Warped = RTRuntimeWarpCharacterDirect(
                    Runtime,
                    Client->CharacterEntity,
                    Dest,
                    Client->PendingGMTeleport.TargetX,
                    Client->PendingGMTeleport.TargetY,
                    true
                );
                Client->DeferDungeonRespawnMobs = false;
            }
            if (Warped) {
                Character->GMDungeonVisitor = Client->PendingGMTeleport.IsDungeonVisitor;
                LogMessageFormat(LOG_LEVEL_CONNECTION,
                    "GM /tp warp completed: account=%d character=%d target_world=%d dungeon=%d visitor=%d pos=(%d,%d)",
                    Client->Account.AccountID, Client->CharacterDatabaseID,
                    Dest->WorldIndex, Dest->DungeonID, (Int32)Character->GMDungeonVisitor,
                    Character->Info.Position.X, Character->Info.Position.Y);
            }
        }
        memset(&Client->PendingGMTeleport, 0, sizeof(Client->PendingGMTeleport));
    }
    else if (Packet->NpcID == RUNTIME_NPC_ID_GM_EP42 || Packet->NpcID == RUNTIME_NPC_ID_GM) {
        ViaGM = true;
        if (RTCharacterIsGM(Character)) {
            if (Packet->NpcID == RUNTIME_NPC_ID_GM_EP42 && Packet->Signature.Length >= 23) {
                const UInt8* Raw = (const UInt8*)Packet;
                UInt8 TargetY = Raw[17];
                UInt8 TargetX = Raw[18];
                UInt32 TargetWorldID = 0;
                memcpy(&TargetWorldID, Raw + 19, sizeof(TargetWorldID));
                RTWorldRef Dest = NULL;
                if (Origin && (Int32)TargetWorldID == Origin->WorldIndex) {
                    Dest = Origin;
                } else {
                    Dest = RTRuntimeGetWorldByID(Runtime, (Int32)TargetWorldID);
                    if (Dest && Dest->Type != RUNTIME_WORLD_TYPE_GLOBAL && Dest->WorldIndex != 30) Dest = NULL;
                }
                if (Dest) {
                    Warped = RTRuntimeWarpCharacterDirect(
                        Runtime,
                        Client->CharacterEntity,
                        Dest,
                        (Int32)TargetX,
                        (Int32)TargetY,
                        true
                    );
                }
                LogMessageFormat(Warped ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR,
                    "GM warp (EP42 NpcID=201): account=%d character=%d target_world=%u pos=(%u,%u) result=%d",
                    Client->Account.AccountID, Client->CharacterDatabaseID,
                    TargetWorldID, (UInt32)TargetX, (UInt32)TargetY, Warped);
            } else if (Packet->NpcID == RUNTIME_NPC_ID_GM && Packet->WarpIndex > 0) {
                RTWarpIndexRef WarpIdx = RTRuntimeGetWarpIndexByID(Runtime, Packet->WarpIndex);
                RTPositionRef Pos = WarpIdx ? RTWarpResolveTargetPosition(WarpIdx, Character->Nation) : NULL;
                RTWorldRef Dest = Pos ? RTRuntimeGetWorldByID(Runtime, WarpIdx->WorldID) : NULL;
                if (Dest && (Dest->Type == RUNTIME_WORLD_TYPE_GLOBAL || Dest->WorldIndex == 30)) {
                    Warped = RTRuntimeWarpCharacterDirect(
                        Runtime,
                        Client->CharacterEntity,
                        Dest,
                        Pos->X,
                        Pos->Y,
                        true
                    );
                }
            }
        }
    }
    else if (Packet->NpcID == RUNTIME_NPC_ID_WAR_LOBBY && Client->ClientVersion == 681) {
        /* Fim da Missao de Guerra: do campo para o lobby (NationWar.c) */
        ViaWar = true;
        Warped = NationWarWarpToLobby(Server, Client, Character);
    }
    else if (Packet->NpcID == WARP_NPC_ID_DUNGEON_ENTRY_ITEM && Packet->Signature.Length > WARP_DUNGEON_ENTRY_ITEM_OFFSET + sizeof(UInt32)) {
        UInt32 DungeonID = 0;
        memcpy(&DungeonID, (UInt8*)Packet + WARP_DUNGEON_ENTRY_ITEM_OFFSET, sizeof(UInt32));
        Int32 FromWorldID = Character->Info.Position.WorldID;
        Warped = WarpToDungeonEntrance(Runtime, Client->CharacterEntity, Character, (Int32)DungeonID);
        ViaDungeonItem = true;
        LogMessageFormat(Warped ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR,
            "WARP dungeon entry item: account=%d character=%d dungeon=%u result=%d source=%d target=%d position=(%d,%d)",
            Client->Account.AccountID, Client->CharacterDatabaseID, DungeonID, Warped,
            FromWorldID, (Int32)Character->Info.Position.WorldID, Character->Info.Position.X, Character->Info.Position.Y);
    }
    else if (Packet->NpcID == GEM_WARP_NPC_ID_POINT && Client->ClientVersion == 681) {
        ViaGem = true;
        Warped = GemServicePointWarp(Server, Client, Character, Packet);
    }
    else if (Packet->NpcID == GEM_WARP_NPC_ID_MEMBER && Client->PendingGemTeleport.Deadline) {
        ViaGem = true;
        Warped = GemServiceMemberWarp(Server, Client, Character);
    }
    else if (Packet->NpcID==RUNTIME_NPC_ID_NAVIGATION && Client->ClientVersion==681) {
        Int32 GPSIndex=0;
        if (!GPSWarpRequestIndex(Packet,&GPSIndex)) goto error;
        /* Teleporte de Recompensa da Nacao: quem nao e da vencedora manda o slot da Pedra de Teleporte, que e gasta */
        Int32 StoneSlot=-1;
        const Bool NeedsStone=NationRewardIsWarpPoint(GPSIndex) && (!NationRewardWinner() || Character->Nation!=NationRewardWinner());
        if (NeedsStone) {
            RTItemSlotRef Stone=RTInventoryGetSlot(Runtime,&Character->InventoryInfo,Packet->SlotIndex);
            if (Stone && (Stone->Item.ID & RUNTIME_ITEM_MASK_INDEX)==NATION_REWARD_WARP_ITEM) StoneSlot=Packet->SlotIndex;
            for (UInt32 Index=0; StoneSlot<0 && Index<Character->InventoryInfo.Count; Index++) {
                RTItemSlotRef Slot=&Character->InventoryInfo.Slots[Index];
                if ((Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX)==NATION_REWARD_WARP_ITEM) StoneSlot=Slot->SlotIndex;
            }
            LogMessageFormat(LOG_LEVEL_CONNECTION,"NATION_REWARD warp: character=%d point=%d requested_slot=%d stone_slot=%d",
                Client->CharacterDatabaseID,GPSIndex,(Int32)Packet->SlotIndex,StoneSlot);
        }
        Warped=(!NeedsStone || StoneSlot>=0) &&
            RTRuntimeWarpCharacter(Runtime,Client->CharacterEntity,Packet->NpcID,GPSIndex,Packet->SlotIndex);
        ViaGPS=true;
        if (Warped && StoneSlot>=0) {
            RTItemSlotRef Stone=RTInventoryGetSlot(Runtime,&Character->InventoryInfo,StoneSlot);
            if (Stone && Stone->ItemOptions>1) Stone->ItemOptions-=1;
            else RTInventoryClearSlot(Runtime,&Character->InventoryInfo,StoneSlot);
            Character->SyncMask|=RUNTIME_CHARACTER_SYNC_INVENTORY;
            Character->SyncPriority|=RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
        }
        LogMessageFormat(LOG_LEVEL_CONNECTION,"GPS warp: account=%d point=%d result=%d world=%d position=(%d,%d)",
            Client->Account.AccountID,GPSIndex,Warped,Character->Info.Position.WorldID,
            Character->Info.Position.X,Character->Info.Position.Y);
    }
    else {
        // The captured EP42 request can send order 0 after selecting 4104 in opcode 2029.
        Int32 WarpIndex = ViaLocomotivaGate ? LOCOMOTIVA_PILOT_PORTAL_ORDER : Packet->WarpIndex;
        if (!ViaLocomotivaGate && Character->ClientVersion == 681 && Origin &&
            RTRuntimeGetNpcByWorldNpcID(Runtime, Origin->WorldIndex, Packet->NpcID)) {
            RTWarpRef Warp = RTRuntimeGetWarpByClientIndex(Runtime, Origin->WorldIndex, Packet->NpcID, WarpIndex);
            if (Warp) {
                WarpIndex = Warp->Index;
            } else {
                Warp = RTRuntimeGetWarpByWorldNpcID(Runtime, Origin->WorldIndex, Packet->NpcID, WarpIndex);
                if (Warp) {
                    WarpIndex = Warp->Index;
                }
            }
        }
        DungeonRespawn = Origin &&
            (Origin->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON || Origin->Type == RUNTIME_WORLD_TYPE_DUNGEON) &&
            !RTCharacterIsAlive(Runtime, Character) &&
            (Packet->NpcID == RUNTIME_NPC_ID_DEAD || Packet->NpcID == RUNTIME_NPC_ID_QUEST_DUNGEON_EXIT);
        Client->DeferDungeonRespawnMobs = DungeonRespawn;
        Warped = RTRuntimeWarpCharacter(Runtime, Client->CharacterEntity, Packet->NpcID, WarpIndex, Packet->SlotIndex);
        Client->DeferDungeonRespawnMobs = false;
    }
    if (Warped && !ViaGM && !ViaGem && !ViaWar) NationWarLeaveLostBase(Server, Client, Character, FromX, FromY);

    if (!Warped) {
        LogMessageFormat(
            LOG_LEVEL_ERROR,
            "WARP refused: account=%d character=%d connection=%d length=%d npc=%d warp=%d slot=%d alive=%d world=%d position=(%d,%d)",
            Client->Account.AccountID,
            Client->CharacterDatabaseID,
            Connection->ID,
            Packet->Signature.Length,
            Packet->NpcID,
            Packet->WarpIndex,
            Packet->SlotIndex,
            RTCharacterIsAlive(Runtime, Character),
            Character->Info.Position.WorldID,
            Character->Info.Position.X,
            Character->Info.Position.Y
        );

        LogPacketSample("world", C2S_WARP, Connection->ID,
            (const UInt8*)Packet, Packet->Signature.Length, offsetof(C2S_DATA_WARP, NpcID));

        S2C_DATA_WARP* Response = PacketInit(S2C_DATA_WARP);
        Response->Command = S2C_WARP;
        Response->AccumulatedExp = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
        Response->AccumulatedOxp = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp;
        Response->AccumulatedMxp = Character->MythInfo.Exp;
        Response->Currency = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
        Response->Position.X = Character->Info.Position.X;
        Response->Position.Y = Character->Info.Position.Y;
        Response->WorldID = Character->Info.Position.WorldID;
        Response->Result = 0;
        if ((ViaGM || ViaGem || ViaWar) && Character->ClientVersion == 681) {
            WarpFormatEp42Response(Character, Origin, Response, false);
        } else if (ViaGPS) {
            WarpFillEp42World(Character, Response);
        }
        return SocketSend(Socket, Connection, Response);
    }

    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

    S2C_DATA_WARP* Response = PacketInit(S2C_DATA_WARP);
    Response->Command = S2C_WARP;
    Response->AccumulatedExp = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
    Response->AccumulatedOxp = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp;
    Response->AccumulatedMxp = Character->MythInfo.Exp;
    Response->Currency = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    Response->Position.X = Character->Info.Position.X;
    Response->Position.Y = Character->Info.Position.Y;
    Response->WorldID = Character->Info.Position.WorldID;
    Response->Entity = Client->CharacterEntity;
    RTWorldRef DungeonWorld = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (Character->ClientVersion == 681 && !DungeonRespawn) {
        WarpFormatEp42Response(Character, DungeonWorld, Response, true);
        if (DungeonWorld && DungeonWorld != Origin &&
            DungeonWorld->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON && DungeonWorld->DungeonID > 0) {
            LogMessageFormat(LOG_LEVEL_CONNECTION,
                "Quest dungeon entered: account=%d character=%d connection=%d dungeon=%u source=%d world=%u",
                Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID,
                (UInt32)DungeonWorld->DungeonID, Origin ? Origin->WorldIndex : 0,
                (UInt32)Character->Info.Position.WorldID);
        }
    } else {
        Response->Result = 1;
        WarpFillEp42World(Character, Response);
        if (Character->ClientVersion == 681 && DungeonWorld && DungeonWorld != Origin &&
            DungeonWorld->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON && DungeonWorld->DungeonID > 0) {
            const UInt32 DungeonID = DungeonWorld->DungeonID;
            Response->Entity = Client->CharacterEntity;
            Response->WorldType = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
            PacketAppendMemory(68 - sizeof(*Response));
            memcpy((UInt8*)Response + 0x38, &DungeonID, sizeof(DungeonID));
            memset((UInt8*)Response + 0x3c, 0, sizeof(UInt64));
            LogMessageFormat(LOG_LEVEL_CONNECTION,
                "Quest dungeon entered: account=%d character=%d connection=%d dungeon=%u source=%d world=%u",
                Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID, DungeonID,
                Origin ? Origin->WorldIndex : 0, (UInt32)Character->Info.Position.WorldID);
        }
    }
    SocketSend(Socket, Connection, Response);
    if (DungeonWorld && DungeonWorld == Origin && RTCharacterIsAlive(Runtime, Character) &&
        !(Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) &&
        Character->MercenaryActive.Count) {
        MercenaryRelocateAll(Server, Character, DungeonWorld);
    }
    if (DungeonRespawn && DungeonWorld && !(Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) {
        // The client processes the warp before the mob list at the new position.
        ServerBroadcastMobListToClient(Server, Client);
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "Dungeon resurrection: account=%d character=%d connection=%d dungeon=%d npc=%d world=%d position=(%d,%d) same_instance=%d",
            Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID, Origin->DungeonID, Packet->NpcID,
            DungeonWorld->WorldIndex, Character->Info.Position.X, Character->Info.Position.Y, DungeonWorld == Origin);
    } else if (ViaGM && ConsumedPendingGM && DungeonWorld && DungeonWorld != Origin &&
               !(Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) {
        if (DungeonWorld->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON ||
            DungeonWorld->Type == RUNTIME_WORLD_TYPE_DUNGEON) {
            ServerBroadcastMobListToClient(Server, Client);
        }
    }
    /* Todo warp (portal, NPC, GPS, GM): reenvia jogadores e mobs em volta quando o mapa termina de carregar */
    if (!(Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) {
        if (Server->OnFieldBossRaidCharacterEnterWorld) Server->OnFieldBossRaidCharacterEnterWorld(Server, Client, Character);
        Client->ViewRefreshTimestamp = GetMonotonicMilliseconds() + SERVER_CHARACTER_VIEW_REFRESH_DELAY;
    }
    return;

error:
	return SocketDisconnect(Socket, Connection);
}
