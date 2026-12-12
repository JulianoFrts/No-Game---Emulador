#pragma once

#include "BotAuth.h"
#include "BotInventory.h"

EXTERN_C_BEGIN

typedef struct {
    BotAuthOptions Auth;
    CString WorldHost;
    Int32 WorldPort;
    Int32 CharacterID;
    Int32 Slot;
} BotSessionOptions;

typedef struct {
    BotConn World;
    UInt32 EntitySerial;
    Int32 MapID;
    Int32 X;
    Int32 Y;
    Int32 Level;
    BotInventory Inventory;
} BotSession;

/* World CONNECT -> AuthSvr login + VERIFYLINKS -> GET_CHARACTERS -> INITIALIZE. */
Bool BotSessionEnter(const BotSessionOptions* Options, BotSession* Session, Char* Error, Int32 ErrorLength);

/* Next world packet with Command within TimeoutMs (other packets are handed to Other when set). */
UInt8* BotSessionWait(BotSession* Session, UInt16 Command, Int32 TimeoutMs,
    Void (*Other)(Void* Context, UInt8* Packet, Int32 Length), Void* Context);

EXTERN_C_END
