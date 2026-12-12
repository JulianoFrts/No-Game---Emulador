#pragma once

#include "BotNet.h"

EXTERN_C_BEGIN

#define BOT_CLIENT_VERSION 681
#define BOT_CLIENT_MAGIC_KEY 743426083u /* AuthSvr/ClientVersionProfile.h for version 681 */

typedef struct {
    CString AuthHost;
    Int32 AuthPort;
    CString User;
    CString Password;
    Int32 ServerID;
    Int32 WorldID;
} BotAuthOptions;

/* RSA-OAEP of the 162 byte credential block (user at 0, password at 129) the AuthSvr expects.
   Returns the cipher length, or -1 for an invalid key or credentials longer than 16. */
Int32 BotAuthEncryptCredentials(const UInt8* PublicKeyDer, Int32 DerLength, CString User, CString Password,
    UInt8* Out, Int32 OutCapacity);

/* Command of a decrypted S2C packet (plain or extended header). */
UInt16 BotPacketCommand(const UInt8* Packet);

/* Logs in on the AuthSvr and links the session to an already open world connection
   (its S2C CONNECT AuthKey and ConnectionID). False with Error filled on any refusal. */
Bool BotAuthLogin(const BotAuthOptions* Options, UInt32 WorldAuthKey, UInt16 WorldConnectionID,
    Char* Error, Int32 ErrorLength);

EXTERN_C_END
