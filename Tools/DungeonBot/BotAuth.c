#include "BotAuth.h"
#include "AuthSvr/ClientProtocol.h"
#include "Shared/Enumerations.h"
#include <openssl/rsa.h>
#include <openssl/x509.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BOT_AUTH_TIMEOUT_MS 10000
#define BOT_CREDENTIAL_BLOCK 162
#define BOT_CREDENTIAL_PASSWORD_OFFSET 129
#define BOT_CREDENTIAL_MAX 16

#define BOT_C2S(Variable, Type, CommandValue)                     \
    Type Variable;                                                \
    memset(&Variable, 0, sizeof(Variable));                       \
    Variable.Signature.Magic = 0xB7E2;                            \
    Variable.Signature.Length = (UInt16)sizeof(Variable);         \
    Variable.Command = (CommandValue)

UInt16 BotPacketCommand(const UInt8* Packet) {
    UInt16 Magic = 0, Command = 0;
    memcpy(&Magic, Packet, sizeof(Magic));
    memcpy(&Command, Packet + (Magic == 0xC8F3 ? 6 : 4), sizeof(Command));
    return Command;
}

Int32 BotAuthEncryptCredentials(const UInt8* PublicKeyDer, Int32 DerLength, CString User, CString Password,
    UInt8* Out, Int32 OutCapacity) {
    if (!User || !Password || strlen(User) > BOT_CREDENTIAL_MAX || strlen(Password) > BOT_CREDENTIAL_MAX) return -1;

    const UInt8* Cursor = PublicKeyDer;
    RSA* Key = d2i_RSAPublicKey(NULL, &Cursor, DerLength);
    if (!Key) return -1;
    if (RSA_size(Key) > OutCapacity) {
        RSA_free(Key);
        return -1;
    }

    UInt8 Block[BOT_CREDENTIAL_BLOCK] = { 0 };
    memcpy(&Block[0], User, strlen(User));
    memcpy(&Block[BOT_CREDENTIAL_PASSWORD_OFFSET], Password, strlen(Password));
    Int32 Length = RSA_public_encrypt(BOT_CREDENTIAL_BLOCK, Block, Out, Key, RSA_PKCS1_OAEP_PADDING);
    memset(Block, 0, sizeof(Block));
    RSA_free(Key);
    return Length;
}

static Bool BotAuthFail(Char* Error, Int32 ErrorLength, CString Message) {
    if (Error && ErrorLength > 0) snprintf(Error, (size_t)ErrorLength, "%s", Message);
    return false;
}

/* Next packet with the given command; other packets (timers, url list, ...) are skipped. */
static UInt8* BotAuthWait(BotConn* Conn, UInt16 Command) {
    UInt8* Packet = NULL;
    for (;;) {
        Int32 Length = BotConnPoll(Conn, BOT_AUTH_TIMEOUT_MS, &Packet);
        if (Length <= 0) {
            if (getenv("DUNGEONBOT_TRACE_AUTH"))
                fprintf(stderr, "auth_rx_end expected=%u poll=%d\n", Command, Length);
            return NULL;
        }
        UInt16 ReceivedCommand = BotPacketCommand(Packet);
        if (getenv("DUNGEONBOT_TRACE_AUTH"))
            fprintf(stderr, "auth_rx command=%u expected=%u length=%d\n", ReceivedCommand, Command, Length);
        if (ReceivedCommand == Command) return Packet;
    }
}

Bool BotAuthLogin(const BotAuthOptions* Options, UInt32 WorldAuthKey, UInt16 WorldConnectionID,
    Char* Error, Int32 ErrorLength) {
    static BotConn Conn;
    if (!BotConnOpen(&Conn, Options->AuthHost, Options->AuthPort)) return BotAuthFail(Error, ErrorLength, "auth_unreachable");
    CString Stage = "connect_send";

    BOT_C2S(Connect, C2S_DATA_CONNECT, C2S_CONNECT);
    if (!BotConnSend(&Conn, &Connect)) goto disconnected;
    Stage = "connect_reply";
    S2C_DATA_CONNECT* Connected = (S2C_DATA_CONNECT*)BotAuthWait(&Conn, S2C_CONNECT);
    if (!Connected) goto disconnected;
    if (getenv("DUNGEONBOT_TRACE_AUTH"))
        fprintf(stderr, "auth_connect_seed index=%u connection=%u authkey=%u\n",
            Connected->XorKeyIndex, Connected->ConnectionID, Connected->AuthKey);
    BotConnSeed(&Conn, Connected->XorKey, Connected->XorKeyIndex);

    BOT_C2S(Version, C2S_DATA_CHECKVERSION, C2S_CHECKVERSION);
    Version.ClientVersion = BOT_CLIENT_VERSION;
    Stage = "checkversion";
    if (getenv("DUNGEONBOT_TRACE_AUTH"))
        fprintf(stderr, "auth_tx command=%u length=%u version=%u\n",
            Version.Command, Version.Signature.Length, Version.ClientVersion);
    if (!BotConnSend(&Conn, &Version) || !BotAuthWait(&Conn, S2C_CHECKVERSION)) goto disconnected;

    BOT_C2S(Environment, C2S_DATA_SERVERENV, C2S_SERVERENV);
    snprintf(Environment.Username, sizeof(Environment.Username), "%s", Options->User);
    Stage = "serverenv";
    if (!BotConnSend(&Conn, &Environment) || !BotAuthWait(&Conn, S2C_SERVERENV)) goto disconnected;

    BOT_C2S(KeyRequest, C2S_DATA_PUBLICKEY, C2S_PUBLICKEY);
    Stage = "publickey_send";
    if (!BotConnSend(&Conn, &KeyRequest)) goto disconnected;
    Stage = "publickey_reply";
    S2C_DATA_PUBLICKEY* PublicKey = (S2C_DATA_PUBLICKEY*)BotAuthWait(&Conn, S2C_PUBLICKEY);
    if (!PublicKey) goto disconnected;
    static UInt8 KeyDer[4096];
    Int32 KeyLength = PublicKey->PublicKeyLength;
    if (KeyLength <= 0 || KeyLength > (Int32)sizeof(KeyDer)) goto disconnected;
    memcpy(KeyDer, (UInt8*)PublicKey + sizeof(S2C_DATA_PUBLICKEY), (size_t)KeyLength);

    BOT_C2S(Account, C2S_DATA_AUTHACCOUNT, C2S_AUTHACCOUNT);
    Stage = "authaccount_send";
    if (!BotConnSend(&Conn, &Account)) goto disconnected;
    Stage = "authaccount_reply";
    S2C_DATA_AUTHACCOUNT* AccountResult = (S2C_DATA_AUTHACCOUNT*)BotAuthWait(&Conn, S2C_AUTHACCOUNT);
    if (!AccountResult) goto disconnected;
    if (AccountResult->ServerStatus != SERVER_STATUS_ONLINE) {
        BotConnClose(&Conn);
        return BotAuthFail(Error, ErrorLength, "auth_maintenance");
    }

    static UInt8 AuthenticatePacket[sizeof(C2S_DATA_AUTHENTICATE) + 512];
    memset(AuthenticatePacket, 0, sizeof(AuthenticatePacket));
    C2S_DATA_AUTHENTICATE* Authenticate = (C2S_DATA_AUTHENTICATE*)AuthenticatePacket;
    Int32 CipherLength = BotAuthEncryptCredentials(KeyDer, KeyLength, Options->User, Options->Password,
        Authenticate->Payload, 512);
    if (CipherLength <= 0) {
        BotConnClose(&Conn);
        return BotAuthFail(Error, ErrorLength, "credentials_invalid");
    }
    Authenticate->Signature.Magic = 0xB7E2;
    Authenticate->Signature.Length = (UInt16)(sizeof(C2S_DATA_AUTHENTICATE) + CipherLength);
    Authenticate->Command = C2S_AUTHENTICATE;
    Stage = "authenticate_send";
    if (!BotConnSend(&Conn, Authenticate)) goto disconnected;

    /* The AuthSvr answers twice: a keep-alive result first, then the extended one with the session. */
    Stage = "authenticate_reply";
    S2C_DATA_AUTHENTICATE* Result = (S2C_DATA_AUTHENTICATE*)BotAuthWait(&Conn, S2C_AUTHENTICATE);
    if (!Result) goto disconnected;
    if (Result->LoginStatus != LOGIN_STATUS_SUCCESS || Result->AccountStatus != ACCOUNT_STATUS_NORMAL) {
        Char Message[96];
        snprintf(Message, sizeof(Message), "login_refused status=%d account=%d", Result->LoginStatus, Result->AccountStatus);
        BotConnClose(&Conn);
        return BotAuthFail(Error, ErrorLength, Message);
    }
    Stage = "authenticate_session_reply";
    if (!BotAuthWait(&Conn, S2C_AUTHENTICATE)) goto disconnected;

    BOT_C2S(Links, C2S_DATA_VERIFYLINKS, C2S_VERIFYLINKS);
    Links.AuthKey = WorldAuthKey;
    Links.EntityID = WorldConnectionID;
    Links.WorldID = (UInt8)Options->WorldID;
    Links.ServerID = (UInt8)Options->ServerID;
    Links.ClientMagicKey = BOT_CLIENT_MAGIC_KEY;
    Stage = "verifylinks_send";
    if (!BotConnSend(&Conn, &Links)) goto disconnected;
    Stage = "verifylinks_reply";
    S2C_DATA_VERIFYLINKS* Linked = (S2C_DATA_VERIFYLINKS*)BotAuthWait(&Conn, S2C_VERIFYLINKS);
    if (!Linked) goto disconnected;
    Bool Success = Linked->Status == 1;
    BotConnClose(&Conn);
    return Success ? true : BotAuthFail(Error, ErrorLength, "verify_links_refused");

disconnected:
    BotConnClose(&Conn);
    Char Message[96];
    snprintf(Message, sizeof(Message), "auth_disconnected:%s", Stage);
    return BotAuthFail(Error, ErrorLength, Message);
}
