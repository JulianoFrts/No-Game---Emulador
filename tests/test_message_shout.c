#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/Notification.h"
#include "WorldSvr/Server.h"
#include "WorldSvr/Announcements.h"
#include <assert.h>
#include <stdlib.h>

static int sends, broadcasts, disconnects;
static UInt8 response[64], notification[256];
Void SocketSend(SocketRef socket, SocketConnectionRef connection, Void* packet) {
    PacketRef p = packet; assert(p->Length <= sizeof(response));
    memcpy(response, packet, p->Length); sends++;
}
Void BroadcastToServer(ServerContextRef server, Void* packet) {
    PacketRef p = packet; assert(p->Length <= sizeof(notification));
    memcpy(notification, packet, p->Length); broadcasts++;
}
Void SocketDisconnect(SocketRef socket, SocketConnectionRef connection) { disconnects++; }

static Bool acceptedRole;
static Int32 gmShouts;
Bool AnnouncementQueueGMShout(ServerContextRef server, ClientContextRef client, RTCharacterRef character,
    const UInt8* data, UInt16 size) {
    assert(RTCharacterIsGM(character) && size == 11);
    gmShouts++;
    return true;
}
static UInt32 megaphoneResult = 8;
UInt32 AnnouncementSendMegaphone(ServerContextRef server, ClientContextRef client,
    RTRuntimeRef runtime, RTCharacterRef character, UInt16 slot, const UInt8* data, UInt16 size, Bool shout) {
    assert(slot == 3 && size == 11 && shout);
    return megaphoneResult;
}
Bool AnnouncementTryRoleShout(ServerContextRef server, ClientContextRef client, RTCharacterRef character,
    const UInt8* data, UInt16 size, Bool shout, UInt32 type) {
    assert(size == 11 && shout && type == 0);
    return acceptedRole;
}
int main(void) {
    // C2S 2232 captured from the EP35 client for "/l a"
    UInt8 request[] = {
        0xE2,0xB7,0x21,0x00,0x00,0x00,0x00,0x00,0xB8,0x08,0x00,0x00,0x00,0x00,0xDE,0xFF,
        0xFF,0xFF,0xFF,0xFF,0x0B,0x00,0x06,0x00,0xFE,0xFE,0xA0,0x18,0x1C,0x61,0x00,0x00,0x00
    };
    C2S_DATA_MESSAGE_SHOUT* packet = (void*)request;
    assert(packet->InventorySlotIndex == -1 && packet->PayloadLength == 11);

    struct _ClientContext client = {0};
    client.CharacterIndex = 0x31;
    strcpy(client.CharacterName, "Juliano");
    RTCharacterRef character = calloc(1, sizeof(*character)); assert(character);
    PROC_MESSAGE_SHOUT(NULL, NULL, &client, NULL, NULL, character, packet);

    // Sender gets Success 1 with the received slot, everyone gets 394 with the name
    assert(sends == 1 && broadcasts == 1 && disconnects == 0);
    assert(gmShouts == 0);
    const UInt8 accepted[] = {0xE2,0xB7,11,0,0xB8,0x08,1,0xFF,0xFF,0xFF,0xFF};
    assert(memcmp(response, accepted, sizeof(accepted)) == 0);
    S2C_DATA_NFY_MESSAGE_SHOUT* shout = (void*)notification;
    assert(shout->Command == 394 && shout->CharacterIndex == 0x31 && shout->NameLength == 7);
    assert(shout->Signature.Length == 7 + 14 + 11 && shout->PayloadLength == 11);
    assert(memcmp(notification + 14, "Juliano", 7) == 0 && memcmp(notification + 21, &request[22], 11) == 0);

    character->Nation = 3;
    PROC_MESSAGE_SHOUT(NULL, NULL, &client, NULL, NULL, character, packet);
    assert(sends == 2 && broadcasts == 2 && notification[10] == 3);
    assert(gmShouts == 1);
    assert(memcmp(notification + 21, &request[22], 11) == 0);

    // Ineligible and eligible item shouts use the native result and avoid the ordinary local echo.
    packet->InventorySlotIndex = 3;
    PROC_MESSAGE_SHOUT(NULL, NULL, &client, NULL, NULL, character, packet);
    assert(sends == 3 && broadcasts == 2 && response[6] == 0);

    megaphoneResult = 0;
    PROC_MESSAGE_SHOUT(NULL, NULL, &client, NULL, NULL, character, packet);
    assert(sends == 4 && broadcasts == 2 && response[6] == 1);

    acceptedRole = true;
    packet->InventorySlotIndex = -1;
    character->Nation = 1;
    PROC_MESSAGE_SHOUT(NULL, NULL, &client, NULL, NULL, character, packet);
    assert(sends == 5 && broadcasts == 2 && response[6] == 1);

    // Inconsistent lengths are dropped
    packet->InventorySlotIndex = -1; packet->PayloadLength = 12;
    PROC_MESSAGE_SHOUT(NULL, NULL, &client, NULL, NULL, character, packet);
    assert(disconnects == 1 && broadcasts == 2);
    assert(gmShouts == 1);
    free(character); return 0;
}
