#pragma once

#include "CoreLib/Base.h"
#include "NetLib/Keychain.h"

EXTERN_C_BEGIN

#define BOT_NET_MAX_PACKET 0x10000
#define BOT_NET_BUFFER (BOT_NET_MAX_PACKET * 4)

/* One encrypted client connection (bot side of NetLib's Keychain). */
typedef struct _BotConn {
    Int32 Socket;
    Keychain Keys;
    UInt8 Received[BOT_NET_BUFFER];
    Int32 ReceivedLength;
    UInt8 Packet[BOT_NET_MAX_PACKET + 8];
} BotConn;

Void BotConnInitKeys(BotConn* Conn);
Void BotConnSeed(BotConn* Conn, UInt32 XorKey, UInt32 XorKeyIndex);

/* Encrypts a C2S packet in place; Packet must have 4 spare zeroed bytes after Length. */
Void BotConnEncrypt(BotConn* Conn, UInt8* Packet, Int32 Length);

/* Appends raw bytes from the wire. False when the buffer would overflow. */
Bool BotConnFeed(BotConn* Conn, const UInt8* Data, Int32 Length);

/* Decrypts the next complete S2C packet into Conn->Packet: its length, 0 if incomplete, -1 if malformed. */
Int32 BotConnExtract(BotConn* Conn, UInt8** Packet);

Bool BotConnOpen(BotConn* Conn, CString Host, Int32 Port);
Void BotConnClose(BotConn* Conn);

/* Copies, encrypts and sends a plain C2S packet (Length taken from its signature). */
Bool BotConnSend(BotConn* Conn, const Void* Packet);

/* Waits up to TimeoutMs for the next packet: its length, 0 on timeout, -1 when disconnected. */
Int32 BotConnPoll(BotConn* Conn, Int32 TimeoutMs, UInt8** Packet);

EXTERN_C_END
