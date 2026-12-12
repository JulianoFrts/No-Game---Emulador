#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/Server.h"
#include <assert.h>
#include <stdlib.h>

static int sends, disconnects, saves, despawns;
static Bool saving;
static RTCharacterRef current;
static UInt8 bytes[16];
Void SocketSend(SocketRef socket, SocketConnectionRef connection, Void* packet) {
    PacketRef p = packet; assert(p->Length <= sizeof(bytes));
    memcpy(bytes, packet, p->Length); sends++;
}
Void SocketDisconnect(SocketRef socket, SocketConnectionRef connection) { disconnects++; }
Void SocketSendAll(SocketRef socket, Void* packet) { (void)socket; (void)packet; }
Void ServerPartyMemberOffline(ServerContextRef server, ClientContextRef client) { (void)server; (void)client; }
Void ServerSaveCharacterOnExit(ServerContextRef server, ClientContextRef client) { saves++; saving = true; }
Void ServerClearViewOfLeavingClient(ServerContextRef server, ClientContextRef client) { (void)server; (void)client; }
Void ServerSendOwnDespawn(ServerContextRef server, ClientContextRef client) { (void)server; (void)client; }
RTCharacterRef ServerGetSavingCharacter(ServerContextRef server, Int32 id) { return saving ? current : NULL; }
RTWorldRef RTRuntimeGetWorldByCharacter(RTRuntimeRef runtime, RTCharacterRef character) { return (RTWorldRef)1; }
Void RTWorldDespawnCharacter(RTRuntimeRef runtime, RTWorldRef world, RTEntity entity) { despawns++; }
static int lists, transfers;
static UInt8 transferWorld;
Void ServerNotifyCharacterTransfer(ServerContextRef server, ClientContextRef client, UInt8 worldID) { transfers++; transferWorld = worldID; }
CLIENT_PROCEDURE_BINDING(GET_CHARACTERS) { assert(Packet->Command == C2S_GET_CHARACTERS); lists++; }
int main(void) {
    struct _ClientContext client = {0};
    current = calloc(1, sizeof(*current)); assert(current);
    client.Flags = CLIENT_FLAGS_VERIFIED | CLIENT_FLAGS_CHARACTER_INDEX_LOADED;
    client.Account.AccountID = 2; client.CharacterDatabaseID = 1;
    client.CharacterIndex = 8; client.CharacterEntity.Serial = 1;
    C2S_DATA_LEAVE_WORLD request = {0}; request.Signature.Length = sizeof(request);
    PROC_LEAVE_WORLD(NULL, NULL, &client, NULL, NULL, current, &request);
    assert(saves == 1 && despawns == 1 && sends == 0 && disconnects == 0);
    assert(client.ReturnToSelectionPending && !client.CharacterEntity.Serial);
    PROC_LEAVE_WORLD(NULL, NULL, &client, NULL, NULL, NULL, &request);
    assert(saves == 1 && despawns == 1 && sends == 0);
    ServerCompleteWorldLeave(NULL, NULL, &client, NULL);
    assert(sends == 0 && client.ReturnToSelectionPending);
    saving = false;
    ServerCompleteWorldLeave(NULL, NULL, &client, NULL);
    const UInt8 expected[] = {0xe2,0xb7,8,0,0x8f,0,0,2};
    assert(sends == 1 && memcmp(bytes, expected, sizeof(expected)) == 0 && lists == 0);
    assert(!client.ReturnToSelectionPending && client.CharacterDatabaseID == 0 && client.CharacterIndex == 0);
    assert(client.Flags == CLIENT_FLAGS_VERIFIED);
    ServerCompleteWorldLeave(NULL, NULL, &client, NULL);
    assert(sends == 1);
    request.Signature.Length--;
    PROC_LEAVE_WORLD(NULL, NULL, &client, NULL, NULL, NULL, &request);
    assert(disconnects == 1 && sends == 1);

    // EP35 Select Character: C2S 141 takes the same save path, S2C 141 is the bare header
    client.Flags = CLIENT_FLAGS_VERIFIED | CLIENT_FLAGS_CHARACTER_INDEX_LOADED;
    client.CharacterDatabaseID = 1; client.CharacterIndex = 8; client.CharacterEntity.Serial = 1;
    C2S_DATA_RETURN_TO_CHARACTER_SELECTION selection = {0}; selection.Signature.Length = sizeof(selection);
    assert(sizeof(selection) == 22);
    PROC_RETURN_TO_CHARACTER_SELECTION(NULL, NULL, &client, NULL, NULL, current, &selection);
    assert(saves == 2 && despawns == 2 && sends == 1 && client.ReturnToSelectionPending);
    PROC_LEAVE_WORLD(NULL, NULL, &client, NULL, NULL, NULL, &request);
    assert(saves == 2 && sends == 1);
    ServerCompleteWorldLeave(NULL, NULL, &client, NULL);
    assert(sends == 1);
    saving = false;
    ServerCompleteWorldLeave(NULL, NULL, &client, NULL);
    const UInt8 selected[] = {0xe2,0xb7,6,0,0x8d,0};
    assert(sends == 2 && memcmp(bytes, selected, sizeof(selected)) == 0 && lists == 1);
    assert(!client.ReturnToSelectionPending && client.Flags == CLIENT_FLAGS_VERIFIED);

    // Observed EP35 order: 985 -> 143 -> S2C 143 -> 141, the character already left the world
    PROC_RETURN_TO_CHARACTER_SELECTION(NULL, NULL, &client, NULL, NULL, NULL, &selection);
    assert(sends == 3 && memcmp(bytes, selected, sizeof(selected)) == 0 && lists == 2 && saves == 2);

    // 141 arriving while the 143 save is pending answers both, 143 first
    request.Signature.Length = sizeof(request);
    client.CharacterDatabaseID = 1; client.CharacterEntity.Serial = 1;
    PROC_LEAVE_WORLD(NULL, NULL, &client, NULL, NULL, current, &request);
    PROC_RETURN_TO_CHARACTER_SELECTION(NULL, NULL, &client, NULL, NULL, NULL, &selection);
    assert(saves == 3 && sends == 3);
    saving = false;
    ServerCompleteWorldLeave(NULL, NULL, &client, NULL);
    assert(sends == 5 && memcmp(bytes, selected, sizeof(selected)) == 0 && lists == 3);
    assert(!client.ReturnToSelectionPending && !client.ReturnToSelectionFollowUp);

    // Select Channel 2141: save first, then Result 1, no character list
    client.Flags = CLIENT_FLAGS_VERIFIED | CLIENT_FLAGS_CHARACTER_INDEX_LOADED;
    client.CharacterDatabaseID = 1; client.CharacterEntity.Serial = 1;
    C2S_DATA_CHANGE_CHANNEL change = {0}; change.Signature.Length = sizeof(change); change.ServerID = 1; change.WorldID = 3;
    assert(sizeof(change) == 12);
    PROC_CHANGE_CHANNEL(NULL, NULL, &client, NULL, NULL, current, &change);
    assert(transfers == 1 && transferWorld == 3);
    assert(saves == 4 && despawns == 4 && sends == 5 && client.ReturnToSelectionPending);
    ServerCompleteWorldLeave(NULL, NULL, &client, NULL);
    assert(sends == 5);
    saving = false;
    ServerCompleteWorldLeave(NULL, NULL, &client, NULL);
    const UInt8 changed[] = {0xe2,0xb7,10,0,0x5d,0x08,1,0,0,0};
    assert(sends == 6 && memcmp(bytes, changed, sizeof(changed)) == 0 && lists == 3);
    assert(!client.ReturnToSelectionPending && client.Flags == CLIENT_FLAGS_VERIFIED);

    // The client follows with 143: reason 0 reconnects it to the picked channel
    request.Signature.Length = sizeof(request);
    int dropped = disconnects;
    PROC_LEAVE_WORLD(NULL, NULL, &client, NULL, NULL, NULL, &request);
    const UInt8 reconnect[] = {0xe2,0xb7,8,0,0x8f,0,0,0};
    assert(sends == 7 && memcmp(bytes, reconnect, sizeof(reconnect)) == 0 && disconnects == dropped && saves == 4);

    // Select Server (EP42): the client sends reason 4 and the answer echoes it, no character list
    client.Flags = CLIENT_FLAGS_VERIFIED | CLIENT_FLAGS_CHARACTER_INDEX_LOADED;
    client.CharacterDatabaseID = 1; client.CharacterIndex = 8; client.CharacterEntity.Serial = 1;
    request.Reason = 4;
    int before_sends = sends, before_lists = lists;
    PROC_LEAVE_WORLD(NULL, NULL, &client, NULL, NULL, current, &request);
    saving = false;
    ServerCompleteWorldLeave(NULL, NULL, &client, NULL);
    const UInt8 reason4[] = {0xe2,0xb7,8,0,0x8f,0,0,4};
    assert(sends == before_sends + 1 && memcmp(bytes, reason4, sizeof(reason4)) == 0 && lists == before_lists);
    // 143 was the only answer; the client then sends 141 with 0x80 at byte 17 and gets the 9 byte echo, no list
    // (official capture 20261030-122305, client sender 0x14090aef0)
    int before_disconnects = disconnects;
    C2S_DATA_RETURN_TO_CHARACTER_SELECTION marker = {0}; marker.Signature.Length = sizeof(marker);
    marker.Unknown1[6] = 0x01; marker.Unknown1[7] = 0x80;
    PROC_RETURN_TO_CHARACTER_SELECTION(NULL, NULL, &client, NULL, NULL, NULL, &marker);
    const UInt8 server_select[] = {0xe2,0xb7,9,0,0x8d,0,0x01,0x80,0x01};
    assert(sends == before_sends + 2 && memcmp(bytes, server_select, sizeof(server_select)) == 0 && lists == before_lists);
    assert(disconnects == before_disconnects + 1); // the world connection is closed after the echo
    // EP42 official capture 20261101-195803, flow 10:
    // 2141 -> 143 reason 8 -> 141 marker 1 -> server FIN, without a character list.
    client.ClientVersion = 681;
    client.ChannelTransferNotified = true;
    client.CharacterDatabaseID = 1; client.CharacterIndex = 8; client.CharacterEntity.Serial = 1;
    client.Flags = CLIENT_FLAGS_VERIFIED | CLIENT_FLAGS_CHARACTER_INDEX_LOADED;
    before_sends = sends; before_lists = lists; before_disconnects = disconnects;
    PROC_CHANGE_CHANNEL(NULL, NULL, &client, NULL, NULL, current, &change);
    ServerCompleteWorldLeave(NULL, NULL, &client, NULL);
    assert(sends == before_sends); // save must still complete before 2141
    saving = false;
    ServerCompleteWorldLeave(NULL, NULL, &client, NULL);
    assert(sends == before_sends + 1 && memcmp(bytes, changed, sizeof(changed)) == 0);
    request.Reason = 8;
    PROC_LEAVE_WORLD(NULL, NULL, &client, NULL, NULL, NULL, &request);
    const UInt8 channel_leave[] = {0xe2,0xb7,8,0,0x8f,0,0,8};
    assert(sends == before_sends + 2 && memcmp(bytes, channel_leave, sizeof(channel_leave)) == 0);
    assert(disconnects == before_disconnects); // wait for the client's 141 marker
    memset(marker.Unknown1, 0, sizeof(marker.Unknown1));
    marker.Unknown1[6] = 1; marker.Unknown1[7] = 1;
    PROC_RETURN_TO_CHARACTER_SELECTION(NULL, NULL, &client, NULL, NULL, NULL, &marker);
    const UInt8 channel_select[] = {0xe2,0xb7,9,0,0x8d,0,1,1,0};
    assert(sends == before_sends + 3 && memcmp(bytes, channel_select, sizeof(channel_select)) == 0);
    assert(lists == before_lists && disconnects == before_disconnects + 1);
    assert(client.ChannelTransferNotified); // source close must not release the transferring session

    // Ensure arbitrary payload / non-1 marker during channel transfer still hands off cleanly without triggering character list
    client.ReturnToSelectionPending = false;
    client.ReturnToSelectionCommand = S2C_CHANGE_CHANNEL;
    client.LeaveWorldReason = 8;
    client.ChannelTransferNotified = true;
    before_sends = sends; before_lists = lists; before_disconnects = disconnects;
    memset(marker.Unknown1, 0, sizeof(marker.Unknown1));
    PROC_RETURN_TO_CHARACTER_SELECTION(NULL, NULL, &client, NULL, NULL, NULL, &marker);
    assert(sends == before_sends + 1 && memcmp(bytes, channel_select, sizeof(channel_select)) == 0);
    assert(lists == before_lists && disconnects == before_disconnects + 1);

    free(current); return 0;
}
