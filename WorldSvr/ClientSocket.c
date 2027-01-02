#include "ClientCommands.h"
#include "ClientSocket.h"
#include "ClientProcedures.h"
#include "IPCProtocol.h"
#include "Server.h"
#include "Notification.h"
#include "Collection.h"
#include "CharacterPresence.h"
#include <CoreLib/ServerOptions.h>
#include <stdio.h>
#include <unistd.h>

/* Pacotes que carregam senha/credenciais: o historico de desconexao guarda so o cabecalho, nunca o corpo. */
static Bool ClientCommandIsSensitive(UInt32 Command) {
    switch (Command) {
        case C2S_VERIFY_CREDENTIALS:
        case C2S_CREATE_SUBPASSWORD:
        case C2S_VERIFY_SUBPASSWORD:
        case C2S_VERIFY_DELETE_SUBPASSWORD:
        case C2S_VERIFY_CREDENTIALS_SUBPASSWORD:
            return true;
        default:
            return false;
    }
}

static CString ClientCommandNameC2S(UInt32 Command) {
    switch (Command) {
#define C2S_COMMAND(__NAME__, __VALUE__) case C2S_ ## __NAME__: return #__NAME__;
#define S2C_COMMAND(__NAME__, __VALUE__)
#include "ClientCommands.h"
        default: return "UNKNOWN";
    }
}

static CString ClientCommandNameS2C(UInt32 Command) {
    switch (Command) {
#define S2C_COMMAND(__NAME__, __VALUE__) case S2C_ ## __NAME__: return #__NAME__;
#define C2S_COMMAND(__NAME__, __VALUE__)
#include "ClientCommands.h"
        default: return "UNKNOWN";
    }
}

/* Guarda o pacote (opcode, tamanho, amostra) no ring buffer da conexao e atualiza os contadores da sessao. */
static Void ClientRecordPacket(
    ClientContextRef Client,
    UInt8 Direction,
    UInt32 Command,
    UInt32 Length,
    const UInt8* Data,
    Bool Sensitive
) {
    Timestamp Now = GetMonotonicMilliseconds();

    if (Direction == CLIENT_PACKET_DIRECTION_C2S) {
        Client->C2SPacketCount++;
        Client->C2SBytes += Length;
        Client->LastC2SAtMs = Now;
        Client->LastC2SCommand = (UInt16)Command;
        Client->LastC2SLength = (UInt16)MIN(Length, 0xFFFFu);
        if (Command == C2S_MAIL_CHECK) Client->HeartbeatCount++;
    } else {
        Client->S2CPacketCount++;
        Client->S2CBytes += Length;
        Client->LastS2CAtMs = Now;
        Client->LastS2CCommand = (UInt16)Command;
        Client->LastS2CLength = (UInt16)MIN(Length, 0xFFFFu);
    }

    struct _ClientPacketHistoryEntry* Entry = &Client->PacketHistory[Client->PacketHistoryHead % CLIENT_PACKET_HISTORY_COUNT];
    memset(Entry, 0, sizeof(*Entry));
    Entry->TimeMs = Now;
    Entry->Command = Command;
    Entry->Length = (UInt16)MIN(Length, 0xFFFFu);
    Entry->Direction = Direction;
    if (!Sensitive && Data && Length > 0) {
        UInt32 Count = MIN(Length, (UInt32)CLIENT_PACKET_HISTORY_SAMPLE);
        memcpy(Entry->Sample, Data, Count);
        Entry->Sampled = (UInt8)Count;
    }

    Client->PacketHistoryHead = (Client->PacketHistoryHead + 1) % CLIENT_PACKET_HISTORY_COUNT;
    if (Client->PacketHistoryCount < CLIENT_PACKET_HISTORY_COUNT) Client->PacketHistoryCount++;
}

/* Relatorio de desconexao: motivo/codigo do SO/detalhe da camada de rede, sessao e os ultimos pacotes C2S/S2C. */
static Void ClientLogDisconnect(
    ServerContextRef Server,
    SocketConnectionRef Connection,
    ClientContextRef Client
) {
    Timestamp Now = GetMonotonicMilliseconds();
    Timestamp ConnectedAt = Client->ConnectedAtMs ? Client->ConnectedAtMs : Now;
    Int64 DurationMs = Now >= ConnectedAt ? (Int64)(Now - ConnectedAt) : 0;
    Int64 SinceC2S = Client->LastC2SAtMs ? (Now >= Client->LastC2SAtMs ? (Int64)(Now - Client->LastC2SAtMs) : 0) : -1;
    Int64 SinceS2C = Client->LastS2CAtMs ? (Now >= Client->LastS2CAtMs ? (Int64)(Now - Client->LastS2CAtMs) : 0) : -1;
    Int64 NotifyDelayMs = -1;
    if (Connection->DisconnectTimestamp > 0) {
        Timestamp DrainMs = (Timestamp)ServerOptionsGet()->SocketDrainTimeoutMs;
        Timestamp DetectedAt = Connection->DisconnectTimestamp > DrainMs ? Connection->DisconnectTimestamp - DrainMs : 0;
        if (DetectedAt && Now >= DetectedAt) NotifyDelayMs = (Int64)(Now - DetectedAt);
    }

    CString ReasonName = SocketDisconnectReasonName(Connection->DisconnectReason);
    UInt32 WorldID = (UInt32)Server->Config->WorldSvr.WorldID;
    UInt32 PeerPort = (UInt32)ntohs(Connection->Address.sin_port);

    LogMessageFormat(
        LOG_LEVEL_CONNECTION,
        "event=client.disconnect world=%u connection=%d ip=%s port=%u duration_ms=%lld reason=%s(%d) error=%d detail=\"%s\" "
        "notify_delay_ms=%lld account=%d character_db=%d character_index=%u character_serial=%u character_name=\"%s\" "
        "guild_id=%u version=%u flags=0x%X verified=%d handoff=%d channel_transfer=%d return_to_selection=%d leave_reason=%u "
        "c2s_packets=%llu s2c_packets=%llu c2s_bytes=%llu s2c_bytes=%llu heartbeats=%u "
        "last_c2s=%u(%s) last_c2s_len=%u since_last_c2s_ms=%lld last_s2c=%u(%s) last_s2c_len=%u since_last_s2c_ms=%lld "
        "write_buffer=%d connection_flags=0x%X",
        WorldID, Connection->ID, Connection->AddressIP, PeerPort, (long long)DurationMs,
        ReasonName, Connection->DisconnectReason, Connection->DisconnectError, Connection->DisconnectDetail,
        (long long)NotifyDelayMs,
        Client->Account.AccountID, Client->CharacterDatabaseID, (UInt32)Client->CharacterIndex,
        (UInt32)Client->CharacterEntity.Serial, Client->CharacterName, (UInt32)Client->GuildID,
        (UInt32)Client->ClientVersion, (UInt32)Client->Flags,
        (Client->Flags & CLIENT_FLAGS_VERIFIED) ? 1 : 0,
        Client->SessionHandoffPending ? 1 : 0,
        Client->ChannelTransferNotified ? 1 : 0,
        Client->ReturnToSelectionPending ? 1 : 0,
        (UInt32)Client->LeaveWorldReason,
        (unsigned long long)Client->C2SPacketCount, (unsigned long long)Client->S2CPacketCount,
        (unsigned long long)Client->C2SBytes, (unsigned long long)Client->S2CBytes,
        (UInt32)Client->HeartbeatCount,
        (UInt32)Client->LastC2SCommand, ClientCommandNameC2S(Client->LastC2SCommand), (UInt32)Client->LastC2SLength, (long long)SinceC2S,
        (UInt32)Client->LastS2CCommand, ClientCommandNameS2C(Client->LastS2CCommand), (UInt32)Client->LastS2CLength, (long long)SinceS2C,
        Connection->WriteBufferOffset, (UInt32)Connection->Flags
    );

    for (UInt32 Index = 0; Index < Client->PacketHistoryCount; Index++) {
        UInt32 Position = (Client->PacketHistoryHead + CLIENT_PACKET_HISTORY_COUNT - Client->PacketHistoryCount + Index) % CLIENT_PACKET_HISTORY_COUNT;
        struct _ClientPacketHistoryEntry* Entry = &Client->PacketHistory[Position];
        Bool IsC2S = Entry->Direction == CLIENT_PACKET_DIRECTION_C2S;
        Bool Redacted = IsC2S && ClientCommandIsSensitive(Entry->Command);
        Char Hex[CLIENT_PACKET_HISTORY_SAMPLE * 2 + 1];
        if (Redacted) {
            snprintf(Hex, sizeof(Hex), "redacted");
        } else {
            for (UInt32 Byte = 0; Byte < Entry->Sampled; Byte++) {
                snprintf(Hex + Byte * 2, 3, "%02x", Entry->Sample[Byte]);
            }
            Hex[Entry->Sampled * 2] = 0;
        }
        Int64 AtMs = Entry->TimeMs >= ConnectedAt ? (Int64)(Entry->TimeMs - ConnectedAt) : 0;
        Int64 AgoMs = Now >= Entry->TimeMs ? (Int64)(Now - Entry->TimeMs) : 0;
        CString Name = IsC2S ? ClientCommandNameC2S(Entry->Command) : ClientCommandNameS2C(Entry->Command);

        LogMessageFormat(
            LOG_LEVEL_CONNECTION,
            "event=client.disconnect.packet world=%u connection=%d account=%d character_db=%d dir=%s command=%u name=%s length=%u "
            "at_ms=%lld ago_ms=%lld sampled=%u hex=%s",
            WorldID, Connection->ID, Client->Account.AccountID, Client->CharacterDatabaseID,
            IsC2S ? "c2s" : "s2c", Entry->Command, Name, (UInt32)Entry->Length,
            (long long)AtMs, (long long)AgoMs, Redacted ? 0u : (UInt32)Entry->Sampled, Hex
        );
    }
}

Void ClientSocketOnConnect(
    SocketRef Socket,
    SocketConnectionRef Connection
) {
    ServerContextRef Server = (ServerContextRef)Socket->Userdata;
    ClientContextRef Client = (ClientContextRef)malloc(sizeof(struct _ClientContext));
    if (!Client) FatalError("Memory allocation failed!");

    memset(Client, 0, sizeof(struct _ClientContext));
    Client->Connection = Connection;
    Client->ConnectedAtMs = GetMonotonicMilliseconds();
    Connection->Binding = &Client->Connection;
    Client->Account.AccountID = -1;

    Connection->Userdata = Client;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "World %u accepted client connection %d", (UInt32)Server->Config->WorldSvr.WorldID, Connection->ID);
}

Void ClientSocketOnDisconnect(
    SocketRef Socket,
    SocketConnectionRef Connection
) {
    ServerContextRef Server = (ServerContextRef)Socket->Userdata;
    ClientContextRef Client = (ClientContextRef)Connection->Userdata;
    assert(Client);

    ClientLogDisconnect(Server, Connection, Client);

    ServerPartyMemberOffline(Server, Client);

    if (Client->CharacterEntity.Serial > 0) {
        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
        RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);

        // TODO: Delete character dungeon instance and respawn to global world

        CharacterPresenceLeave(Server, Client);
        ServerSaveCharacterOnExit(Server, Client);

        RTWorldDespawnCharacter(
            Server->Runtime,
            World,
            Client->CharacterEntity
        );

        // TODO: Delete Entity from Runtime!
    }

    /* Depois do salvamento entrar na fila: com personagem a salvar, a conta so e liberada quando o banco confirmar. Antes um novo
       login muito rapido podia carregar o inventario antigo. */
    if ((Client->Flags & CLIENT_FLAGS_VERIFIED) && Client->Account.AccountID > 0 && Client->SessionKey[0] &&
        !Client->SessionHandoffPending && !Client->ChannelTransferNotified && !ServerLogoutAfterSave(Server, Client)) {
        ServerSendLogout(Server, Client->Account.AccountID, Client->SessionKey);
    }

    CollectionUnload(Client);
    free(Client);

    Connection->Userdata = NULL;

    LogMessage(LOG_LEVEL_INFO, "Client disconnected...");
}

Void ClientSocketOnSend(
    SocketRef Socket,
    SocketConnectionRef Connection,
    PacketRef Packet
) {
    ServerContextRef Server = (ServerContextRef)Socket->Userdata;
    ClientContextRef Client = (ClientContextRef)Connection->Userdata;

    struct { S2C_DATA_SIGNATURE; } *Header = (void*)Packet;

    if (Client) {
        ClientRecordPacket(Client, CLIENT_PACKET_DIRECTION_S2C, Header->Command, (UInt32)Packet->Length, (const UInt8*)Packet, false);
    }

    switch (Header->Command) {
#define S2C_COMMAND(__NAME__, __VALUE__)                         \
    case S2C_ ## __NAME__: {                                     \
        LogMessageFormat(LOG_LEVEL_INFO, "SEND: %s", #__NAME__); \
        return;                                                  \
    }
#include "ClientCommands.h"

    default:
        return;
    }
}

Void ClientSocketOnReceived(
    SocketRef Socket,
    SocketConnectionRef Connection,
    PacketRef Packet
) {
    ServerContextRef Server = (ServerContextRef)Socket->Userdata;
    ClientContextRef Client = (ClientContextRef)Connection->Userdata;
    RTRuntimeRef Runtime = Server->Runtime;
    RTCharacterRef Character = NULL;

    if (Client->CharacterEntity.Serial > 0) {
        Character = RTRuntimeGetCharacter(Runtime, Client->CharacterEntity);
    }
    
    struct { C2S_DATA_SIGNATURE; } *Header = (void*)Packet;

    if (Client) {
        Bool Sensitive = ClientCommandIsSensitive((UInt32)Header->Command);
        ClientRecordPacket(Client, CLIENT_PACKET_DIRECTION_C2S, (UInt32)Header->Command, (UInt32)Packet->Length, (const UInt8*)Packet, Sensitive);
    }

    /* Diagnostico: com o arquivo /tmp/cabal-trace-c2s no container, registra todo pedido recebido (fora movimento) com os
       primeiros bytes. Confere o arquivo a cada 2 s. */
    static Int32 TraceC2S = 0;
    static Timestamp TraceCheckedAt = 0;
    Timestamp TraceNow = GetMonotonicMilliseconds();
    if (TraceNow - TraceCheckedAt > 2000) { TraceCheckedAt = TraceNow; TraceC2S = access("/tmp/cabal-trace-c2s", F_OK) == 0; }
    if (TraceC2S && Header->Command != 190 && Header->Command != 191 && Header->Command != 192 && Header->Command != 193 &&
        Header->Command != 194 && Header->Command != 195 && Header->Command != 196 && Header->Command != 197 && Header->Command != 210) {
        Char Hex[97] = { 0 };
        UInt32 Count = MIN((UInt32)Header->Signature.Length, 48u);
        for (UInt32 Index = 0; Index < Count; Index++) snprintf(Hex + Index * 2, 3, "%02x", ((UInt8*)Packet)[Index]);
        LogMessageFormat(LOG_LEVEL_ERROR, "C2S trace: command=%u length=%u %s", (UInt32)Header->Command, (UInt32)Header->Signature.Length, Hex);
    }

    if (Client->PremiumUsePending || Client->BlessingBeadUsePending) return;

    // The character is detached while its final save or channel transition countdown is pending.
    // Do not dispatch queued gameplay requests with a NULL Character during this transition.
    if ((Client->ReturnToSelectionPending || Client->ChannelTransferNotified ||
         Client->ReturnToSelectionCommand == S2C_CHANGE_CHANNEL ||
         Client->ReturnToSelectionCommand == S2C_NFY_CHANGE_CHANNEL_FORCE) &&
        !Character && Header->Command != C2S_LEAVE_WORLD &&
        Header->Command != C2S_RETURN_TO_CHARACTER_SELECTION) return;

    switch (Header->Command) {
#define C2S_COMMAND(__NAME__, __VALUE__)                         \
    case C2S_ ## __NAME__: {                                     \
        LogMessageFormat(LOG_LEVEL_INFO, "RECV: %s", #__NAME__); \
        PROC_ ## __NAME__(                                       \
            Server,                                              \
            Socket,                                              \
            Client,                                              \
            Connection,                                          \
            Runtime,                                             \
            Character,                                           \
            (C2S_DATA_ ## __NAME__ *)Packet                      \
        );                                                       \
        return;                                                  \
    }
#include "ClientCommands.h"

    default: {
        /* O cliente EP42 (681/684) envia estes comandos que o WorldSvr ainda nao implementa;
           sao pacotes legitimos do cliente e continuam apenas ignorados. */
        if (Header->Command == 2253 || Header->Command == 346) {
            LogMessageFormat(
                LOG_LEVEL_INFO,
                "Ignored client-only world request: command=%u length=%u account=%d character=%d connection=%d",
                (UInt32)Header->Command, (UInt32)Header->Signature.Length,
                Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID
            );
            return;
        }

        /* Cliente ja verificado/logado: comando sem handler e apenas registrado e ignorado,
           nunca derruba o jogador. O bloqueio + desconexao fica so para conexoes nao verificadas
           (anti-scanner / pacote forjado, ex. 31906 de account=-1). */
        if (Client->Flags & CLIENT_FLAGS_VERIFIED) {
            LogMessageFormat(
                LOG_LEVEL_WARNING,
                "Ignored unimplemented world request: command=%u length=%u account=%d character=%d connection=%d",
                (UInt32)Header->Command, (UInt32)Header->Signature.Length,
                Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID
            );
            return;
        }

        /* Comando fora do protocolo do cliente: registra os dados e fecha a conexao. */
        UInt32 Length = (UInt32)Header->Signature.Length;
        UInt32 SampleCount = MIN(Length, 24u);
        Char Hex[24 * 2 + 1];
        for (UInt32 Byte = 0; Byte < SampleCount; Byte++) {
            snprintf(Hex + Byte * 2, 3, "%02x", ((const UInt8*)Packet)[Byte]);
        }
        Hex[SampleCount * 2] = 0;

        LogMessageFormat(
            LOG_LEVEL_ERROR,
            "Invalid world packet blocked: connection=%d ip=%s account=%d character=%d world=%u version=%d flags=%u "
            "command=%u length=%u hex=%s",
            Connection->ID, Connection->AddressIP, Client->Account.AccountID, Client->CharacterDatabaseID,
            (UInt32)Server->Config->WorldSvr.WorldID, Client->ClientVersion, (UInt32)Client->Flags,
            (UInt32)Header->Command, Length, Hex
        );

        if (Client->Flags & CLIENT_FLAGS_VERIFIED) {
            LogPacketSample("world", Header->Command, Connection->ID,
                (const UInt8*)Packet, Header->Signature.Length, sizeof(*Header));
        }

        Char Detail[SOCKET_DISCONNECT_DETAIL_LENGTH];
        snprintf(Detail, sizeof(Detail), "command=%u length=%u hex=%s",
            (UInt32)Header->Command, Length, Hex);
        SocketDisconnectWithReason(Socket, Connection,
            SOCKET_DISCONNECT_REASON_UNKNOWN_COMMAND, 0, Detail);
        return;
    }
    }
}
