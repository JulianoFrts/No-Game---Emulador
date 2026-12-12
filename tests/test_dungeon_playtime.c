#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/DailyDungeon.h"

static UInt8 Sent[82];
static Int32 SentLength;
static Int32 Completed;
static Int32 Remaining;

Int32 DungeonDailyCompleted(Int32 CharacterID, Int32 DungeonID) {
    assert(CharacterID == 7 && DungeonID == 4279);
    return Completed;
}

Int32 DungeonDailyRemainingPlaytime(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 CharacterID, UInt32 DungeonID) {
    assert(Character && CharacterID == 7 && DungeonID == 4279);
    return Remaining;
}

Void SocketSend(SocketRef Socket, SocketConnectionRef Connection, Void* Packet) {
    SentLength = ((PacketRef)Packet)->Length;
    assert(SentLength <= sizeof(Sent));
    memcpy(Sent, Packet, SentLength);
}

Void SocketDisconnect(SocketRef Socket, SocketConnectionRef Connection) {
    assert(false);
}

int main(void) {
    ClientContextRef Client = calloc(1, sizeof(*Client));
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Client && Character);
    Client->ClientVersion = 681;
    Client->CharacterDatabaseID = 7;
    C2S_DATA_CHECK_DUNGEON_PLAYTIME Request = {0};
    Request.Signature.Length = sizeof(Request);
    Request.DungeonID = 4279;

    Completed = 2;
    Remaining = 43200;
    PROC_CHECK_DUNGEON_PLAYTIME(NULL, NULL, Client, NULL, NULL, Character, &Request);
    assert(SentLength == 82);
    assert(Sent[0x20] == 0xc0 && Sent[0x21] == 0xa8);
    assert(Sent[0x12] == 1);
    assert(Sent[0x40] == DUNGEON_DAILY_LIMIT && Sent[0x41] == 2);

    Remaining = 0;
    PROC_CHECK_DUNGEON_PLAYTIME(NULL, NULL, Client, NULL, NULL, Character, &Request);
    assert(Sent[0x20] == 0 && Sent[0x21] == 0);
    assert(Sent[0x12] == 0 && Sent[0x41] == 2);

    Remaining = 21600;
    Completed = DUNGEON_DAILY_LIMIT;
    PROC_CHECK_DUNGEON_PLAYTIME(NULL, NULL, Client, NULL, NULL, Character, &Request);
    assert(Sent[0x12] == 0 && Sent[0x41] == DUNGEON_DAILY_LIMIT);

    Completed = 0;
    Remaining = DUNGEON_PLAYTIME_UNLIMITED;
    PROC_CHECK_DUNGEON_PLAYTIME(NULL, NULL, Client, NULL, NULL, Character, &Request);
    assert(Sent[0x12] == 1 && Sent[0x20] == 0 && Sent[0x21] == 0);

    Client->ClientVersion = 596;
    PROC_CHECK_DUNGEON_PLAYTIME(NULL, NULL, Client, NULL, NULL, Character, &Request);
    assert(SentLength == sizeof(S2C_DATA_CHECK_DUNGEON_PLAYTIME));
    assert(Sent[0x20] == 0x60 && Sent[0x21] == 0x54);

    free(Character);
    free(Client);
    return 0;
}
