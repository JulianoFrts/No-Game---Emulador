#include "Tools/DungeonBot/BotNet.h"
#include "NetLib/Keychain.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

/* C2S packet as the bot builds it: magic, length, checksum (filled by the cipher), command, body. */
static Int32 BuildC2S(UInt8* Out, UInt16 Command, Int32 BodyLength, UInt8 Fill) {
    Int32 Length = 10 + BodyLength;
    memset(Out, 0, (size_t)Length + 4);
    UInt16 Magic = 0xB7E2, Size = (UInt16)Length;
    memcpy(Out, &Magic, 2);
    memcpy(Out + 2, &Size, 2);
    memcpy(Out + 8, &Command, 2);
    for (Int32 Index = 0; Index < BodyLength; Index++) Out[10 + Index] = (UInt8)(Fill + Index);
    return Length;
}

static Int32 BuildS2C(UInt8* Out, UInt16 Command, Int32 BodyLength, UInt8 Fill) {
    Int32 Length = 6 + BodyLength;
    memset(Out, 0, (size_t)Length + 4);
    UInt16 Magic = 0xB7E2, Size = (UInt16)Length;
    memcpy(Out, &Magic, 2);
    memcpy(Out + 2, &Size, 2);
    memcpy(Out + 4, &Command, 2);
    for (Int32 Index = 0; Index < BodyLength; Index++) Out[6 + Index] = (UInt8)(Fill + Index);
    return Length;
}

static void AssertC2SEqualIgnoringChecksum(const UInt8* Expected, const UInt8* Actual, Int32 Length) {
    assert(memcmp(Expected, Actual, 4) == 0);
    assert(memcmp(Expected + 8, Actual + 8, (size_t)Length - 8) == 0);
}

static void TestClientServerKeychainRoundTrip(void) {
    static BotConn Conn;
    BotConnInitKeys(&Conn);
    static Keychain Server;
    KeychainInit(&Server, false);

    UInt8 Plain[64], Wire[64];
    Int32 Length = BuildC2S(Plain, 101, 4, 0x10);
    assert(Length == 14);
    memcpy(Wire, Plain, sizeof(Wire));
    BotConnEncrypt(&Conn, Wire, Length);
    assert(memcmp(Wire, Plain, (size_t)Length) != 0);
    assert(KeychainGetPacketLength(&Server, Wire, Length) == Length);
    KeychainDecryptPacket(&Server, Wire, Length);
    AssertC2SEqualIgnoringChecksum(Plain, Wire, Length);

    KeychainSeed(&Server, 0x12345678, 77);
    BotConnSeed(&Conn, 0x12345678, 77);

    Length = BuildC2S(Plain, 176, 13, 0x40);
    memcpy(Wire, Plain, sizeof(Wire));
    BotConnEncrypt(&Conn, Wire, Length);
    assert(KeychainGetPacketLength(&Server, Wire, Length) == Length);
    KeychainDecryptPacket(&Server, Wire, Length);
    AssertC2SEqualIgnoringChecksum(Plain, Wire, Length);
}

static void TestExtractSplitsConcatenatedPackets(void) {
    static BotConn Conn;
    BotConnInitKeys(&Conn);
    static Keychain Server;
    KeychainInit(&Server, false);

    UInt8 First[64], Second[128], FirstPlain[64], SecondPlain[128];
    Int32 FirstLength = BuildS2C(First, 140, 20, 0x01);
    Int32 SecondLength = BuildS2C(Second, 202, 57, 0x80);
    memcpy(FirstPlain, First, sizeof(First));
    memcpy(SecondPlain, Second, sizeof(Second));
    KeychainEncryptPacket(&Server, First, FirstLength);
    KeychainEncryptPacket(&Server, Second, SecondLength);

    BotConnFeed(&Conn, First, FirstLength);
    BotConnFeed(&Conn, Second, 10);

    UInt8* Packet = NULL;
    assert(BotConnExtract(&Conn, &Packet) == FirstLength);
    assert(memcmp(Packet, FirstPlain, (size_t)FirstLength) == 0);
    assert(BotConnExtract(&Conn, &Packet) == 0);

    BotConnFeed(&Conn, Second + 10, SecondLength - 10);
    assert(BotConnExtract(&Conn, &Packet) == SecondLength);
    assert(memcmp(Packet, SecondPlain, (size_t)SecondLength) == 0);
    assert(BotConnExtract(&Conn, &Packet) == 0);
}

int main(void) {
    TestClientServerKeychainRoundTrip();
    TestExtractSplitsConcatenatedPackets();
    return 0;
}
