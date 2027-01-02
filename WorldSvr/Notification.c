#include "ClientProtocol.h"
#include "AuraMode.h"
#include "BattleMode.h"
#include "Bm3Synergy.h"
#include "ComboMode.h"
#include "VehicleMode.h"
#include "IPCProtocol.h"
#include "Notification.h"
#include "Server.h"
#include "MobSpawn.h"
#include "CharacterSpawn.h"
#include "MercenaryService.h"
#include "AwakenedAuraState.h"
#include "DispatchState.h"
#include "AltarState.h"
#include "PlatinumBuff.h"
#include "GemServices.h"
#include <stddef.h>
#include <stdlib.h>

Void BroadcastUserList(
    ServerContextRef Server
) {
    IPC_DATA_WORLD_NFYUSERLIST* Notification = PacketInit(IPC_DATA_WORLD_NFYUSERLIST);
    Notification->Command = IPC_WORLD_NFYUSERLIST;
    Notification->PlayerCount = Server->ClientSocket->Connections.Count;
    Notification->MaxPlayerCount = Server->ClientSocket->MaxConnectionCount;
    SocketSendAll(Server->MasterSocket, Notification);
}

/* Official EP42 (Locomotiva capture 08/11): every gate of the instance arrives in the entry 202 and its death reaches
   the client wherever it is. The client draws the gates from its own data, so a missed death leaves the gate closed. */
static Bool ServerMobAlwaysInView(RTWorldRef World, RTMobRef Mob) {
    if (!World || !Mob) return false;
    if (World->Type != RUNTIME_WORLD_TYPE_QUEST_DUNGEON && World->Type != RUNTIME_WORLD_TYPE_DUNGEON) return false;
    if (Mob->Spawn.MissionGate > 0 || Mob->Spawn.MobSpeciesID == 646) return true;
    if (RTMandaratLegacyIsVisualPortal(World, Mob)) return true;
    for (Int32 Index = 0; Index < World->ImmuneLinkCount; Index++) {
        if (World->ImmuneLinks[Index].GuardIndex == (Int32)Mob->ID.EntityIndex ||
            World->ImmuneLinks[Index].TargetIndex == (Int32)Mob->ID.EntityIndex) {
            return true;
        }
    }
    return false;
}

#define SERVER_MOB_SPAWN_BATCH_MAX 128

static Void ServerSendMandaratPortalDeath(ServerContextRef Server, ClientContextRef Client, RTMobRef Portal) {
    if (Client->ClientVersion != 681) return;
    S2C_DATA_DUNGEON_MOB_DEATHS* Notification = PacketInit(S2C_DATA_DUNGEON_MOB_DEATHS);
    Notification->Command = S2C_DUNGEON_MOB_DEATHS;
    Notification->Count = 1;
    memcpy(PacketAppendMemory(sizeof(Portal->ID)), &Portal->ID, sizeof(Portal->ID));
    SocketSend(Server->ClientSocket, Client->Connection, Notification);
}

/* Missao de Guerra: registra o registro de spawn (59 bytes, formato do servidor) enviado para Guardioes (897..899) e Barreira (900). */
static Void ServerLogWarMobSpawn(ClientContextRef Client, const S2C_DATA_MOBS_SPAWN_INDEX* Spawn) {
    if (!Client || !Spawn || Spawn->MobSpeciesID < 897 || Spawn->MobSpeciesID > 900) return;
    Char Hex[59 * 2 + 1];
    const UInt8* Bytes = (const UInt8*)Spawn;
    for (Int32 Index = 0; Index < (Int32)sizeof(*Spawn); Index++) snprintf(Hex + Index * 2, 3, "%02x", Bytes[Index]);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR spawn sent: species=%u nation=%u level=%u pos=(%u,%u) hp=%llu/%llu record=%s",
        (UInt32)Spawn->MobSpeciesID, (UInt32)Spawn->UnknownNation, (UInt32)Spawn->Level, (UInt32)Spawn->PositionBegin.X,
        (UInt32)Spawn->PositionBegin.Y, (unsigned long long)Spawn->CurrentHP, (unsigned long long)Spawn->MaxHP, Hex);
}

Void ServerBroadcastMobListToClient(
    ServerContextRef Server,
    ClientContextRef Client
) {
    RTRuntimeRef Runtime = Server->Runtime;
    RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Client->CharacterEntity);
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);

    Int32 ChunkX = Character->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
    Int32 ChunkY = Character->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;

    Bool SentAny = false;
    S2C_DATA_MOBS_SPAWN* Notification = PacketInit(S2C_DATA_MOBS_SPAWN);
    Notification->Command = S2C_MOBS_SPAWN;
    Notification->Count = 0;

    for (Int32 Index = 0; Index < World->MobTable.Count; Index += 1) {
        RTMobRef Mob = &World->MobTable.Mobs[Index];
        if (!Mob->IsSpawned || Mob->IsDead) continue;

        Int32 MobChunkX = Mob->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
        Int32 MobChunkY = Mob->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
        Int32 DeltaChunkX = abs(MobChunkX - ChunkX);
        Int32 DeltaChunkY = abs(MobChunkY - ChunkY);
        if ((DeltaChunkX <= SERVER_CHARACTER_CHUNK_VIEW_RADIUS &&
            DeltaChunkY <= SERVER_CHARACTER_CHUNK_VIEW_RADIUS) || ServerMobAlwaysInView(World, Mob)) {
            if (Notification->Count >= SERVER_MOB_SPAWN_BATCH_MAX) {
                ServerSendProfiledNotification(Server, Client, Notification);
                SentAny = true;
                Notification = PacketInit(S2C_DATA_MOBS_SPAWN);
                Notification->Command = S2C_MOBS_SPAWN;
                Notification->Count = 0;
            }

            Notification->Count += 1;

            S2C_DATA_MOBS_SPAWN_INDEX* Spawn = PacketAppendStruct(S2C_DATA_MOBS_SPAWN_INDEX);
            Spawn->Entity = Mob->ID;
            Spawn->PositionBegin.X = Mob->Movement.PositionBegin.X;
            Spawn->PositionBegin.Y = Mob->Movement.PositionBegin.Y;
            Spawn->PositionEnd.X = Mob->Movement.PositionEnd.X;
            Spawn->PositionEnd.Y = Mob->Movement.PositionEnd.Y;
            Spawn->MobSpeciesID = Mob->Spawn.MobSpeciesID;
            Spawn->MaxHP = Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];
            Spawn->CurrentHP = Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
            Spawn->Level = Mob->Data->Level + Mob->BoostLevel;
            Spawn->UnknownNation = Mob->WarNation;
            ServerLogWarMobSpawn(Client, Spawn);
        }
    }

    if (Notification->Count > 0 || !SentAny) {
        ServerSendProfiledNotification(Server, Client, Notification);
    }
    if (World->Mandarat.Enabled && World->Mandarat.RoomCleared && World->Mandarat.PortalEntityIndex) {
        RTMobRef Portal = RTWorldGetMob(Runtime, World, World->Mandarat.PortalEntityIndex);
        if (Portal && !Portal->IsSpawned && Portal->IsKilled && RTMandaratLegacyIsPortalMarker(World, Portal)) {
            ServerSendMandaratPortalDeath(Server, Client, Portal);
        }
    }
}

Void BroadcastToServer(
    ServerContextRef Server,
    Void* Packet
) {
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
            &Server->ClientSocket->Connections,
            Index
        );
        ClientContextRef Client = (ClientContextRef)Connection->Userdata;
        if (!Client || Client->CharacterEntity.Serial < 1) continue;

        ServerSendProfiledNotification(Server, Client, Packet);
    }
}

static Bool ServerIsChunkInView(
    Int32 ChunkX,
    Int32 ChunkY,
    Int32 OtherChunkX,
    Int32 OtherChunkY
) {
    return ABS(ChunkX - OtherChunkX) <= SERVER_CHARACTER_CHUNK_VIEW_RADIUS &&
        ABS(ChunkY - OtherChunkY) <= SERVER_CHARACTER_CHUNK_VIEW_RADIUS;
}

static Void TraceMobMovement(ServerContextRef Server, RTWorldRef World, ClientContextRef Client,
    const Void* Packet) {
    static Int32 Enabled = -1;
    if (Enabled < 0) Enabled = getenv("CABAL_TRACE_MOB_MOVEMENT") != NULL;
    if (!Enabled) return;

    const S2C_DATA_MOB_MOVEMENT_BEGIN* Header = Packet;
    UInt16 Command = Header->Command;
    Bool Beginning = Command == S2C_MOB_MOVEMENT_BEGIN || Command == S2C_MOB_CHASE_BEGIN;
    if (!Beginning && Command != S2C_MOB_MOVEMENT_END && Command != S2C_MOB_CHASE_END) return;

    const S2C_DATA_MOB_MOVEMENT_END* Stop = Packet;
    RTMobRef Mob = RTWorldGetMobByID(Server->Runtime, World, Beginning ? Header->Entity : Stop->Entity);
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    if (!Mob || !Character) return;
    Int32 PlayerX = Character->Movement.PositionCurrent.X;
    Int32 PlayerY = Character->Movement.PositionCurrent.Y;
    Int32 X = Beginning ? Header->PositionBegin.X : Mob->Movement.Waypoints[0].X;
    Int32 Y = Beginning ? Header->PositionBegin.Y : Mob->Movement.Waypoints[0].Y;
    Int32 EndX = Beginning ? Header->PositionEnd.X : Stop->Position.X;
    Int32 EndY = Beginning ? Header->PositionEnd.Y : Stop->Position.Y;
    if (MAX(ABS(PlayerX - EndX), ABS(PlayerY - EndY)) > 20 &&
        MAX(ABS(PlayerX - X), ABS(PlayerY - Y)) > 20) return;

    UInt32 Mask = Mob->Movement.CollisionMask;
    Bool Valid = RTWorldTraceMovement(Server->Runtime, World, X, Y, EndX, EndY, NULL, NULL,
        Mask, Mob->Movement.IgnoreMask);
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Mob movement trace: channel=%d map=%d dungeon=%d character=%d player=(%d,%d) entity=%u species=%d command=%u from=(%d,%d) to=(%d,%d) home=(%d,%d) speed=%.2f returning=%d trace_ok=%d tick=%u",
        Server->Config->WorldSvr.WorldID, World->WorldIndex, World->DungeonID, Character->CharacterIndex,
        PlayerX, PlayerY, Mob->ID.Serial, Mob->Spawn.MobSpeciesID, (UInt32)Command, X, Y, EndX, EndY,
        Mob->Home.X, Mob->Home.Y, (double)Mob->Movement.Speed, Mob->IsReturning, Valid,
        Beginning ? Header->TickCount : Mob->Movement.TickCount);
}
// Sends to the characters around X/Y within the view radius, the same range used for visibility.
static Void BroadcastProfiledToWorld(
    ServerContextRef Server,
    RTWorldRef World,
    RTEntity Entity,
    Int32 X,
    Int32 Y,
    Void* Packet,
    Void* Ep42Packet
) {
    Bool CheckView = (X >= 0 && Y >= 0);
    Int32 ChunkX = CheckView ? (X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT) : -1;
    Int32 ChunkY = CheckView ? (Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT) : -1;
    RTCharacterRef Subject = Server ? Server->BroadcastSubject : NULL;

    for (Int32 Index = 0; Index < World->CharacterCount; Index++) {
        RTEntity CharacterEntity = World->Characters[Index];
        if (Entity.Serial > 0 && Entity.Serial == CharacterEntity.Serial) continue;

        RTCharacterRef Character = NULL;
        if (CheckView || Subject) {
            Character = RTRuntimeGetCharacter(Server->Runtime, CharacterEntity);
        }
        if (Subject && !ServerCanCharacterSee(Character, Subject)) continue;

        if (CheckView) {
            RTMovementUpdateDeadReckoning(Server->Runtime, &Character->Movement);

            Int32 CharacterChunkX = Character->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
            Int32 CharacterChunkY = Character->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
            if (!ServerIsChunkInView(ChunkX, ChunkY, CharacterChunkX, CharacterChunkY)) continue;
        }

        ClientContextRef Client = ServerGetClientByEntity(Server, CharacterEntity);
        if (Client) {
            TraceMobMovement(Server, World, Client, Packet);
            ServerSendProfiledNotification(Server, Client, Ep42Packet && Client->ClientVersion == 681 ? Ep42Packet : Packet);
        }
    }
}

Void BroadcastToWorld(ServerContextRef Server, RTWorldRef World, RTEntity Entity, Int32 X, Int32 Y, Void* Packet) {
    BroadcastProfiledToWorld(Server, World, Entity, X, Y, Packet, NULL);
}

static Void ServerAppendCharacterSpawnIndex(
    ClientContextRef Client,
    RTCharacterRef Character
) {
    S2C_DATA_CHARACTERS_SPAWN_INDEX* Spawn = PacketAppendStruct(S2C_DATA_CHARACTERS_SPAWN_INDEX);
    Spawn->CharacterIndex = Client->CharacterIndex;
    Spawn->Entity = Character->ID;
    Spawn->MaxHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];
    Spawn->CurrentHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
    Spawn->MaxMP = (UInt32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX];
    Spawn->CurrentMP = (UInt32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
    Spawn->MovementSpeed = (Int32)(Character->Movement.Speed * RUNTIME_MOVEMENT_SPEED_SCALE);
    Spawn->PositionBegin.X = Character->Movement.PositionCurrent.X;
    Spawn->PositionBegin.Y = Character->Movement.PositionCurrent.Y;
    // A standing character has no pending destination, otherwise the client starts a walk
    RTPosition PositionEnd = Character->Movement.IsMoving ? Character->Movement.PositionEnd : Character->Movement.PositionCurrent;
    Spawn->PositionEnd.X = PositionEnd.X;
    Spawn->PositionEnd.Y = PositionEnd.Y;
    Spawn->Level = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
    Spawn->Nation = Character->Nation;
    // Experiment for the target bar "Lv. 0", off by default: breaklee (github.com/notestsoft/breaklee, MIT)
    // has the level as UInt32 right after the entity, where this layout keeps Unknown1
    CString SpawnLevelAt8 = (ServerOptionsGet()->SpawnLevelAt8 ? "1" : "0");
    if (SpawnLevelAt8 && strcmp(SpawnLevelAt8, "1") == 0) {
        Spawn->Unknown1 = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
    }
    // Same byte order as CharacterStyle in INITIALIZE, the receiver takes the battle style from bits 0..2
    Spawn->Style = SwapUInt32(Character->Info.Style.RawValue);
    Spawn->LiveStyle = SwapUInt32(Character->Info.Style.RawValue);

    // Like INITIALIZE: the length counts a terminator that is not sent. The receiver copies
    // NameLength bytes, zeroes the last one and advances by the resulting string length.
    UInt8 NameLength = (UInt8)strnlen(Client->CharacterName, MAX_CHARACTER_NAME_LENGTH);
    UInt8* Name = PacketAppendMemory(sizeof(UInt8) + NameLength);
    Name[0] = NameLength + 1;
    memcpy(&Name[1], Client->CharacterName, NameLength);

    UInt8 GuildLen = (Character && Character->GuildID > 0) ? (UInt8)strnlen(Character->GuildName, MAX_GUILD_NAME_LENGTH) : 0;
    UInt8* GuildNameLength = PacketAppendMemory(sizeof(UInt8));
    *GuildNameLength = GuildLen;
    if (GuildLen > 0) {
        UInt8* GName = PacketAppendMemory(GuildLen);
        memcpy(GName, Character->GuildName, GuildLen);
    }

    UInt8 EquipmentCount = 0;
    for (Int32 Index = 0; Index < Character->EquipmentInfo.Count && Index < RUNTIME_CHARACTER_MAX_EQUIPMENT_COUNT; Index += 1) {
        struct _RTItemSlot* Slot = &Character->EquipmentInfo.Slots[Index];
        S2C_DATA_CHARACTERS_SPAWN_EQUIPMENT* Equipment = PacketAppendStruct(S2C_DATA_CHARACTERS_SPAWN_EQUIPMENT);
        Equipment->SlotIndex = (UInt8)Slot->SlotIndex;
        Equipment->ItemID = Slot->Item.Serial;
        Equipment->ItemOptions = Slot->ItemOptions;
        Equipment->ItemDuration = Slot->ItemDuration.Serial;
        EquipmentCount += 1;
    }
    Spawn->EquipmentCount = EquipmentCount;
}

// Player visibility can be enabled per channel with Features.CharacterSpawn=1.
// EP35 and EP42 use different record layouts, selected for each receiving client.
static Bool ServerCharacterSpawnEnabled(Void) {
    CString Enabled = (ServerOptionsGet()->CharacterSpawn ? "1" : "0");
    return Enabled && strcmp(Enabled, "1") == 0;
}

/* 0x33: o cliente levanta o personagem morto com a animacao de ressurreicao */
enum { SERVER_SPAWN_TYPE_LIST = 0, SERVER_SPAWN_TYPE_INIT = 0x30, SERVER_SPAWN_TYPE_WARP = 0x31, SERVER_SPAWN_TYPE_MOVE = 0x32,
    SERVER_SPAWN_TYPE_RESURRECT = 0x33 };

/* Official player spawns of type list/entry (captures 20261101-102317, 20261101-145124) are followed by S2C 323 with the same index, type 0x32 is not:
 * u32 index, u32 character style (same value as +0x58 of the spawn record), 12 bytes of guild data (0 = no guild), u8 guild name length + name */
static Void ServerSendCharacterInfo323(ServerContextRef Server, ClientContextRef Receiver, RTCharacterRef Target, UInt32 Index, UInt32 StyleWord) {
    UInt8 GuildNameLength = (Target && Target->GuildID > 0) ? (UInt8)strnlen(Target->GuildName, MAX_GUILD_NAME_LENGTH) : 0;
    UInt16 GuildLength = 27 + GuildNameLength;
    UInt8 Guild[27 + MAX_GUILD_NAME_LENGTH + 1] = { 0 };
    UInt16 GuildMagic = 0xb7e2, GuildCommand = 323;
    memcpy(Guild, &GuildMagic, 2);
    memcpy(Guild + 2, &GuildLength, 2);
    memcpy(Guild + 4, &GuildCommand, 2);
    memcpy(Guild + 6, &Index, 4);
    memcpy(Guild + 10, &StyleWord, 4);
    if (Target && Target->GuildID > 0) {
        memcpy(Guild + 0x12, &Target->GuildID, 4);
        Guild[0x1a] = GuildNameLength;
        if (GuildNameLength > 0) {
            memcpy(Guild + 0x1b, Target->GuildName, GuildNameLength);
        }
    }
    SocketSend(Server->ClientSocket, Receiver->Connection, Guild);
}

Void ServerBroadcastGuildUpdate323(ServerContextRef Server, RTCharacterRef Character) {
    if (!Server || !Character) return;
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);
    if (!World) return;
    UInt8 GuildNameLength = Character->GuildID > 0 ? (UInt8)strnlen(Character->GuildName, MAX_GUILD_NAME_LENGTH) : 0;
    UInt16 GuildLength = 27 + GuildNameLength;
    UInt8 Guild[27 + MAX_GUILD_NAME_LENGTH + 1] = { 0 };
    UInt16 GuildMagic = 0xb7e2, GuildCommand = 323;
    memcpy(Guild, &GuildMagic, 2);
    memcpy(Guild + 2, &GuildLength, 2);
    memcpy(Guild + 4, &GuildCommand, 2);
    memcpy(Guild + 6, &Character->CharacterIndex, 4);
    UInt32 StyleWord = SwapUInt32(Character->Info.Style.RawValue);
    memcpy(Guild + 10, &StyleWord, 4);
    if (Character->GuildID > 0) {
        memcpy(Guild + 0x12, &Character->GuildID, 4);
        Guild[0x1a] = GuildNameLength;
        if (GuildNameLength > 0) {
            memcpy(Guild + 0x1b, Character->GuildName, GuildNameLength);
        }
    }
    BroadcastToWorld(Server, World, kEntityNull, -1, -1, Guild);
}

/* Fim do Modo Aura para quem esta em volta (S2C 221 do grupo astral com IsActivation 0 e sem o bit 0x08): sem isso o visual
 * fica no personagem. Receptor 0x140978504, ramo intensity 4: so desliga quando o bit 0x08 ainda esta ligado. */
static Void ServerBroadcastAuraModeEnd(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 SkillID, UInt8 ExtendedStyle) {
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);
    S2C_DATA_NFY_SKILL_TO_CHARACTER* Notification = PacketInit(S2C_DATA_NFY_SKILL_TO_CHARACTER);
    Notification->Command = S2C_NFY_SKILL_TO_CHARACTER;
    Notification->SkillIndex = (UInt16)SkillID;
    S2C_DATA_NFY_SKILL_GROUP_ASTRAL_WEAPON* Data = PacketAppendStruct(S2C_DATA_NFY_SKILL_GROUP_ASTRAL_WEAPON);
    Data->CharacterIndex = Client->CharacterIndex;
    Data->CharacterStyle = SwapUInt32(Character->Info.Style.RawValue);
    Data->CharacterLiveStyle = 0;
    Data->CharacterExtendedStyle = ExtendedStyle & ~AURA_MODE_EXTENDED_STYLE;
    Data->IsActivation = 0;
    Data->Unknown2 = 0;
    if (Client->Connection) SocketSend(Server->ClientSocket, Client->Connection, Notification);
    if (World) BroadcastVisibleToWorld(Server, World, Character->ID, Character, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Notification);
}

/* Fim de um Modo de Batalha decidido pelo servidor (SP acabou e o cliente nao pediu o fim, ou morte): S2C 221 de 23 bytes
 * com IsActivation 0 e sem o bit do BM (receptor 0x1409786F4) */
static Void ServerBroadcastBattleModeEnd(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 SkillID) {
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);
    S2C_DATA_NFY_SKILL_TO_CHARACTER* Notification = PacketInit(S2C_DATA_NFY_SKILL_TO_CHARACTER);
    Notification->Command = S2C_NFY_SKILL_TO_CHARACTER;
    Notification->SkillIndex = (UInt16)SkillID;
    S2C_DATA_NFY_SKILL_GROUP_BATTLE_MODE* Data = PacketAppendStruct(S2C_DATA_NFY_SKILL_GROUP_BATTLE_MODE);
    Data->CharacterIndex = Client->CharacterIndex;
    Data->CharacterStyle = SwapUInt32(Character->Info.Style.RawValue);
    Data->CharacterLiveStyle = 0;
    Data->CharacterExtendedStyle = CharacterExtendedStyle(Character) & ~BATTLE_MODE_STYLE_MASK;
    Data->IsActivation = 0;
    if (Client->Connection) SocketSend(Server->ClientSocket, Client->Connection, Notification);
    if (World) BroadcastVisibleToWorld(Server, World, Character->ID, Character, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Notification);
}

static Void ServerSendSkillModeOffToClient(
    ServerContextRef Server,
    ClientContextRef Client,
    RTCharacterRef Character,
    Int32 SkillID,
    Bool IsAura
) {
    if (!Client || !Client->Connection) return;
    S2C_DATA_SKILL_TO_CHARACTER* Off = PacketInit(S2C_DATA_SKILL_TO_CHARACTER);
    Off->Command = S2C_SKILL_TO_CHARACTER;
    Off->SkillIndex = (UInt16)SkillID;
    UInt32 CurrentMP = (UInt32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
    if (IsAura) {
        S2C_DATA_SKILL_GROUP_ASTRAL* OffData = PacketAppendStruct(S2C_DATA_SKILL_GROUP_ASTRAL);
        OffData->CurrentMP = CurrentMP;
        OffData->IsActivation = 0;
        OffData->Unknown2 = 0;
    } else {
        S2C_DATA_SKILL_GROUP_BATTLE_MODE* OffData = PacketAppendStruct(S2C_DATA_SKILL_GROUP_BATTLE_MODE);
        OffData->CurrentMP = CurrentMP;
        OffData->IsActivation = 0;
    }
    SocketSend(Server->ClientSocket, Client->Connection, Off);
}

Void ServerSendAuraModeEnd(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 SkillID) {
    /* 221 primeiro para apagar o visual antes do 175 limpar o estado/contagem no cliente EP42 */
    ServerBroadcastAuraModeEnd(Server, Client, Character, SkillID, CharacterExtendedStyle(Character));
    ServerSendSkillModeOffToClient(Server, Client, Character, SkillID, true);
    if (!AuraModeActiveSkill(Character)) AwakenedAuraUpdateProgress(Server, Client, Character, GetMonotonicMilliseconds(), true);
}

Void ServerSendBattleModeEnd(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 SkillID) {
    /* 221 primeiro para apagar o visual antes do 175 limpar o estado/contagem no cliente EP42 */
    ServerBroadcastBattleModeEnd(Server, Client, Character, SkillID);
    ServerSendSkillModeOffToClient(Server, Client, Character, SkillID, false);
}

static Void ServerSendEndedModes(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character,
    Int32 Aura, Int32 Battle) {
    if (Aura) {
        // Each EP42 handler checks its previous style bit before applying the transition.
        UInt8 Style = CharacterExtendedStyle(Character) | BattleModeExtendedStyleBit(BattleModeLevel(Battle));
        ServerBroadcastAuraModeEnd(Server, Client, Character, Aura, Style);
        ServerSendSkillModeOffToClient(Server, Client, Character, Aura, true);
    }
    if (Battle) ServerSendBattleModeEnd(Server, Client, Character, Battle);
    if (Aura) AwakenedAuraUpdateProgress(Server, Client, Character, GetMonotonicMilliseconds(), true);
}

Void ServerExpireCharacterModes(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Timestamp Now) {
    CharacterModeEnds Ended = BattleModeExpire(Server->Runtime, Character, Now);
    ServerSendEndedModes(Server, Client, Character, Ended.AuraSkill, Ended.BattleSkill);
    // EP42 needs the visual-off notification before the SP-consumed packet can clear the local Aura state.
    if (Ended.AuraSkill) AuraModeFinish(Server->Runtime, Character);
    if (Ended.AuraSkill || Ended.BattleSkill) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Modes expired: character=%d aura=%d bm=%d",
            Character->CharacterIndex, Ended.AuraSkill, Ended.BattleSkill);
    }
}

Void ServerCancelCharacterMode(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 SkillID, Timestamp Now) {
    Int32 Aura = AuraModeActiveSkill(Character);
    Int32 Battle = BattleModeActiveSkill(Character);
    if (SkillID != Aura && SkillID != Battle) {
        // The client can request the other mode's shutdown again after the pair has already ended.
        Bool IsAura = AuraModeIsAuraSkill(SkillID);
        if (!(IsAura ? Aura : Battle)) ServerSendSkillModeOffToClient(Server, Client, Character, SkillID, IsAura);
        return;
    }
    BattleModeCancelAll(Server->Runtime, Character, Now);
    ServerSendEndedModes(Server, Client, Character, Aura, Battle);
}

/* Desmonta a Moto/Prancha Astral por decisao do servidor (morte ou entrada em dungeon): 221 sem o bit 0x04 e IsActivation 0 para
   a area e o proprio cliente, depois o 175 de 18 bytes com IsActivation 0 (mesmo formato do desmontar pedido na captura oficial) */
Void ServerSendVehicleEnd(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    Int32 SkillID = Character->ActiveVehicleSkill;
    if (!SkillID) return;
    Character->ActiveVehicleSkill = 0;
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);
    S2C_DATA_NFY_SKILL_TO_CHARACTER* Notification = PacketInit(S2C_DATA_NFY_SKILL_TO_CHARACTER);
    Notification->Command = S2C_NFY_SKILL_TO_CHARACTER;
    Notification->SkillIndex = (UInt16)SkillID;
    S2C_DATA_NFY_SKILL_GROUP_ASTRAL_WEAPON* Data = PacketAppendStruct(S2C_DATA_NFY_SKILL_GROUP_ASTRAL_WEAPON);
    Data->CharacterIndex = Client->CharacterIndex;
    Data->CharacterStyle = SwapUInt32(Character->Info.Style.RawValue);
    Data->CharacterLiveStyle = 0;
    Data->CharacterExtendedStyle = CharacterExtendedStyle(Character);
    Data->IsActivation = 0;
    Data->Unknown2 = 0;
    if (World) BroadcastVisibleToWorld(Server, World, kEntityNull, Character, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Notification);
    else if (Client->Connection) SocketSend(Server->ClientSocket, Client->Connection, Notification);
    ServerSendSkillModeOffToClient(Server, Client, Character, SkillID, true);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "VEHICLE end (servidor): character=%d skill=%d", Character->CharacterIndex, SkillID);
}

/* Avisa quem esta em volta que o Combo ligou (0x80) ou desligou (sem o bit) - ComboMode.h */
Void ServerBroadcastComboState(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);
    if (!World) return;
    S2C_DATA_NFY_COMBO_STATE* Notification = PacketInit(S2C_DATA_NFY_COMBO_STATE);
    Notification->Command = S2C_NFY_COMBO_STATE;
    Notification->CharacterIndex = Client->CharacterIndex;
    Notification->ExtendedStyle = ComboModeActive(Character) ? COMBO_MODE_EXTENDED_STYLE : 0;
    BroadcastVisibleToWorld(Server, World, kEntityNull, Character, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Notification);
}

static Void ServerSendCharacterSpawn(
    ServerContextRef Server,
    ClientContextRef Receiver,
    ClientContextRef Client,
    RTCharacterRef Character,
    UInt8 SpawnType
) {
    RTCharacterRef Viewer = (Server && Server->Runtime && Receiver && Receiver->CharacterEntity.Serial)
        ? RTRuntimeGetCharacter(Server->Runtime, Receiver->CharacterEntity) : NULL;
    if (!ServerCanCharacterSee(Viewer, Character)) return;

    RTMovementUpdateDeadReckoning(Server->Runtime, &Character->Movement);
    if (Receiver->ClientVersion == 681) {
        UInt8 Wire[8 + 0x9e + MAX_CHARACTER_NAME_LENGTH + 2 + 21*RUNTIME_CHARACTER_MAX_EQUIPMENT_COUNT + 21*10];
        UInt32 Length=Ep42BuildCharacterSpawn(Client->CharacterIndex,Client->CharacterName,Character,Wire,sizeof(Wire));
        if (!Length) {
            LogMessageFormat(LOG_LEVEL_ERROR,"EP42 player spawn refused: invalid state for character %d",Client->CharacterIndex);
            return;
        }
        Wire[7] = SpawnType;
        SocketSend(Server->ClientSocket,Receiver->Connection,Wire);
        if (SpawnType == SERVER_SPAWN_TYPE_MOVE || SpawnType == SERVER_SPAWN_TYPE_RESURRECT) return;
        UInt32 Index, StyleWord;
        memcpy(&Index,Wire+8,4);
        memcpy(&StyleWord,Wire+8+0x58,4);
        ServerSendCharacterInfo323(Server,Receiver,Character,Index,StyleWord);
        MercenarySendSnapshot(Server,Receiver,Character);
        return;
    }
    S2C_DATA_CHARACTERS_SPAWN* Notification = PacketInit(S2C_DATA_CHARACTERS_SPAWN);
    Notification->Command = S2C_CHARACTERS_SPAWN;
    Notification->Count = 1;
    ServerAppendCharacterSpawnIndex(Client, Character);
    SocketSend(Server->ClientSocket, Receiver->Connection, Notification);
}

static Void ServerSendCharacterDespawn(
    ServerContextRef Server,
    ClientContextRef Receiver,
    RTCharacterRef Character
) {
    S2C_DATA_CHARACTERS_DESPAWN* Notification = PacketInit(S2C_DATA_CHARACTERS_DESPAWN);
    Notification->Command = S2C_CHARACTERS_DESPAWN;
    Notification->CharacterIndex = Character->CharacterIndex;
    Notification->DespawnType = 0x11; /* official player despawns use 0x11 or 0x12, never 0 */
    SocketSend(Server->ClientSocket, Receiver->Connection, Notification);
}

Void ServerSendGMInvisibleState(
    ServerContextRef Server,
    ClientContextRef Receiver,
    UInt32 CharacterIndex,
    UInt8 Flags
) {
    if (!Server || !Server->ClientSocket || !Receiver || !Receiver->Connection ||
        (Receiver->Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) return;

    S2C_DATA_NFY_GM_INVISIBLE* Notification = PacketInit(S2C_DATA_NFY_GM_INVISIBLE);
    Notification->Command = S2C_NFY_GM_INVISIBLE;
    Notification->CharacterIndex = CharacterIndex;
    Notification->Flags = Flags;
    SocketSend(Server->ClientSocket, Receiver->Connection, Notification);
}

Void ServerBroadcastGMVisibilityChange(
    ServerContextRef Server,
    ClientContextRef GMClient,
    RTCharacterRef GMCharacter,
    Bool Invisible
) {
    if (!Server || !Server->Runtime || !GMClient || !GMCharacter) return;

    ServerSendGMInvisibleState(Server, GMClient, GMClient->CharacterIndex, Invisible ? 1 : 0);
    if (!ServerCharacterSpawnEnabled()) return;

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, GMCharacter);
    if (!World) return;

    Int32 ChunkX = GMCharacter->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
    Int32 ChunkY = GMCharacter->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;

    for (Int32 Index = 0; Index < World->CharacterCount; Index += 1) {
        RTEntity Entity = World->Characters[Index];
        if (Entity.Serial == GMClient->CharacterEntity.Serial) continue;

        ClientContextRef OtherClient = ServerGetClientByEntity(Server, Entity);
        RTCharacterRef OtherChar = RTRuntimeGetCharacter(Server->Runtime, Entity);
        if (!OtherClient || !OtherChar || !OtherClient->Connection || !OtherClient->ViewChunkValid ||
            (OtherClient->Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;
        if (!ServerIsChunkInView(OtherClient->ViewChunkX, OtherClient->ViewChunkY, ChunkX, ChunkY)) continue;

        if (RTCharacterIsGM(OtherChar)) {
            ServerSendGMInvisibleState(Server, OtherClient, GMClient->CharacterIndex, Invisible ? 1 : 0);
        } else if (Invisible) {
            ServerSendCharacterDespawn(Server, OtherClient, GMCharacter);
        } else {
            ServerSendCharacterSpawn(Server, OtherClient, GMClient, GMCharacter, SERVER_SPAWN_TYPE_MOVE);
        }
    }
}

/* Reenvia o personagem para quem ja esta vendo */
static Void ServerBroadcastCharacterAgain(ServerContextRef Server, ClientContextRef Client, UInt8 SpawnType) {
    if (!Server || !Server->Runtime || !Server->ClientSocket || !Client ||
        !Client->CharacterEntity.Serial || !ServerCharacterSpawnEnabled()) return;
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    if (!Character) return;
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);
    if (!World) return;
    Int32 X = Character->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
    Int32 Y = Character->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
    for (Int32 Index = 0; Index < World->CharacterCount; Index++) {
        RTEntity Entity = World->Characters[Index];
        if (Entity.Serial == Client->CharacterEntity.Serial) continue;
        ClientContextRef Other = ServerGetClientByEntity(Server, Entity);
        if (!Other || !Other->Connection || !Other->ViewChunkValid || Other->ViewRefreshTimestamp ||
            Other->ReturnToSelectionPending || Other->ChannelTransferNotified ||
            (Other->Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;
        if (!RTRuntimeGetCharacter(Server->Runtime, Entity) ||
            !ServerIsChunkInView(Other->ViewChunkX, Other->ViewChunkY, X, Y)) continue;
        ServerSendCharacterSpawn(Server, Other, Client, Character, SpawnType);
    }
}

Void ServerBroadcastWardrobeAppearance(ServerContextRef Server, ClientContextRef Client) {
    ServerBroadcastCharacterAgain(Server, Client, SERVER_SPAWN_TYPE_MOVE);
}

// Called on map entry and on every chunk change: players entering the view radius appear and
// players leaving it disappear, in both directions. The view is symmetric (same chunk radius).
Void ServerUpdateCharacterView(
    ServerContextRef Server,
    ClientContextRef Client
) {
    RTRuntimeRef Runtime = Server->Runtime;
    RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Client->CharacterEntity);
    if (!Character) return;

    Int32 ChunkX = Character->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
    Int32 ChunkY = Character->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;

    if (ServerCharacterSpawnEnabled()) {
        RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
        for (Int32 Index = 0; World && Index < World->CharacterCount; Index += 1) {
            RTEntity CharacterEntity = World->Characters[Index];
            if (CharacterEntity.Serial == Client->CharacterEntity.Serial) continue;

            ClientContextRef Other = ServerGetClientByEntity(Server, CharacterEntity);
            RTCharacterRef OtherCharacter = RTRuntimeGetCharacter(Runtime, CharacterEntity);
            /* Ainda sem area anunciada: a entrada dele avisa os dois lados */
            if (!Other || !OtherCharacter || !Other->ViewChunkValid) continue;

            /* A area do outro e a ultima anunciada, nao a posicao atual: ela muda antes do aviso, e com os dois andando cada lado
               achava que o outro ja tinha sido enviado (30/12: membros do grupo invisiveis de perto). */
            Bool Visible = ServerIsChunkInView(ChunkX, ChunkY, Other->ViewChunkX, Other->ViewChunkY);
            Bool WasVisible = Client->ViewChunkValid &&
                ServerIsChunkInView(Client->ViewChunkX, Client->ViewChunkY, Other->ViewChunkX, Other->ViewChunkY);

            if (Visible && !WasVisible) {
                // Spawn type (header byte +7, as in Breaklee and the official frames): 0 = list for the client that is entering the map,
                // 0x30 = a player entered the world (sent to the ones already there), 0x32 = a player came into view walking
                Bool Entering = !Client->ViewChunkValid;
                ServerSendCharacterSpawn(Server, Client, Other, OtherCharacter, Entering ? SERVER_SPAWN_TYPE_LIST : SERVER_SPAWN_TYPE_MOVE);
                ServerSendCharacterSpawn(Server, Other, Client, Character, Entering ? SERVER_SPAWN_TYPE_INIT : SERVER_SPAWN_TYPE_MOVE);
            }
            else if (!Visible && WasVisible) {
                ServerSendCharacterDespawn(Server, Client, OtherCharacter);
                ServerSendCharacterDespawn(Server, Other, Character);
            }
        }
    }

    Bool ChunkChanged = Client->ViewChunkValid && (Client->ViewChunkX != ChunkX || Client->ViewChunkY != ChunkY);
    Int32 OldChunkX = Client->ViewChunkX, OldChunkY = Client->ViewChunkY;
    Client->ViewChunkX = ChunkX;
    Client->ViewChunkY = ChunkY;
    Client->ViewChunkValid = true;
    if (ChunkChanged && Server->OnNationWarViewChanged) Server->OnNationWarViewChanged(Server, Client, OldChunkX, OldChunkY);
}

// Sends again the players in view to the clients that entered the world, the spawns sent with
// INITIALIZE arrive while the client loads the map and are dropped. Only the entering client
// receives them, the others already got its spawn.
Void ServerUpdateCharacterRegeneration(
    ServerContextRef Server
) {
    RTRuntimeRef Runtime = Server->Runtime;
    Timestamp CurrentTimestamp = GetMonotonicMilliseconds();

    RTMobDebuffUpdate(CurrentTimestamp);
    ServerUpdateParties(Server);

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index += 1) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
            &Server->ClientSocket->Connections,
            Index
        );
        ClientContextRef Client = (ClientContextRef)Connection->Userdata;
        if (!Client || Client->CharacterEntity.Serial == 0 || Client->ReturnToSelectionPending) continue;

        RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Client->CharacterEntity);
        RTWorldRef TickWorld = Character ? RTRuntimeGetWorldByCharacter(Runtime, Character) : NULL;
        if (!Character || !TickWorld) continue;
        DispatchUpdateResearch(Server->ClientSocket, Client, Connection, Character);
        DispatchUpdateStatBuff(Runtime, Character);
        DispatchUpdateShop(Server->ClientSocket, Client, Connection, Character);
        AltarUpdateBonus(Runtime, Client->CharacterDatabaseID, Character);
        PlatinumBuffUpdate(Server, Client, Character);
        GemServicesUpdate(Server, Client, Character);
        if (Character->ReviveBroadcastPending) {
            Character->ReviveBroadcastPending = false;
            GemServiceReviveStandUp(Server, Client, Character);
            ServerBroadcastCharacterAgain(Server, Client, SERVER_SPAWN_TYPE_RESURRECT);
        }
        /* Calabouco pausado: buffs, Aura/BM e regeneracao ficam parados (a retomada empurra os prazos, RTDungeonResume) */
        if (TickWorld->DungeonPaused) continue;

        Int32 BuffsBefore[RUNTIME_BUFF_MAX_COUNT];
        Int32 BuffCountBefore = Character->BuffList.Count;
        for (Int32 Buff = 0; Buff < BuffCountBefore; Buff += 1) BuffsBefore[Buff] = Character->BuffList.Buffs[Buff].SkillID;

        ServerExpireCharacterModes(Server, Client, Character, CurrentTimestamp);
        RTWorldRef CharacterWorld = RTRuntimeGetWorldByCharacter(Runtime, Character);
        if (VehicleModeMustEnd(Character, RTCharacterIsAlive(Runtime, Character), CharacterWorld && CharacterWorld->DungeonID > 0)) {
            ServerSendVehicleEnd(Server, Client, Character);
        }
        RTCharacterUpdateRegeneration(Runtime, Character, CurrentTimestamp);

        // Tells the client which buffs ended (expired or cleared by death)
        for (Int32 Buff = 0; Buff < BuffCountBefore; Buff += 1) {
            if (RTBuffListHas(&Character->BuffList, BuffsBefore[Buff])) continue;
            if (AuraModeIsAuraSkill(BuffsBefore[Buff])) continue; /* tratado abaixo */
            if (BattleModeLevel(BuffsBefore[Buff])) continue; /* tratado abaixo */
            if (BuffsBefore[Buff] >= BM3_SYNERGY_BUFF_BASE) continue; /* sinergia do BM3: o cliente controla a propria (Bm3Synergy.h) */
            S2C_DATA_REMOVE_BUFF* Removed = PacketInit(S2C_DATA_REMOVE_BUFF);
            Removed->Command = S2C_REMOVE_BUFF;
            Removed->Result = 1;
            Removed->CharacterIndex = (UInt32)Character->CharacterIndex;
            Removed->Unknown2 = BuffsBefore[Buff] == WING_INSTANT_SKILL_DESCENT ? WING_INSTANT_BUFF_TYPE : 0;
            Removed->SkillIndex = (UInt32)BuffsBefore[Buff];
            SocketSend(Server->ClientSocket, Connection, Removed);
        }

        if (AuraModeActiveSkill(Character) > 0) {
            AwakenedAuraUpdateProgress(Server, Client, Character, CurrentTimestamp, false);
        }

        /* Tecnica Combo: acaba ~5 s depois do ultimo golpe, com o S2C 275 sem o bit 0x80 (captura oficial 20261107-160100) */
        if (ComboModeExpired(Character, CurrentTimestamp) && ComboModeEnd(Character)) {
            ServerBroadcastComboState(Server, Client, Character);
            LogMessageFormat(LOG_LEVEL_ERROR, "COMBO end (idle): character=%d", Character->CharacterIndex);
        }
    }
}

/* Lista de monstros na troca de area. No mapa da guerra (tipo 5) o Forte W8 (97,79) fica na divisa de quatro areas: andar ali
   reenviava o S2C 202 a cada passo (mais de 10 por segundo, 31/12). Area que recebeu a lista ha menos de 1,5 s nao a recebe de novo;
   monstro que nasce ou morre nesse meio tempo ja e avisado a parte. */
static Void ServerSendMobListOnChunkChange(ServerContextRef Server, ClientContextRef Client) {
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    RTWorldRef World = Character ? RTRuntimeGetWorldByCharacter(Server->Runtime, Character) : NULL;
    if (World && World->Type == 5) {
        Timestamp Now = GetMonotonicMilliseconds();
        Int32 ChunkX = Character->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
        Int32 ChunkY = Character->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
        Int32 Count = (Int32)(sizeof(Client->RecentMobLists) / sizeof(Client->RecentMobLists[0]));
        for (Int32 Index = 0; Index < Count; Index++) {
            if (Client->RecentMobLists[Index].SentAt && Now < Client->RecentMobLists[Index].SentAt + 1500 &&
                Client->RecentMobLists[Index].WorldIndex == World->WorldIndex &&
                Client->RecentMobLists[Index].ChunkX == ChunkX && Client->RecentMobLists[Index].ChunkY == ChunkY) return;
        }
        Int32 Slot = Client->RecentMobListNext;
        if (Slot < 0 || Slot >= Count) Slot = 0;
        Client->RecentMobLists[Slot].WorldIndex = World->WorldIndex;
        Client->RecentMobLists[Slot].ChunkX = ChunkX;
        Client->RecentMobLists[Slot].ChunkY = ChunkY;
        Client->RecentMobLists[Slot].SentAt = Now;
        Client->RecentMobListNext = (Slot + 1) % Count;
    }
    ServerBroadcastMobListToClient(Server, Client);
}

/* A estimativa de posicao cruza de area entre dois pacotes de movimento, e o pacote seguinte ja compara com a area nova: a troca
   passava sem CHARACTER_CHUNK_UPDATE. Aqui ela e percebida a cada volta do servidor. */
static Void ServerCatchUpCharacterView(ServerContextRef Server, ClientContextRef Client) {
    if (!Client->ViewChunkValid || !Client->CharacterEntity.Serial || Client->ReturnToSelectionPending ||
        !Client->Connection || (Client->Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) return;
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    if (!Character || !RTRuntimeGetWorldByCharacter(Server->Runtime, Character)) return;

    RTMovementUpdateDeadReckoning(Server->Runtime, &Character->Movement);
    if ((Character->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT) == Client->ViewChunkX &&
        (Character->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT) == Client->ViewChunkY) return;
    ServerSendMobListOnChunkChange(Server, Client);
    ServerUpdateCharacterView(Server, Client);
}

Void ServerRefreshCharacterViews(
    ServerContextRef Server
) {
    if (!ServerCharacterSpawnEnabled()) return;

    RTRuntimeRef Runtime = Server->Runtime;
    Timestamp CurrentTimestamp = GetMonotonicMilliseconds();

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index += 1) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
            &Server->ClientSocket->Connections,
            Index
        );
        ClientContextRef Client = (ClientContextRef)Connection->Userdata;
        if (!Client) continue;
        ServerCatchUpCharacterView(Server, Client);
        if (!Client->ViewRefreshTimestamp || CurrentTimestamp < Client->ViewRefreshTimestamp) continue;

        // The players around are sent once more when the map has loaded, the others already got the spawn of this one
        Client->ViewRefreshTimestamp = 0;
        RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Client->CharacterEntity);
        if (!Character || !Client->ViewChunkValid) continue;

        RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
        if (!World) continue;
        /* Os mobs tambem: o 202 da entrada/warp chega com o mapa ainda carregando e se perde, e sem este reenvio os mobs
           so apareciam ao trocar de chunk (andar). Na ressurreicao em dungeon a lista ja sai no fim do warp. */
        if (!Client->DeferDungeonRespawnMobs) ServerBroadcastMobListToClient(Server, Client);
        if (Server->OnNationWarMapReady) Server->OnNationWarMapReady(Server, Client);
        for (Int32 CharacterIndex = 0; CharacterIndex < World->CharacterCount; CharacterIndex += 1) {
            RTEntity CharacterEntity = World->Characters[CharacterIndex];
            if (CharacterEntity.Serial == Client->CharacterEntity.Serial) continue;

            ClientContextRef Other = ServerGetClientByEntity(Server, CharacterEntity);
            RTCharacterRef OtherCharacter = RTRuntimeGetCharacter(Runtime, CharacterEntity);
            if (!Other || !OtherCharacter || !Other->ViewChunkValid) continue;
            if (!ServerIsChunkInView(Client->ViewChunkX, Client->ViewChunkY, Other->ViewChunkX, Other->ViewChunkY)) continue;

            ServerSendCharacterSpawn(Server, Client, Other, OtherCharacter, SERVER_SPAWN_TYPE_LIST);
        }

        if (RTCharacterIsGMInvisible(Character)) {
            ServerSendGMInvisibleState(Server, Client, Client->CharacterIndex, 1);
        }
        if (Server->OnGMTriggerPendingTeleport && Client->PendingGMTeleport.Active && Client->PendingGMTeleport.DeferredTrigger) {
            Server->OnGMTriggerPendingTeleport(Server, Client, Character);
        }
    }
}

/* A mob that starts moving outside a player's view and ends inside it was never spawned for that player: without
   this 202 the client gets nothing (movements go to the viewers of the starting point) and the mob stays invisible
   while still taking area damage and counting for triggers. */
static Void ServerSpawnMobForNewViewers(ServerContextRef Server, RTWorldRef World, RTMobRef Mob,
    Int32 BeginX, Int32 BeginY, Int32 EndX, Int32 EndY) {
    if (!World || !Mob || Mob->IsDead || !Mob->Data) return;
    Int32 BeginChunkX = BeginX >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT, BeginChunkY = BeginY >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
    Int32 EndChunkX = EndX >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT, EndChunkY = EndY >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
    if (BeginChunkX == EndChunkX && BeginChunkY == EndChunkY) return;

    for (Int32 Index = 0; Index < World->CharacterCount; Index++) {
        RTEntity CharacterEntity = World->Characters[Index];
        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, CharacterEntity);
        if (!Character) continue;
        Int32 ChunkX = Character->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
        Int32 ChunkY = Character->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
        if (ServerIsChunkInView(BeginChunkX, BeginChunkY, ChunkX, ChunkY) ||
            !ServerIsChunkInView(EndChunkX, EndChunkY, ChunkX, ChunkY)) continue;
        ClientContextRef Client = ServerGetClientByEntity(Server, CharacterEntity);
        if (!Client) continue;

        S2C_DATA_MOBS_SPAWN* Notification = PacketInit(S2C_DATA_MOBS_SPAWN);
        Notification->Command = S2C_MOBS_SPAWN;
        Notification->Count = 1;
        S2C_DATA_MOBS_SPAWN_INDEX* Spawn = PacketAppendStruct(S2C_DATA_MOBS_SPAWN_INDEX);
        Spawn->Entity = Mob->ID;
        Spawn->PositionBegin.X = BeginX;
        Spawn->PositionBegin.Y = BeginY;
        Spawn->PositionEnd.X = EndX;
        Spawn->PositionEnd.Y = EndY;
        Spawn->MobSpeciesID = Mob->Spawn.MobSpeciesID;
        Spawn->MaxHP = Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];
        Spawn->CurrentHP = Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
        Spawn->Level = Mob->Data->Level + Mob->BoostLevel;
        Spawn->UnknownNation = Mob->WarNation;
        ServerLogWarMobSpawn(Client, Spawn);
        ServerSendProfiledNotification(Server, Client, Notification);
    }
}

Void ServerSendPartyExp(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    _Static_assert(offsetof(S2C_DATA_NFY_CHARACTER_DATA, AP) == 7, "S2C 287 AP");
    _Static_assert(offsetof(S2C_DATA_NFY_CHARACTER_DATA, AXP) == 9, "S2C 287 AXP");
    _Static_assert(offsetof(S2C_DATA_NFY_CHARACTER_DATA, Oxp) == 13, "S2C 287 Oxp");
    _Static_assert(offsetof(S2C_DATA_NFY_CHARACTER_DATA, Mxp) == 21, "S2C 287 Mxp");
    S2C_DATA_NFY_CHARACTER_DATA* Notification = PacketInit(S2C_DATA_NFY_CHARACTER_DATA);
    Notification->Command = S2C_NFY_CHARACTER_DATA;
    Notification->Type = RUNTIME_CHARACTER_DATA_TYPE_EXP;
    Notification->AP = Character->Info.Ability.Point;
    Notification->AXP = (UInt32)Character->Info.Ability.Exp;
    Notification->Oxp = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp;
    Notification->Mxp = Character->MythInfo.Exp;
    Notification->Exp = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
    SocketSend(Server->ClientSocket, Client->Connection, Notification);
}

Void ServerRuntimeOnEvent(
    RTRuntimeRef Runtime,
    RTEventRef Event,
    Void* UserData
) {
    ServerContextRef Server = (ServerContextRef)UserData;

    if (Server->SacrificeReceiver.Serial && Server->SacrificeReceiver.Serial == Event->TargetID.Serial &&
        (Event->Type == RUNTIME_EVENT_CHARACTER_OVERLORD_EXP ||
         (Event->Type == RUNTIME_EVENT_CHARACTER_DATA && Event->Data.CharacterData.Type == RUNTIME_CHARACTER_DATA_TYPE_EXP))) return;
    if (Server->MonsterExpReceiver.Serial && Server->MonsterExpReceiver.Serial == Event->TargetID.Serial &&
        (Event->Type == RUNTIME_EVENT_CHARACTER_OVERLORD_EXP ||
         (Event->Type == RUNTIME_EVENT_CHARACTER_DATA && Event->Data.CharacterData.Type == RUNTIME_CHARACTER_DATA_TYPE_EXP))) return;

    // Map entry is followed by a chunk update, which sends the view in both directions
    if (Event->Type == RUNTIME_EVENT_CHARACTER_SPAWN) {}

    if (Event->Type == RUNTIME_EVENT_CHARACTER_DESPAWN) {
        // The character already left World->Characters, the players around its last position are notified
        RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Event->TargetID);
        if (!Character) return;
        /* Mercenario so existe dentro do calabouco: saiu do mundo (warp externo, saida, morte) = dispensado com o aviso 2146.
         * Portal interno na mesma instancia de calabouco (IntraDungeonWarp) mantem os mercenarios vivos. */
        if (!Character->IntraDungeonWarp) {
            MercenaryCancelAllNotify(Server, Character, Event->World,
                RTCharacterIsAlive(Runtime, Character) ? RUNTIME_MERCENARY_CANCEL_DUNGEON_OUT : RUNTIME_MERCENARY_CANCEL_DEAD);
        }

        ClientContextRef Client = ServerGetClientByEntity(Server, Event->TargetID);
        const Bool HadView = Client && Client->ViewChunkValid;
        if (Client) Client->ViewChunkValid = false;
        if (HadView && ServerCharacterSpawnEnabled()) {
            /* Quem recebeu o personagem (mesma regra de ServerUpdateCharacterView) recebe a saida */
            for (Int32 Index = 0; Index < Event->World->CharacterCount; Index++) {
                ClientContextRef Other = ServerGetClientByEntity(Server, Event->World->Characters[Index]);
                if (!Other || Other == Client || !Other->ViewChunkValid ||
                    !ServerIsChunkInView(Client->ViewChunkX, Client->ViewChunkY, Other->ViewChunkX, Other->ViewChunkY) ||
                    !ServerCanCharacterSee(RTRuntimeGetCharacter(Runtime, Other->CharacterEntity), Character)) continue;
                S2C_DATA_CHARACTERS_DESPAWN* Notification = PacketInit(S2C_DATA_CHARACTERS_DESPAWN);
                Notification->Command = S2C_CHARACTERS_DESPAWN;
                Notification->CharacterIndex = Character->CharacterIndex;
                Notification->DespawnType = 0x12; /* the player left the world (0x11 is used when it only leaves the view) */
                SocketSend(Server->ClientSocket, Other->Connection, Notification);
            }
        } else if (ServerCharacterSpawnEnabled()) {
            S2C_DATA_CHARACTERS_DESPAWN* Notification = PacketInit(S2C_DATA_CHARACTERS_DESPAWN);
            Notification->Command = S2C_CHARACTERS_DESPAWN;
            Notification->CharacterIndex = Character->CharacterIndex;
            Notification->DespawnType = 0x12; /* the player left the world (0x11 is used when it only leaves the view) */
            BroadcastVisibleToWorld(Server, Event->World, kEntityNull, Character, Event->X, Event->Y, Notification);
        }
        if (Server->OnGMCharacterDespawn) {
            Server->OnGMCharacterDespawn(Server, Event->World, Character);
        }
        return;
    }

    if (Event->Type == RUNTIME_EVENT_CHARACTER_CHUNK_UPDATE) {
        ClientContextRef Client = ServerGetClientByEntity(Server, Event->TargetID);
        if (Client) {
            if (!Client->DeferDungeonRespawnMobs) ServerSendMobListOnChunkChange(Server, Client);
            ServerUpdateCharacterView(Server, Client);
        }
    }

    // S2C 287, 53 bytes like the official EP42 captures: type 3 HP (UInt64 at +45), type 4 MP (UInt32 at +41)
    _Static_assert(sizeof(S2C_DATA_NFY_CHARACTER_DATA) == 53, "S2C 287 size");
    _Static_assert(offsetof(S2C_DATA_NFY_CHARACTER_DATA, HP) == 45, "S2C 287 HP");
    _Static_assert(offsetof(S2C_DATA_NFY_CHARACTER_DATA, MP) == 41, "S2C 287 MP");
    _Static_assert(offsetof(S2C_DATA_NFY_CHARACTER_DATA, Exp) == 41, "S2C 287 Exp");
    _Static_assert(offsetof(S2C_DATA_NFY_CHARACTER_DATA, PotionItemOptions) == 16, "S2C 287 potion stack");
    if (Event->Type == RUNTIME_EVENT_CHARACTER_DATA) {
        ClientContextRef Client = ServerGetClientByEntity(Server, Event->TargetID);
        if (!Client) return;

        /* O tipo 8 leva tambem AP/AXP; com zero neles o cliente zerava o painel da Alma */
        RTCharacterRef ExpCharacter = Event->Data.CharacterData.Type == RUNTIME_CHARACTER_DATA_TYPE_EXP
            ? RTRuntimeGetCharacter(Runtime, Event->TargetID) : NULL;
        if (ExpCharacter) {
            ServerSendPartyExp(Server, Client, ExpCharacter);
            return;
        }

        S2C_DATA_NFY_CHARACTER_DATA* Notification = PacketInit(S2C_DATA_NFY_CHARACTER_DATA);
        Notification->Command = S2C_NFY_CHARACTER_DATA;
        Notification->Type = Event->Data.CharacterData.Type;

        switch (Event->Data.CharacterData.Type) {
        case RUNTIME_CHARACTER_DATA_TYPE_OVERLORD_LEVEL:
            Notification->Level = (UInt32)Event->Data.CharacterData.Value;
            break;
        case RUNTIME_CHARACTER_DATA_TYPE_EXP:
            Notification->Exp = (UInt64)Event->Data.CharacterData.Value;
            break;
        case RUNTIME_CHARACTER_DATA_TYPE_HP_POTION:
            Notification->HPAfterPotion = (UInt64)Event->Data.CharacterData.Value;
            Notification->PotionItemOptions = Event->Data.CharacterData.PotionItemOptions;
            break;

        case RUNTIME_CHARACTER_DATA_TYPE_MP_POTION:
            Notification->MP = (UInt32)Event->Data.CharacterData.Value;
            Notification->PotionItemOptions = Event->Data.CharacterData.PotionItemOptions;
            break;

        case RUNTIME_CHARACTER_DATA_TYPE_HP:
            Notification->HP = (UInt64)Event->Data.CharacterData.Value;
            break;

        case RUNTIME_CHARACTER_DATA_TYPE_SP:
            Notification->SP = (UInt32)Event->Data.CharacterData.Value;
            Notification->PotionItemOptions = Event->Data.CharacterData.PotionItemOptions; /* Furia; 0 fora da pocao */
            break;

        case RUNTIME_CHARACTER_DATA_TYPE_SP_INCREASE:
        case RUNTIME_CHARACTER_DATA_TYPE_SP_CONSUMED:
        case RUNTIME_CHARACTER_DATA_TYPE_SP_COMBO:
            Notification->SP = (UInt32)Event->Data.CharacterData.Value;
            break;

        case RUNTIME_CHARACTER_DATA_TYPE_BP:
        case RUNTIME_CHARACTER_DATA_TYPE_BP_RECOVERY:
            Notification->BP = (UInt32)Event->Data.CharacterData.Value;
            break;

        default:
            Notification->MP = (UInt32)Event->Data.CharacterData.Value;
            break;
        }

        return SocketSend(Server->ClientSocket, Client->Connection, Notification);
    }

    if (Event->Type == RUNTIME_EVENT_CHARACTER_LEVEL_UP) {
        ClientContextRef Client = ServerGetClientByEntity(Server, Event->TargetID);
        if (!Client) return;

        RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Client->CharacterEntity);
        {
            S2C_DATA_NFY_CHARACTER_DATA* Notification = PacketInit(S2C_DATA_NFY_CHARACTER_DATA);
            Notification->Command = S2C_NFY_CHARACTER_DATA;
            Notification->Type = S2C_DATA_CHARACTER_UPDATE_TYPE_LEVEL;
            Notification->Level = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
            SocketSend(Server->ClientSocket, Client->Connection, Notification);
        }

        S2C_DATA_NFY_CHARACTER_EVENT* Notification = PacketInit(S2C_DATA_NFY_CHARACTER_EVENT);
        Notification->Command = S2C_NFY_CHARACTER_EVENT;
        Notification->Type = S2C_DATA_CHARACTER_EVENT_TYPE_LEVELUP;
        Notification->CharacterIndex = Client->CharacterIndex;

        return BroadcastVisibleToWorld(
            Server,
            Event->World,
            kEntityNull,
            Character,
            Event->X,
            Event->Y,
            Notification
        );
    }

    if (Event->Type == RUNTIME_EVENT_CHARACTER_UPDATE_SKILL_STATUS) {
        ClientContextRef Client = ServerGetClientByEntity(Server, Event->TargetID);
        if (Client) {
            RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Client->CharacterEntity);

            Int32 BattleStyleIndex = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
            Int32 SkillLevelMax = RTRuntimeDataCharacterRankUpConditionGet(
                Runtime->Context,
                Character->Info.Skill.Rank,
                BattleStyleIndex
            );

            S2C_DATA_UPDATE_SKILL_STATUS* Notification = PacketInit(S2C_DATA_UPDATE_SKILL_STATUS);
            Notification->Command = S2C_UPDATE_SKILL_STATUS;
            Notification->SkillRank = Character->Info.Skill.Rank;
            Notification->SkillLevel = Character->Info.Skill.Level;
            Notification->SkillLevelMax = SkillLevelMax;
            Notification->SkillExp = Character->Info.Skill.Exp;
            Notification->SkillPoint = Character->Info.Skill.Point;
            SocketSend(Server->ClientSocket, Client->Connection, Notification);
        }

        return;
    }

    if (Event->Type == RUNTIME_EVENT_CHARACTER_BATTLE_RANK_UP) {
        ClientContextRef Client = ServerGetClientByEntity(Server, Event->TargetID);
        if (!Client) return;

        RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Client->CharacterEntity);
        {
            S2C_DATA_BATTLE_RANK_UP* Notification = PacketInit(S2C_DATA_BATTLE_RANK_UP);
            Notification->Command = S2C_BATTLE_RANK_UP;
            Notification->Level = Character->Info.Style.BattleRank;
            SocketSend(Server->ClientSocket, Client->Connection, Notification);
        }

        S2C_DATA_NFY_CHARACTER_EVENT* Notification = PacketInit(S2C_DATA_NFY_CHARACTER_EVENT);
        Notification->Command = S2C_NFY_CHARACTER_EVENT;
        Notification->Type = S2C_DATA_CHARACTER_EVENT_TYPE_RANKUP;
        Notification->CharacterIndex = Client->CharacterIndex;

        return BroadcastVisibleToWorld(
            Server,
            Event->World,
            kEntityNull,
            Character,
            Event->X,
            Event->Y,
            Notification
        );
    }

    if (Event->Type == RUNTIME_EVENT_CHARACTER_OVERLORD_EXP) {
        ClientContextRef Client = ServerGetClientByEntity(Server, Event->TargetID);
        if (!Client) return;

        RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Client->CharacterEntity);
        if (!Character) return;

        S2C_DATA_NFY_MYTH_EXP* Notification = PacketInit(S2C_DATA_NFY_MYTH_EXP);
        Notification->Command = S2C_NFY_MYTH_EXP;
        Notification->Exp = (Int64)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
        Notification->Oxp = (Int64)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp;
        Notification->Mxp = (Int64)Character->MythInfo.Exp;
        Notification->Axp = 0;
        Notification->AP = Character->Info.Ability.Point;
        Notification->TotalAxp = Character->Info.Ability.Exp;
        SocketSend(Server->ClientSocket, Client->Connection, Notification);
        return;
    }

    if (Event->Type == RUNTIME_EVENT_CHARACTER_MYTH_EXP) {
        ClientContextRef Client = ServerGetClientByEntity(Server, Event->TargetID);
        if (!Client) return;

        RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Client->CharacterEntity);
        if (!Character) return;

        // O cliente trata Mxp do S2C 2929 como TOTAL acumulado (calcula o delta e anima "Obtidos X MXP")
        S2C_DATA_NFY_MYTH_EXP* Notification = PacketInit(S2C_DATA_NFY_MYTH_EXP);
        Notification->Command = S2C_NFY_MYTH_EXP;
        Notification->Exp = (Int64)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
        Notification->Oxp = (Int64)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp;
        Notification->Mxp = (Int64)Character->MythInfo.Exp;
        Notification->Axp = 0;
        Notification->AP = Character->Info.Ability.Point;
        Notification->TotalAxp = Character->Info.Ability.Exp;
        SocketSend(Server->ClientSocket, Client->Connection, Notification);

        // S2C 2963 grava [MythMgr+0x170] direto e atualiza a barra de MXP
        S2C_DATA_NFY_MYTH_EXP_SYNC* Sync = PacketInit(S2C_DATA_NFY_MYTH_EXP_SYNC);
        Sync->Command = S2C_NFY_MYTH_EXP_SYNC;
        Sync->Exp = Character->MythInfo.Exp;
        SocketSend(Server->ClientSocket, Client->Connection, Sync);
        return;
    }

    if (Event->Type == RUNTIME_EVENT_CHARACTER_MYTH_LEVEL_UP ||
        Event->Type == RUNTIME_EVENT_CHARACTER_MYTH_REBIRTH) {
        ClientContextRef Client = ServerGetClientByEntity(Server, Event->TargetID);
        if (!Client) return;

        RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Client->CharacterEntity);
        Bool IsRebirth = Event->Type == RUNTIME_EVENT_CHARACTER_MYTH_REBIRTH;

        if (Character) {
            // S2C 287 tipo 28/29 atualiza "Mlv." e o contador de renascimentos em tempo real
            S2C_DATA_NFY_CHARACTER_DATA* Data = PacketInit(S2C_DATA_NFY_CHARACTER_DATA);
            Data->Command = S2C_NFY_CHARACTER_DATA;
            Data->Type = IsRebirth ? S2C_DATA_CHARACTER_UPDATE_TYPE_MYTH_REBIRTH : S2C_DATA_CHARACTER_UPDATE_TYPE_MYTH_LEVEL;
            Data->Level = IsRebirth ? Character->MythInfo.RebirthCount : (UInt32)Character->MythInfo.Level;
            SocketSend(Server->ClientSocket, Client->Connection, Data);

            S2C_DATA_NFY_MYTH_POINTS* Points = PacketInit(S2C_DATA_NFY_MYTH_POINTS);
            Points->Command = S2C_NFY_MYTH_POINTS;
            Points->Points = Character->MythInfo.Points;
            SocketSend(Server->ClientSocket, Client->Connection, Points);

            S2C_DATA_NFY_MYTH_EXP_SYNC* Sync = PacketInit(S2C_DATA_NFY_MYTH_EXP_SYNC);
            Sync->Command = S2C_NFY_MYTH_EXP_SYNC;
            Sync->Exp = Character->MythInfo.Exp;
            SocketSend(Server->ClientSocket, Client->Connection, Sync);
        }

        S2C_DATA_NFY_CHARACTER_EVENT* Notification = PacketInit(S2C_DATA_NFY_CHARACTER_EVENT);
        Notification->Command = S2C_NFY_CHARACTER_EVENT;
        Notification->Type = IsRebirth
            ? S2C_DATA_CHARACTER_EVENT_TYPE_MYTH_REBIRTH
            : S2C_DATA_CHARACTER_EVENT_TYPE_MYTH_LEVELUP;
        Notification->CharacterIndex = Client->CharacterIndex;

        if (!Event->World) {
            SocketSend(Server->ClientSocket, Client->Connection, Notification);
            return;
        }
        return BroadcastVisibleToWorld(
            Server,
            Event->World,
            kEntityNull,
            Character,
            Event->X,
            Event->Y,
            Notification
        );
    }

    if (Event->Type == RUNTIME_EVENT_MOB_SPAWN || Event->Type == RUNTIME_EVENT_MOB_UPDATE ||
        Event->Type == RUNTIME_EVENT_MOB_DESPAWN) {
        RTMobRef EventMob = Event->World ? RTWorldGetMobByID(Runtime, Event->World, Event->TargetID) : NULL;
        if (Event->World && ServerMobAlwaysInView(Event->World, EventMob)) {
            Event->X = -1;
            Event->Y = -1;
        }
    }

    if (Event->Type == RUNTIME_EVENT_MOB_SPAWN || Event->Type == RUNTIME_EVENT_MOB_UPDATE) {
        S2C_DATA_MOBS_SPAWN* Notification = PacketInit(S2C_DATA_MOBS_SPAWN);
        Notification->Command = S2C_MOBS_SPAWN;
        Notification->Count = 1;

        S2C_DATA_MOBS_SPAWN_INDEX* Spawn = PacketAppendStruct(S2C_DATA_MOBS_SPAWN_INDEX);
        Spawn->Entity = Event->TargetID;
        Spawn->PositionBegin.X = Event->Data.MobSpawnOrUpdate.PositionBeginX;
        Spawn->PositionBegin.Y = Event->Data.MobSpawnOrUpdate.PositionBeginY;
        Spawn->PositionEnd.X = Event->Data.MobSpawnOrUpdate.PositionEndX;
        Spawn->PositionEnd.Y = Event->Data.MobSpawnOrUpdate.PositionEndY;
        Spawn->MobSpeciesID = Event->Data.MobSpawnOrUpdate.MobSpeciesID;
        Spawn->MaxHP = Event->Data.MobSpawnOrUpdate.MaxHP;
        Spawn->CurrentHP = Event->Data.MobSpawnOrUpdate.CurrentHP;
        Spawn->Level = Event->Data.MobSpawnOrUpdate.Level;
        Spawn->UnknownNation = Event->Data.MobSpawnOrUpdate.Nation;

        return BroadcastToWorld(
            Server,
            Event->World,
            kEntityNull,
            Event->X,
            Event->Y,
            Notification
        );
    }

    if (Event->Type == RUNTIME_EVENT_MOB_DESPAWN) {
        RTWorldRef World = Event->World;
        RTMobRef Mob = RTWorldGetMobByID(Runtime, World, Event->TargetID);
        /* The first Nazabrum is removed off-screen before its combat form appears. */
        Bool NazabrumRetired = World->DungeonID == 4280 && Event->TargetID.EntityIndex == 9 &&
            Mob && Mob->Spawn.MobSpeciesID == 2639 && Mob->SuppressKillTrigger;
        S2C_DATA_MOBS_DESPAWN* Notification = PacketInit(S2C_DATA_MOBS_DESPAWN);
        Notification->Command = S2C_MOBS_DESPAWN;
        Notification->Entity = Event->TargetID;
        Notification->DespawnType = NazabrumRetired
            ? S2C_DATA_ENTITY_DESPAWN_TYPE_DISAPPEAR : S2C_DATA_ENTITY_DESPAWN_TYPE_DEAD;

        BroadcastToWorld(
            Server,
            Event->World,
            kEntityNull,
            NazabrumRetired ? -1 : Event->X,
            NazabrumRetired ? -1 : Event->Y,
            Notification
        );
        if (!World->Mandarat.RoomCleared || Event->TargetID.EntityIndex != World->Mandarat.PortalEntityIndex) return;
        if (!Mob || !Mob->IsKilled || !RTMandaratLegacyIsPortalMarker(World, Mob)) return;
        for (Int32 Index = 0; Index < World->CharacterCount; Index++) {
            ClientContextRef Client = ServerGetClientByEntity(Server, World->Characters[Index]);
            if (Client) ServerSendMandaratPortalDeath(Server, Client, Mob);
        }
        return;
    }

    if (Event->Type == RUNTIME_EVENT_MOB_MOVEMENT_BEGIN) {
        ServerSpawnMobForNewViewers(Server, Event->World, RTWorldGetMobByID(Runtime, Event->World, Event->TargetID),
            Event->Data.MobMovementBegin.PositionBeginX, Event->Data.MobMovementBegin.PositionBeginY,
            Event->Data.MobMovementBegin.PositionEndX, Event->Data.MobMovementBegin.PositionEndY);
        S2C_DATA_MOB_MOVEMENT_BEGIN* Notification = PacketInit(S2C_DATA_MOB_MOVEMENT_BEGIN);
        Notification->Command = S2C_MOB_MOVEMENT_BEGIN;
        Notification->Entity = Event->TargetID;
        Notification->TickCount = Event->Data.MobMovementBegin.TickCount;
        Notification->PositionBegin.X = Event->Data.MobMovementBegin.PositionBeginX;
        Notification->PositionBegin.Y = Event->Data.MobMovementBegin.PositionBeginY;
        Notification->PositionEnd.X = Event->Data.MobMovementBegin.PositionEndX;
        Notification->PositionEnd.Y = Event->Data.MobMovementBegin.PositionEndY;

        return BroadcastToWorld(
            Server,
            Event->World,
            kEntityNull,
            Event->X,
            Event->Y,
            Notification
        );
    }

    if (Event->Type == RUNTIME_EVENT_MOB_MOVEMENT_END) {
        S2C_DATA_MOB_MOVEMENT_END* Notification = PacketInit(S2C_DATA_MOB_MOVEMENT_END);
        Notification->Command = S2C_MOB_MOVEMENT_END;
        Notification->Entity = Event->TargetID;
        Notification->Position.X = Event->Data.MobMovementEnd.PositionCurrentX;
        Notification->Position.Y = Event->Data.MobMovementEnd.PositionCurrentY;

        return BroadcastToWorld(
            Server,
            Event->World,
            kEntityNull,
            Event->X,
            Event->Y,
            Notification
        );
    }

    if (Event->Type == RUNTIME_EVENT_MOB_CHASE_BEGIN) {
        ServerSpawnMobForNewViewers(Server, Event->World, RTWorldGetMobByID(Runtime, Event->World, Event->TargetID),
            Event->Data.MobMovementBegin.PositionBeginX, Event->Data.MobMovementBegin.PositionBeginY,
            Event->Data.MobMovementBegin.PositionEndX, Event->Data.MobMovementBegin.PositionEndY);
        S2C_DATA_MOB_CHASE_BEGIN* Notification = PacketInit(S2C_DATA_MOB_CHASE_BEGIN);
        Notification->Command = S2C_MOB_CHASE_BEGIN;
        Notification->Entity = Event->TargetID;
        Notification->TickCount = Event->Data.MobMovementBegin.TickCount;
        Notification->PositionBegin.X = Event->Data.MobMovementBegin.PositionBeginX;
        Notification->PositionBegin.Y = Event->Data.MobMovementBegin.PositionBeginY;
        Notification->PositionEnd.X = Event->Data.MobMovementBegin.PositionEndX;
        Notification->PositionEnd.Y = Event->Data.MobMovementBegin.PositionEndY;

        return BroadcastToWorld(
            Server,
            Event->World,
            kEntityNull,
            Event->X,
            Event->Y,
            Notification
        );
    }

    if (Event->Type == RUNTIME_EVENT_MOB_CHASE_END) {
        S2C_DATA_MOB_CHASE_END* Notification = PacketInit(S2C_DATA_MOB_CHASE_END);
        Notification->Command = S2C_MOB_CHASE_END;
        Notification->Entity = Event->TargetID;
        Notification->Position.X = Event->Data.MobMovementEnd.PositionCurrentX;
        Notification->Position.Y = Event->Data.MobMovementEnd.PositionCurrentY;

        return BroadcastToWorld(
            Server,
            Event->World,
            kEntityNull,
            Event->X,
            Event->Y,
            Notification
        );
    }

    if (Event->Type == RUNTIME_EVENT_MANDARAT_MARKED_ATTACK_WARNING) {
        static const Char Warning[] = "O Guardiao prepara um golpe em area. Afaste-se!";
        S2C_DATA_NFY_HUD_MESSAGE* Notification = PacketInit(S2C_DATA_NFY_HUD_MESSAGE);
        Notification->Command = S2C_NFY_HUD_MESSAGE;
        PacketAppendMemoryCopy(Warning, sizeof(Warning));
        return BroadcastToWorld(Server, Event->World, kEntityNull, Event->X, Event->Y, Notification);
    }

    if (Event->Type == RUNTIME_EVENT_MOB_HAZARD_TELEGRAPH) {
        UInt8 Raw[27] = { 0 };
        UInt16 Magic = 0xb7e2, Length = sizeof(Raw), Command = 939;
        Int32 X = Event->X, Y = Event->Y;
        memcpy(Raw + 0, &Magic, 2);
        memcpy(Raw + 2, &Length, 2);
        memcpy(Raw + 4, &Command, 2);
        memcpy(Raw + 6, &Event->SourceID, 4);
        memcpy(Raw + 10, &Event->Data.MobHazard.ActionID, 4);
        memcpy(Raw + 14, &X, 4);
        memcpy(Raw + 18, &Y, 4);
        return BroadcastToWorld(Server, Event->World, kEntityNull, Event->X, Event->Y, Raw);
    }

    if (Event->Type == RUNTIME_EVENT_MOB_HAZARD_DETONATE) {
        UInt8 Raw[103] = { 0 };
        UInt16 Magic = 0xb7e2, Length = sizeof(Raw), Command = 940;
        Int32 X = Event->X, Y = Event->Y;
        memcpy(Raw + 0, &Magic, 2);
        memcpy(Raw + 2, &Length, 2);
        memcpy(Raw + 4, &Command, 2);
        memcpy(Raw + 6, &Event->SourceID, 4);
        memcpy(Raw + 10, &Event->Data.MobHazard.ActionID, 4);
        memcpy(Raw + 27, &Event->Data.MobHazard.MobHP, 8);
        memcpy(Raw + 47, &X, 4);
        memcpy(Raw + 51, &Y, 4);
        return BroadcastToWorld(Server, Event->World, kEntityNull, Event->X, Event->Y, Raw);
    }

    if (Event->Type == RUNTIME_EVENT_MOB_ATTACK) {
        S2C_DATA_NFY_MOB_ATTACK_AOE* Notification = PacketInit(S2C_DATA_NFY_MOB_ATTACK_AOE);
        Notification->Command = S2C_NFY_MOB_ATTACK_AOE;
        Notification->Entity = Event->SourceID;
        Notification->IsDefaultSkill = Event->Data.MobAttack.IsDefaultSkill;
        Notification->MobHP = Event->Data.MobAttack.MobHP;
        Notification->TargetCount = Event->Data.MobAttack.ResultCount;

        for (Int32 Index = 0; Index < Event->Data.MobAttack.ResultCount; Index += 1) {
            S2C_DATA_MOB_ATTACK_TARGET* Target = PacketAppendStruct(S2C_DATA_MOB_ATTACK_TARGET);
            Target->CharacterIndex = RTRuntimeGetCharacterIndex(Runtime, Event->Data.MobAttack.Results[Index].Entity);
            Target->IsDead = Event->Data.MobAttack.Results[Index].IsDead;
            Target->Result = Event->Data.MobAttack.Results[Index].Result;
            Target->AppliedDamage = Event->Data.MobAttack.Results[Index].AppliedDamage;
            Target->TargetHP = Event->Data.MobAttack.Results[Index].TargetHP;
        }

        UInt8 Pattern[sizeof(S2C_DATA_NFY_MOB_PATTERN_ATTACK) +
            (RUNTIME_MOB_MAX_ATTACK_RESULT_COUNT + 1) * sizeof(S2C_DATA_MOB_PATTERN_ATTACK_TARGET)];
        UInt32 PatternLength = Ep42EncodeMobPatternAttack(
            Notification, Event->Data.MobAttack.PatternAttackID, Event->X, Event->Y, Pattern, sizeof(Pattern));
        return BroadcastProfiledToWorld(Server, Event->World, kEntityNull, Event->X, Event->Y,
            Notification, PatternLength ? Pattern : NULL);
    }

    if (Event->Type == RUNTIME_EVENT_ITEM_SPAWN) {
        S2C_DATA_NFY_SPAWN_ITEM* Notification = PacketInit(S2C_DATA_NFY_SPAWN_ITEM);
        Notification->Command = S2C_NFY_SPAWN_ITEM;
        Notification->Count = 1;

        UInt32 CharacterIndex = 0;
        ClientContextRef SourceClient = NULL;
        if (Event->SourceID.EntityType == RUNTIME_ENTITY_TYPE_CHARACTER) {
            RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Event->SourceID);
            if (Character) {
                CharacterIndex = Character->CharacterIndex;
                SourceClient = ServerGetClientByEntity(Server, Event->SourceID);
            }
        }

        S2C_DATA_NFY_SPAWN_ITEM_INDEX* Spawn = PacketAppendStruct(S2C_DATA_NFY_SPAWN_ITEM_INDEX);
        Spawn->Entity = Event->Data.ItemSpawn.Entity;
        Spawn->ItemOptions = Event->Data.ItemSpawn.ItemOptions;
        Spawn->SourceIndex = 0;
        Spawn->Padding = Event->Data.ItemSpawn.DropSource.Serial;
        Spawn->ItemID = Event->Data.ItemSpawn.ItemID;
        Spawn->X = Event->Data.ItemSpawn.X;
        Spawn->Y = Event->Data.ItemSpawn.Y;
        Spawn->UniqueKey = Event->Data.ItemSpawn.UniqueKey;
        Spawn->Type = 1;
        Spawn->Context = 4;
        if (SourceClient && SourceClient->PartyID != 0) {
            Spawn->CharacterIndex = 0;
            Spawn->PartyID = SourceClient->PartyID;
        } else {
            Spawn->CharacterIndex = CharacterIndex;
            Spawn->PartyID = 0;
        }

        return BroadcastToWorld(
            Server,
            Event->World,
            kEntityNull,
            Event->X,
            Event->Y,
            Notification
        );
    }

    if (Event->Type == RUNTIME_EVENT_ITEM_DESPAWN) {
        S2C_DATA_ITEM_DESPAWN_EP42* Notification = PacketInit(S2C_DATA_ITEM_DESPAWN_EP42);
        Notification->Command = S2C_ITEM_DESPAWN;
        Notification->Entity = Event->TargetID;
        Notification->DespawnType = S2C_DATA_ENTITY_DESPAWN_TYPE_DISAPPEAR;
        RTCharacterRef Collector = Event->SourceID.Serial ? RTRuntimeGetCharacter(Runtime, Event->SourceID) : NULL;
        Notification->CollectorCharacterIndex = Collector ? Collector->CharacterIndex : 0;

        return BroadcastToWorld(
            Server,
            Event->World,
            kEntityNull,
            Event->X,
            Event->Y,
            Notification
        );
    }

    if (Event->Type == RUNTIME_EVENT_DUNGEON_TIME_CONTROL) {
        S2C_DATA_NFY_DUNGEON_TIME_CONTROL* Notification = PacketInit(S2C_DATA_NFY_DUNGEON_TIME_CONTROL);
        Notification->Command = S2C_NFY_DUNGEON_TIME_CONTROL;
        Notification->TimeAddition = Event->Data.DungeonTimeControl.TimeAddition;
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "Dungeon time notification: dungeon=%d world=%d mob=%u addition_ms=%d",
            Event->World ? Event->World->DungeonID : 0,
            Event->World ? Event->World->WorldIndex : 0,
            (UInt32)Event->TargetID.EntityIndex,
            Notification->TimeAddition);
        return BroadcastToWorld(Server, Event->World, kEntityNull, -1, -1, Notification);
    }

    if (Event->Type == RUNTIME_EVENT_DUNGEON_TIMER) {
        S2C_DATA_NFY_DUNGEON_TIMER* Notification = PacketInit(S2C_DATA_NFY_DUNGEON_TIMER);
        Notification->Command = S2C_NFY_DUNGEON_TIMER;
        Notification->TimerType = (UInt32)Event->Data.DungeonTimer.Type;
        Notification->Interval = (UInt32)MAX(0, Event->Data.DungeonTimer.Interval);
        return BroadcastToWorld(Server, Event->World, kEntityNull, -1, -1, Notification);
    }

    if (Event->Type == RUNTIME_EVENT_DUNGEON_TIMER_ITEM) {
        S2C_DATA_NFY_DUNGEON_TIMER_INFO* Notification = PacketInit(S2C_DATA_NFY_DUNGEON_TIMER_INFO);
        Notification->Command = S2C_NFY_DUNGEON_TIMER_INFO;
        Notification->Type = 0;
        Notification->ItemID = Event->Data.DungeonTimerItem.ItemID;
        Notification->ItemCount = (UInt16)Event->Data.DungeonTimerItem.Count;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon timer item: dungeon=%d world=%d item=%u count=%u",
            Event->World ? Event->World->DungeonID : 0, Event->World ? Event->World->WorldIndex : 0,
            Event->Data.DungeonTimerItem.ItemID, (UInt32)Notification->ItemCount);
        return BroadcastToWorld(Server, Event->World, kEntityNull, -1, -1, Notification);
    }

    if (Event->Type == RUNTIME_EVENT_QUEST_DUNGEON_MISSION_MOB_STATUS) {
        S2C_DATA_QUEST_DUNGEON_MISSION_STATUS* Notification = PacketInit(S2C_DATA_QUEST_DUNGEON_MISSION_STATUS);
        Notification->Command = S2C_QUEST_DUNGEON_MISSION_STATUS;
        Notification->CountType = Event->Data.QuestDungeonMissionStatus.CountType;
        Notification->Count = Event->Data.QuestDungeonMissionStatus.Count;
        Notification->KindIdx = Event->Data.QuestDungeonMissionStatus.MobSpeciesID;

        return BroadcastToWorld(
            Server,
            Event->World,
            kEntityNull,
            -1,
            -1,
            Notification
        );
    }

    if (Event->Type == RUNTIME_EVENT_QUEST_DUNGEON_PATTERN_PART_COMPLETED) {
        S2C_DATA_QUEST_DUNGEON_PATTERN_PART_COMPLETED* Notification = PacketInit(S2C_DATA_QUEST_DUNGEON_PATTERN_PART_COMPLETED);
        Notification->Command = S2C_QUEST_DUNGEON_PATTERN_PART_COMPLETED;
        Notification->PatternPartIndex = Event->World->PatternPartIndex;

        return BroadcastToWorld(
            Server,
            Event->World,
            kEntityNull,
            Event->X,
            Event->Y,
            Notification
        );
    }
}
