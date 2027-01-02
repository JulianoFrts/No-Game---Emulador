#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "CharacterNation.h"
#include "GMCommands.h"
#include "GPSWarpRequest.h"
#include "MercenaryService.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static Bool GMStringEqualsIgnoreCase(const Char* Left, const Char* Right) {
    if (!Left || !Right) return false;
    while (*Left && *Right) {
        if (tolower((UInt8)*Left) != tolower((UInt8)*Right)) return false;
        Left += 1;
        Right += 1;
    }
    return *Left == '\0' && *Right == '\0';
}

static Bool GMCommandMatchesWord(const Char* Text, UInt16 TextLength, const Char* Word, const Char** OutArgs, UInt16* OutArgsLength) {
    size_t WordLength = strlen(Word);
    if (TextLength < WordLength) return false;
    for (size_t Index = 0; Index < WordLength; Index += 1) {
        if (tolower((UInt8)Text[Index]) != tolower((UInt8)Word[Index])) return false;
    }
    if (TextLength > WordLength && !isspace((UInt8)Text[WordLength])) return false;

    const Char* Cursor = Text + WordLength;
    UInt16 Remaining = (UInt16)(TextLength - WordLength);
    while (Remaining > 0 && isspace((UInt8)*Cursor)) {
        Cursor += 1;
        Remaining -= 1;
    }
    while (Remaining > 0 && isspace((UInt8)Cursor[Remaining - 1])) {
        Remaining -= 1;
    }
    if (OutArgs) *OutArgs = Cursor;
    if (OutArgsLength) *OutArgsLength = Remaining;
    return true;
}

Void GMSendNotice(
    ServerContextRef Server,
    ClientContextRef Client,
    const Char* Text
) {
    if (!Server || !Server->ClientSocket || !Client || !Client->Connection ||
        (Client->Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) || !Text) return;

    size_t TextLen = strnlen(Text, 240);
    if (TextLen == 0) return;

    Char Formatted[260] = { 0 };
    int Written = snprintf(Formatted, sizeof(Formatted), "0`0`[Sistema] %.*s", (int)TextLen, Text);
    if (Written <= 0) return;
    if (Written >= (int)sizeof(Formatted)) Written = (int)sizeof(Formatted) - 1;

    /* O leitor EP42 de S2C 241 tipo 7 exibe na aba Sistema o texto após o segundo acento grave. */
    S2C_DATA_SYSTEM_NOTIFICATION* Notice = PacketInit(S2C_DATA_SYSTEM_NOTIFICATION);
    Notice->Command = S2C_SYSTEM_NOTIFICATION;
    Notice->Type = 7;
    Notice->TextLength = (UInt16)Written;
    PacketAppendMemoryCopy(Formatted, (size_t)Written);
    SocketSend(Server->ClientSocket, Client->Connection, Notice);
}

Void GMSendErrorNotice(
    ServerContextRef Server,
    ClientContextRef Client,
    const Char* Text
) {
    GMSendNotice(Server, Client, Text);
}

static Bool GMClientIsOnline(ClientContextRef Client) {
    if (!Client || !Client->Connection || !Client->CharacterEntity.Serial) return false;
    if (Client->ReturnToSelectionPending || Client->ChannelTransferNotified) return false;
    if (Client->Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) return false;
    return true;
}

ClientContextRef GMFindLocalClientByName(
    ServerContextRef Server,
    const Char* Name
) {
    if (!Server || !Server->ClientSocket || !Name || !Name[0]) return NULL;

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index += 1) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
            &Server->ClientSocket->Connections,
            Index
        );
        ClientContextRef Candidate = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!GMClientIsOnline(Candidate)) continue;
        if (GMStringEqualsIgnoreCase(Candidate->CharacterName, Name)) return Candidate;
    }
    return NULL;
}

ClientContextRef GMFindLocalClientByDatabaseID(
    ServerContextRef Server,
    Int32 CharacterDatabaseID
) {
    if (!Server || !Server->ClientSocket || CharacterDatabaseID <= 0) return NULL;

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index += 1) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
            &Server->ClientSocket->Connections,
            Index
        );
        ClientContextRef Candidate = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!GMClientIsOnline(Candidate)) continue;
        if (Candidate->CharacterDatabaseID == CharacterDatabaseID) return Candidate;
    }
    return NULL;
}

Void GMTriggerPendingDungeonTeleport(
    ServerContextRef Server,
    ClientContextRef Client,
    RTCharacterRef Character
) {
    if (!Server || !Server->ClientSocket || !Client || !Client->Connection || !Character) return;
    if (!Client->PendingGMTeleport.Active) return;

    Client->PendingGMTeleport.DeferredTrigger = false;

    S2C_DATA_ENTER_DUNGEON_GATE* Gate = PacketInit(S2C_DATA_ENTER_DUNGEON_GATE);
    Gate->Command = S2C_ENTER_DUNGEON_GATE;
    Gate->Result = 1;
    Gate->DungeonID = (UInt32)MAX(0, Client->PendingGMTeleport.TargetDungeonID);
    Gate->Unknown1 = 1;
    Gate->Unknown4 = -1; /* != -1 faz o cliente (0x1408ff4ed) validar item de entrada e nunca enviar C2S 244 */
    Gate->NpcID = RUNTIME_NPC_ID_GM_EP42;
    Gate->WorldID = (UInt32)MAX(0, Client->PendingGMTeleport.TargetWorldID);
    SocketSend(Server->ClientSocket, Client->Connection, Gate);
}

static Bool GMDispatchTeleportToWorldTarget(
    ServerContextRef Server,
    ClientContextRef GMClient,
    RTCharacterRef GMCharacter,
    RTWorldRef Origin,
    RTWorldRef DestWorld,
    Int32 TargetX,
    Int32 TargetY,
    Bool IsDungeonVisitor
) {
    if (!Server || !GMClient || !GMCharacter || !DestWorld) return false;

    /* Mesmo WorldIndex (ex.: outra instancia do mesmo mapa): o S2C 2029 nao recarrega o mapa, entao teleporta direto. */
    if (DestWorld == Origin || (Origin && DestWorld->WorldIndex == Origin->WorldIndex)) {
        if (!RTRuntimeWarpCharacterDirect(Server->Runtime, GMClient->CharacterEntity, DestWorld, TargetX, TargetY, true)) {
            return false;
        }
        if (DestWorld != Origin) {
            Bool DestIsDungeonInstance = DestWorld->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON ||
                                         DestWorld->Type == RUNTIME_WORLD_TYPE_DUNGEON;
            GMCharacter->GMDungeonVisitor = DestIsDungeonInstance && IsDungeonVisitor;
        }
        if (GMClient->ClientVersion == 681) {
            S2C_DATA_GM_WARP_XY* Warp = PacketInit(S2C_DATA_GM_WARP_XY);
            Warp->Command = S2C_GM_WARP_XY;
            Warp->X = (UInt32)GMCharacter->Info.Position.X;
            Warp->Y = (UInt32)GMCharacter->Info.Position.Y;
            SocketSend(Server->ClientSocket, GMClient->Connection, Warp);
        } else {
            S2C_DATA_WARP* Response = PacketInit(S2C_DATA_WARP);
            Response->Command = S2C_WARP;
            Response->AccumulatedExp = GMCharacter->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
            Response->AccumulatedOxp = GMCharacter->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp;
            Response->AccumulatedMxp = GMCharacter->MythInfo.Exp;
            Response->Currency = GMCharacter->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
            Response->Position.X = GMCharacter->Info.Position.X;
            Response->Position.Y = GMCharacter->Info.Position.Y;
            Response->WorldID = GMCharacter->Info.Position.WorldID;
            Response->Entity = GMClient->CharacterEntity;
            Response->Result = 1;
            SocketSend(Server->ClientSocket, GMClient->Connection, Response);
        }
        if (DestWorld == Origin && RTCharacterIsAlive(Server->Runtime, GMCharacter) &&
            GMCharacter->MercenaryActive.Count) {
            MercenaryRelocateAll(Server, GMCharacter, DestWorld);
        }
        GMClient->ViewRefreshTimestamp = GetMonotonicMilliseconds() + SERVER_CHARACTER_VIEW_REFRESH_DELAY;
        return true;
    }

    Bool DestIsDungeon = DestWorld->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON ||
                         DestWorld->Type == RUNTIME_WORLD_TYPE_DUNGEON;

    /* Teleporte entre mapas normais de mundo aberto: transicao direta via S2C 124 (sem gate de dungeon). */
    if (!DestIsDungeon) {
        if (!RTRuntimeWarpCharacterDirect(Server->Runtime, GMClient->CharacterEntity, DestWorld, TargetX, TargetY, true)) {
            return false;
        }
        S2C_DATA_WARP* Response = PacketInit(S2C_DATA_WARP);
        Response->Command = S2C_WARP;
        Response->AccumulatedExp = GMCharacter->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
        Response->AccumulatedOxp = GMCharacter->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp;
        Response->AccumulatedMxp = GMCharacter->MythInfo.Exp;
        Response->Currency = GMCharacter->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
        Response->Position.X = GMCharacter->Info.Position.X;
        Response->Position.Y = GMCharacter->Info.Position.Y;
        Response->WorldID = GMCharacter->Info.Position.WorldID;
        Response->Entity = GMClient->CharacterEntity;
        Response->Result = 1;
        WarpFormatEp42Response(GMCharacter, DestWorld, Response, true);
        SocketSend(Server->ClientSocket, GMClient->Connection, Response);
        GMClient->ViewRefreshTimestamp = GetMonotonicMilliseconds() + SERVER_CHARACTER_VIEW_REFRESH_DELAY;
        return true;
    }

    memset(&GMClient->PendingGMTeleport, 0, sizeof(GMClient->PendingGMTeleport));
    GMClient->PendingGMTeleport.Active = true;
    GMClient->PendingGMTeleport.DeferredTrigger = false;
    GMClient->PendingGMTeleport.IsDungeonVisitor = DestIsDungeon && IsDungeonVisitor;
    GMClient->PendingGMTeleport.TargetWorldID = DestWorld->WorldIndex;
    GMClient->PendingGMTeleport.TargetDungeonID = DestIsDungeon ? DestWorld->DungeonID : 0;
    GMClient->PendingGMTeleport.TargetOwnerSerial = DestIsDungeon ? DestWorld->Owner.Serial : 0;
    GMClient->PendingGMTeleport.TargetX = TargetX;
    GMClient->PendingGMTeleport.TargetY = TargetY;
    GMClient->PendingGMTeleport.Deadline = GetMonotonicMilliseconds() + 10000;

    GMTriggerPendingDungeonTeleport(Server, GMClient, GMCharacter);
    return true;
}

Void GMSetInvisible(
    ServerContextRef Server,
    ClientContextRef Client,
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Bool Enable
) {
    if (Enable) {
        Character->GMFlags |= RUNTIME_CHARACTER_GM_FLAG_INVISIBLE;
        RTCharacterDropMobAggro(Runtime, Character);
    } else {
        Character->GMFlags &= (UInt8)~RUNTIME_CHARACTER_GM_FLAG_INVISIBLE;
    }
    Client->ActiveGMFlags = Character->GMFlags;

    ServerBroadcastGMVisibilityChange(Server, Client, Character, Enable);
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "GM command invisible: account=%d character=%d (%s) active=%d flags=0x%02x",
        Client->Account.AccountID, Client->CharacterDatabaseID, Client->CharacterName,
        (Int32)Enable, (UInt32)Character->GMFlags);
    if (Server->OnGMPanelState) Server->OnGMPanelState(Server, Client, Character);
}

static Bool GMHandleGodCommand(
    ServerContextRef Server,
    ClientContextRef Client,
    RTRuntimeRef Runtime,
    RTCharacterRef Character
) {
    if (RTCharacterIsGMGod(Character)) {
        Character->GMFlags &= (UInt8)~RUNTIME_CHARACTER_GM_FLAG_GOD;
    } else {
        Character->GMFlags |= RUNTIME_CHARACTER_GM_FLAG_GOD;
        Int32 RemovedSkillIDs[RUNTIME_BUFF_MAX_COUNT] = { 0 };
        Int32 RemovedCount = RTCharacterPurgeDebuffs(Runtime, Character, RemovedSkillIDs, RUNTIME_BUFF_MAX_COUNT);
        RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
        for (Int32 Index = 0; Index < RemovedCount; Index += 1) {
            S2C_DATA_REMOVE_BUFF* Removed = PacketInit(S2C_DATA_REMOVE_BUFF);
            Removed->Command = S2C_REMOVE_BUFF;
            Removed->Result = 1;
            Removed->CharacterIndex = (UInt32)Character->CharacterIndex;
            Removed->SkillIndex = (UInt32)RemovedSkillIDs[Index];
            if (World) {
                BroadcastVisibleToWorld(Server, World, kEntityNull, Character,
                    Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Removed);
            } else if (Client->Connection) {
                SocketSend(Server->ClientSocket, Client->Connection, Removed);
            }
        }
    }
    Client->ActiveGMFlags = Character->GMFlags;
    RTCharacterInitializeAttributes(Runtime, Character);

    Bool NowGod = RTCharacterIsGMGod(Character);
    GMSendNotice(Server, Client, NowGod ? "Modo God: ATIVADO" : "Modo God: DESATIVADO");
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "GM command !god: account=%d character=%d (%s) active=%d flags=0x%02x",
        Client->Account.AccountID, Client->CharacterDatabaseID, Client->CharacterName,
        (Int32)NowGod, (UInt32)Character->GMFlags);
    return true;
}

static Bool GMHandleWallCommand(
    ServerContextRef Server,
    ClientContextRef Client,
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    const Char* Args,
    UInt16 ArgsLength
) {
    Bool Enable = false;
    if (ArgsLength == 0) {
        Enable = !RTCharacterIsGMWall(Character);
    } else {
        Char ArgBuf[32] = { 0 };
        UInt16 CopyLen = ArgsLength < (UInt16)(sizeof(ArgBuf) - 1) ? ArgsLength : (UInt16)(sizeof(ArgBuf) - 1);
        memcpy(ArgBuf, Args, CopyLen);
        ArgBuf[CopyLen] = '\0';

        Char* Ptr = ArgBuf;
        while (*Ptr == ' ') Ptr++;

        if (strcasecmp(Ptr, "on") == 0 || strcmp(Ptr, "1") == 0) {
            Enable = true;
        } else if (strcasecmp(Ptr, "off") == 0 || strcmp(Ptr, "0") == 0) {
            Enable = false;
        } else {
            GMSendErrorNotice(Server, Client, "Uso: !wall, !wall on ou !wall off");
            return true;
        }
    }

    /* Desligar dentro de uma parede prende o personagem */
    if (!Enable && RTCharacterIsGMWall(Character)) {
        RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
        RTMovementUpdateDeadReckoning(Runtime, &Character->Movement);
        if (World && RTWorldIsTileColliding(Runtime, World, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y,
                RUNTIME_WORLD_TILE_WALL)) {
            GMSendErrorNotice(Server, Client, "Voce esta dentro de uma parede. Va para um lugar aberto antes de desligar.");
            return true;
        }
    }

    if (Enable) {
        Character->GMFlags |= RUNTIME_CHARACTER_GM_FLAG_WALL;
        Character->Movement.CollisionMask = 0;
    } else {
        Character->GMFlags &= (UInt8)~RUNTIME_CHARACTER_GM_FLAG_WALL;
        Character->Movement.CollisionMask = RUNTIME_WORLD_TILE_WALL;
    }
    Client->ActiveGMFlags = Character->GMFlags;

    Bool NowWall = RTCharacterIsGMWall(Character);
    GMSendNotice(Server, Client, NowWall ? "Modo Wall: ATIVADO (atravessar paredes)" : "Modo Wall: DESATIVADO");
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "GM command !wall: account=%d character=%d (%s) active=%d flags=0x%02x mask=0x%x",
        Client->Account.AccountID, Client->CharacterDatabaseID, Client->CharacterName,
        (Int32)NowWall, (UInt32)Character->GMFlags, Character->Movement.CollisionMask);
    return true;
}

static Bool GMHandleSpeedCommand(
    ServerContextRef Server,
    ClientContextRef Client,
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    const Char* Args,
    UInt16 ArgsLength
) {
    if (ArgsLength == 0) {
        if (Client->GMSpeedMultiplier > 0.0f) {
            Char StatusMsg[96] = { 0 };
            snprintf(StatusMsg, sizeof(StatusMsg), "Modo Speed atual: %.1fx (Uso: !speed <valor> ou !speed off)", (Float64)Client->GMSpeedMultiplier);
            GMSendNotice(Server, Client, StatusMsg);
        } else {
            GMSendErrorNotice(Server, Client, "Uso: !speed <valor> ou !speed off (ex: !speed 2.0)");
        }
        return true;
    }

    Char ArgBuf[32] = { 0 };
    UInt16 CopyLen = ArgsLength < (UInt16)(sizeof(ArgBuf) - 1) ? ArgsLength : (UInt16)(sizeof(ArgBuf) - 1);
    memcpy(ArgBuf, Args, CopyLen);
    ArgBuf[CopyLen] = '\0';

    Char* Ptr = ArgBuf;
    while (*Ptr == ' ') Ptr++;

    if (strcasecmp(Ptr, "off") == 0 || strcmp(Ptr, "0") == 0) {
        Client->GMSpeedMultiplier = 0.0f;
        Character->Movement.Speed = (Float32)RUNTIME_MOVEMENT_SPEED_BASE / RUNTIME_MOVEMENT_SPEED_SCALE;
        GMSendNotice(Server, Client, "Modo Speed: DESATIVADO");
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "GM command !speed off: account=%d character=%d (%s) restored speed=%.2f",
            Client->Account.AccountID, Client->CharacterDatabaseID, Client->CharacterName,
            (Float64)Character->Movement.Speed);
        return true;
    }

    Float32 Multiplier = (Float32)atof(Ptr);
    if (!(Multiplier > 0.0f && Multiplier <= 50.0f)) { /* escrito assim para recusar "nan" tambem */
        GMSendErrorNotice(Server, Client, "Valor de speed invalido. Use entre 0.1 e 50.0 (ex: !speed 2.0)");
        return true;
    }

    Client->GMSpeedMultiplier = Multiplier;
    Character->Movement.Speed = ((Float32)RUNTIME_MOVEMENT_SPEED_BASE / RUNTIME_MOVEMENT_SPEED_SCALE) * Multiplier;

    Char Msg[96] = { 0 };
    snprintf(Msg, sizeof(Msg), "Modo Speed: ATIVADO (%.1fx)", (Float64)Multiplier);
    GMSendNotice(Server, Client, Msg);
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "GM command !speed: account=%d character=%d (%s) multiplier=%.2f speed=%.2f",
        Client->Account.AccountID, Client->CharacterDatabaseID, Client->CharacterName,
        (Float64)Multiplier, (Float64)Character->Movement.Speed);
    return true;
}

static struct _ServerWorldListItem* GMFindServerWorldListItem(ServerContextRef Server, UInt8 WorldID) {
    if (!Server) return NULL;
    for (Int32 Index = 0; Index < Server->WorldListCount; Index += 1) {
        if (Server->WorldList[Index].WorldID == WorldID) return &Server->WorldList[Index];
    }
    return NULL;
}

static Bool GMHandleTpCommand(
    ServerContextRef Server,
    SocketRef Socket,
    ClientContextRef Client,
    SocketConnectionRef Connection,
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    const Char* Args,
    UInt16 ArgsLength
) {
    RTWorldRef Origin = RTRuntimeGetWorldByCharacter(Runtime, Character);
    UInt8 CurrentChannelID = Server->Config ? (UInt8)Server->Config->WorldSvr.WorldID : 0;

    if (ArgsLength == 0) {
        if (!Client->HasGMReturn) {
            GMSendErrorNotice(Server, Client, "Nenhuma posicao anterior salva. Use: !tp <nickname>");
            return true;
        }
        UInt8 ReturnChannel = Client->GMReturnChannelID;
        UInt8 ReturnWorldID = Client->GMReturnWorldID;
        UInt16 ReturnX = Client->GMReturnX;
        UInt16 ReturnY = Client->GMReturnY;
        Client->HasGMReturn = false;

        if (ReturnChannel == 0 || ReturnChannel == CurrentChannelID) {
            RTWorldRef DestWorld = RTRuntimeGetWorldByID(Runtime, ReturnWorldID);
            if (!DestWorld || (DestWorld->Type != RUNTIME_WORLD_TYPE_GLOBAL && DestWorld->WorldIndex != 30) ||
                !GMDispatchTeleportToWorldTarget(Server, Client, Character, Origin, DestWorld, ReturnX, ReturnY, false)) {
                GMSendErrorNotice(Server, Client, "Nao foi possivel retornar para a posicao anterior.");
                return true;
            }
            GMSendNotice(Server, Client, "Retornando para a posicao anterior...");
            LogMessageFormat(LOG_LEVEL_CONNECTION,
                "GM command !tp return (same channel): account=%d character=%d world=%u pos=(%u,%u)",
                Client->Account.AccountID, Client->CharacterDatabaseID, (UInt32)ReturnWorldID,
                (UInt32)ReturnX, (UInt32)ReturnY);
            return true;
        }

        struct _ServerWorldListItem* ChannelInfo = GMFindServerWorldListItem(Server, ReturnChannel);
        if (!ChannelInfo) {
            GMSendErrorNotice(Server, Client, "Canal de origem indisponivel no momento.");
            return true;
        }

        Client->ActiveGMFlags = Character->GMFlags;
        Client->HasPendingTransferGMTP = true;
        Client->TransferGMTargetMapWorldID = ReturnWorldID;
        Client->TransferGMTargetX = ReturnX;
        Client->TransferGMTargetY = ReturnY;
        Client->TransferGMTargetCharacterDatabaseID = 0;

        GMSendNotice(Server, Client, "Retornando para o canal anterior...");
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "GM command !tp return (cross channel): account=%d character=%d target_channel=%u world=%u pos=(%u,%u)",
            Client->Account.AccountID, Client->CharacterDatabaseID, (UInt32)ReturnChannel,
            (UInt32)ReturnWorldID, (UInt32)ReturnX, (UInt32)ReturnY);
        ServerForceGMChannelSwitch(Server, Socket, Client, Connection, Runtime, Character,
            ReturnChannel, ChannelInfo->WorldHost, ChannelInfo->WorldPort);
        return true;
    }

    if (ArgsLength > MAX_CHARACTER_NAME_LENGTH) {
        GMSendErrorNotice(Server, Client, "Nickname invalido.");
        return true;
    }

    Char TargetName[MAX_CHARACTER_NAME_LENGTH + 1] = { 0 };
    memcpy(TargetName, Args, ArgsLength);
    TargetName[ArgsLength] = '\0';

    if (strpbrk(TargetName, " \t\r\n") != NULL) {
        GMSendErrorNotice(Server, Client, "Uso: !tp <nickname>");
        return true;
    }

    if (GMStringEqualsIgnoreCase(TargetName, Client->CharacterName)) {
        GMSendErrorNotice(Server, Client, "Voce ja esta em si mesmo.");
        return true;
    }

    if (Origin && (Origin->Type == RUNTIME_WORLD_TYPE_GLOBAL || Origin->WorldIndex == 30)) {
        Client->HasGMReturn = true;
        Client->GMReturnChannelID = CurrentChannelID;
        Client->GMReturnWorldID = (UInt8)Origin->WorldIndex;
        Client->GMReturnX = (UInt16)Character->Movement.PositionCurrent.X;
        Client->GMReturnY = (UInt16)Character->Movement.PositionCurrent.Y;
    }

    ClientContextRef TargetClient = GMFindLocalClientByName(Server, TargetName);
    if (TargetClient) {
        RTCharacterRef TargetChar = RTRuntimeGetCharacter(Runtime, TargetClient->CharacterEntity);
        RTWorldRef TargetWorld = TargetChar ? RTRuntimeGetWorldByCharacter(Runtime, TargetChar) : NULL;
        if (!TargetChar || !TargetWorld) {
            GMSendErrorNotice(Server, Client, "Jogador alvo indisponivel.");
            return true;
        }
        RTMovementUpdateDeadReckoning(Runtime, &TargetChar->Movement);
        Bool TargetInDungeon = TargetWorld->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON ||
                               TargetWorld->Type == RUNTIME_WORLD_TYPE_DUNGEON;
        Bool IsVisitor = TargetInDungeon && (TargetWorld->Owner.Serial != Character->ID.Serial);
        Int32 DestX = TargetChar->Movement.PositionCurrent.X;
        Int32 DestY = TargetChar->Movement.PositionCurrent.Y;

        if (!GMDispatchTeleportToWorldTarget(Server, Client, Character, Origin, TargetWorld, DestX, DestY, IsVisitor)) {
            GMSendErrorNotice(Server, Client, "Falha ao iniciar teleporte.");
            return true;
        }

        Char Msg[160] = { 0 };
        snprintf(Msg, sizeof(Msg), "Teleportando para %s...", TargetClient->CharacterName);
        GMSendNotice(Server, Client, Msg);
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "GM command !tp (same channel): account=%d character=%d target=%s target_id=%d world=%d dungeon=%d pos=(%d,%d)",
            Client->Account.AccountID, Client->CharacterDatabaseID, TargetClient->CharacterName,
            TargetClient->CharacterDatabaseID, TargetWorld->WorldIndex, TargetWorld->DungeonID, DestX, DestY);
        return true;
    }

    if (!Server->MasterSocket) {
        GMSendErrorNotice(Server, Client, "Jogador nao encontrado online.");
        return true;
    }

    UInt32 RequestID = ++Server->GMFindRequestSequence;
    if (!RequestID) RequestID = ++Server->GMFindRequestSequence;

    IPC_DATA_WORLD_GM_FIND_PLAYER_REQ* Request = PacketInit(IPC_DATA_WORLD_GM_FIND_PLAYER_REQ);
    Request->Command = IPC_WORLD_GM_FIND_PLAYER_REQ;
    Request->RequestID = RequestID;
    Request->SourceChannelWorldID = CurrentChannelID;
    Request->GMCharacterDatabaseID = Client->CharacterDatabaseID;
    strncpy(Request->TargetName, TargetName, MAX_CHARACTER_NAME_LENGTH);
    Request->TargetName[MAX_CHARACTER_NAME_LENGTH] = '\0';
    SocketSendAll(Server->MasterSocket, Request);

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "GM command !tp cross-channel lookup: account=%d character=%d target=%s request_id=%u",
        Client->Account.AccountID, Client->CharacterDatabaseID, TargetName, RequestID);
    return true;
}

Void GMTeleportToPlayer(
    ServerContextRef Server,
    SocketRef Socket,
    ClientContextRef Client,
    SocketConnectionRef Connection,
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    const Char* Name
) {
    UInt16 Length = (UInt16)strnlen(Name, MAX_CHARACTER_NAME_LENGTH);
    if (Length) GMHandleTpCommand(Server, Socket, Client, Connection, Runtime, Character, Name, Length);
}

#define GM_COMMAND_MAX_LENGTH 200

static Bool GMIsCommand(const Char* Message, UInt16 MessageLength) {
    static const Char* const Words[] = { "!invisible", "!god", "!wall", "!speed", "!tp", "!item", "!char", "!war" };
    for (size_t Index = 0; Index < sizeof(Words) / sizeof(Words[0]); Index += 1) {
        if (GMCommandMatchesWord(Message, MessageLength, Words[Index], NULL, NULL)) return true;
    }
    return false;
}

/* Sem caractere de controle nem acento grave, que separa os campos do aviso do sistema (GMSendNotice) */
static Bool GMCommandTextIsValid(const Char* Message, UInt16 MessageLength) {
    if (MessageLength > GM_COMMAND_MAX_LENGTH) return false;
    for (UInt16 Index = 0; Index < MessageLength; Index += 1) {
        UInt8 Value = (UInt8)Message[Index];
        if (Value < 0x20 || Value == 0x7F || Value == '`') return false;
    }
    return true;
}

/* Item, Alz e Gems: confere de novo no banco, para valer na hora quando alguem deixa de ser GM */
static Bool GMConfirmInDatabase(ServerContextRef Server, ClientContextRef Client) {
#ifdef CABAL_DATABASE_POSTGRESQL
    if (ServerLoadCharacterNation(Client->Account.AccountID, Client->CharacterDatabaseID) != 3) {
        LogMessageFormat(LOG_LEVEL_WARNING, "GM command refused, database does not confirm the GM: account=%d character=%d",
            Client->Account.AccountID, Client->CharacterDatabaseID);
        GMSendErrorNotice(Server, Client, "O banco nao confirmou que este personagem e GM. Nada foi feito.");
        return false;
    }
#else
    (void)Server;
    (void)Client;
#endif
    return true;
}

Bool GMHandleChatCommand(
    ServerContextRef Server,
    SocketRef Socket,
    ClientContextRef Client,
    SocketConnectionRef Connection,
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    const Char* Message,
    UInt16 MessageLength
) {
    if (!Server || !Client || !Runtime || !Character || !Message || MessageLength == 0) return false;
    if (Message[0] != '!') return false;

    const Char* Args = NULL;
    UInt16 ArgsLength = 0;

    /* Link Estelar automatico (WorldSvr/StellarAuto.c): vale para qualquer jogador */
    if (Server->OnStellarAutoCommand && GMCommandMatchesWord(Message, MessageLength, "!estelar", &Args, &ArgsLength)) {
        Server->OnStellarAutoCommand(Server, Client, Args, ArgsLength);
        return true;
    }

    /* "!" seguido de outra coisa e fala normal. Comando de GM nunca vai para o chat, seja quem for que mandou. */
    if (!GMIsCommand(Message, MessageLength)) return false;

    /* A nacao vem do banco ao entrar no jogo (OnInitialize.c); nenhum pacote do cliente a transforma em 3 */
    if (!RTCharacterIsGM(Character)) {
        LogMessageFormat(LOG_LEVEL_WARNING, "GM command refused, not a GM: account=%d character=%d (%s) nation=%u length=%u",
            Client->Account.AccountID, Client->CharacterDatabaseID, Client->CharacterName, (UInt32)Character->Nation, (UInt32)MessageLength);
        return true;
    }
    if (!GMCommandTextIsValid(Message, MessageLength)) {
        GMSendErrorNotice(Server, Client, "Comando recusado: texto longo demais ou com caractere invalido.");
        return true;
    }

    if (GMCommandMatchesWord(Message, MessageLength, "!invisible", &Args, &ArgsLength)) {
        if (ArgsLength > 0) {
            GMSendErrorNotice(Server, Client, "Uso: !invisible");
            return true;
        }
        Bool Enable = !RTCharacterIsGMInvisible(Character);
        GMSetInvisible(Server, Client, Runtime, Character, Enable);
        GMSendNotice(Server, Client, Enable ? "Modo Invisivel: ATIVADO" : "Modo Invisivel: DESATIVADO");
        return true;
    }

    if (GMCommandMatchesWord(Message, MessageLength, "!god", &Args, &ArgsLength)) {
        if (ArgsLength > 0) {
            GMSendErrorNotice(Server, Client, "Uso: !god");
            return true;
        }
        GMHandleGodCommand(Server, Client, Runtime, Character);
        if (Server->OnGMPanelState) Server->OnGMPanelState(Server, Client, Character);
        return true;
    }

    if (GMCommandMatchesWord(Message, MessageLength, "!wall", &Args, &ArgsLength)) {
        GMHandleWallCommand(Server, Client, Runtime, Character, Args, ArgsLength);
        if (Server->OnGMPanelState) Server->OnGMPanelState(Server, Client, Character);
        return true;
    }

    if (GMCommandMatchesWord(Message, MessageLength, "!speed", &Args, &ArgsLength)) {
        GMHandleSpeedCommand(Server, Client, Runtime, Character, Args, ArgsLength);
        if (Server->OnGMPanelState) Server->OnGMPanelState(Server, Client, Character);
        return true;
    }

    if (GMCommandMatchesWord(Message, MessageLength, "!tp", &Args, &ArgsLength)) {
        return GMHandleTpCommand(Server, Socket, Client, Connection, Runtime, Character, Args, ArgsLength);
    }

    /* Criar, ver, editar e apagar itens (WorldSvr/GMItems.c) */
    if (Server->OnGMItemCommand && GMCommandMatchesWord(Message, MessageLength, "!item", &Args, &ArgsLength)) {
        if (!GMConfirmInDatabase(Server, Client)) return true;
        Server->OnGMItemCommand(Server, Client, Args, ArgsLength);
        return true;
    }

    /* Nivel, Alz, Gems e pontos (WorldSvr/GMCharacter.c) */
    if (Server->OnGMCharacterCommand && GMCommandMatchesWord(Message, MessageLength, "!char", &Args, &ArgsLength)) {
        if (!GMConfirmInDatabase(Server, Client)) return true;
        Server->OnGMCharacterCommand(Server, Client, Args, ArgsLength);
        return true;
    }

    /* Missao de Guerra (WorldSvr/NationWar.c): !war [status|start|stop] */
    if (GMCommandMatchesWord(Message, MessageLength, "!war", &Args, &ArgsLength)) {
        if (ArgsLength >= 5 && strncmp(Args, "forts", 5) == 0 && Server->OnNationWarForts) {
            Server->OnNationWarForts(Server, Client);
            return true;
        }
        Char Reply[192] = { 0 };
        if (Server->OnNationWarCommand) Server->OnNationWarCommand(Server, Args, ArgsLength, Reply, (Int32)sizeof(Reply));
        else snprintf(Reply, sizeof(Reply), "Missao de Guerra indisponivel neste servidor.");
        GMSendNotice(Server, Client, Reply);
        return true;
    }

    return false;
}

Void GMOnWorldCharacterDespawn(
    ServerContextRef Server,
    RTWorldRef World,
    RTCharacterRef DepartingCharacter
) {
    (void)DepartingCharacter;
    if (!Server || !Server->Runtime || !World || World->CharacterCount <= 0) return;
    if (World->Type != RUNTIME_WORLD_TYPE_QUEST_DUNGEON &&
        World->Type != RUNTIME_WORLD_TYPE_DUNGEON) return;

    Int32 NonVisitorCount = 0;
    for (Int32 Index = 0; Index < World->CharacterCount; Index += 1) {
        RTCharacterRef Member = RTRuntimeGetCharacter(Server->Runtime, World->Characters[Index]);
        if (Member && !Member->GMDungeonVisitor) {
            NonVisitorCount += 1;
        }
    }
    if (NonVisitorCount > 0) return;

    Timestamp Now = GetMonotonicMilliseconds();
    for (Int32 Index = 0; Index < World->CharacterCount; Index += 1) {
        RTEntity Entity = World->Characters[Index];
        RTCharacterRef Member = RTRuntimeGetCharacter(Server->Runtime, Entity);
        ClientContextRef GMClient = ServerGetClientByEntity(Server, Entity);
        if (!Member || !Member->GMDungeonVisitor || !GMClient || !GMClient->Connection ||
            GMClient->PendingGMTeleport.Active) continue;

        Int32 ExitWorldID = 0, ExitX = 0, ExitY = 0;
        if (!RTRuntimeResolveDungeonEntrancePosition(
                Server->Runtime, World->DungeonID, World, Member->Nation, &ExitWorldID, &ExitX, &ExitY)) {
            continue;
        }

        GMSendNotice(Server, GMClient, "Todos sairam da dungeon. Retornando para a entrada...");
        memset(&GMClient->PendingGMTeleport, 0, sizeof(GMClient->PendingGMTeleport));
        GMClient->PendingGMTeleport.Active = true;
        GMClient->PendingGMTeleport.DeferredTrigger = false;
        GMClient->PendingGMTeleport.IsDungeonVisitor = false;
        GMClient->PendingGMTeleport.TargetWorldID = ExitWorldID;
        GMClient->PendingGMTeleport.TargetDungeonID = 0;
        GMClient->PendingGMTeleport.TargetOwnerSerial = 0;
        GMClient->PendingGMTeleport.TargetX = ExitX;
        GMClient->PendingGMTeleport.TargetY = ExitY;
        GMClient->PendingGMTeleport.Deadline = Now + 10000;

        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "GM dungeon visitor ejected: account=%d character=%d dungeon=%d exit_world=%d pos=(%d,%d)",
            GMClient->Account.AccountID, GMClient->CharacterDatabaseID, World->DungeonID,
            ExitWorldID, ExitX, ExitY);
        GMTriggerPendingDungeonTeleport(Server, GMClient, Member);
    }
}

Void GMUpdate(ServerContextRef Server) {
    if (!Server || !Server->ClientSocket) return;
    Timestamp Now = GetMonotonicMilliseconds();

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index += 1) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
            &Server->ClientSocket->Connections,
            Index
        );
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client || !Client->PendingGMTeleport.Active) continue;
        if (Client->PendingGMTeleport.Deadline < Now) {
            memset(&Client->PendingGMTeleport, 0, sizeof(Client->PendingGMTeleport));
        }
    }
}

Void GMCommandsRegister(ServerContextRef Server) {
    if (!Server) return;
    Server->OnGMCharacterDespawn = &GMOnWorldCharacterDespawn;
    Server->OnGMTriggerPendingTeleport = &GMTriggerPendingDungeonTeleport;
    Server->OnGMHandleChatCommand = &GMHandleChatCommand;
}

IPC_PROCEDURE_BINDING(OnWorldGMFindPlayerQuery, IPC_WORLD_GM_FIND_PLAYER_QUERY, IPC_DATA_WORLD_GM_FIND_PLAYER_QUERY) {
    (void)Socket;
    (void)Master;
    (void)Connection;
    (void)ClientConnection;
    (void)Client;
    (void)Character;
    if (!Server || !Server->MasterSocket || !Packet) return;

    IPC_DATA_WORLD_GM_FIND_PLAYER_RSP* Response = PacketInit(IPC_DATA_WORLD_GM_FIND_PLAYER_RSP);
    Response->Command = IPC_WORLD_GM_FIND_PLAYER_RSP;
    Response->RequestID = Packet->RequestID;
    Response->Found = false;

    ClientContextRef TargetClient = GMFindLocalClientByName(Server, Packet->TargetName);
    if (TargetClient && Runtime) {
        RTCharacterRef TargetChar = RTRuntimeGetCharacter(Runtime, TargetClient->CharacterEntity);
        RTWorldRef TargetWorld = TargetChar ? RTRuntimeGetWorldByCharacter(Runtime, TargetChar) : NULL;
        if (TargetChar && TargetWorld) {
            RTMovementUpdateDeadReckoning(Runtime, &TargetChar->Movement);
            Response->Found = true;
            Response->ChannelWorldID = Server->Config ? (UInt8)Server->Config->WorldSvr.WorldID : 0;
            Response->MapWorldID = (UInt8)TargetWorld->WorldIndex;
            Response->DungeonID = (TargetWorld->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON ||
                                   TargetWorld->Type == RUNTIME_WORLD_TYPE_DUNGEON) ? TargetWorld->DungeonID : 0;
            Response->X = (UInt16)TargetChar->Movement.PositionCurrent.X;
            Response->Y = (UInt16)TargetChar->Movement.PositionCurrent.Y;
            Response->TargetCharacterDatabaseID = TargetClient->CharacterDatabaseID;
            strncpy(Response->ExactName, TargetClient->CharacterName, MAX_CHARACTER_NAME_LENGTH);
            Response->ExactName[MAX_CHARACTER_NAME_LENGTH] = '\0';
        }
    }

    SocketSendAll(Server->MasterSocket, Response);
}

IPC_PROCEDURE_BINDING(OnWorldGMFindPlayerAck, IPC_WORLD_GM_FIND_PLAYER_ACK, IPC_DATA_WORLD_GM_FIND_PLAYER_ACK) {
    (void)Socket;
    (void)Master;
    (void)Connection;
    (void)ClientConnection;
    (void)Client;
    (void)Character;
    if (!Server || !Packet) return;

    ClientContextRef GMClient = GMFindLocalClientByDatabaseID(Server, Packet->GMCharacterDatabaseID);
    if (!GMClient) return;

    RTCharacterRef GMChar = Runtime ? RTRuntimeGetCharacter(Runtime, GMClient->CharacterEntity) : NULL;
    if (!GMChar || !RTCharacterIsGM(GMChar)) return;

    if (!Packet->Found) {
        GMSendNotice(Server, GMClient, "Jogador nao encontrado online.");
        return;
    }

    GMClient->ActiveGMFlags = GMChar->GMFlags;
    GMClient->HasPendingTransferGMTP = true;
    GMClient->TransferGMTargetMapWorldID = Packet->MapWorldID;
    GMClient->TransferGMTargetX = Packet->X;
    GMClient->TransferGMTargetY = Packet->Y;
    GMClient->TransferGMTargetCharacterDatabaseID = Packet->TargetCharacterDatabaseID;

    Char Msg[160] = { 0 };
    snprintf(Msg, sizeof(Msg), "Trocando para o canal %u ate %s...",
        (UInt32)Packet->ChannelWorldID, Packet->ExactName[0] ? Packet->ExactName : "jogador");
    GMSendNotice(Server, GMClient, Msg);
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "GM command !tp switching channel: account=%d character=%d target=%s target_channel=%u map=%u dungeon=%d pos=(%u,%u)",
        GMClient->Account.AccountID, GMClient->CharacterDatabaseID, Packet->ExactName,
        (UInt32)Packet->ChannelWorldID, (UInt32)Packet->MapWorldID, Packet->DungeonID,
        (UInt32)Packet->X, (UInt32)Packet->Y);

    ServerForceGMChannelSwitch(Server, Server->ClientSocket, GMClient, GMClient->Connection, Runtime, GMChar,
        Packet->ChannelWorldID, Packet->HostIP, Packet->Port);
}
