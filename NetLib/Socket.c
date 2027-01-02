#include <CoreLib/ServerOptions.h>
#include "Socket.h"

Void SocketInitEncryptedServer(
    SocketRef Socket,
    Int32 MaxConnectionCount,
    SocketConnectionCallback OnConnect,
    SocketConnectionCallback OnDisconnect,
    SocketPacketCallback OnSend,
    SocketPacketCallback OnReceived,
    Void* Userdata
) {
    PlatformLoadSocketLibrary();

    Socket->Handle = -1;
    Socket->Flags = SOCKET_FLAGS_ENCRYPTED;
    Socket->MaxConnectionCount = MaxConnectionCount;
    Socket->NextConnectionID = 1;
    Socket->Timeout = 0;
    Socket->ConnectRetryTimestamp = 0;
    Socket->OnConnect = OnConnect;
    Socket->OnDisconnect = OnDisconnect;
    Socket->OnSend = OnSend;
    Socket->OnReceived = OnReceived;
    Socket->OnSendRaw = NULL;
    Socket->OnReceivedRaw = NULL;
    ArrayInitializeEmpty(&Socket->Connections, sizeof(struct _SocketConnection), MAX(0, MaxConnectionCount));
    Socket->Userdata = Userdata;
}

Void SocketInitEncryptedClient(
    SocketRef Socket,
    Int32 MaxConnectionCount,
    SocketConnectionCallback OnConnect,
    SocketConnectionCallback OnDisconnect,
    SocketPacketCallback OnSend,
    SocketPacketCallback OnReceived,
    Void* Userdata
) {
    PlatformLoadSocketLibrary();

    Socket->Handle = -1;
    Socket->Flags = SOCKET_FLAGS_ENCRYPTED | SOCKET_FLAGS_CLIENT;
    Socket->MaxConnectionCount = MaxConnectionCount;
    Socket->NextConnectionID = 1;
    Socket->Timeout = 0;
    Socket->ConnectRetryTimestamp = 0;
    Socket->OnConnect = OnConnect;
    Socket->OnDisconnect = OnDisconnect;
    Socket->OnSend = OnSend;
    Socket->OnReceived = OnReceived;
    Socket->OnSendRaw = NULL;
    Socket->OnReceivedRaw = NULL;
    ArrayInitializeEmpty(&Socket->Connections, sizeof(struct _SocketConnection), MAX(0, MaxConnectionCount));
    Socket->Userdata = Userdata;
}

Void SocketInitPlainServer(
    SocketRef Socket,
    Int32 MaxConnectionCount,
    SocketConnectionCallback OnConnect,
    SocketConnectionCallback OnDisconnect,
    SocketPacketCallback OnSend,
    SocketPacketCallback OnReceived,
    Void* Userdata
) {
    PlatformLoadSocketLibrary();

    Socket->Handle = -1;
    Socket->Flags = SOCKET_FLAGS_PLAIN;
    Socket->MaxConnectionCount = MaxConnectionCount;
    Socket->NextConnectionID = 1;
    Socket->Timeout = 0;
    Socket->ConnectRetryTimestamp = 0;
    Socket->OnConnect = OnConnect;
    Socket->OnDisconnect = OnDisconnect;
    Socket->OnSend = OnSend;
    Socket->OnReceived = OnReceived;
    Socket->OnSendRaw = NULL;
    Socket->OnReceivedRaw = NULL;
    ArrayInitializeEmpty(&Socket->Connections, sizeof(struct _SocketConnection), MAX(0, MaxConnectionCount));
    Socket->Userdata = Userdata;
}

Void SocketInitRaw(
    SocketRef Socket,
    Int32 MaxConnectionCount,
    SocketConnectionCallback OnConnect,
    SocketConnectionCallback OnDisconnect,
    SocketRawPacketCallback OnSend,
    SocketRawPacketCallback OnReceived,
    Void* Userdata
) {
    PlatformLoadSocketLibrary();

    Socket->Handle = -1;
    Socket->Flags = 0;
    Socket->MaxConnectionCount = MaxConnectionCount;
    Socket->NextConnectionID = 1;
    Socket->Timeout = 0;
    Socket->ConnectRetryTimestamp = 0;
    Socket->OnConnect = OnConnect;
    Socket->OnDisconnect = OnDisconnect;
    Socket->OnSend = NULL;
    Socket->OnReceived = NULL;
    Socket->OnSendRaw = OnSend;
    Socket->OnReceivedRaw = OnReceived;
    ArrayInitializeEmpty(&Socket->Connections, sizeof(struct _SocketConnection), MAX(0, MaxConnectionCount));
    Socket->Userdata = Userdata;
}

Void SocketConnect(
    SocketRef Socket,
    CString Host,
    UInt16 Port,
    Timestamp Timeout
) {
    assert(!(Socket->Flags & (SOCKET_FLAGS_LISTENING | SOCKET_FLAGS_CONNECTING | SOCKET_FLAGS_CONNECTED)));

    // The peer may not be resolvable or reachable yet (e.g. a restarting container), callers retry
    if (GetMonotonicMilliseconds() < Socket->ConnectRetryTimestamp) return;
    Socket->ConnectRetryTimestamp = GetMonotonicMilliseconds() + SOCKET_CONNECT_RETRY_INTERVAL;

    struct hostent* Server = (struct hostent*)gethostbyname(Host);
    if (!Server) {
        LogMessageFormat(LOG_LEVEL_WARNING, "Socket host not resolved: %s", Host);
        return;
    }

    Socket->Timeout = Timeout;
    Socket->Handle = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (Socket->Handle < 0) FatalError("Socket creation failed");

    PlatformSetSocketIOBlocking(Socket->Handle, false);

    memset(&Socket->Address, 0, sizeof(Socket->Address));
    Socket->Address.sin_family = AF_INET;

    memmove(&Socket->Address.sin_addr.s_addr, Server->h_addr, Server->h_length);
    Socket->Address.sin_port = htons(Port);

    Socket->Flags |= SOCKET_FLAGS_CONNECTING;

    LogMessageFormat(LOG_LEVEL_INFO, "Socket connecting to port: %d", Port);

    Int32 Result = PlatformSocketConnect(Socket->Handle, (struct sockaddr*)&Socket->Address, sizeof(Socket->Address));
    if (Result == 0) {
        // TODO: Add remote address to `Connection`!
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayAppendUninitializedElement(&Socket->Connections);
        memset(Connection, 0, sizeof(struct _SocketConnection));
        Connection->ID = Socket->NextConnectionID;
        Connection->Handle = Socket->Handle;
        Socket->NextConnectionID += 1;
        Socket->Flags &= ~SOCKET_FLAGS_CONNECTING;
        Socket->Flags |= SOCKET_FLAGS_CONNECTED;
        Socket->OnConnect(Socket, Connection);
        LogMessage(LOG_LEVEL_INFO, "Socket connection established");
    } else if (Result == -1) {
        LogMessageFormat(LOG_LEVEL_WARNING, "Socket connection to %s:%d failed", Host, Port);
        PlatformSocketClose(Socket->Handle);
        Socket->Handle = -1;
        Socket->Flags &= ~SOCKET_FLAGS_CONNECTING;
    }
}

Void SocketListen(
    SocketRef Socket,
    UInt16 Port
) {
    assert(!(Socket->Flags & (SOCKET_FLAGS_LISTENING | SOCKET_FLAGS_CONNECTING | SOCKET_FLAGS_CONNECTED)));

    Socket->Handle = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (Socket->Handle < 0) FatalError("Socket creation failed");

    PlatformSetSocketIOBlocking(Socket->Handle, false);

    Socket->Address.sin_family = AF_INET;
    Socket->Address.sin_addr.s_addr = htonl(INADDR_ANY);
    Socket->Address.sin_port = htons(Port);

    if ((bind(Socket->Handle, (struct sockaddr*)&Socket->Address, sizeof(Socket->Address))) != 0)
        FatalError("Socket binding failed");

    if ((listen(Socket->Handle, Socket->MaxConnectionCount)) != 0)
        FatalError("Socket listening failed");

    Socket->Flags |= SOCKET_FLAGS_LISTENING;

    LogMessageFormat(LOG_LEVEL_INFO, "Socket started listening on port: %d", Port);
}

Bool SocketTrySendRaw(SocketRef Socket, SocketConnectionRef Connection, UInt8 *Data, Int32 Length) {
    if (!(Socket->Flags & (SOCKET_FLAGS_LISTENING | SOCKET_FLAGS_CONNECTED)) || !Connection ||
        (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) || Length < 0 ||
        Length > SOCKET_WRITE_BUFFER_SIZE - Connection->WriteBufferOffset) return false;
    if (Length) memcpy(Connection->WriteBuffer + Connection->WriteBufferOffset, Data, Length);
    Connection->WriteBufferOffset += Length; return true;
}
Void SocketSendRaw(SocketRef Socket, SocketConnectionRef Connection, UInt8 *Data, Int32 Length) {
    if (!SocketTrySendRaw(Socket, Connection, Data, Length) && Connection) {
        Char Detail[SOCKET_DISCONNECT_DETAIL_LENGTH];
        snprintf(Detail, sizeof(Detail), "length=%d buffered=%d max=%d socket_flags=0x%X connection_flags=0x%X",
            Length, Connection->WriteBufferOffset, (Int32)SOCKET_WRITE_BUFFER_SIZE, Socket->Flags, Connection->Flags);
        SocketDisconnectWithReason(Socket, Connection, SOCKET_DISCONNECT_REASON_SEND_BUFFER_FULL, 0, Detail);
    }
}
Bool SocketTrySendAll(SocketRef Socket, Void* Data) {
    PacketRef Packet = Data;
    if (!(Socket->Flags & (SOCKET_FLAGS_LISTENING | SOCKET_FLAGS_CONNECTED)) || Socket->Connections.Count < 1) return false;
    for (Int32 i=0;i<Socket->Connections.Count;++i) {
        SocketConnectionRef connection=(SocketConnectionRef)ArrayGetElementAtIndex(&Socket->Connections,i);
        if ((connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) ||
            Packet->Length > SOCKET_WRITE_BUFFER_SIZE - connection->WriteBufferOffset) return false;
    }
    for (Int32 i=0;i<Socket->Connections.Count;++i) {
        SocketConnectionRef connection=(SocketConnectionRef)ArrayGetElementAtIndex(&Socket->Connections,i);
        if (!SocketTrySendRaw(Socket,connection,(UInt8 *)Packet,Packet->Length)) return false;
    }
    return true;
}

Void SocketSendAllRaw(
    SocketRef Socket,
    UInt8* Data,
    Int32 Length
) {
    if (!(Socket->Flags & (SOCKET_FLAGS_LISTENING | SOCKET_FLAGS_CONNECTED))) return;

    for (Int32 Index = 0; Index < Socket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Socket->Connections, Index);
        SocketSendRaw(Socket, Connection, Data, Length);
    }
}

Void SocketSend(
    SocketRef Socket,
    SocketConnectionRef Connection,
    Void* Data
) {
    PacketRef Packet = Data;
    // Diagnostic, off by default (Logging.Sends=1): every packet sent to a client, as "SENDOP <opcode> <length>"
    Int32 LogSends = (Int32)ServerOptionsGet()->LogSends;
    if (LogSends && Packet->Length >= 6) {
        UInt16 Opcode = 0;
        memcpy(&Opcode, (UInt8*)Packet + 4, sizeof(Opcode));
        if (LogSends == 1) LogMessageFormat(LOG_LEVEL_ERROR, "SENDOP %u %d", (UInt32)Opcode, (Int32)Packet->Length);
    }
    // Logging.Sends=2: hex dos pacotes de item (coleta, caixa, cash, inventario temporario) e de qualquer pacote com o ID do Draca
    if (LogSends == 2 && Packet->Length >= 6 && Packet->Length <= 4096) {
        UInt8* Bytes = (UInt8*)Packet;
        UInt16 Opcode = 0;
        memcpy(&Opcode, Bytes + 4, sizeof(Opcode));
        Bool Item = Opcode == 174 || Opcode == 153 || Opcode == 419 || Opcode == 2037 || Opcode == 2753 || Opcode == 2754 ||
            Opcode == 2796 || Opcode == 2797 || Opcode == 2818 || Opcode == 2819;
        Bool Draca = false;
        for (Int32 Offset = 0; !Draca && Offset + 4 <= (Int32)Packet->Length; Offset++) {
            UInt32 Value = 0;
            memcpy(&Value, Bytes + Offset, sizeof(Value));
            Draca = Value == 33558526u;
        }
        if (Item || Draca) {
            Char Hex[1024] = { 0 };
            Int32 Count = MIN((Int32)Packet->Length, (Int32)(sizeof(Hex) / 2) - 1);
            for (Int32 Offset = 0; Offset < Count; Offset++) snprintf(Hex + Offset * 2, 3, "%02x", Bytes[Offset]);
            LogMessageFormat(LOG_LEVEL_ERROR, "SENDHEX op=%u len=%d draca=%d conn=%d %s", (UInt32)Opcode, (Int32)Packet->Length, Draca,
                Connection ? (Int32)Connection->ID : -1, Hex);
        }
    }
    SocketSendRaw(Socket, Connection, (UInt8 *)Packet, Packet->Length);
}

Void SocketSendAll(
    SocketRef Socket,
    Void* Data
) {
    PacketRef Packet = Data;
    if (!(Socket->Flags & (SOCKET_FLAGS_LISTENING | SOCKET_FLAGS_CONNECTED))) return;

    for (Int32 Index = 0; Index < Socket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Socket->Connections, Index);
        SocketSend(Socket, Connection, Packet);
    }
}

Bool SocketFetchReadBuffer(SocketRef Socket, SocketConnectionRef Connection) {
    if (Socket->Flags & (SOCKET_FLAGS_ENCRYPTED | SOCKET_FLAGS_PLAIN)) {
        while (Connection->ReadBufferOffset >= sizeof(struct _PacketSignature)) {
            if ((Socket->Flags & SOCKET_FLAGS_ENCRYPTED) && Connection->ReadBufferOffset < 8) break;
            /* C2S criptografado tem no minimo assinatura (4) + checksum (4) + comando (2) = 10 bytes. */
            Int32 minimum = (Socket->Flags & SOCKET_FLAGS_ENCRYPTED) ? 10 : sizeof(struct _PacketSignature);
            Int32 length = (Socket->Flags & SOCKET_FLAGS_ENCRYPTED)
                ? KeychainGetPacketLength(&Connection->Keychain, Connection->ReadBuffer, Connection->ReadBufferOffset)
                : ((PacketRef)Connection->ReadBuffer)->Length;
            if ((Socket->Flags & SOCKET_FLAGS_ENCRYPTED) && ServerOptionsGet()->AuthPacketTrace) {
                LogMessageFormat(LOG_LEVEL_CONNECTION, "Auth frame trace: connection=%d buffered=%d declared=%d",
                    Connection->ID, Connection->ReadBufferOffset, length);
            }
            if (length < minimum || length > SOCKET_MAX_PACKET_SIZE) {
                Char Detail[SOCKET_DISCONNECT_DETAIL_LENGTH];
                snprintf(Detail, sizeof(Detail), "declared=%d minimum=%d buffered=%d encrypted=%d",
                    length, minimum, Connection->ReadBufferOffset,
                    (Socket->Flags & SOCKET_FLAGS_ENCRYPTED) ? 1 : 0);
                SocketDisconnectWithReason(Socket, Connection, SOCKET_DISCONNECT_REASON_INVALID_PACKET_LENGTH, 0, Detail);
                return false;
            }
            if (length > Connection->ReadBufferOffset) break;
            if (Socket->Flags & SOCKET_FLAGS_ENCRYPTED)
                KeychainDecryptPacket(&Connection->Keychain, Connection->ReadBuffer, length);
            if (Socket->OnReceived) Socket->OnReceived(Socket, Connection, (PacketRef)Connection->ReadBuffer);
            Connection->ReadBufferOffset -= length;
            memmove(Connection->ReadBuffer, Connection->ReadBuffer + length, Connection->ReadBufferOffset);
            if (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) break;
        }
    } else {
        while (Connection->ReadBufferOffset > 0) {
            assert(Socket->OnReceivedRaw);
            Int32 length = Socket->OnReceivedRaw(Socket, Connection, Connection->ReadBuffer, Connection->ReadBufferOffset);
            if (length == 0) break;
            if (length < 0 || length > Connection->ReadBufferOffset) {
                Char Detail[SOCKET_DISCONNECT_DETAIL_LENGTH];
                snprintf(Detail, sizeof(Detail), "raw declared=%d buffered=%d", length, Connection->ReadBufferOffset);
                SocketDisconnectWithReason(Socket, Connection, SOCKET_DISCONNECT_REASON_INVALID_RAW_PACKET_LENGTH, 0, Detail);
                return false;
            }
            Connection->ReadBufferOffset -= length;
            memmove(Connection->ReadBuffer, Connection->ReadBuffer + length, Connection->ReadBufferOffset);
        }
    }
    return true;
}

Bool SocketFlushWriteBuffer(SocketRef Socket, SocketConnectionRef Connection) {
    Int32 DisconnectReason = SOCKET_DISCONNECT_REASON_NONE;
    Int32 DisconnectError = 0;
    Char DisconnectDetail[SOCKET_DISCONNECT_DETAIL_LENGTH];
    DisconnectDetail[0] = 0;
    while (Connection->WriteBufferOffset > 0) {
        if (Connection->WritePacketLength == 0) {
            Int32 length;
            if (Socket->Flags & (SOCKET_FLAGS_ENCRYPTED | SOCKET_FLAGS_PLAIN)) {
                if (Connection->WriteBufferOffset < (Int32)sizeof(struct _PacketSignature)) {
                    DisconnectReason = SOCKET_DISCONNECT_REASON_INVALID_WRITE_PACKET;
                    snprintf(DisconnectDetail, sizeof(DisconnectDetail), "incomplete write header buffered=%d minimum=%d",
                        Connection->WriteBufferOffset, (Int32)sizeof(struct _PacketSignature));
                    goto error;
                }
                PacketRef packet = (PacketRef)Connection->WriteBuffer;
                length = packet->Length;
                if (length < (Int32)sizeof(struct _PacketSignature) || length > Connection->WriteBufferOffset) {
                    DisconnectReason = SOCKET_DISCONNECT_REASON_INVALID_WRITE_PACKET;
                    snprintf(DisconnectDetail, sizeof(DisconnectDetail), "declared=%d buffered=%d minimum=%d",
                        length, Connection->WriteBufferOffset, (Int32)sizeof(struct _PacketSignature));
                    goto error;
                }
                if (Socket->OnSend) Socket->OnSend(Socket, Connection, packet);
                if (Socket->Flags & SOCKET_FLAGS_ENCRYPTED)
                    KeychainEncryptPacket(&Connection->Keychain, Connection->WriteBuffer, length);
            } else {
                assert(Socket->OnSendRaw);
                length = Socket->OnSendRaw(Socket, Connection, Connection->WriteBuffer, Connection->WriteBufferOffset);
                if (length == 0) return true;
                if (length < 0 || length > Connection->WriteBufferOffset) {
                    DisconnectReason = SOCKET_DISCONNECT_REASON_INVALID_WRITE_PACKET;
                    snprintf(DisconnectDetail, sizeof(DisconnectDetail), "raw declared=%d buffered=%d",
                        length, Connection->WriteBufferOffset);
                    goto error;
                }
            }
            Connection->WritePacketLength = length;
            Connection->WritePacketSent = 0;
        }
        Int32 written = 0, remaining = Connection->WritePacketLength - Connection->WritePacketSent;
        if (!PlatformSocketSend(Connection->Handle, Connection->WriteBuffer + Connection->WritePacketSent, remaining, &written)) {
            DisconnectReason = SOCKET_DISCONNECT_REASON_SEND_ERROR;
            DisconnectError = PlatformSocketLastError();
            snprintf(DisconnectDetail, sizeof(DisconnectDetail), "written=%d remaining=%d packet_length=%d sent=%d",
                written, remaining, Connection->WritePacketLength, Connection->WritePacketSent);
            goto error;
        }
        if (written < 0 || written > remaining) {
            DisconnectReason = SOCKET_DISCONNECT_REASON_SEND_ERROR;
            snprintf(DisconnectDetail, sizeof(DisconnectDetail), "invalid written=%d remaining=%d", written, remaining);
            goto error;
        }
        Connection->WritePacketSent += written;
        if (Connection->WritePacketSent < Connection->WritePacketLength) return true;
        Connection->WriteBufferOffset -= Connection->WritePacketLength;
        memmove(Connection->WriteBuffer, Connection->WriteBuffer + Connection->WritePacketLength, Connection->WriteBufferOffset);
        Connection->WritePacketLength = 0; Connection->WritePacketSent = 0;
    }
    return true;
error:
    SocketDisconnectWithReason(Socket, Connection,
        DisconnectReason != SOCKET_DISCONNECT_REASON_NONE ? DisconnectReason : SOCKET_DISCONNECT_REASON_SEND_ERROR,
        DisconnectError, DisconnectDetail);
    Connection->Flags |= SOCKET_CONNECTION_FLAGS_DISCONNECTED_END;
    return false;
}

// The connections from FirstIndex on have moved in memory, the pointers kept by their owners must follow them
static Void SocketRebindConnections(
    SocketRef Socket,
    Int32 FirstIndex
) {
    for (Int32 Index = FirstIndex; Index < Socket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Socket->Connections, Index);
        if (Connection->Binding) *Connection->Binding = Connection;
    }
}

Void SocketUpdate(
    SocketRef Socket
) {
    if (!(Socket->Flags & (SOCKET_FLAGS_LISTENING | SOCKET_FLAGS_CONNECTING | SOCKET_FLAGS_CONNECTED))) return;

    if (Socket->Flags & SOCKET_FLAGS_LISTENING) {
        if (Socket->Connections.Count < Socket->MaxConnectionCount || Socket->MaxConnectionCount < 0) {
            SocketAddress ClientAddress;
            SocketHandle Client;
            if (PlatformSocketAccept(Socket->Handle, (struct sockaddr*)&ClientAddress, sizeof(ClientAddress), &Client)) {
                UInt8* ConnectionsMemory = Socket->Connections.Memory;
                SocketConnectionRef Connection = (SocketConnectionRef)ArrayAppendUninitializedElement(&Socket->Connections);
                memset(Connection, 0, sizeof(struct _SocketConnection));
                if (Socket->Connections.Memory != ConnectionsMemory) SocketRebindConnections(Socket, 0);
                Connection->ID = Socket->NextConnectionID;
                Connection->Handle = Client;
                Connection->Address = ClientAddress;
                PlatformSocketAddressToString(ClientAddress, sizeof(Connection->AddressIP), Connection->AddressIP);

                if (Socket->Flags & SOCKET_FLAGS_ENCRYPTED) {
                    KeychainInit(&Connection->Keychain, (Socket->Flags & SOCKET_FLAGS_CLIENT) > 0);
                }

                Socket->NextConnectionID += 1;
                Socket->OnConnect(Socket, Connection);
            }
        }
    }

    if ((Socket->Flags & SOCKET_FLAGS_CONNECTING) && !(Socket->Flags & SOCKET_FLAGS_CONNECTED)) {
        if (PlatformSocketSelect(Socket->Handle, Socket->Timeout)) {
            SocketConnectionRef Connection = (SocketConnectionRef)ArrayAppendUninitializedElement(&Socket->Connections);
            memset(Connection, 0, sizeof(struct _SocketConnection));
            Connection->ID = Socket->NextConnectionID;
            Connection->Handle = Socket->Handle;

            if (Socket->Flags & SOCKET_FLAGS_ENCRYPTED) {
                KeychainInit(&Connection->Keychain, (Socket->Flags & SOCKET_FLAGS_CLIENT) > 0);
            }

            Socket->NextConnectionID += 1;
            Socket->Flags &= ~SOCKET_FLAGS_CONNECTING;
            Socket->Flags |= SOCKET_FLAGS_CONNECTED;
            Socket->OnConnect(Socket, Connection);
            LogMessage(LOG_LEVEL_INFO, "Socket connection established");
        } else {
            PlatformSocketConnect(Socket->Handle, (struct sockaddr*)&Socket->Address, sizeof(Socket->Address));
        }

        return;
    }

    for (Int32 Index = 0; Index < Socket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Socket->Connections, Index);
        SocketFlushWriteBuffer(Socket, Connection);
        if (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) continue;

        Int32 ReadLength = 0;
        Int32 RecvError = 0;
        Int32 RecvStatus = PlatformSocketRecvStatus(
            Connection->Handle,
            &Connection->ReadBuffer[Connection->ReadBufferOffset],
            SOCKET_MAX_PACKET_SIZE - Connection->ReadBufferOffset,
            &ReadLength,
            &RecvError
        );
        if (RecvStatus == PLATFORM_SOCKET_IO_PEER_CLOSED) {
            SocketDisconnectWithReason(Socket, Connection, SOCKET_DISCONNECT_REASON_PEER_CLOSED, 0, "peer closed TCP connection (recv returned 0)");
            continue;
        }
        if (RecvStatus == PLATFORM_SOCKET_IO_ERROR) {
            Char Detail[SOCKET_DISCONNECT_DETAIL_LENGTH];
            snprintf(Detail, sizeof(Detail), "recv error=%d buffered=%d", RecvError, Connection->ReadBufferOffset);
            SocketDisconnectWithReason(Socket, Connection, SOCKET_DISCONNECT_REASON_RECV_ERROR, RecvError, Detail);
            continue;
        }
        if (ReadLength > 0) Connection->ReadBufferOffset += ReadLength;
        if (ReadLength > 0 && (Socket->Flags & SOCKET_FLAGS_ENCRYPTED) && ServerOptionsGet()->AuthPacketTrace) {
            LogMessageFormat(LOG_LEVEL_CONNECTION, "Auth bytes trace: connection=%d received=%d buffered=%d",
                Connection->ID, ReadLength, Connection->ReadBufferOffset);
        }
        SocketFetchReadBuffer(Socket, Connection);
    }

    for (Int32 Index = Socket->Connections.Count - 1; Index >= 0; Index--) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Socket->Connections, Index);
        if (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) {
            SocketFlushWriteBuffer(Socket, Connection);
            if (Connection->WriteBufferOffset > 0 &&
                !(Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED_END) &&
                GetMonotonicMilliseconds() < Connection->DisconnectTimestamp) continue;
            Connection->Flags |= SOCKET_CONNECTION_FLAGS_DISCONNECTED_END;
            Socket->OnDisconnect(Socket, Connection);
            Socket->Flags &= ~SOCKET_FLAGS_CONNECTED;
            PlatformSocketClose(Connection->Handle);
            ArrayRemoveElementAtIndex(&Socket->Connections, Index);
            SocketRebindConnections(Socket, Index);
        }
    }
}

Void SocketDisconnectWithReason(
    SocketRef Socket,
    SocketConnectionRef Connection,
    Int32 Reason,
    Int32 ErrorCode,
    CString Detail
) {
    if (!(Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) {
        Connection->DisconnectTimestamp = GetMonotonicMilliseconds() + ServerOptionsGet()->SocketDrainTimeoutMs;
        Connection->DisconnectReason = Reason;
        Connection->DisconnectError = ErrorCode;
        if (Detail) snprintf(Connection->DisconnectDetail, sizeof(Connection->DisconnectDetail), "%s", Detail);
        else Connection->DisconnectDetail[0] = 0;
    }
    Connection->Flags |= SOCKET_CONNECTION_FLAGS_DISCONNECTED;
}

Void SocketDisconnect(
    SocketRef Socket,
    SocketConnectionRef Connection
) {
    SocketDisconnectWithReason(Socket, Connection, SOCKET_DISCONNECT_REASON_SERVER_REQUEST, 0, NULL);
}

CString SocketDisconnectReasonName(
    Int32 Reason
) {
    switch (Reason) {
        case SOCKET_DISCONNECT_REASON_NONE: return "none";
        case SOCKET_DISCONNECT_REASON_PEER_CLOSED: return "peer_closed";
        case SOCKET_DISCONNECT_REASON_RECV_ERROR: return "recv_error";
        case SOCKET_DISCONNECT_REASON_SEND_ERROR: return "send_error";
        case SOCKET_DISCONNECT_REASON_INVALID_PACKET_LENGTH: return "invalid_packet_length";
        case SOCKET_DISCONNECT_REASON_INVALID_RAW_PACKET_LENGTH: return "invalid_raw_packet_length";
        case SOCKET_DISCONNECT_REASON_INVALID_WRITE_PACKET: return "invalid_write_packet";
        case SOCKET_DISCONNECT_REASON_SEND_BUFFER_FULL: return "send_buffer_full";
        case SOCKET_DISCONNECT_REASON_SERVER_REQUEST: return "server_request";
        case SOCKET_DISCONNECT_REASON_SOCKET_SHUTDOWN: return "socket_shutdown";
        case SOCKET_DISCONNECT_REASON_UNKNOWN_COMMAND: return "unknown_command";
        default: return "unknown";
    }
}

Void SocketClose(
    SocketRef Socket
) {
    for (Int32 Index = 0; Index < Socket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Socket->Connections, Index);
        if (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) {
            SocketFlushWriteBuffer(Socket, Connection);
            if (Connection->WriteBufferOffset > 0 &&
                !(Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED_END) &&
                GetMonotonicMilliseconds() < Connection->DisconnectTimestamp) continue;
            Connection->Flags |= SOCKET_CONNECTION_FLAGS_DISCONNECTED_END;
            Socket->OnDisconnect(Socket, Connection);
            PlatformSocketClose(Connection->Handle);
        }
    }

    if (Socket->Handle >= 0) {
        PlatformSocketClose(Socket->Handle);
        Socket->Handle = -1;
    }

    Socket->Flags = 0;
    ArrayDeinitialize(&Socket->Connections);
}

SocketConnectionRef SocketGetConnection(
    SocketRef Socket,
    Int32 ConnectionID
) {
    for (Int32 Index = 0; Index < Socket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
            &Socket->Connections,
            Index
        );
        if (Connection->ID == ConnectionID) return Connection;
    }

    return NULL;
}

Void SocketConnectionKeychainSeed(
    SocketRef Socket,
    SocketConnectionRef Connection,
    UInt32 Key,
    UInt32 Step
) {
    assert(Socket->Flags & SOCKET_FLAGS_ENCRYPTED);
    KeychainSeed(&Connection->Keychain, Key, Step);
}
