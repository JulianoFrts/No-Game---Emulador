#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/Notification.h"
#include "WorldSvr/Server.h"
#include <assert.h>
#include <stdlib.h>

static int broadcasts, disconnects;
static RTEntity target;
static UInt8 bytes[256];
Void SocketDisconnect(SocketRef socket, SocketConnectionRef connection) { disconnects++; }
RTWorldRef RTRuntimeGetWorldByCharacter(RTRuntimeRef runtime, RTCharacterRef character) { return (RTWorldRef)1; }
Void BroadcastToWorld(ServerContextRef server, RTWorldRef world, RTEntity entity, Int32 x, Int32 y, Void* packet) {
    PacketRef p = packet; assert(p->Length <= sizeof(bytes));
    memcpy(bytes, packet, p->Length); target = entity; broadcasts++;
}

int main(void) {
    // C2S 195 captured from the EP35 client for the message "abcdefghijklmnopqrst"
    UInt8 request[] = {
        0xE2,0xB7,0x2E,0x00,0x00,0x00,0x00,0x00,0xC3,0x00,0x00,0x00,0x00,0x00,0xAB,0xFF,
        0x1C,0x00,0x17,0x00,0xFE,0xFE,0xA0,0x61,0x62,0x63,0x64,0x65,0x66,0x67,0x68,0x69,
        0x6A,0x6B,0x6C,0x6D,0x6E,0x6F,0x70,0x71,0x72,0x73,0x74,0x00,0x00,0x00
    };
    C2S_DATA_MESSAGE_NEARBY* packet = (void*)request;
    assert(sizeof(request) == 46 && packet->Signature.Length == sizeof(request) && packet->PayloadLength == 28);

    struct _ClientContext client = {0};
    client.CharacterIndex = 0x21;
    RTCharacterRef character = calloc(1, sizeof(*character)); assert(character);
    PROC_MESSAGE_NEARBY(NULL, NULL, &client, NULL, NULL, character, packet);

    // S2C 217: index, byte, payload length, then the payload unchanged; receiver checks length + 13
    assert(broadcasts == 1 && disconnects == 0 && target.Serial == 0);
    S2C_DATA_MESSAGE_NEARBY* notification = (void*)bytes;
    assert(notification->Signature.Length == 13 + 28 && notification->Command == 217);
    assert(notification->CharacterIndex == 0x21 && notification->PayloadLength == 28);
    assert(memcmp(notification->Payload, &request[18], 28) == 0);

    character->Nation = 3;
    PROC_MESSAGE_NEARBY(NULL, NULL, &client, NULL, NULL, character, packet);
    assert(broadcasts == 2 && bytes[10] == 3);
    assert(memcmp(notification->Payload, &request[18], 28) == 0);

    // Lengths that do not match the packet are dropped
    packet->PayloadLength = 29;
    PROC_MESSAGE_NEARBY(NULL, NULL, &client, NULL, NULL, character, packet);
    packet->PayloadLength = 28; request[18] = 0x1B;
    PROC_MESSAGE_NEARBY(NULL, NULL, &client, NULL, NULL, character, packet);
    request[18] = 0x17;
    PROC_MESSAGE_NEARBY(NULL, NULL, &client, NULL, NULL, NULL, packet);
    assert(broadcasts == 2 && disconnects == 3);

    free(character); return 0;
}
