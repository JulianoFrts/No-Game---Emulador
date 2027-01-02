#include "NationReward.h"
#include "ClientProtocol.h"
#include "DatabaseConnection.h"
#include "GMCommands.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define NATION_REWARD_PERCENT 10 /* War.enc reward_set 1, tipos 8 a 11 */
#define NATION_REWARD_POLL_SECONDS 30

/* War.enc reward_set 1, tipo 3: posicao no Warp.enc */
static const Int32 kNationRewardWarpPoints[] = { 185, 275, 276, 289, 323, 446, 486 };

_Static_assert(offsetof(S2C_DATA_NFY_NATION_REWARD, StartAt) == 22, "S2C 621 start");
_Static_assert(offsetof(S2C_DATA_NFY_NATION_REWARD, WarMapID) == 42, "S2C 621 map");
_Static_assert(sizeof(S2C_DATA_NFY_NATION_REWARD) == 43, "S2C 621 size");

typedef struct {
    Int32 ID;
    UInt8 Winner;
    Int32 WarMapID;
    Int64 StartAt;
    Int64 EndAt;
} NationReward;

static NationReward Current;    /* ID 0 = nada lido ainda */
static Int64 NextPoll = 0;
static UInt8 AppliedWinner = 0; /* o que os jogadores deste canal ja sabem */
static Int32 AppliedID = 0;

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* NationRewardDatabase(Void) {
    static PGconn* DB = NULL;
    if (DB && PQstatus(DB) != CONNECTION_OK) {
        PQfinish(DB);
        DB = NULL;
    }
    if (!DB) DB = ServerOptionsConnectDatabase("cabal-nation-reward");
    return DB && PQstatus(DB) == CONNECTION_OK ? DB : NULL;
}
#endif

/* Sem resposta do banco fica valendo o que ja foi lido; EndAt encerra sozinho */
static Void NationRewardLoad(Void) {
#ifdef CABAL_DATABASE_POSTGRESQL
    static Bool Failed = false;
    PGconn* DB = NationRewardDatabase();
    PGresult* Result = DB ? PQexec(DB,
        "SELECT id, winner_nation, war_map_id, EXTRACT(EPOCH FROM started_at)::bigint, EXTRACT(EPOCH FROM ends_at)::bigint "
        "FROM nation_war_reward WHERE ends_at > now() ORDER BY id DESC LIMIT 1") : NULL;
    if (!Result || PQresultStatus(Result) != PGRES_TUPLES_OK) {
        if (!Failed) LogMessage(LOG_LEVEL_ERROR, "NATION_REWARD not loaded (migration 0104 required)");
        Failed = true;
        PQclear(Result);
        return;
    }
    Failed = false;
    NationReward Loaded;
    memset(&Loaded, 0, sizeof(Loaded));
    if (PQntuples(Result) == 1) {
        Loaded.ID = atoi(PQgetvalue(Result, 0, 0));
        Loaded.Winner = (UInt8)atoi(PQgetvalue(Result, 0, 1));
        Loaded.WarMapID = atoi(PQgetvalue(Result, 0, 2));
        Loaded.StartAt = strtoll(PQgetvalue(Result, 0, 3), NULL, 10);
        Loaded.EndAt = strtoll(PQgetvalue(Result, 0, 4), NULL, 10);
    }
    Current = Loaded;
    PQclear(Result);
#endif
}

Bool NationRewardGrant(ServerContextRef Server, UInt8 Winner, Int32 WarMapID) {
    (void)Server;
    Bool Saved = false;
#ifdef CABAL_DATABASE_POSTGRESQL
    Char Nation[8], Map[16];
    snprintf(Nation, sizeof(Nation), "%u", (UInt32)Winner);
    snprintf(Map, sizeof(Map), "%d", WarMapID);
    const char* Values[] = { Nation, Map };
    PGconn* DB = NationRewardDatabase();
    PGresult* Result = DB ? PQexecParams(DB, "INSERT INTO nation_war_reward (winner_nation, war_map_id, ends_at) "
        "VALUES ($1::int, $2::int, now() + interval '7 days')", 2, NULL, Values, NULL, NULL, 0) : NULL;
    Saved = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    PQclear(Result);
#else
    (void)Winner;
    (void)WarMapID;
#endif
    LogMessageFormat(Saved ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR, "NATION_REWARD granted: nation=%u warmap=%d saved=%d",
        (UInt32)Winner, WarMapID, (Int32)Saved);
    NextPoll = 0;
    return Saved;
}

UInt8 NationRewardWinner(Void) {
    return (Current.Winner == 1 || Current.Winner == 2) && (Int64)time(NULL) < Current.EndAt ? Current.Winner : 0;
}

Bool NationRewardIsWarpPoint(Int32 PointIndex) {
    for (Int32 Index = 0; Index < (Int32)(sizeof(kNationRewardWarpPoints) / sizeof(kNationRewardWarpPoints[0])); Index++) {
        if (kNationRewardWarpPoints[Index] == PointIndex) return true;
    }
    return false;
}

Void NationRewardSend(ServerContextRef Server, ClientContextRef Client) {
    if (!Server || !Server->ClientSocket || !Client || !Client->Connection || Client->ClientVersion != 681) return;
    if (Client->Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) return;
    UInt8 Winner = NationRewardWinner();
    S2C_DATA_NFY_NATION_REWARD* Packet = PacketInit(S2C_DATA_NFY_NATION_REWARD);
    Packet->Command = S2C_NFY_NATION_REWARD;
    if (Winner) {
        Packet->Active = 1;
        Packet->WarCount = 1;
        Packet->CapellaWins = Winner == 1 ? 1 : 0;
        Packet->ProcyonWins = Winner == 2 ? 1 : 0;
        Packet->StartAt = Current.StartAt;
        Packet->EndAt = Current.EndAt;
        Packet->WarMapID = (UInt8)Current.WarMapID;
    }
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

Void NationRewardUpdate(ServerContextRef Server) {
    static Int64 LastSecond = 0;
    Int64 Now = (Int64)time(NULL);
    if (Now == LastSecond || !Server || !Server->Runtime || !Server->ClientSocket || !Server->Config->NationWar.Enabled) return;
    LastSecond = Now;
    if (Now >= NextPoll) {
        NextPoll = Now + NATION_REWARD_POLL_SECONDS;
        NationRewardLoad();
    }

    UInt8 Winner = NationRewardWinner();
    Bool Changed = Winner != AppliedWinner || (Winner && Current.ID != AppliedID);
    if (Changed) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_REWARD active: nation=%u id=%d ends=%lld", (UInt32)Winner, Current.ID,
            (long long)Current.EndAt);
    }
    AppliedWinner = Winner;
    AppliedID = Current.ID;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client || !Client->Connection || !Client->CharacterEntity.Serial ||
            (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;
        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
        if (!Character) continue;
        Bool Won = Winner && Character->Nation == Winner;
        Character->NationRewardPercent = Won ? NATION_REWARD_PERCENT : 0;
        if (Changed) NationRewardSend(Server, Client);
    }
}
