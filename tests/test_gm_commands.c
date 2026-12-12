#include "WorldSvr/ClientProtocol.h"
#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/CharacterSpawn.h"
#include "WorldSvr/GMCommands.h"
#include "WorldSvr/IPCProcs.h"
#include "WorldSvr/Notification.h"
#include "WorldSvr/Server.h"
#include "RuntimeLib/Mob.h"
#include "RuntimeLib/Runtime.h"
#include "RuntimeLib/Warp.h"
#include "OptionsFixture.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

extern Void RTMobAttackTarget(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob, RTCharacterRef Character);

typedef struct {
    Int32 ClientIdx;
    UInt16 Command;
    UInt32 Length;
    UInt8 Bytes[1024];
} CapturedPacket;

static struct _ClientContext clients[4];
static struct _Socket clientSocket;
static struct _Socket masterSocket;
static CapturedPacket captured[64];
static Int32 capturedCount;
static Int32 disconnects;
static UInt16 masterCommands[8];
static Int32 masterSendCount;
static UInt8 forcedSwitchWorldID;
static Char forcedSwitchHost[65];
static UInt16 forcedSwitchPort;
static Int32 forcedSwitchCount;

static Int32 ClientIndexForConnection(SocketConnectionRef Connection) {
    for (Int32 i = 0; i < 4; i++) {
        if (clients[i].Connection == Connection) return i;
    }
    return -1;
}

Void SocketSend(SocketRef Socket, SocketConnectionRef Connection, Void* Packet) {
    (void)Socket;
    PacketRef P = Packet;
    struct { S2C_DATA_SIGNATURE; }* Header = Packet;
    if (capturedCount < (Int32)(sizeof(captured) / sizeof(captured[0]))) {
        CapturedPacket* Out = &captured[capturedCount++];
        Out->ClientIdx = ClientIndexForConnection(Connection);
        Out->Command = Header->Command;
        Out->Length = P->Length;
        assert(P->Length <= sizeof(Out->Bytes));
        memcpy(Out->Bytes, Packet, P->Length);
    }
}

Void SocketSendAll(SocketRef Socket, Void* Packet) {
    (void)Socket;
    struct { IPC_DATA_SIGNATURE; }* Header = Packet;
    if (masterSendCount < (Int32)(sizeof(masterCommands) / sizeof(masterCommands[0]))) {
        masterCommands[masterSendCount++] = Header->Command;
    }
}

Void SocketDisconnect(SocketRef Socket, SocketConnectionRef Connection) {
    (void)Socket;
    (void)Connection;
    disconnects++;
}

Void ServerUpdateParties(ServerContextRef Server) { (void)Server; }
Void AwakenedAuraUpdateProgress(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Timestamp Now, Bool Force) {
    (void)Server; (void)Client; (void)Character; (void)Now; (void)Force;
}

Void ServerForceGMChannelSwitch(
    ServerContextRef Server,
    SocketRef Socket,
    ClientContextRef Client,
    SocketConnectionRef Connection,
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 TargetChannelWorldID,
    const Char* HostIP,
    UInt16 Port
) {
    (void)Server; (void)Socket; (void)Client; (void)Connection; (void)Runtime; (void)Character;
    forcedSwitchWorldID = TargetChannelWorldID;
    memset(forcedSwitchHost, 0, sizeof(forcedSwitchHost));
    if (HostIP) strncpy(forcedSwitchHost, HostIP, MAX_HOSTNAME_LENGTH);
    forcedSwitchPort = Port;
    forcedSwitchCount++;
}

ClientContextRef ServerGetClientByEntity(ServerContextRef Server, RTEntity Entity) {
    (void)Server;
    for (Int32 i = 0; i < 4; i++) {
        if (clients[i].CharacterEntity.Serial == Entity.Serial) return &clients[i];
    }
    return NULL;
}

static Void ResetCaptures(Void) {
    capturedCount = 0;
    disconnects = 0;
    masterSendCount = 0;
    forcedSwitchCount = 0;
}

static CapturedPacket* FindPacket(Int32 ClientIdx, UInt16 Command) {
    for (Int32 i = 0; i < capturedCount; i++) {
        if (captured[i].ClientIdx == ClientIdx && captured[i].Command == Command) {
            return &captured[i];
        }
    }
    return NULL;
}

static Int32 CountPackets(Int32 ClientIdx, UInt16 Command) {
    Int32 Count = 0;
    for (Int32 i = 0; i < capturedCount; i++) {
        if (captured[i].ClientIdx == ClientIdx && captured[i].Command == Command) Count++;
    }
    return Count;
}

static Void SendNearbyChat(
    ServerContextRef Server,
    Int32 ClientIdx,
    RTCharacterRef Character,
    const Char* Text,
    Bool WithCabalPrefix
) {
    UInt8 Buffer[512] = { 0 };
    C2S_DATA_MESSAGE_NEARBY* Req = (Void*)Buffer;
    size_t TextLen = strlen(Text);
    UInt16 MsgLen = (UInt16)(TextLen + (WithCabalPrefix ? 3 : 0));
    UInt16 PayloadLen = (UInt16)(2 + MsgLen + 3);
    Req->Signature.Magic = 0xb7e2;
    Req->Signature.Length = (UInt16)(sizeof(*Req) + PayloadLen);
    Req->Command = C2S_MESSAGE_NEARBY;
    Req->PayloadLength = PayloadLen;
    memcpy(&Req->Payload[0], &MsgLen, sizeof(UInt16));
    UInt8* Cursor = &Req->Payload[2];
    if (WithCabalPrefix) {
        Cursor[0] = 0xFE;
        Cursor[1] = 0xFE;
        Cursor[2] = 0xA0;
        Cursor += 3;
    }
    memcpy(Cursor, Text, TextLen);
    PROC_MESSAGE_NEARBY(Server, &clientSocket, &clients[ClientIdx], clients[ClientIdx].Connection,
        Server->Runtime, Character, Req);
}

static Void SetupCharacter(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    Int32 ClientIdx,
    UInt32 CharIndex,
    Int32 DbID,
    const Char* Name,
    UInt8 Nation,
    Int32 X,
    Int32 Y
) {
    RTCharacterRef C = RTRuntimeCreateCharacter(Runtime);
    C->CharacterIndex = CharIndex;
    C->Nation = Nation;
    C->ClientVersion = 681;
    C->Info.Style.BattleStyle = 1;
    C->Info.Style.BattleRank = 20;
    C->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 200;
    C->Info.Position.WorldID = (UInt8)World->WorldIndex;
    C->Info.Position.X = (UInt16)X;
    C->Info.Position.Y = (UInt16)Y;
    C->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 5000;
    C->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 5000;
    C->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] = 1000;
    C->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = 1000;
    RTMovementInitialize(Runtime, &C->Movement, X, Y, RUNTIME_MOVEMENT_SPEED_BASE, RUNTIME_WORLD_TILE_WALL);

    clients[ClientIdx].ClientVersion = 681;
    clients[ClientIdx].CharacterDatabaseID = DbID;
    clients[ClientIdx].CharacterIndex = CharIndex;
    clients[ClientIdx].CharacterEntity = C->ID;
    strncpy(clients[ClientIdx].CharacterName, Name, MAX_CHARACTER_NAME_LENGTH);
    clients[ClientIdx].ViewChunkValid = true;
    clients[ClientIdx].ViewChunkX = X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
    clients[ClientIdx].ViewChunkY = Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;

    World->Characters[World->CharacterCount++] = C->ID;
}

int main(void) {
    LoadOptionsFixture("[Features]\nCharacterSpawn=1\n");

    struct _ServerContext* Server = calloc(1, sizeof(*Server));
    struct _Config* Config = calloc(1, sizeof(*Config));
    assert(Server && Config);
    Config->WorldSvr.WorldID = 1;
    Server->Config = Config;
    Server->ClientSocket = &clientSocket;
    Server->MasterSocket = &masterSocket;
    ArrayInitializeEmpty(&clientSocket.Connections, sizeof(struct _SocketConnection), 8);
    for (Int32 i = 0; i < 4; i++) {
        SocketConnectionRef Conn = (SocketConnectionRef)ArrayAppendUninitializedElement(&clientSocket.Connections);
        memset(Conn, 0, sizeof(*Conn));
        Conn->ID = i + 1;
        Conn->Userdata = &clients[i];
        clients[i].Connection = Conn;
    }

    RTRuntimeRef Runtime = RTRuntimeCreate(&ServerRuntimeOnEvent, Server);
    Server->Runtime = Runtime;
    GMCommandsRegister(Server);

    /* Worlds: 0 = Map 1 (Bloody Ice), 1 = Map 2 (Desert), 2 = Dungeon template 43 */
    Runtime->WorldCount = 3;
    RTWorldRef Map1 = &Runtime->Worlds[0];
    Map1->WorldIndex = 1;
    Map1->Type = RUNTIME_WORLD_TYPE_GLOBAL;
    Map1->Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    Map1->TownTiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));

    RTWorldRef Map2 = &Runtime->Worlds[1];
    Map2->WorldIndex = 2;
    Map2->Type = RUNTIME_WORLD_TYPE_GLOBAL;
    Map2->Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    Map2->TownTiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));

    RTWorldRef DungeonTemplate = &Runtime->Worlds[2];
    DungeonTemplate->WorldIndex = 43;
    DungeonTemplate->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    DungeonTemplate->Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    DungeonTemplate->TownTiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));

    Runtime->WarpIndexCount = 2;
    Runtime->WarpIndices[0] = (struct _RTWarpIndex){
        .Index = 1, .WorldID = 2, .Position = { 80, 90 },
        .Target = { { 80, 90 }, { 80, 90 }, { 80, 90 } },
    };
    Runtime->WarpIndices[1] = (struct _RTWarpIndex){
        .Index = 2, .WorldID = 43, .Position = { 20, 25 },
        .Target = { { 20, 25 }, { 20, 25 }, { 20, 25 } },
    };
    Runtime->DungeonDataCount = 1;
    Runtime->DungeonData[0] = (struct _RTDungeonData){
        .DungeonID = 4104,
        .WorldID = 43,
        .FailWarpNpcID = 1,
        .SuccessWarpNpcID = 1,
        .EntryWarpID = 2,
    };

    /* Clients:
     * 0: GM1 (Nation=3) in Map1 (50, 50)
     * 1: Normal player "Player1" (Nation=1) in Map1 (52, 50)
     * 2: Second GM "GM2" (Nation=3) in Map1 (54, 50)
     * 3: Normal player "Runner" (Nation=2) starts in Map2 (85, 95) -> opens dungeon 4104
     */
    SetupCharacter(Runtime, Map1, 0, 1001, 101, "AdminGM", 3, 50, 50);
    SetupCharacter(Runtime, Map1, 1, 1002, 102, "Player1", 1, 52, 50);
    SetupCharacter(Runtime, Map1, 2, 1003, 103, "GM2", 3, 54, 50);
    SetupCharacter(Runtime, Map2, 3, 1004, 104, "Runner", 2, 85, 95);

    RTCharacterRef GM = RTRuntimeGetCharacter(Runtime, clients[0].CharacterEntity);
    RTCharacterRef Normal = RTRuntimeGetCharacter(Runtime, clients[1].CharacterEntity);
    RTCharacterRef GM2 = RTRuntimeGetCharacter(Runtime, clients[2].CharacterEntity);
    RTCharacterRef Runner = RTRuntimeGetCharacter(Runtime, clients[3].CharacterEntity);

    /* 1. Non-GM cannot use !invisible, !god, !tp (falls through as chat) or NpcID=201 warp.
     *    Slash prefix '/' is never a GM command; only '!' prefix is accepted. */
    ResetCaptures();
    SendNearbyChat(Server, 1, Normal, "!invisible", true);
    assert(!RTCharacterIsGMInvisible(Normal));
    assert(FindPacket(1, S2C_MESSAGE_NEARBY) != NULL);
    assert(FindPacket(0, S2C_MESSAGE_NEARBY) != NULL);

    ResetCaptures();
    SendNearbyChat(Server, 0, GM, "/invisible", true);
    assert(!RTCharacterIsGMInvisible(GM));
    assert(FindPacket(0, S2C_MESSAGE_NEARBY) != NULL);

    ResetCaptures();
    UInt8 NonGmWarpBuf[42] = { 0 };
    C2S_DATA_WARP* NonGmWarp = (Void*)NonGmWarpBuf;
    NonGmWarp->Signature.Magic = 0xb7e2;
    NonGmWarp->Signature.Length = 42;
    NonGmWarp->Command = C2S_WARP;
    NonGmWarp->NpcID = RUNTIME_NPC_ID_GM_EP42;
    NonGmWarpBuf[17] = 100;
    NonGmWarpBuf[18] = 100;
    UInt32 TargetMap1 = 1;
    memcpy(NonGmWarpBuf + 19, &TargetMap1, 4);
    PROC_WARP(Server, &clientSocket, &clients[1], clients[1].Connection, Runtime, Normal, NonGmWarp);
    CapturedPacket* RefusedWarp = FindPacket(1, S2C_WARP);
    assert(RefusedWarp && RefusedWarp->Length == 68 && RefusedWarp->Bytes[0x32] == 1);
    assert(Normal->Info.Position.X == 52 && Normal->Info.Position.Y == 50);

    /* 2. !invisible toggle ON:
     *    - drops existing mob aggro, ignored in RTMobUpdate & RTMobGetMaxAggroTarget & RTMobApplyDamage
     *    - GM + GM2 receive S2C 491 (Flags=1), Normal receives S2C 201 despawn
     *    - Ep42BuildCharacterSpawn sets +0x69 == 1
     *    - invisible GM nearby chat is visible to GM2/self, hidden from Normal
     *    - Feedback notice sent via S2C 397 Type 0 (System window)
     */
    struct _RTMobData AggressiveMobData = {
        .Index = 1, .MoveSpeed = 2.0f, .ChaseSpeed = 4.0f, .AggressiveType = RUNTIME_MOB_AGGRESSIVE_TYPE_AGGRESSIVE,
        .FindCount = 3, .FindInterval = 1000, .AlertRange = 10, .Level = 1, .HP = 1000,
        .CanMove = 1, .CanAttack = 1,
        .DefaultSkill = { .PhysicalAttackMin = 80, .PhysicalAttackMax = 100, .Distance = 3, .Interval = 1000 },
    };
    RTMobRef Mob = RTMobTableAppend(&Map1->MobTable);
    Mob->ID = (RTEntity){ .EntityType = RUNTIME_ENTITY_TYPE_MOB, .WorldIndex = 1, .EntityIndex = 1 };
    Mob->Data = &AggressiveMobData;
    Mob->Spawn.AreaX = 48; Mob->Spawn.AreaY = 48; Mob->Spawn.AreaWidth = 8; Mob->Spawn.AreaHeight = 8;
    Mob->Spawn.SpawnInterval = 5000;
    RTMobInit(Runtime, Mob);
    Mob->IsSpawned = true;
    Mob->Home = (RTPosition){ 50, 50 };
    RTMovementInitialize(Runtime, &Mob->Movement, 50, 50, 2.0f, RUNTIME_WORLD_TILE_WALL);
    Mob->Aggro.Entities[0] = GM->ID;
    Mob->Aggro.ReceivedDamage[0] = 50;
    Mob->Aggro.Count = 1;
    Mob->IsChasing = true;

    ResetCaptures();
    SendNearbyChat(Server, 0, GM, "!invisible", true);
    assert(RTCharacterIsGMInvisible(GM));
    assert(GM->GMFlags == RUNTIME_CHARACTER_GM_FLAG_INVISIBLE);
    assert(Mob->Aggro.Count == 0 && !Mob->IsChasing);

    CapturedPacket* Self491 = FindPacket(0, S2C_NFY_GM_INVISIBLE);
    CapturedPacket* Gm2491 = FindPacket(2, S2C_NFY_GM_INVISIBLE);
    CapturedPacket* NormalDespawn = FindPacket(1, S2C_CHARACTERS_DESPAWN);
    assert(Self491 && Self491->Length == 11 && Self491->Bytes[10] == 1);
    assert(Gm2491 && Gm2491->Length == 11 && Gm2491->Bytes[10] == 1);
    assert(NormalDespawn != NULL);
    assert(FindPacket(0, S2C_SYSTEM_NOTIFICATION) != NULL);
    CapturedPacket* SysNotice = FindPacket(0, S2C_SYSTEM_NOTIFICATION);
    assert(SysNotice && SysNotice->Bytes[6] == 7);
    const char ExpectedNotice[] = "0`0`[Sistema] Modo Invisivel: ATIVADO";
    assert(SysNotice->Length == 9 + sizeof(ExpectedNotice) - 1);
    assert(SysNotice->Bytes[7] == sizeof(ExpectedNotice) - 1 && SysNotice->Bytes[8] == 0);
    assert(memcmp(SysNotice->Bytes + 9, ExpectedNotice, sizeof(ExpectedNotice) - 1) == 0);
    assert(FindPacket(1, S2C_SYSTEM_NOTIFICATION) == NULL);
    assert(FindPacket(2, S2C_SYSTEM_NOTIFICATION) == NULL);

    UInt8 SpawnBuf[2048] = { 0 };
    UInt32 SpawnLen = Ep42BuildCharacterSpawn(clients[0].CharacterIndex, clients[0].CharacterName, GM, SpawnBuf, sizeof(SpawnBuf));
    assert(SpawnLen > 0 && SpawnBuf[8 + 0x69] == 0x01);
    assert(!ServerCanCharacterSee(Normal, GM));
    assert(ServerCanCharacterSee(GM2, GM));

    /* Invisible GM attacks mob: damage applies, but no aggro added; RTMobUpdate skips invisible GM */
    RTMobApplyDamage(Runtime, Map1, Mob, GM->ID, 25);
    assert(Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 975 && Mob->Aggro.Count == 0);
    Mob->RemainingFindCount = 3;
    Mob->NextTimestamp = 0;
    RTMobUpdate(Runtime, Map1, Mob);
    /* Normal player is in alert range too, so ensure invisible GM was never picked as aggro */
    for (Int32 i = 0; i < Mob->Aggro.Count; i++) {
        assert(Mob->Aggro.Entities[i].Serial != GM->ID.Serial);
    }

    /* Chat from invisible GM reaches GM2 & self, never Normal */
    ResetCaptures();
    SendNearbyChat(Server, 0, GM, "gm secret", true);
    assert(FindPacket(0, S2C_MESSAGE_NEARBY) != NULL);
    assert(FindPacket(2, S2C_MESSAGE_NEARBY) != NULL);
    assert(FindPacket(1, S2C_MESSAGE_NEARBY) == NULL);

    /* !invisible toggle OFF restores visibility */
    ResetCaptures();
    SendNearbyChat(Server, 0, GM, "!invisible", false);
    assert(!RTCharacterIsGMInvisible(GM));
    Self491 = FindPacket(0, S2C_NFY_GM_INVISIBLE);
    assert(Self491 && Self491->Bytes[10] == 0);
    assert(FindPacket(1, S2C_CHARACTERS_SPAWN) != NULL);

    /* 3. !god toggle ON:
     *    - purges active RUNTIME_SKILL_GROUP_DEBUFF (emitting S2C 2307), preserves regular buff
     *    - sets CC resists >= 10000
     *    - forces mob attack to MISS with 0 damage and untouched HP
     *    - blocks incoming RUNTIME_SKILL_GROUP_DEBUFF casts
     */
    struct _RTCharacterSkillData BuffSkill = {
        .SkillID = 900, .SkillGroup = RUNTIME_SKILL_GROUP_BUFF, .ValueCount = 1,
        .Values = { { .ForceID = 1, .Value = { 0, 500 }, .Duration = { 0, 60000 } } },
    };
    struct _RTCharacterSkillData DebuffSkill = {
        .SkillID = 901, .SkillGroup = RUNTIME_SKILL_GROUP_DEBUFF, .ValueCount = 1,
        .Values = { { .ForceID = 62, .Value = { 0, 100 }, .Duration = { 0, 10000 } } },
    };
    assert(RTBuffListAdd(&GM->BuffList, &BuffSkill, 1, GetMonotonicMilliseconds()));
    assert(RTBuffListAdd(&GM->BuffList, &DebuffSkill, 1, GetMonotonicMilliseconds()));
    assert(GM->BuffList.Count == 2);

    ResetCaptures();
    SendNearbyChat(Server, 0, GM, "!god", true);
    assert(RTCharacterIsGMGod(GM));
    assert(GM->BuffList.Count == 1 && GM->BuffList.Buffs[0].SkillID == 900);
    CapturedPacket* Removed2307 = FindPacket(0, S2C_REMOVE_BUFF);
    assert(Removed2307 != NULL && ((S2C_DATA_REMOVE_BUFF*)Removed2307->Bytes)->SkillIndex == 901);
    assert(GM->Attributes.Values[RUNTIME_ATTRIBUTE_RESIST_STUN] >= 10000);
    assert(GM->Attributes.Values[RUNTIME_ATTRIBUTE_RESIST_DOWN] >= 10000);
    assert(GM->Attributes.Values[RUNTIME_ATTRIBUTE_RESIST_KNOCK_BACK] >= 10000);
    assert(FindPacket(0, S2C_SYSTEM_NOTIFICATION) != NULL);

    ResetCaptures();
    Int32 HPBefore = GM->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
    RTMobAttackTarget(Runtime, Map1, Mob, GM);
    assert(GM->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == HPBefore);
    RTCharacterApplyDamage(Runtime, GM, Mob->ID, 999);
    assert(GM->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == HPBefore);

    /* Incoming debuff skill against /god target must miss without adding buff */
    Runtime->CharacterSkillDataCount = 1;
    Runtime->CharacterSkillData[0] = DebuffSkill;
    Normal->SkillSlotInfo.Count = 1;
    Normal->SkillSlotInfo.Skills[0] = (struct _RTSkillSlot){ .ID = 901, .Index = 0, .Level = 1 };
    UInt8 DebuffReqBuf[sizeof(C2S_DATA_SKILL_TO_TARGET) + sizeof(C2S_DATA_SKILL_TO_TARGET_BUFF) + sizeof(C2S_DATA_SKILL_TO_TARGET_BUFF_TARGET)] = { 0 };
    C2S_DATA_SKILL_TO_TARGET* DebuffReq = (Void*)DebuffReqBuf;
    DebuffReq->Signature.Magic = 0xb7e2;
    DebuffReq->Signature.Length = sizeof(DebuffReqBuf);
    DebuffReq->Command = C2S_SKILL_TO_TARGET;
    DebuffReq->SkillIndex = 901;
    C2S_DATA_SKILL_TO_TARGET_BUFF* DebuffData = (Void*)DebuffReq->Data;
    DebuffData->SlotIndex = 0;
    DebuffData->TargetCount = 1;
    C2S_DATA_SKILL_TO_TARGET_BUFF_TARGET* DebuffTarget = (Void*)(DebuffReq->Data + sizeof(*DebuffData));
    DebuffTarget->Entity = GM->ID;
    DebuffTarget->EntityIDType = RUNTIME_ENTITY_TYPE_CHARACTER;
    ResetCaptures();
    PROC_SKILL_TO_TARGET(Server, &clientSocket, &clients[1], clients[1].Connection, Runtime, Normal, DebuffReq);
    assert(GM->BuffList.Count == 1);
    CapturedPacket* SkillRsp = FindPacket(1, S2C_SKILL_TO_TARGET_BUFF);
    assert(SkillRsp != NULL);
    S2C_DATA_SKILL_TO_TARGET_BUFF* BuffRsp = (Void*)SkillRsp->Bytes;
    S2C_DATA_SKILL_TO_TARGET_BUFF_TARGET* RspItem = (Void*)((UInt8*)BuffRsp + sizeof(*BuffRsp));
    assert(RspItem->Result == RUNTIME_SKILL_RESULT_MISS);

    /* !god toggle OFF */
    SendNearbyChat(Server, 0, GM, "!god", true);
    assert(!RTCharacterIsGMGod(GM));

    /* 4. EP42 GM Teleport (C2S 244, NpcID=201, 42B) works while moving and sends clean 68B S2C 244 */
    GM->Movement.IsMoving = true;
    GM->Movement.IsDeadReckoning = true;
    ResetCaptures();
    UInt8 GmWarpBuf[42] = { 0 };
    C2S_DATA_WARP* GmWarp = (Void*)GmWarpBuf;
    GmWarp->Signature.Magic = 0xb7e2;
    GmWarp->Signature.Length = 42;
    GmWarp->Command = C2S_WARP;
    GmWarp->NpcID = RUNTIME_NPC_ID_GM_EP42;
    GmWarpBuf[17] = 135; /* Y */
    GmWarpBuf[18] = 120; /* X */
    UInt32 DestWorld2 = 2;
    memcpy(GmWarpBuf + 19, &DestWorld2, 4);
    PROC_WARP(Server, &clientSocket, &clients[0], clients[0].Connection, Runtime, GM, GmWarp);
    CapturedPacket* GmWarpRsp = FindPacket(0, S2C_WARP);
    assert(GmWarpRsp && GmWarpRsp->Length == 68);
    assert(GmWarpRsp->Bytes[0x32] == 0);
    UInt32 RspWorldID = 0, RspDungeonID = 0xFFFFFFFFu;
    memcpy(&RspWorldID, GmWarpRsp->Bytes + 0x34, 4);
    memcpy(&RspDungeonID, GmWarpRsp->Bytes + 0x38, 4);
    assert(RspWorldID == 2 && RspDungeonID == 0);
    assert(GM->Info.Position.WorldID == 2 && GM->Info.Position.X == 120 && GM->Info.Position.Y == 135);
    assert(!GM->Movement.IsMoving);

    /* 5. Same-channel !tp on same map uses S2C 246 (14B) */
    ResetCaptures();
    SendNearbyChat(Server, 0, GM, "!tp Runner", true);
    CapturedPacket* W246 = FindPacket(0, S2C_GM_WARP_XY);
    assert(W246 && W246->Length == 14);
    S2C_DATA_GM_WARP_XY* W246Pkt = (Void*)W246->Bytes;
    assert(W246Pkt->X == 85 && W246Pkt->Y == 95);
    assert(GM->Info.Position.X == 85 && GM->Info.Position.Y == 95);
    assert(clients[0].HasGMReturn && clients[0].GMReturnWorldID == 2 &&
           clients[0].GMReturnX == 120 && clients[0].GMReturnY == 135);

    /* 6. Runner enters dungeon instance -> GM !tp Runner enters dungeon as GMDungeonVisitor -> Runner exits -> GM ejected to entrance NPC warp (2, 80, 90) */
    RTWorldRef Dungeon = RTRuntimeOpenDungeon(Runtime, Runner, DungeonTemplate, 4104);
    assert(Dungeon != NULL);
    assert(RTRuntimeWarpCharacterDirect(Runtime, Runner->ID, Dungeon, 30, 35, true));
    assert(Runner->Info.Position.WorldID == 43);

    /* Move GM back to Map1 first to simulate cross-map !tp into Runner's dungeon */
    assert(RTRuntimeWarpCharacterDirect(Runtime, GM->ID, Map1, 60, 65, true));

    ResetCaptures();
    SendNearbyChat(Server, 0, GM, "!tp Runner", true);
    CapturedPacket* GatePkt = FindPacket(0, S2C_ENTER_DUNGEON_GATE);
    assert(GatePkt != NULL && clients[0].PendingGMTeleport.Active && clients[0].PendingGMTeleport.IsDungeonVisitor);
    S2C_DATA_ENTER_DUNGEON_GATE* GateData = (Void*)GatePkt->Bytes;
    assert(GateData->Unknown4 == -1);
    assert(clients[0].HasGMReturn && clients[0].GMReturnWorldID == 1 && clients[0].GMReturnX == 60 && clients[0].GMReturnY == 65);

    /* Client responds with C2S 244 */
    ResetCaptures();
    C2S_DATA_WARP EnterWarp = { 0 };
    EnterWarp.Signature.Magic = 0xb7e2;
    EnterWarp.Signature.Length = sizeof(EnterWarp);
    EnterWarp.Command = C2S_WARP;
    EnterWarp.NpcID = RUNTIME_NPC_ID_GM_EP42;
    PROC_WARP(Server, &clientSocket, &clients[0], clients[0].Connection, Runtime, GM, &EnterWarp);
    CapturedPacket* EnterRsp = FindPacket(0, S2C_WARP);
    assert(EnterRsp && EnterRsp->Length == 68 && EnterRsp->Bytes[0x32] == 0);
    memcpy(&RspWorldID, EnterRsp->Bytes + 0x34, 4);
    memcpy(&RspDungeonID, EnterRsp->Bytes + 0x38, 4);
    assert(RspWorldID == 43 && RspDungeonID == 4104);
    assert(GM->GMDungeonVisitor);
    assert(RTRuntimeGetWorldByCharacter(Runtime, GM) == Dungeon);

    /* Runner exits dungeon -> 0 non-visitors remain -> GM is automatically ejected to entrance NPC warp (world=2, 80, 90) */
    ResetCaptures();
    assert(RTRuntimeWarpCharacterDirect(Runtime, Runner->ID, Map2, 80, 90, true));
    CapturedPacket* EjectGate = FindPacket(0, S2C_ENTER_DUNGEON_GATE);
    assert(EjectGate != NULL && clients[0].PendingGMTeleport.Active);
    S2C_DATA_ENTER_DUNGEON_GATE* EjectGateData = (Void*)EjectGate->Bytes;
    assert(EjectGateData->Unknown4 == -1);
    assert(!clients[0].PendingGMTeleport.IsDungeonVisitor);
    assert(clients[0].PendingGMTeleport.TargetWorldID == 2 &&
           clients[0].PendingGMTeleport.TargetX == 80 &&
           clients[0].PendingGMTeleport.TargetY == 90);

    ResetCaptures();
    PROC_WARP(Server, &clientSocket, &clients[0], clients[0].Connection, Runtime, GM, &EnterWarp);
    CapturedPacket* EjectRsp = FindPacket(0, S2C_WARP);
    assert(EjectRsp && EjectRsp->Length == 68 && EjectRsp->Bytes[0x32] == 0);
    memcpy(&RspWorldID, EjectRsp->Bytes + 0x34, 4);
    memcpy(&RspDungeonID, EjectRsp->Bytes + 0x38, 4);
    assert(RspWorldID == 2 && RspDungeonID == 0);
    assert(!GM->GMDungeonVisitor);
    assert(GM->Info.Position.WorldID == 2 && GM->Info.Position.X == 80 && GM->Info.Position.Y == 90);

    /* 7. !tp with no args returns GM to saved Map1 (60, 65) via direct open-world S2C_WARP */
    ResetCaptures();
    SendNearbyChat(Server, 0, GM, "!tp", true);
    CapturedPacket* ReturnWarp = FindPacket(0, S2C_WARP);
    assert(ReturnWarp != NULL && !clients[0].HasGMReturn);
    assert(ReturnWarp->Length == 68 && ReturnWarp->Bytes[0x32] == 0);
    assert(GM->Info.Position.WorldID == 1 && GM->Info.Position.X == 60 && GM->Info.Position.Y == 65);

    /* 8. Cross-channel lookup request and Ack handling */
    ResetCaptures();
    SendNearbyChat(Server, 0, GM, "!tp RemoteHero", true);
    assert(masterSendCount == 1 && masterCommands[0] == IPC_WORLD_GM_FIND_PLAYER_REQ);

    /* 9. Critical error notice: !tp with no return point sends S2C 241 Type 7 (System tab) */
    clients[0].HasGMReturn = false;
    ResetCaptures();
    SendNearbyChat(Server, 0, GM, "!tp", true);
    assert(FindPacket(0, S2C_SYSTEM_NOTIFICATION) != NULL);

    IPC_DATA_WORLD_GM_FIND_PLAYER_ACK Ack = { 0 };
    Ack.Command = IPC_WORLD_GM_FIND_PLAYER_ACK;
    Ack.Found = true;
    Ack.GMCharacterDatabaseID = 101;
    Ack.ChannelWorldID = 3;
    strcpy(Ack.HostIP, "10.20.30.40");
    Ack.Port = 39003;
    Ack.MapWorldID = 5;
    Ack.X = 111;
    Ack.Y = 222;
    Ack.TargetCharacterDatabaseID = 999;
    strcpy(Ack.ExactName, "RemoteHero");
    OnWorldGMFindPlayerAck(Server, NULL, NULL, NULL, NULL, NULL, Runtime, NULL, &Ack);
    assert(forcedSwitchCount == 1 && forcedSwitchWorldID == 3 && forcedSwitchPort == 39003);
    assert(strcmp(forcedSwitchHost, "10.20.30.40") == 0);
    assert(clients[0].HasPendingTransferGMTP && clients[0].TransferGMTargetCharacterDatabaseID == 999);

    /* 10. !wall command tests */
    /* Non-GM character typing !wall has no effect */
    ResetCaptures();
    SendNearbyChat(Server, 1, Normal, "!wall", true);
    assert(!RTCharacterIsGMWall(Normal));
    assert(Normal->Movement.CollisionMask == RUNTIME_WORLD_TILE_WALL);

    /* GM character typing !wall toggles ON */
    ResetCaptures();
    SendNearbyChat(Server, 0, GM, "!wall", true);
    assert(RTCharacterIsGMWall(GM));
    assert(GM->Movement.CollisionMask == 0);
    assert(clients[0].ActiveGMFlags & RUNTIME_CHARACTER_GM_FLAG_WALL);
    assert(FindPacket(0, S2C_SYSTEM_NOTIFICATION) != NULL);

    /* GM character typing !wall toggles OFF */
    ResetCaptures();
    SendNearbyChat(Server, 0, GM, "!wall", true);
    assert(!RTCharacterIsGMWall(GM));
    assert(GM->Movement.CollisionMask == RUNTIME_WORLD_TILE_WALL);
    assert(!(clients[0].ActiveGMFlags & RUNTIME_CHARACTER_GM_FLAG_WALL));
    assert(FindPacket(0, S2C_SYSTEM_NOTIFICATION) != NULL);

    /* GM character typing !wall on */
    ResetCaptures();
    SendNearbyChat(Server, 0, GM, "!wall on", true);
    assert(RTCharacterIsGMWall(GM));
    assert(GM->Movement.CollisionMask == 0);

    /* GM character typing !wall off */
    ResetCaptures();
    SendNearbyChat(Server, 0, GM, "!wall off", true);
    assert(!RTCharacterIsGMWall(GM));
    assert(GM->Movement.CollisionMask == RUNTIME_WORLD_TILE_WALL);

    /* 11. !speed command tests */
    /* Non-GM typing !speed has no effect */
    ResetCaptures();
    SendNearbyChat(Server, 1, Normal, "!speed 2.0", true);
    assert(clients[1].GMSpeedMultiplier == 0.0f);
    assert(Normal->Movement.Speed == 4.5f);

    /* GM character typing !speed 2.5 activates multiplier */
    ResetCaptures();
    SendNearbyChat(Server, 0, GM, "!speed 2.5", true);
    assert(clients[0].GMSpeedMultiplier == 2.5f);
    assert(GM->Movement.Speed == 4.5f * 2.5f);
    assert(FindPacket(0, S2C_SYSTEM_NOTIFICATION) != NULL);

    /* Speed and Wall persist across warps */
    SendNearbyChat(Server, 0, GM, "!wall on", true);
    assert(RTCharacterIsGMWall(GM));
    assert(RTRuntimeWarpCharacterDirect(Runtime, GM->ID, Map1, 55, 55, true));
    assert(GM->Movement.Speed == 4.5f * 2.5f);
    assert(GM->Movement.CollisionMask == 0);

    /* GM character typing !speed off restores normal speed */
    ResetCaptures();
    SendNearbyChat(Server, 0, GM, "!speed off", true);
    assert(clients[0].GMSpeedMultiplier == 0.0f);
    assert(GM->Movement.Speed == 4.5f);
    assert(FindPacket(0, S2C_SYSTEM_NOTIFICATION) != NULL);

    assert(disconnects == 0);
    free(Map1->Tiles); free(Map1->TownTiles); Map1->Tiles = Map1->TownTiles = NULL;
    free(Map2->Tiles); free(Map2->TownTiles); Map2->Tiles = Map2->TownTiles = NULL;
    free(DungeonTemplate->Tiles); free(DungeonTemplate->TownTiles); DungeonTemplate->Tiles = DungeonTemplate->TownTiles = NULL;
    RTRuntimeDestroy(Runtime);
    free(Config);
    free(Server);
    return 0;
}
