#include "ClientProtocol.h"
#include "ClientProcs.h"
#include "Server.h"

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
extern PGconn* MailConnection;
#endif
#include "CharacterPresence.h"

// NULL = this connection may speak as that character
static const Char* AuthenticateRefusal(ServerContextRef Server, ClientContextRef Client, SocketConnectionRef Connection, UInt32 CharacterIndex) {
    Int32 CharacterID = (Int32)(CharacterIndex >> 4);
    if (CharacterID < 1) return "invalid_character";
    if ((Client->Flags & CLIENT_FLAGS_AUTHENTICATED) && Client->CharacterID != CharacterID) return "character_changed";

    // The client opens one messenger connection and closes it before the next one: a second one is someone else
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Other = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        if (!Other || Other == Connection || (Other->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;
        ClientContextRef OtherClient = (ClientContextRef)Other->Userdata;
        if (OtherClient && (OtherClient->Flags & CLIENT_FLAGS_AUTHENTICATED) && OtherClient->CharacterID == CharacterID) return "already_connected";
    }

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MailConnectionReady()) return "database";
    Char Param[16];
    snprintf(Param, sizeof(Param), "%d", CharacterID);
    const Char* Params[] = { Param, Connection->AddressIP };
    PGresult* Result = PQexecParams(MailConnection, CHARACTER_PRESENCE_CHECK_SQL, 2, NULL, Params, NULL, NULL, 0);
    const Char* Refusal = PQresultStatus(Result) != PGRES_TUPLES_OK ? "database" : PQntuples(Result) != 1 ? "not_in_world" : NULL;
    PQclear(Result);
    return Refusal;
#else
    return NULL;
#endif
}

CLIENT_PROCEDURE_BINDING(OnAuthenticate, C2S_AUTHENTICATE, C2S_DATA_AUTHENTICATE) {
    if (!(Client->Flags & CLIENT_FLAGS_CONNECTED)) return SocketDisconnect(Socket, Connection);
    if (Packet->Signature.Length < sizeof(*Packet)) return SocketDisconnect(Socket, Connection);

    // The request only names the character, any client could name another one: the WorldSvr has to confirm it
    const Char* Refusal = AuthenticateRefusal(Server, Client, Connection, Packet->Unknown1);
    if (Refusal) {
        LogMessageFormat(LOG_LEVEL_WARNING, "Messenger login refused: connection=%d ip=%s character=%d reason=%s",
            Connection->ID, Connection->AddressIP, (Int32)(Packet->Unknown1 >> 4), Refusal);
        return SocketDisconnect(Socket, Connection);
    }

    // The request carries the CharacterIndex of the WorldSvr (CharacterID * 16 + slot)
    Client->CharacterIndex = Packet->Unknown1;
    Client->CharacterID = (Int32)(Packet->Unknown1 >> 4);
    Client->Flags |= CLIENT_FLAGS_AUTHENTICATED;
    Client->GuildID = 0;
    if (Client->ServerID == 0) Client->ServerID = 1;
    if (Client->ChannelID == 0) Client->ChannelID = 1;
    if (Client->WorldID == 0) Client->WorldID = 1;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (MailConnectionReady()) {
        Char Param[16];
        snprintf(Param, sizeof(Param), "%d", Client->CharacterID);
        const Char* Params[] = { Param };
        PGresult* Result = PQexecParams(MailConnection,
            "SELECT c.name, "
            "       COALESCE(gm.guild_id, 0), "
            "       CASE WHEN octet_length(c.character_data) > 111 THEN get_byte(c.character_data, 111) ELSE 1 END, "
            "       c.account_id "
            "FROM characters c "
            "LEFT JOIN guild_members gm ON gm.character_id = c.id "
            "WHERE c.id = $1::int LIMIT 1",
            1, NULL, Params, NULL, NULL, 0);
        if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) {
            const Char* Name = PQgetvalue(Result, 0, 0);
            if (Name && Name[0]) {
                strncpy(Client->CharacterName, Name, sizeof(Client->CharacterName) - 1);
                Client->CharacterName[sizeof(Client->CharacterName) - 1] = 0;
            }
            Client->GuildID = (UInt32)strtoull(PQgetvalue(Result, 0, 1), NULL, 10);
            UInt8 DbWorld = (UInt8)atoi(PQgetvalue(Result, 0, 2));
            if (DbWorld > 0) Client->WorldID = DbWorld;
            Client->AccountID = atoi(PQgetvalue(Result, 0, 3));
        }
        if (Result) PQclear(Result);
    }
#endif

    Client->AuthenticatedAt = GetMonotonicMilliseconds();
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Messenger connection %d for character index %u (char_id=%d name=%s guild_id=%u)",
        Connection->ID, Client->CharacterIndex, Client->CharacterID, Client->CharacterName, Client->GuildID);

    S2C_DATA_AUTHENTICATE* Response = PacketInit(S2C_DATA_AUTHENTICATE);
    Response->Command = S2C_AUTHENTICATE;
    Response->Unknown1 = Packet->Unknown1;
    Response->SessionKey = Client->GuildID;
    Response->Result = 0;
    SocketSend(Socket, Connection, Response);

    if (Client->GuildID > 0) {
        GuildBroadcastMemberPresence(Server, Client, 1);
    }
    GuildSendSearchList(Socket, Connection);
}
