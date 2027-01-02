#include "ClientProcedures.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "PartyOath.h"
#include "PartyService.h"
#include "MercenaryProtocol.h"

/* Worlds own authenticated presence only. All group decisions are serialized
   by MasterSvr; the existing client protocol is carried unchanged over IPC. */
static UInt64 NextPartySession;

static Void PublishMember(ServerContextRef Server, ClientContextRef Client, UInt8 Mode) {
    if (!Server || !Client || !Server->MasterSocket || !(Server->Flags & SERVER_FLAGS_MASTER_CONNECTED)) return;
    if (Mode == PARTY_PRESENCE_OFFLINE || Mode == PARTY_PRESENCE_TRANSFER) {
        if (!Client->PartyPresenceAnnounced) return;
    } else {
        if (!Client->CharacterEntity.Serial || !Client->CharacterIndex) return;
        if (Client->PartyCharacterIndex != Client->CharacterIndex) {
            ServerPartyMemberOffline(Server, Client);
            Client->PartyCharacterIndex = Client->CharacterIndex;
        }
        if (!Client->PartySession) Client->PartySession = GetMonotonicMilliseconds() * 65536 + (++NextPartySession & 65535);
        if (!Client->PartyPresenceAnnounced) Mode = PARTY_PRESENCE_ENTER;
    }
    IPC_DATA_WORLD_PARTY_PRESENCE* Notice = PacketInit(IPC_DATA_WORLD_PARTY_PRESENCE);
    Notice->Command = IPC_WORLD_PARTY_PRESENCE;
    Notice->CharacterIndex = Client->PartyCharacterIndex; Notice->Session = Client->PartySession; Notice->Mode = Mode;
    if (Mode != PARTY_PRESENCE_OFFLINE && Mode != PARTY_PRESENCE_TRANSFER) {
        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
        if (!Character) return;
        ServerBuildMemberStatus(Server, Client, Character, Notice->Status);
        Notice->Mercenaries = Character->MercenaryActive.Count;
        Client->PartyPresenceAnnounced = true;
    }
    SocketSendAll(Server->MasterSocket, Notice);
}

/* Registro de 163 bytes do membro (2015/2016/2028), com os mercenarios ativos e o tempo de cada um em +55/+139 */
Void ServerBuildMemberStatus(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, UInt8* Record) {
    {
        memcpy(Record, &Client->CharacterIndex, 4);
        UInt32 Level = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
        memcpy(Record + 4, &Level, 4);
        Record[16] = (UInt8)Server->Config->WorldSvr.WorldID;
        Record[17] = (UInt8)(SwapUInt32(Character->Info.Style.RawValue) & 7); Record[18] = 1;
        UInt16 Overlord = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level;
        if (Overlord > 100) Overlord = 0; memcpy(Record + 22, &Overlord, 2);
        UInt8 Wing = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level;
        if (Wing > 0 && Wing <= 100) { Record[36] = 1; Record[37] = Wing; }
        UInt32 NameLength = (UInt32)strnlen(Client->CharacterName, 16);
        Record[38] = (UInt8)(NameLength + 1); memcpy(Record + 39, Client->CharacterName, NameLength);
        UInt64 HP = (UInt64)Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
        UInt64 MaxHP = (UInt64)Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];
        UInt32 MP = (UInt32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
        UInt32 MaxMP = (UInt32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX];
        UInt32 X = (UInt32)Character->Movement.PositionCurrent.X, Y = (UInt32)Character->Movement.PositionCurrent.Y;
        /* +91 mapa e +8 calabouco (0 fora dele): o cliente so mostra o membro por perto se o mapa dele for o seu, e no minimapa do
           calabouco se o calabouco for o mesmo (0x14061FF70, 0x1408E2598). O mapa ia fixo em 1: longe em todo o resto. */
        RTWorldRef World = (Server && Server->Runtime) ? RTRuntimeGetWorldByCharacter(Server->Runtime, Character) : NULL;
        UInt32 MapIndex = (UInt32)Character->Info.Position.WorldID;
        UInt32 DungeonID = World && World->DungeonID > 0 ? (UInt32)World->DungeonID : 0;
        memcpy(Record + 8, &DungeonID, 4); memcpy(Record + 91, &MapIndex, 4); memcpy(Record + 95, &HP, 8); memcpy(Record + 103, &MaxHP, 8);
        memcpy(Record + 111, &MP, 4); memcpy(Record + 115, &MaxMP, 4);
        memcpy(Record + 119, &X, 4); memcpy(Record + 123, &Y, 4);
        Timestamp Now = GetMonotonicMilliseconds();
        if (World && World->DungeonPaused && World->DungeonPausedAt && World->DungeonPausedAt < Now) Now = World->DungeonPausedAt;
        MercenaryWritePartyStatus(Record, PARTY_MEMBER_STATUS_SIZE, &Character->MercenaryActive, Now);
    }
}

/* Sem grupo e com mercenario ativo o oficial manda o 2028 so com o proprio registro (Count 1) a cada ~2 s; e dele que o cliente
   tira o tempo de cada mercenario (EP7: "grupo so de mercenario"). Sem mercenario o envio para. */
Void ServerSendMercenaryStatus(ServerContextRef Server, ClientContextRef Client) {
    if (!Server || !Client || !Client->Connection || !Client->CharacterEntity.Serial || Client->PartyID) return;
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    if (!Character || !Character->MercenaryActive.Count) return;
    S2C_DATA_PARTY_STATUS* Status = PacketInit(S2C_DATA_PARTY_STATUS);
    Status->Command = S2C_PARTY_STATUS;
    Status->Count = 1;
    ServerBuildMemberStatus(Server, Client, Character, Status->Records);
    SocketSend(Server->ClientSocket, Client->Connection, Status);
}

Void ServerPartyMemberOffline(ServerContextRef Server, ClientContextRef Client) {
    if (!Client) return;
    PublishMember(Server, Client, (Client->ChannelTransferNotified || Client->ChannelTransferQueued) ? PARTY_PRESENCE_TRANSFER : PARTY_PRESENCE_OFFLINE);
    Client->PartyPresenceAnnounced = false; Client->PartySession = 0; Client->PartyCharacterIndex = 0;
    Client->PartyID = 0;
    Client->PartyLeaderIndex = 0;
    Client->PartyMemberCount = 0;
    Client->PartyItemRule = 0;
    Client->PartyBoundItemRule = 0;
    if (Server && Server->Runtime && Client->CharacterEntity.Serial > 0) {
        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
        if (Character) Character->PartyID = 0;
    }
}
/* Mercenario invocado ou dispensado: o MasterSvr precisa da contagem nova para as vagas do grupo */
Void ServerPartyPublishUpdate(ServerContextRef Server, ClientContextRef Client) {
    if (Client && Client->PartyPresenceAnnounced) PublishMember(Server, Client, PARTY_PRESENCE_UPDATE);
}
Void ServerSendPartyOnEntry(ServerContextRef Server, ClientContextRef Client) {
    PublishMember(Server, Client, PARTY_PRESENCE_ENTER);
}
Void ServerPartyResync(ServerContextRef Server) {
    if (!Server || !Server->ClientSocket) return;
    for (Int32 I = 0; I < Server->ClientSocket->Connections.Count; I++) {
        SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, I);
        ClientContextRef Client = Connection ? Connection->Userdata : NULL;
        if (!Client || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;
        Client->PartyPresenceAnnounced = false;
        if (Client->CharacterEntity.Serial) PublishMember(Server, Client, PARTY_PRESENCE_ENTER);
    }
}
Void ServerUpdateParties(ServerContextRef Server) {
    Timestamp Now = GetMonotonicMilliseconds();
    static Timestamp SoloMercenaryStatusAt;
    if (Server && Server->ClientSocket && Now - SoloMercenaryStatusAt >= 2000) {
        SoloMercenaryStatusAt = Now;
        for (Int32 I = 0; I < Server->ClientSocket->Connections.Count; I++) {
            SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, I);
            ClientContextRef Client = Connection ? Connection->Userdata : NULL;
            if (Client && !(Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) ServerSendMercenaryStatus(Server, Client);
        }
    }
    if (!Server || !Server->ClientSocket || Now - Server->PartyPublishTimestamp < (Timestamp)ServerOptionsGet()->PartyPublishIntervalMs) return;
    Server->PartyPublishTimestamp = Now;
    for (Int32 I = 0; I < Server->ClientSocket->Connections.Count; I++) {
        SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, I);
        ClientContextRef Client = Connection ? Connection->Userdata : NULL;
        if (!Client) continue;
        if (!Client->CharacterEntity.Serial || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) ServerPartyMemberOffline(Server, Client);
        else PublishMember(Server, Client, PARTY_PRESENCE_UPDATE);
    }
}
static Void ForwardPartyRequest(ServerContextRef Server, ClientContextRef Client, const Void* Data, UInt16 Length, UInt16 Command) {
    if (!Server || !Client || !Client->CharacterEntity.Serial || !Server->MasterSocket ||
        !(Server->Flags & SERVER_FLAGS_MASTER_CONNECTED) || Length > PARTY_REQUEST_MAX) return;
    PublishMember(Server, Client, PARTY_PRESENCE_UPDATE);
    IPC_DATA_WORLD_PARTY_REQUEST* Request = PacketInit(IPC_DATA_WORLD_PARTY_REQUEST);
    Request->Command = IPC_WORLD_PARTY_REQUEST; Request->CharacterIndex = Client->CharacterIndex;
    Request->Session = Client->PartySession; Request->PacketLength = Length;
    memcpy(Request->Data, Data, Length); memcpy(Request->Data + 8, &Command, 2);
    SocketSendAll(Server->MasterSocket, Request);
}
#define FORWARD_PARTY(NAME) CLIENT_PROCEDURE_BINDING(NAME) { \
    if (!Character || !Client || !Packet || Packet->Signature.Length != sizeof(*Packet)) return; \
    ForwardPartyRequest(Server, Client, Packet, sizeof(*Packet), C2S_##NAME); \
}
FORWARD_PARTY(PARTY_INVITE)
FORWARD_PARTY(PARTY_RESPOND)
FORWARD_PARTY(PARTY_CANCEL)
FORWARD_PARTY(PARTY_DELEGATE)
FORWARD_PARTY(PARTY_KICK)
FORWARD_PARTY(PARTY_LEAVE)
FORWARD_PARTY(PARTY_INVITE_RULE)
FORWARD_PARTY(PARTY_LOOT_RULE)
#undef FORWARD_PARTY

static Void ClearClientParty(ServerContextRef Server, ClientContextRef Client) {
    Client->PartyID = 0;
    Client->PartyLeaderIndex = 0;
    Client->PartyMemberCount = 0;
    Client->PartyItemRule = 0;
    Client->PartyBoundItemRule = 0;
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    if (Character) Character->PartyID = 0;
}

/* Outro membro saiu ou foi expulso. O MasterSvr desfaz o grupo quando sobra um e nao manda outro aviso: sem isto ele continuava "em
   grupo" aqui (nao podia pausar o calabouco, e o EXP e os itens seguiam as regras de grupo). */
static Void RemoveOtherPartyMember(ServerContextRef Server, ClientContextRef Client) {
    if (Client->PartyMemberCount > 0) Client->PartyMemberCount--;
    if (Client->PartyMemberCount <= 1) ClearClientParty(Server, Client);
}

IPC_PROCEDURE_BINDING(OnPartyDelivery, IPC_WORLD_PARTY_DELIVERY, IPC_DATA_WORLD_PARTY_DELIVERY) {
    if (!Packet || Packet->Signature.Length != sizeof(*Packet) || Packet->PacketLength < 6 || Packet->PacketLength > PARTY_DELIVERY_MAX) return;
    UInt16 Declared, Command;
    memcpy(&Declared, Packet->Data + 2, 2); memcpy(&Command, Packet->Data + 4, 2);
    if (Declared != Packet->PacketLength || ((Command < 2011 || Command > 2034) &&
        !(Command == S2C_PARTY_LOOT_ITEM_NOTIFY && Packet->PacketLength == sizeof(S2C_DATA_PARTY_LOOT_ITEM_NOTIFY)))) return;
    for (Int32 I = 0; I < Server->ClientSocket->Connections.Count; I++) {
        SocketConnectionRef Target = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, I);
        ClientContextRef Receiver = Target ? Target->Userdata : NULL;
        if (!Receiver || (Target->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) || !Receiver->CharacterEntity.Serial ||
            Receiver->CharacterIndex != Packet->CharacterIndex || Receiver->PartySession != Packet->Session) continue;

        if (Command == S2C_PARTY_LOOT_ITEM_NOTIFY) {
            UInt32 TargetIndex; memcpy(&TargetIndex, Packet->Data + 6, 4);
            if (!Receiver->PartyID || TargetIndex == Receiver->CharacterIndex) return;
        }

        if (Command == S2C_PARTY_MEMBERS && Packet->PacketLength >= 22) {
            memcpy(&Receiver->PartyID, Packet->Data + 6, 4);
            memcpy(&Receiver->PartyLeaderIndex, Packet->Data + 10, 4);
            Receiver->PartyItemRule = Packet->Data[19];
            Receiver->PartyBoundItemRule = Packet->Data[20];
            Receiver->PartyMemberCount = Packet->Data[21];
            RTCharacterRef ReceiverChar = RTRuntimeGetCharacter(Server->Runtime, Receiver->CharacterEntity);
            if (ReceiverChar) ReceiverChar->PartyID = Receiver->PartyID;
        } else if (Command == S2C_PARTY_STATUS && Packet->PacketLength >= 10) {
            UInt32 Count = 0;
            memcpy(&Count, Packet->Data + 6, 4);
            if (Count <= 7) Receiver->PartyMemberCount = (UInt8)Count;
        } else if (Command == S2C_PARTY_LOOT_RULE_NOTIFY && Packet->PacketLength >= 14) {
            UInt32 ItemRule = 0, BoundItemRule = 0;
            memcpy(&ItemRule, Packet->Data + 6, 4);
            memcpy(&BoundItemRule, Packet->Data + 10, 4);
            Receiver->PartyItemRule = (UInt8)ItemRule;
            Receiver->PartyBoundItemRule = (UInt8)BoundItemRule;
        } else if (Command == S2C_PARTY_LEADER_NOTIFY && Packet->PacketLength >= 10) {
            memcpy(&Receiver->PartyLeaderIndex, Packet->Data + 6, 4);
        } else if (Command == S2C_PARTY_LEAVE && Packet->PacketLength >= 10) {
            UInt32 Result = 0;
            memcpy(&Result, Packet->Data + 6, 4);
            if (Result == 1) ClearClientParty(Server, Receiver);
        } else if (Command == S2C_PARTY_MEMBER_JOINED) {
            if (Receiver->PartyMemberCount < 7) Receiver->PartyMemberCount++;
        } else if ((Command == S2C_PARTY_MEMBER_KICKED || Command == S2C_PARTY_MEMBER_LEFT) && Packet->PacketLength >= 10) {
            UInt32 MemberIndex = 0;
            memcpy(&MemberIndex, Packet->Data + 6, 4);
            if (MemberIndex == Receiver->CharacterIndex) ClearClientParty(Server, Receiver);
            else {
                PartyOathMemberLeft(Server, Receiver, MemberIndex);
                RemoveOtherPartyMember(Server, Receiver);
            }
        }

        SocketSend(Server->ClientSocket, Target, Packet->Data); return;
    }
}
