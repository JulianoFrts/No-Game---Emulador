#include "ClientProtocol.h"
#include "ClientProcs.h"
#include "Server.h"

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
extern PGconn* MailConnection;
#endif

CLIENT_PROCEDURE_BINDING(OnAuthenticate, C2S_AUTHENTICATE, C2S_DATA_AUTHENTICATE) {
    if (!(Client->Flags & CLIENT_FLAGS_CONNECTED)) return SocketDisconnect(Socket, Connection);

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
