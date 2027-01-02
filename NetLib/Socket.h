#pragma once

#include "Base.h"
#include "Keychain.h"
#include "Platform.h"

EXTERN_C_BEGIN

#define SOCKET_MAX_PACKET_SIZE 0xFFFF
/* Fila de envio de uma conexao: varios pacotes. Com o tamanho de um so, a entrada no canal da guerra com 495 itens no inventario (43 KB so
 * no S2C 142) estourava a fila e derrubava o jogador (02/01/2027). */
#define SOCKET_WRITE_BUFFER_SIZE 0x40000
#define SOCKET_CONNECT_RETRY_INTERVAL 1000

#pragma pack(push, 1)
struct _PacketSignature {
    UInt16 Magic;
    UInt16 Length;
};
#pragma pack(pop)

typedef struct _PacketSignature* PacketRef;
typedef struct _Socket* SocketRef;
typedef struct _SocketConnection* SocketConnectionRef;

enum {
    SOCKET_FLAGS_LISTENING = 1 << 0,
    SOCKET_FLAGS_CONNECTING = 1 << 1,
    SOCKET_FLAGS_CONNECTED = 1 << 2,
    SOCKET_FLAGS_ENCRYPTED = 1 << 3,
    SOCKET_FLAGS_CLIENT = 1 << 4,
    SOCKET_FLAGS_PLAIN = 1 << 4,
};

enum {
    SOCKET_CONNECTION_FLAGS_DISCONNECTED = 1 << 0,
    SOCKET_CONNECTION_FLAGS_DISCONNECTED_END = 1 << 1,
};

/* Motivo do primeiro fechamento pedido/detectado para a conexao (diagnostico de desconexao). */
enum {
    SOCKET_DISCONNECT_REASON_NONE = 0,
    SOCKET_DISCONNECT_REASON_PEER_CLOSED = 1,
    SOCKET_DISCONNECT_REASON_RECV_ERROR = 2,
    SOCKET_DISCONNECT_REASON_SEND_ERROR = 3,
    SOCKET_DISCONNECT_REASON_INVALID_PACKET_LENGTH = 4,
    SOCKET_DISCONNECT_REASON_INVALID_RAW_PACKET_LENGTH = 5,
    SOCKET_DISCONNECT_REASON_INVALID_WRITE_PACKET = 6,
    SOCKET_DISCONNECT_REASON_SEND_BUFFER_FULL = 7,
    SOCKET_DISCONNECT_REASON_SERVER_REQUEST = 8,
    SOCKET_DISCONNECT_REASON_SOCKET_SHUTDOWN = 9,
    SOCKET_DISCONNECT_REASON_UNKNOWN_COMMAND = 10,
};

#define SOCKET_DISCONNECT_DETAIL_LENGTH 96

typedef Void (*SocketConnectionCallback)(
    SocketRef Socket,
    SocketConnectionRef Connection
);

typedef Void (*SocketPacketCallback)(
    SocketRef Socket,
    SocketConnectionRef Connection,
    PacketRef Packet
);

typedef Int32 (*SocketRawPacketCallback)(
    SocketRef Socket,
    SocketConnectionRef Connection,
    UInt8 *Buffer,
    Int32 Length
);

struct _Socket {
    SocketHandle Handle;
    SocketAddress Address;
    UInt32 Flags;
    Int32 MaxConnectionCount;
    Int32 NextConnectionID;
    Timestamp Timeout;
    Timestamp ConnectRetryTimestamp;
    SocketConnectionCallback OnConnect;
    SocketConnectionCallback OnDisconnect;
    SocketPacketCallback OnSend;
    SocketPacketCallback OnReceived;
    SocketRawPacketCallback OnSendRaw;
    SocketRawPacketCallback OnReceivedRaw;
    Array Connections;
    Void* Userdata;
};

struct _SocketConnection {
    SocketHandle Handle;
    SocketAddress Address;
    Char AddressIP[16];
    Int32 ID;
    UInt32 Flags;
    struct _Keychain Keychain;
    Int32 ReadBufferOffset;
    UInt8 ReadBuffer[SOCKET_MAX_PACKET_SIZE + 4];
    Int32 WriteBufferOffset;
    Int32 WritePacketLength;
    Int32 WritePacketSent;
    Timestamp DisconnectTimestamp;
    Int32 DisconnectReason;
    Int32 DisconnectError;
    Char DisconnectDetail[SOCKET_DISCONNECT_DETAIL_LENGTH];
    UInt8 WriteBuffer[SOCKET_WRITE_BUFFER_SIZE];
    Void* Userdata;
    // Connections live by value in Socket->Connections and move when another one is removed:
    // whoever keeps a pointer to this connection registers it here so it follows the move
    SocketConnectionRef* Binding;
};

Void SocketInitEncryptedServer(
    SocketRef Socket,
    Int32 MaxConnectionCount,
    SocketConnectionCallback OnConnect,
    SocketConnectionCallback OnDisconnect,
    SocketPacketCallback OnSend,
    SocketPacketCallback OnReceived,
    Void* Userdata
);

Void SocketInitEncryptedClient(
    SocketRef Socket,
    Int32 MaxConnectionCount,
    SocketConnectionCallback OnConnect,
    SocketConnectionCallback OnDisconnect,
    SocketPacketCallback OnSend,
    SocketPacketCallback OnReceived,
    Void* Userdata
);

Void SocketInitPlainServer(
    SocketRef Socket,
    Int32 MaxConnectionCount,
    SocketConnectionCallback OnConnect,
    SocketConnectionCallback OnDisconnect,
    SocketPacketCallback OnSend,
    SocketPacketCallback OnReceived,
    Void* Userdata
);

Void SocketInitRaw(
    SocketRef Socket,
    Int32 MaxConnectionCount,
    SocketConnectionCallback OnConnect,
    SocketConnectionCallback OnDisconnect,
    SocketRawPacketCallback OnSend,
    SocketRawPacketCallback OnReceived,
    Void* Userdata
);

Void SocketConnect(
    SocketRef Socket,
    CString Host,
    UInt16 Port,
    Timestamp Timeout
);

Void SocketListen(
    SocketRef Socket,
    UInt16 Port
);

Void SocketSendRaw(
    SocketRef Socket,
    SocketConnectionRef Connection,
    UInt8* Data,
    Int32 Length
);

Void SocketSendAllRaw(
    SocketRef Socket,
    UInt8* Data,
    Int32 Length
);

Void SocketSend(
    SocketRef Socket,
    SocketConnectionRef Connection,
    Void* Packet
);

Void SocketSendAll(
    SocketRef Socket,
    Void* Packet
);

Void SocketUpdate(
    SocketRef Socket
);

Void SocketDisconnect(
    SocketRef Socket,
    SocketConnectionRef Connection
);

/* Registra motivo/codigo de erro do SO/detalhe apenas se a conexao ainda nao estava marcada como desconectada
   (o primeiro motivo prevalece). SocketDisconnect equivale a reason=SERVER_REQUEST. */
Void SocketDisconnectWithReason(
    SocketRef Socket,
    SocketConnectionRef Connection,
    Int32 Reason,
    Int32 ErrorCode,
    CString Detail
);

CString SocketDisconnectReasonName(
    Int32 Reason
);

Void SocketClose(
    SocketRef Socket
);

SocketConnectionRef SocketGetConnection(
    SocketRef Socket,
    Int32 ConnectionID
);

Void SocketConnectionKeychainSeed(
    SocketRef Socket,
    SocketConnectionRef Connection,
    UInt32 Key,
    UInt32 Step
);

EXTERN_C_END

Bool SocketTrySendRaw(SocketRef Socket, SocketConnectionRef Connection, UInt8 *Data, Int32 Length);
Bool SocketTrySendAll(SocketRef Socket, Void* Packet);
