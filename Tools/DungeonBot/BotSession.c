#include "BotSession.h"
#include "WorldSvr/ClientProtocol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define BOT_WORLD_TIMEOUT_MS 15000

#define BOT_C2S(Variable, Type, CommandValue)                     \
    Type Variable;                                                \
    memset(&Variable, 0, sizeof(Variable));                       \
    Variable.Signature.Magic = 0xB7E2;                            \
    Variable.Signature.Length = (UInt16)sizeof(Variable);         \
    Variable.Command = (CommandValue)

static UInt64 BotSessionNowMs(Void) {
    struct timespec Now;
    clock_gettime(CLOCK_MONOTONIC, &Now);
    return (UInt64)Now.tv_sec * 1000 + (UInt64)Now.tv_nsec / 1000000;
}

static Bool BotSessionFail(Char* Error, Int32 ErrorLength, CString Message) {
    if (Error && ErrorLength > 0) snprintf(Error, (size_t)ErrorLength, "%s", Message);
    return false;
}

UInt8* BotSessionWait(BotSession* Session, UInt16 Command, Int32 TimeoutMs,
    Void (*Other)(Void* Context, UInt8* Packet, Int32 Length), Void* Context) {
    UInt8* Packet = NULL;
    UInt64 Deadline = BotSessionNowMs() + (UInt64)(TimeoutMs > 0 ? TimeoutMs : 1);
    for (;;) {
        UInt64 Now = BotSessionNowMs();
        if (Now >= Deadline) return NULL;
        Int32 Remaining = (Int32)(Deadline - Now);
        Int32 Length = BotConnPoll(&Session->World, Remaining, &Packet);
        if (Length <= 0) {
            if (getenv("DUNGEONBOT_TRACE_SESSION"))
                fprintf(stderr, "world_rx_end expected=%u poll=%d\n", Command, Length);
            return NULL;
        }
        UInt16 ReceivedCommand = BotPacketCommand(Packet);
        if (getenv("DUNGEONBOT_TRACE_SESSION"))
            fprintf(stderr, "world_rx command=%u expected=%u length=%d\n", ReceivedCommand, Command, Length);
        if (ReceivedCommand == Command) return Packet;
        if (Other) Other(Context, Packet, Length);
    }
}

Bool BotSessionEnter(const BotSessionOptions* Options, BotSession* Session, Char* Error, Int32 ErrorLength) {
    if (!BotConnOpen(&Session->World, Options->WorldHost, Options->WorldPort)) {
        return BotSessionFail(Error, ErrorLength, "world_unreachable");
    }

    BOT_C2S(Connect, C2S_DATA_CONNECT, C2S_CONNECT);
    Connect.ServerID = (UInt8)Options->Auth.ServerID;
    Connect.ChannelID = (UInt8)Options->Auth.WorldID;
    if (!BotConnSend(&Session->World, &Connect)) return BotSessionFail(Error, ErrorLength, "world_disconnected");
    S2C_DATA_CONNECT* Connected = (S2C_DATA_CONNECT*)BotSessionWait(Session, S2C_CONNECT, BOT_WORLD_TIMEOUT_MS, NULL, NULL);
    if (!Connected) return BotSessionFail(Error, ErrorLength, "world_connect_timeout");
    UInt32 AuthKey = Connected->AuthKey;
    UInt16 ConnectionID = Connected->ConnectionID;
    BotConnSeed(&Session->World, Connected->XorKey, Connected->XorKeyIndex);

    if (!BotAuthLogin(&Options->Auth, AuthKey, ConnectionID, Error, ErrorLength)) {
        BotConnClose(&Session->World);
        return false;
    }

    BOT_C2S(Characters, C2S_DATA_GET_CHARACTERS, C2S_GET_CHARACTERS);
    if (!BotConnSend(&Session->World, &Characters) ||
        !BotSessionWait(Session, S2C_GET_CHARACTERS, BOT_WORLD_TIMEOUT_MS, NULL, NULL)) {
        BotConnClose(&Session->World);
        return BotSessionFail(Error, ErrorLength, "character_list_refused");
    }

    BOT_C2S(Initialize, C2S_DATA_INITIALIZE, C2S_INITIALIZE);
    Initialize.CharacterIndex = (UInt32)(Options->CharacterID * MAX_CHARACTER_COUNT + Options->Slot);
    if (!BotConnSend(&Session->World, &Initialize)) return BotSessionFail(Error, ErrorLength, "world_disconnected");
    S2C_DATA_INITIALIZE* Initialized = (S2C_DATA_INITIALIZE*)BotSessionWait(Session, S2C_INITIALIZE, BOT_WORLD_TIMEOUT_MS, NULL, NULL);
    if (!Initialized) {
        BotConnClose(&Session->World);
        return BotSessionFail(Error, ErrorLength, "initialize_refused");
    }

    Session->EntitySerial = Initialized->Entity.Serial;
    Session->MapID = (Int32)Initialized->MapID;
    Session->X = Initialized->Position.X;
    Session->Y = Initialized->Position.Y;
    Session->Level = Initialized->Level;
    memset(&Session->Inventory, 0, sizeof(Session->Inventory));
    BotInventoryParseInitialize(&Session->Inventory, (const UInt8*)Initialized, Initialized->Signature.Length);
    return true;
}
