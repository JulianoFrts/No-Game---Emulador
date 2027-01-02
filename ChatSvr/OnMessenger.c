#include "ClientProtocol.h"
#include "ClientProcs.h"
#include "Server.h"

// Answers the lists the EP42 client requests after INITIALIZE with the empty equivalents of the
// official replies (captured at 18.208.255.50:38111); without them the client shows no chat.
// On by default; revert with Features.Messenger=0.
static Bool MessengerEnabled(Void) {
    const char* Value = (ServerOptionsGet()->Messenger ? "1" : "0");
    return !Value || Value[0] != '0';
}

#define MESSENGER_EMPTY_LIST(__HANDLER__, __COMMAND__, __TYPE__)                                  \
CLIENT_PROCEDURE_BINDING(__HANDLER__, C2S_##__COMMAND__, C2S_DATA_MESSENGER_REQUEST) {            \
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection); \
    if (!MessengerEnabled()) return;                                                              \
    __TYPE__* Response = PacketInit(__TYPE__);                                                    \
    Response->Command = S2C_##__COMMAND__;                                                        \
    SocketSend(Socket, Connection, Response);                                                     \
}

// Mail lists 2005 / 2006 are answered from the database in OnMail.c
// The friend request list (2019) is answered from the database in OnFriend.c

CLIENT_PROCEDURE_BINDING(OnMessengerGroups, C2S_MESSENGER_GROUPS, C2S_DATA_MESSENGER_REQUEST) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    if (!MessengerEnabled()) return;

    // Default group "Buddy", copied from the official reply
    static const UInt8 Body[21] = {
        0x00, 0x00, 0x00, 0x00, 0x0f, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0x7f,
        0x05, 0x00, 'B', 'u', 'd', 'd', 'y'
    };
    S2C_DATA_MESSENGER_GROUPS* Response = PacketInit(S2C_DATA_MESSENGER_GROUPS);
    Response->Command = S2C_MESSENGER_GROUPS;
    memcpy(Response->Data, Body, sizeof(Body));
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(OnMessengerSlots, C2S_MESSENGER_SLOTS, C2S_DATA_MESSENGER_REQUEST) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    if (!MessengerEnabled()) return;

    // The official server sends two records: slot 0 (next 1) and slot 1 (next 2)
    for (UInt8 Slot = 0; Slot < 2; Slot += 1) {
        S2C_DATA_MESSENGER_SLOTS* Response = PacketInit(S2C_DATA_MESSENGER_SLOTS);
        Response->Command = S2C_MESSENGER_SLOTS;
        Response->Slot = Slot;
        Response->Next = Slot + 1;
        SocketSend(Socket, Connection, Response);
    }
}

// Handshake replies the official server sends after INITIALIZE (captured at 18.208.255.50:38111,
// character without friends or mail)
#define MESSENGER_REPLY_BEGIN(__HANDLER__, __COMMAND__, __REQUEST__)                              \
CLIENT_PROCEDURE_BINDING(__HANDLER__, C2S_##__COMMAND__, __REQUEST__) {                           \
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection); \
    if (!MessengerEnabled()) return;                                                              \
    S2C_DATA_##__COMMAND__* Response = PacketInit(S2C_DATA_##__COMMAND__);                        \
    Response->Command = S2C_##__COMMAND__;

MESSENGER_REPLY_BEGIN(OnMessenger404, MESSENGER_404, C2S_DATA_MESSENGER_REQUEST)
    SocketSend(Socket, Connection, Response);
}

// The friend list (462) is answered from the database in OnFriend.c

MESSENGER_REPLY_BEGIN(OnMessenger2009, MESSENGER_2009, C2S_DATA_MESSENGER_REQUEST)
    SocketSend(Socket, Connection, Response);
}

MESSENGER_REPLY_BEGIN(OnMessenger2016, MESSENGER_2016, C2S_DATA_MESSENGER_2016)
    memcpy(Response->Data, Packet->Data, sizeof(Packet->Data));
    SocketSend(Socket, Connection, Response);
}

MESSENGER_REPLY_BEGIN(OnMessenger2055, MESSENGER_2055, C2S_DATA_MESSENGER_REQUEST)
    static const UInt8 Body[93] = {
        0xb0, 0xb7, 0x16, 0x63, 0x00, 0x00, 0x00, 0x00, 0x2f, 0xac, 0x1a, 0x63, 0x00, 0x00, 0x00, 0x00,
        0x6b, 0xac, 0x1a, 0x63, 0x00, 0x00, 0x00, 0x00, 0xaf, 0xa0, 0x1e, 0x63, 0x00, 0x00, 0x00, 0x00,
        0x1e, 0x00, 0x00, 0x00, 0x32, 0x00, 0x00, 0x00, 0x32, 0x00, 0x00, 0x00, 0x08, 0x07, 0x00, 0x00,
        0x07, 0x00, 0x00, 0x00, 0x09, 0x00, 0x00, 0x00, 0x14, 0x00, 0x00, 0x00, 0x96, 0x00, 0x00, 0x00,
        0x0f, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x96, 0x00, 0x00, 0x00,
        0xc4, 0x09, 0x00, 0x00, 0x98, 0x3a, 0x00, 0x00, 0x01
    };
    memcpy(Response->Data, Body, sizeof(Body));
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(OnMessenger2076, C2S_MESSENGER_2076, C2S_DATA_MESSENGER_REQUEST) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    if (!MessengerEnabled()) return;
    (void)Packet;
    GuildSendTreasureWeeklyRank(Client, Socket, Connection);
}