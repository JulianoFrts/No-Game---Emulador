#include "ClientProtocol.h"
#include "ClientProcs.h"
#include "Server.h"

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>

// Shared database connection of the ChatSvr (OnMail.c)
extern PGconn* MailConnection;

// Character id, account id and exact name of a character looked up by name (case-insensitive); 0 when it does not exist
static Int32 FriendCharacterByName(const char* Name, Int32* AccountID, Char* Exact, Int32 Size) {
    if (!MailConnectionReady()) return 0;
    const char* Params[1] = { Name };
    PGresult* Result = PQexecParams(MailConnection, "SELECT id, account_id, name FROM characters WHERE lower(name) = lower($1) LIMIT 1", 1, NULL, Params, NULL, NULL, 0);
    Int32 ID = 0;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) {
        ID = atoi(PQgetvalue(Result, 0, 0));
        *AccountID = atoi(PQgetvalue(Result, 0, 1));
        strncpy(Exact, PQgetvalue(Result, 0, 2), Size - 1);
        Exact[Size - 1] = 0;
    }
    PQclear(Result);
    return ID;
}

static Bool FriendCharacterByID(Int32 ID, Int32* AccountID, Char* Name, Int32 Size) {
    if (!MailConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", ID);
    const char* Params[1] = { Id };
    PGresult* Result = PQexecParams(MailConnection, "SELECT account_id, name FROM characters WHERE id = $1::int", 1, NULL, Params, NULL, NULL, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1;
    if (Ok) { *AccountID = atoi(PQgetvalue(Result, 0, 0)); strncpy(Name, PQgetvalue(Result, 0, 1), Size - 1); Name[Size - 1] = 0; }
    PQclear(Result);
    return Ok;
}

static Bool FriendQueryExists(const char* Sql, Int32 A, Int32 B) {
    char First[16], Second[16];
    snprintf(First, sizeof(First), "%d", A);
    snprintf(Second, sizeof(Second), "%d", B);
    const char* Params[2] = { First, Second };
    PGresult* Result = PQexecParams(MailConnection, Sql, 2, NULL, Params, NULL, NULL, 0);
    Bool Exists = Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) > 0;
    PQclear(Result);
    return Exists;
}

static Bool FriendRequestInsert(Int32 From, Int32 To) {
    char First[16], Second[16];
    snprintf(First, sizeof(First), "%d", From);
    snprintf(Second, sizeof(Second), "%d", To);
    const char* Params[2] = { First, Second };
    PGresult* Result = PQexecParams(MailConnection, "INSERT INTO character_friend_request(from_id, to_id) VALUES($1::int, $2::int) ON CONFLICT DO NOTHING", 2, NULL, Params, NULL, NULL, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    PQclear(Result);
    return Ok;
}
#endif

// Answer of the friend request (S2C 2018): the result picks the client message: 0 request sent, 2 same account, 3 no such character,
// 5 already a friend, 6 cannot be added, 7 blocked, 8 "you have a new friend request" (sent to the target), 9 already requested
static Void FriendSendResult(SocketRef Socket, SocketConnectionRef Connection, UInt8 Result) {
    S2C_DATA_FRIEND_RESULT* Response = PacketInit(S2C_DATA_FRIEND_RESULT);
    Response->Command = S2C_FRIEND_RESULT;
    Response->Result = Result;
    SocketSend(Socket, Connection, Response);
}


#ifdef CABAL_DATABASE_POSTGRESQL
// Friend request lists (S2C 2019, client receiver 0x140879268): UInt32 count A, UInt32 count B, UInt16 flag (1 when records follow), then the
// A records and the B records. Record: UInt32 character index, UInt32, UInt8, UInt8, UInt32 x3, UInt8, UInt64, then UInt16 length + name.
// A is the list "Pedido de Amigo Recebido" (requests to this character), B is "Envie Pedido de Amizade" (requests it sent).
static Int32 FriendAppendRequests(Int32 CharacterID, Bool Received) {
    if (!MailConnectionReady()) return 0;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", CharacterID);
    const char* Params[1] = { Id };
    PGresult* Result = PQexecParams(MailConnection,
        Received
            ? "SELECT c.id * 16 + c.index, c.name, get_byte(c.character_data,4), get_byte(c.character_data,0) + get_byte(c.character_data,1) * 256 + get_byte(c.character_data,2) * 65536 + get_byte(c.character_data,3)::bigint * 16777216 FROM character_friend_request r JOIN characters c ON c.id = r.from_id WHERE r.to_id = $1::int ORDER BY r.id LIMIT 50"
            : "SELECT c.id * 16 + c.index, c.name, get_byte(c.character_data,4), get_byte(c.character_data,0) + get_byte(c.character_data,1) * 256 + get_byte(c.character_data,2) * 65536 + get_byte(c.character_data,3)::bigint * 16777216 FROM character_friend_request r JOIN characters c ON c.id = r.to_id WHERE r.from_id = $1::int ORDER BY r.id LIMIT 50",
        1, NULL, Params, NULL, NULL, 0);
    Int32 Count = 0;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK) {
        Count = PQntuples(Result);
        for (Int32 Row = 0; Row < Count; Row++) {
            UInt8* Record = PacketAppendMemory(31);
            memset(Record, 0, 31);
            UInt32 Index = (UInt32)strtoul(PQgetvalue(Result, Row, 0), NULL, 10);
            memcpy(Record, &Index, 4);
            // Style (+4) and level (+8) of the character, as in the official records (capture 20261031-232309)
            UInt32 Style = (UInt32)strtoull(PQgetvalue(Result, Row, 3), NULL, 10);
            memcpy(Record + 4, &Style, 4);
            Record[8] = (UInt8)atoi(PQgetvalue(Result, Row, 2));
            const char* Name = PQgetvalue(Result, Row, 1);
            UInt16 NameLength = (UInt16)strlen(Name);
            PacketAppendMemoryCopy(&NameLength, 2);
            PacketAppendMemoryCopy(Name, NameLength);
        }
    }
    PQclear(Result);
    return Count;
}

static Int32 FriendCountRequests(Int32 CharacterID, Bool Received) {
    if (!MailConnectionReady()) return 0;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", CharacterID);
    const char* Params[1] = { Id };
    PGresult* Result = PQexecParams(MailConnection, Received ? "SELECT count(*) FROM character_friend_request WHERE to_id = $1::int" : "SELECT count(*) FROM character_friend_request WHERE from_id = $1::int", 1, NULL, Params, NULL, NULL, 0);
    Int32 Count = (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) ? atoi(PQgetvalue(Result, 0, 0)) : 0;
    PQclear(Result);
    return Count > 50 ? 50 : Count;
}

Void FriendSendRequestLists(SocketRef Socket, SocketConnectionRef Connection, Int32 CharacterID) {
    Int32 ReceivedCount = FriendCountRequests(CharacterID, true), SentCount = FriendCountRequests(CharacterID, false);
    S2C_DATA_MESSENGER_LIST_2019* Response = PacketInit(S2C_DATA_MESSENGER_LIST_2019);
    Response->Command = S2C_MESSENGER_LIST_2019;
    UInt32 A = (UInt32)ReceivedCount, B = (UInt32)SentCount;
    UInt16 Flag = (ReceivedCount || SentCount) ? 1 : 0;
    memcpy(Response->Data, &A, 4);
    memcpy(Response->Data + 4, &B, 4);
    memcpy(Response->Data + 8, &Flag, 2);
    FriendAppendRequests(CharacterID, true);
    FriendAppendRequests(CharacterID, false);
    SocketSend(Socket, Connection, Response);
}
#else
Void FriendSendRequestLists(SocketRef Socket, SocketConnectionRef Connection, Int32 CharacterID) { (void)Socket; (void)Connection; (void)CharacterID; }
#endif

CLIENT_PROCEDURE_BINDING(OnMessengerList2019, C2S_MESSENGER_LIST_2019, C2S_DATA_MESSENGER_REQUEST) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    FriendSendRequestLists(Socket, Connection, (Int32)(Client->CharacterIndex / MAX_CHARACTER_COUNT));
}

#ifdef CABAL_DATABASE_POSTGRESQL
// Friend list (S2C 462, client receiver 0x14087bb8c): 8 unknown bytes, UInt16 size of the records (+14), then records of 48 bytes plus two
// strings (UInt16 length + text): +0 UInt32 id, +16 UInt32 character index, +20 UInt32 style, +24 UInt8 level, +48 name, then a second text.
// The layout comes from the receiver; no capture of a character with friends exists yet.
static Void FriendSendList(SocketRef Socket, SocketConnectionRef Connection, Int32 CharacterID) {
    S2C_DATA_MESSENGER_462* Response = PacketInit(S2C_DATA_MESSENGER_462);
    Response->Command = S2C_MESSENGER_462;
    UInt16 Total = 0;
    if (MailConnectionReady()) {
        char Id[16];
        snprintf(Id, sizeof(Id), "%d", CharacterID);
        const char* Params[1] = { Id };
        PGresult* Result = PQexecParams(MailConnection,
            "SELECT c.id * 16 + c.index, c.name, get_byte(c.character_data,4), get_byte(c.character_data,0) + get_byte(c.character_data,1) * 256 + get_byte(c.character_data,2) * 65536 + get_byte(c.character_data,3)::bigint * 16777216 "
            "FROM character_friend f JOIN characters c ON c.id = f.friend_id WHERE f.character_id = $1::int ORDER BY c.name LIMIT 50",
            1, NULL, Params, NULL, NULL, 0);
        if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK) {
            for (Int32 Row = 0; Row < PQntuples(Result); Row++) {
                UInt8* Record = PacketAppendMemory(48);
                memset(Record, 0, 48);
                UInt32 Index = (UInt32)strtoul(PQgetvalue(Result, Row, 0), NULL, 10);
                UInt32 Style = (UInt32)strtoull(PQgetvalue(Result, Row, 3), NULL, 10);
                // +0 is the friend (character index) and +16 the id of its friend group (0 = the default group "Buddy"): the receiver
                // 0x14087bb8c passes +16 as the group to the list insertion
                memcpy(Record, &Index, 4);
                memcpy(Record + 20, &Style, 4);
                // The level the list shows is the byte at +25 (probe of 01/11/2026)
                Record[25] = (UInt8)atoi(PQgetvalue(Result, Row, 2));
                const char* Name = PQgetvalue(Result, Row, 1);
                UInt16 NameLength = (UInt16)strlen(Name), EmptyLength = 0;
                PacketAppendMemoryCopy(&NameLength, 2);
                PacketAppendMemoryCopy(Name, NameLength);
                PacketAppendMemoryCopy(&EmptyLength, 2);
                Total = (UInt16)(Total + 48 + 2 + NameLength + 2);
            }
        }
        PQclear(Result);
    }
    memcpy(Response->Data + 8, &Total, 2);
    SocketSend(Socket, Connection, Response);
}
#else
static Void FriendSendList(SocketRef Socket, SocketConnectionRef Connection, Int32 CharacterID) { (void)Socket; (void)Connection; (void)CharacterID; }
#endif

CLIENT_PROCEDURE_BINDING(OnMessenger462, C2S_MESSENGER_462, C2S_DATA_MESSENGER_REQUEST) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    FriendSendList(Socket, Connection, (Int32)(Client->CharacterIndex / MAX_CHARACTER_COUNT));
}
// Add friend (menu "Adicione Amigo"). Request layout (captured, 1/11/2026): UInt16 name length + name, padded to 16 bytes
CLIENT_PROCEDURE_BINDING(OnFriendAdd, C2S_FRIEND_ADD, C2S_DATA_FRIEND_ADD) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    if (Packet->Signature.Length < sizeof(C2S_DATA_FRIEND_ADD) || Packet->NameLength == 0 || Packet->NameLength > sizeof(Packet->Name)) return;

#ifdef CABAL_DATABASE_POSTGRESQL
    Char Target[20] = { 0 };
    memcpy(Target, Packet->Name, Packet->NameLength);

    Int32 SenderID = (Int32)(Client->CharacterIndex / MAX_CHARACTER_COUNT);
    Int32 SenderAccount = 0;
    Char SenderName[24] = { 0 };
    if (!FriendCharacterByID(SenderID, &SenderAccount, SenderName, sizeof(SenderName))) return;

    Int32 TargetAccount = 0;
    Char Exact[24] = { 0 };
    Int32 TargetID = FriendCharacterByName(Target, &TargetAccount, Exact, sizeof(Exact));
    UInt8 Result = 0;
    if (!TargetID) Result = 3;
    else if (TargetID == SenderID || TargetAccount == SenderAccount) Result = 2;
    else if (FriendQueryExists("SELECT 1 FROM character_friend WHERE character_id = $1::int AND friend_id = $2::int", SenderID, TargetID)) Result = 5;
    else if (FriendQueryExists("SELECT 1 FROM character_friend_request WHERE (from_id = $1::int AND to_id = $2::int) OR (from_id = $2::int AND to_id = $1::int)", SenderID, TargetID)) Result = 9;
    else if (!FriendRequestInsert(SenderID, TargetID)) Result = 6;

    LogMessageFormat(LOG_LEVEL_CONNECTION, "Friend request %s -> %s: result %u", SenderName, Target, (UInt32)Result);
    FriendSendResult(Socket, Connection, Result);
    if (Result == 0) FriendSendRequestLists(Socket, Connection, SenderID);

    // The target online learns about it ("new friend request exists")
    if (Result == 0) {
        for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
            SocketConnectionRef Other = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
            ClientContextRef OtherClient = Other ? (ClientContextRef)Other->Userdata : NULL;
            if (OtherClient && (OtherClient->Flags & CLIENT_FLAGS_AUTHENTICATED) && (Int32)(OtherClient->CharacterIndex / MAX_CHARACTER_COUNT) == TargetID) {
                FriendSendResult(Socket, Other, 8);
                FriendSendRequestLists(Socket, Other, TargetID);
                break;
            }
        }
    }
#else
    (void)Server;
#endif
}

#ifdef CABAL_DATABASE_POSTGRESQL
static Bool FriendAccept(Int32 RequesterID, Int32 MyID) {
    char First[16], Second[16];
    snprintf(First, sizeof(First), "%d", RequesterID);
    snprintf(Second, sizeof(Second), "%d", MyID);
    const char* Params[2] = { First, Second };
    PGresult* Result = PQexecParams(MailConnection, "DELETE FROM character_friend_request WHERE from_id = $1::int AND to_id = $2::int RETURNING id", 2, NULL, Params, NULL, NULL, 0);
    Bool Existed = Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1;
    PQclear(Result);
    if (!Existed) return false;
    Result = PQexecParams(MailConnection, "INSERT INTO character_friend(character_id, friend_id) VALUES($1::int, $2::int), ($2::int, $1::int) ON CONFLICT DO NOTHING", 2, NULL, Params, NULL, NULL, 0);
    PQclear(Result);
    return true;
}
#endif

static ClientContextRef FriendFindOnline(ServerContextRef Server, Int32 CharacterID) {
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Other = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef OtherClient = Other ? (ClientContextRef)Other->Userdata : NULL;
        if (OtherClient && (OtherClient->Flags & CLIENT_FLAGS_AUTHENTICATED) && (Int32)(OtherClient->CharacterIndex / MAX_CHARACTER_COUNT) == CharacterID) return OtherClient;
    }
    return NULL;
}

static Void FriendSendAdded(SocketRef Socket, SocketConnectionRef Connection, UInt32 CharacterIndex) {
    S2C_DATA_FRIEND_ADDED* Added = PacketInit(S2C_DATA_FRIEND_ADDED);
    Added->Command = S2C_MESSENGER_2016;
    Added->CharacterIndex = CharacterIndex;
    SocketSend(Socket, Connection, Added);
}

// Accept a friend request (C2S 2020, Action 1). Captured reply: S2C 2020 { 0, 5, 0, 0, index }, then the lists are refreshed
CLIENT_PROCEDURE_BINDING(OnFriendRespond, C2S_FRIEND_RESPOND, C2S_DATA_FRIEND_RESPOND) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    if (Packet->Signature.Length < sizeof(C2S_DATA_FRIEND_RESPOND)) return;

    Int32 MyID = (Int32)(Client->CharacterIndex / MAX_CHARACTER_COUNT);
    Int32 OtherID = (Int32)(Packet->CharacterIndex / MAX_CHARACTER_COUNT);
    if (Packet->Action != 1) {
        LogMessageFormat(LOG_LEVEL_WARNING, "Friend response action %u (kind %u) is not handled yet", (UInt32)Packet->Action, (UInt32)Packet->Kind);
        return;
    }

    UInt8 Result = 5;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (MailConnectionReady() && FriendAccept(OtherID, MyID)) Result = 0;
#endif
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Friend request of character %d accepted by %d: result %u", OtherID, MyID, (UInt32)Result);

    S2C_DATA_FRIEND_RESPONSE* Response = PacketInit(S2C_DATA_FRIEND_RESPONSE);
    Response->Command = S2C_FRIEND_RESPONSE;
    Response->Result = Result;
    Response->Kind = 5;
    Response->Unknown2 = Result ? 8 : 0;
    Response->CharacterIndex = Packet->CharacterIndex;
    SocketSend(Socket, Connection, Response);
    if (Result) return;

    FriendSendAdded(Socket, Connection, Packet->CharacterIndex);
    FriendSendRequestLists(Socket, Connection, MyID);
    FriendSendList(Socket, Connection, MyID);

    // The one who asked learns that it was accepted
    ClientContextRef Requester = FriendFindOnline(Server, OtherID);
    if (Requester) {
        FriendSendAdded(Socket, Requester->Connection, Client->CharacterIndex);
        FriendSendRequestLists(Socket, Requester->Connection, OtherID);
        FriendSendList(Socket, Requester->Connection, OtherID);
    }
}

// Remove friend (C2S 471, captured 01/11/2026: UInt32 character index of the friend). The friendship is deleted in both directions and
// both lists are sent again; the official reply is not captured, the lists refresh is what the client needs.
CLIENT_PROCEDURE_BINDING(OnFriendRemove, C2S_FRIEND_REMOVE, C2S_DATA_FRIEND_REMOVE) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    if (Packet->Signature.Length < sizeof(C2S_DATA_FRIEND_REMOVE)) return;

    Int32 MyID = (Int32)(Client->CharacterIndex / MAX_CHARACTER_COUNT);
    Int32 OtherID = (Int32)(Packet->CharacterIndex / MAX_CHARACTER_COUNT);
#ifdef CABAL_DATABASE_POSTGRESQL
    if (MailConnectionReady()) {
        char First[16], Second[16];
        snprintf(First, sizeof(First), "%d", MyID);
        snprintf(Second, sizeof(Second), "%d", OtherID);
        const char* Params[2] = { First, Second };
        PGresult* Result = PQexecParams(MailConnection, "DELETE FROM character_friend WHERE (character_id = $1::int AND friend_id = $2::int) OR (character_id = $2::int AND friend_id = $1::int)", 2, NULL, Params, NULL, NULL, 0);
        PQclear(Result);
    }
#endif
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Friend %d removed by %d", OtherID, MyID);
    FriendSendList(Socket, Connection, MyID);
    ClientContextRef Other = FriendFindOnline(Server, OtherID);
    if (Other) FriendSendList(Socket, Other->Connection, OtherID);
}