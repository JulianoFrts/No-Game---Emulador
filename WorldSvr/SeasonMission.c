#include "SeasonMission.h"
#include "EventPass.h"
#include "ClientProtocol.h"
#include "ClientSocket.h"
#include "DatabaseConnection.h"
#include "Notification.h"
#include <CoreLib/Archive.h>
#include <CoreLib/ParsePrimitives.h>
#include <CoreLib/ServerDataArchive.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SEASON_MISSION_OPCODE_DEFINITIONS 3120
#define SEASON_MISSION_OPCODE_PROGRESS    3121
#define SEASON_MISSION_OPCODE_CHANGE      3122
#define SEASON_MISSION_OPCODE_CLAIM_MISSIONS 3123
#define SEASON_MISSION_OPCODE_CLAIM_SEASON   3124
#define SEASON_MISSION_OPCODE_LIST        3126

#define SEASON_MISSION_LIST_SLOTS     5
#define SEASON_MISSION_LOGIN_DELAY_MS 1000
#define SEASON_MISSION_RETRY_MS       5000
#define SEASON_MISSION_FLUSH_MS       5000
#define SEASON_MISSION_NOTIFY_MS      1000
#define SEASON_MISSION_DELIVERY_DELAY_SECONDS 60
#define SEASON_MISSION_DELIVERY_RETRY_MS      60000
#define SEASON_MISSION_DAY_SECONDS    86400LL
#define SEASON_MISSION_RESET_OFFSET_SECONDS 46800LL /* 13:00 UTC = 10:00 de Brasilia */

/* Formato do cliente EP42 (little-endian, sem alinhamento) */
#pragma pack(push, 1)
typedef struct {
    UInt64 ItemID;
    UInt64 ItemOptions;
    Int32 Duration;
    Int32 EffectID;
    Int32 TitleID;
} SeasonMissionRewardWire;

/* Botao de cada aba: o cliente (0x140206774) so mostra a aba com Visible != 0 e usa Name como texto */
typedef struct {
    UInt8 Visible;
    Char Name[SEASON_MISSION_PAGE_NAME_SIZE];
} SeasonMissionPageWire;

typedef struct {
    Int32 Key;
    Int32 SeasonID;
    Int64 StartTime;
    Int64 MissionEndTime;
    Int64 ClaimEndTime;
    Int32 PremiumPrice;
    UInt8 SeasonCharacterOnly;
    Char Name[SEASON_MISSION_NAME_SIZE];
    SeasonMissionPageWire Pages[SEASON_MISSION_PAGE_COUNT];
    SeasonMissionRewardWire Rewards[SEASON_MISSION_SEASON_REWARD_COUNT];
} SeasonMissionSeasonWire;

typedef struct {
    Int32 Key;
    Int32 SeasonID;
    UInt8 Page;
    Int32 MissionID;
    Int32 Type;
    Int32 Params[10];
    Int32 Target;
    SeasonMissionRewardWire Rewards[SEASON_MISSION_PAGE_REWARD_COUNT];
} SeasonMissionMissionWire;

typedef struct {
    Int32 Key;
    Int32 SeasonID;
    UInt8 Unknown[36];
    UInt8 Premium;
    UInt8 Claimed[SEASON_MISSION_SEASON_REWARD_COUNT];
} SeasonMissionStateWire;

typedef struct {
    Int32 Key;
    Int32 SeasonID;
    Int32 MissionID;
    Int32 Value;
    UInt8 Claimed[SEASON_MISSION_PAGE_REWARD_COUNT];
} SeasonMissionProgressWire;

typedef struct {
    UInt16 Magic;
    UInt16 Length;
    UInt16 Command;
    SeasonMissionSeasonWire Seasons[SEASON_MISSION_LIST_SLOTS];
} SeasonMissionListPacket;

typedef struct {
    UInt16 Magic;
    UInt16 Length;
    UInt16 Command;
    SeasonMissionSeasonWire Season;
    Int32 MissionCount;
    SeasonMissionMissionWire Missions[0];
} SeasonMissionDefinitionsPacket;

typedef struct {
    UInt16 Magic;
    UInt16 Length;
    UInt16 Command;
    SeasonMissionStateWire State;
    Int32 MissionCount;
    SeasonMissionProgressWire Missions[0];
} SeasonMissionProgressPacket;

typedef struct {
    UInt16 Magic;
    UInt16 Length;
    UInt16 Command;
    SeasonMissionProgressWire Mission;
} SeasonMissionChangePacket;

typedef struct {
    UInt64 ItemID;
    UInt64 ItemOptions;
    UInt16 SlotIndex;
    UInt32 ItemDuration;
} SeasonMissionItemWire;

/* Resultado do resgate (S2C 3123 missoes, 3124 temporada; receptor EP42 0x1401FC790) */
typedef struct {
    UInt16 Magic;
    UInt16 Length;
    UInt16 Command;
    UInt8 Success;
    Int32 ItemCount;
    UInt8 Unknown[8];
    SeasonMissionItemWire Items[0];
} SeasonMissionClaimPacket;

/* Pedido de resgate, um registro por premio (emissores EP42 0x1401FDEA0 e 0x1401FC9A0) */
typedef struct {
    Int32 Key;
    Int32 SeasonID;
    Int32 MissionID;
    UInt8 RewardIndex;
    UInt16 SlotIndex;
} SeasonMissionMissionClaimWire;

typedef struct {
    Int32 Key;
    Int32 SeasonID;
    UInt8 RewardIndex;
    UInt16 SlotIndex;
} SeasonMissionSeasonClaimWire;
#pragma pack(pop)

_Static_assert(sizeof(SeasonMissionChangePacket) == 25, "S2C 3122 deve ter 25 bytes");
_Static_assert(sizeof(SeasonMissionItemWire) == 22, "item entregue deve ter 22 bytes");
_Static_assert(sizeof(SeasonMissionClaimPacket) == 19, "S2C 3123/3124 fixo deve ter 19 bytes");
_Static_assert(sizeof(SeasonMissionMissionClaimWire) == 15, "C2S 3123 registro deve ter 15 bytes");
_Static_assert(sizeof(SeasonMissionSeasonClaimWire) == 11, "C2S 3124 registro deve ter 11 bytes");

_Static_assert(sizeof(SeasonMissionRewardWire) == 28, "premio deve ter 28 bytes");
_Static_assert(sizeof(SeasonMissionSeasonWire) == 422, "temporada deve ter 422 bytes");
_Static_assert(offsetof(SeasonMissionSeasonWire, Name) == 37, "nome da temporada em +37");
_Static_assert(sizeof(SeasonMissionPageWire) == 22, "aba deve ter 22 bytes");
_Static_assert(offsetof(SeasonMissionSeasonWire, Pages) == 88, "abas da temporada em +88");
_Static_assert(offsetof(SeasonMissionSeasonWire, Rewards) == 198, "premios da temporada em +198");
_Static_assert(sizeof(SeasonMissionMissionWire) == 145, "missao deve ter 145 bytes");
_Static_assert(offsetof(SeasonMissionMissionWire, Target) == 57, "alvo da missao em +57");
_Static_assert(sizeof(SeasonMissionStateWire) == 53, "estado da temporada deve ter 53 bytes");
_Static_assert(sizeof(SeasonMissionProgressWire) == 19, "progresso da missao deve ter 19 bytes");
_Static_assert(sizeof(SeasonMissionListPacket) == 2116, "S2C 3126 deve ter 2116 bytes");
_Static_assert(sizeof(SeasonMissionDefinitionsPacket) == 432, "S2C 3120 fixo deve ter 432 bytes");
_Static_assert(sizeof(SeasonMissionProgressPacket) == 63, "S2C 3121 fixo deve ter 63 bytes");

static Bool kEnabled = false;
static SeasonMissionSeasonWire kSeason;
static SeasonMissionMissionWire kMissions[SEASON_MISSION_MAX_MISSIONS];
static Int32 kMissionCount = 0;

/* ---------- leitura de season_mission.xml ---------- */

static Bool SeasonMissionReadReward(Archive* Data, Int32 Node, SeasonMissionRewardWire* Reward) {
    UInt32 Item = 0, ItemOpt = 0;
    Int32 Count = 0, Duration = 0;
    if (!ParseAttributeUInt32(Data, Node, "item", &Item) || !ParseAttributeUInt32(Data, Node, "item_opt", &ItemOpt) ||
        !ParseAttributeInt32(Data, Node, "count", &Count) || !ParseAttributeInt32(Data, Node, "duration", &Duration)) return false;
    if (!Item || Count < 1 || Duration < 0) return false;
    Reward->ItemID = (UInt64)Item | ((UInt64)ItemOpt << 32);
    Reward->ItemOptions = (UInt64)Count;
    Reward->Duration = Duration;
    return true;
}

static Bool SeasonMissionReadSeason(Archive* Data) {
    Int32 Root = ArchiveNodeGetChildByPath(Data, -1, "season_mission");
    if (Root < 0) return false;
    ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Data, Root, "season");
    if (!It) return false;

    Char Name[1024] = { 0 };
    Int32 MissionDays = 0, ClaimDays = 0, CharacterOnly = 0;
    UInt64 StartTime = 0;
    if (!ParseAttributeInt32(Data, It->Index, "id", &kSeason.SeasonID) ||
        !ParseAttributeInt32(Data, It->Index, "key", &kSeason.Key) ||
        !ParseAttributeString(Data, It->Index, "name", Name, sizeof(Name)) ||
        !ParseAttributeUInt64(Data, It->Index, "start_time", &StartTime) ||
        !ParseAttributeInt32(Data, It->Index, "mission_days", &MissionDays) ||
        !ParseAttributeInt32(Data, It->Index, "claim_days", &ClaimDays) ||
        !ParseAttributeInt32(Data, It->Index, "premium_price", &kSeason.PremiumPrice) ||
        !ParseAttributeInt32(Data, It->Index, "season_character_only", &CharacterOnly)) return false;

    /* Com Key = 0 o cliente trata os tres premios da missao como gratis */
    if (kSeason.SeasonID < 1 || kSeason.Key < 1 || kSeason.PremiumPrice < 1 || !Name[0] || strlen(Name) >= sizeof(kSeason.Name) ||
        !StartTime || StartTime > 0xFFFFFFFFULL || MissionDays < 1 || MissionDays > 3650 || ClaimDays < 0 || ClaimDays > 3650) return false;

    memcpy(kSeason.Name, Name, strlen(Name));
    kSeason.StartTime = (Int64)StartTime;
    kSeason.MissionEndTime = kSeason.StartTime + MissionDays * SEASON_MISSION_DAY_SECONDS;
    kSeason.ClaimEndTime = kSeason.MissionEndTime + ClaimDays * SEASON_MISSION_DAY_SECONDS;
    kSeason.SeasonCharacterOnly = CharacterOnly ? 1 : 0;
    return true;
}

/* Nome de cada aba; aba sem <page> fica escondida */
static Bool SeasonMissionReadPages(Archive* Data) {
    Int32 Parent = ArchiveNodeGetChildByPath(Data, -1, "season_mission.pages");
    if (Parent < 0) return false;
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Data, Parent, "page"); It; It = ArchiveQueryNodeIteratorNext(Data, It)) {
        Int32 Page = 0;
        Char Name[1024] = { 0 };
        if (!ParseAttributeInt32(Data, It->Index, "id", &Page) || Page < 1 || Page > SEASON_MISSION_PAGE_COUNT ||
            !ParseAttributeString(Data, It->Index, "name", Name, sizeof(Name)) ||
            !Name[0] || strlen(Name) >= SEASON_MISSION_PAGE_NAME_SIZE || kSeason.Pages[Page - 1].Visible) return false;
        kSeason.Pages[Page - 1].Visible = 1;
        memcpy(kSeason.Pages[Page - 1].Name, Name, strlen(Name));
    }
    return true;
}

static Bool SeasonMissionReadSeasonRewards(Archive* Data) {
    Int32 Parent = ArchiveNodeGetChildByPath(Data, -1, "season_mission.season_rewards");
    if (Parent < 0) return false;
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Data, Parent, "reward"); It; It = ArchiveQueryNodeIteratorNext(Data, It)) {
        Int32 Index = -1;
        if (!ParseAttributeInt32(Data, It->Index, "index", &Index) || Index < 0 || Index >= SEASON_MISSION_SEASON_REWARD_COUNT ||
            kSeason.Rewards[Index].ItemID || !SeasonMissionReadReward(Data, It->Index, &kSeason.Rewards[Index])) return false;
    }
    return true;
}

static Bool SeasonMissionReadMissions(Archive* Data) {
    SeasonMissionRewardWire PageRewards[SEASON_MISSION_PAGE_COUNT][SEASON_MISSION_PAGE_REWARD_COUNT];
    memset(PageRewards, 0, sizeof(PageRewards));

    Int32 Parent = ArchiveNodeGetChildByPath(Data, -1, "season_mission.page_rewards");
    if (Parent < 0) return false;
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Data, Parent, "reward"); It; It = ArchiveQueryNodeIteratorNext(Data, It)) {
        Int32 Page = 0, Index = -1;
        if (!ParseAttributeInt32(Data, It->Index, "page", &Page) || !ParseAttributeInt32(Data, It->Index, "index", &Index) ||
            Page < 1 || Page > SEASON_MISSION_PAGE_COUNT || Index < 0 || Index >= SEASON_MISSION_PAGE_REWARD_COUNT ||
            PageRewards[Page - 1][Index].ItemID ||
            !SeasonMissionReadReward(Data, It->Index, &PageRewards[Page - 1][Index])) return false;
    }

    Parent = ArchiveNodeGetChildByPath(Data, -1, "season_mission.missions");
    if (Parent < 0) return false;
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Data, Parent, "mission"); It; It = ArchiveQueryNodeIteratorNext(Data, It)) {
        Int32 MissionID = 0, Page = 0, Type = 0, Target = 0;
        if (kMissionCount >= SEASON_MISSION_MAX_MISSIONS ||
            !ParseAttributeInt32(Data, It->Index, "id", &MissionID) || !ParseAttributeInt32(Data, It->Index, "page", &Page) ||
            !ParseAttributeInt32(Data, It->Index, "type", &Type) || !ParseAttributeInt32(Data, It->Index, "target", &Target) ||
            MissionID < 1 || Page < 1 || Page > SEASON_MISSION_PAGE_COUNT || !kSeason.Pages[Page - 1].Visible ||
            Type < 1 || Target < 1) return false;
        for (Int32 Index = 0; Index < kMissionCount; Index++) {
            if (kMissions[Index].MissionID == MissionID) return false;
        }
        SeasonMissionMissionWire* Mission = &kMissions[kMissionCount++];
        Mission->Key = kSeason.Key;
        Mission->SeasonID = kSeason.SeasonID;
        Mission->Page = (UInt8)Page;
        Mission->MissionID = MissionID;
        Mission->Type = Type;
        Mission->Target = Target;
        memcpy(Mission->Rewards, PageRewards[Page - 1], sizeof(Mission->Rewards));
    }
    return kMissionCount > 0;
}

Void SeasonMissionLoad(ServerContextRef Server) {
    kEnabled = false;
    kMissionCount = 0;
    memset(&kSeason, 0, sizeof(kSeason));
    memset(kMissions, 0, sizeof(kMissions));
    if (!Server || !Server->Config->SeasonMission.Enabled) return;

    Char FilePath[MAX_PATH] = { 0 };
    PathCombine(Server->Config->WorldSvr.ServerDataPath, "season_mission.xml", FilePath);
    if (!ServerDataArchiveExists(FilePath)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "SEASON_MISSION disabled: file missing: %s", FilePath);
        return;
    }
    Archive Data = { 0 };
    if (!ServerDataLoadArchive(&Data, FilePath, false)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "SEASON_MISSION disabled: failed to parse: %s", FilePath);
        return;
    }
    const Char* Invalid = NULL;
    if (!SeasonMissionReadSeason(&Data)) Invalid = "season";
    else if (!SeasonMissionReadPages(&Data)) Invalid = "pages";
    else if (!SeasonMissionReadSeasonRewards(&Data)) Invalid = "season_rewards";
    else if (!SeasonMissionReadMissions(&Data)) Invalid = "page_rewards/missions";
    ArchiveUnload(&Data);
    if (Invalid) {
        LogMessageFormat(LOG_LEVEL_ERROR, "SEASON_MISSION disabled: invalid <%s> in %s", Invalid, FilePath);
        return;
    }

    kEnabled = true;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "SEASON_MISSION loaded: season=%d missions=%d start=%lld mission_end=%lld claim_end=%lld",
        kSeason.SeasonID, kMissionCount, (long long)kSeason.StartTime, (long long)kSeason.MissionEndTime,
        (long long)kSeason.ClaimEndTime);
}

/* Visivel do inicio ate o fim do prazo de resgate */
static Bool SeasonMissionVisible(Void) {
    Int64 Now = (Int64)time(NULL);
    return kEnabled && Now >= kSeason.StartTime && Now < kSeason.ClaimEndTime;
}

/* ---------- banco ---------- */

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* SeasonMissionDatabase(Void) {
    static PGconn* DB;
    if (DB && PQstatus(DB) != CONNECTION_OK) { PQfinish(DB); DB = NULL; }
    if (!DB) DB = ServerOptionsConnectDatabase("cabal-season-mission");
    return DB && PQstatus(DB) == CONNECTION_OK ? DB : NULL;
}

static PGresult* SeasonMissionQuery(PGconn* DB, const Char* Query, Int32 CharacterID) {
    Char Character[16], Season[16];
    snprintf(Character, sizeof(Character), "%d", CharacterID);
    snprintf(Season, sizeof(Season), "%d", kSeason.SeasonID);
    const char* Values[2] = { Character, Season };
    PGresult* Result = PQexecParams(DB, Query, 2, NULL, Values, NULL, NULL, 0);
    if (PQresultStatus(Result) == PGRES_TUPLES_OK) return Result;
    LogMessageFormat(LOG_LEVEL_ERROR, "SEASON_MISSION: query failed character=%d: %s", CharacterID, PQerrorMessage(DB));
    PQclear(Result);
    return NULL;
}
#endif

/* Le o estado e o progresso para a memoria do cliente (0 para as missoes sem linha). UpdatedAt = ultima gravacao de cada missao
 * (a de login conta uma vez por dia). false = banco indisponivel */
static Bool SeasonMissionReadProgress(ClientContextRef Client, Int64 UpdatedAt[SEASON_MISSION_MAX_MISSIONS]) {
    memset(UpdatedAt, 0, sizeof(Int64) * SEASON_MISSION_MAX_MISSIONS);
#ifdef CABAL_DATABASE_POSTGRESQL
    Int32 CharacterID = Client->CharacterDatabaseID;
    PGconn* DB = SeasonMissionDatabase();
    if (!DB) return false;

    PGresult* Result = SeasonMissionQuery(DB,
        "SELECT premium::int, claimed FROM public.season_mission_state WHERE character_id = $1::int AND season_id = $2::int", CharacterID);
    if (!Result) return false;
    if (PQntuples(Result) > 0) {
        Client->SeasonMissionPremium = atoi(PQgetvalue(Result, 0, 0)) != 0;
        Client->SeasonMissionSeasonClaimed = (UInt8)atoi(PQgetvalue(Result, 0, 1));
    }
    PQclear(Result);

    Result = SeasonMissionQuery(DB,
        "SELECT mission_id, value, claimed, floor(extract(epoch FROM updated_at))::bigint FROM public.season_mission_progress "
        "WHERE character_id = $1::int AND season_id = $2::int", CharacterID);
    if (!Result) return false;
    for (Int32 Row = 0; Row < PQntuples(Result); Row++) {
        Int32 MissionID = atoi(PQgetvalue(Result, Row, 0));
        Int32 Value = atoi(PQgetvalue(Result, Row, 1));
        for (Int32 Index = 0; Index < kMissionCount; Index++) {
            if (kMissions[Index].MissionID != MissionID) continue;
            Client->SeasonMissionValue[Index] = MIN(Value, kMissions[Index].Target);
            Client->SeasonMissionClaimed[Index] = (UInt8)atoi(PQgetvalue(Result, Row, 2));
            UpdatedAt[Index] = strtoll(PQgetvalue(Result, Row, 3), NULL, 10);
            break;
        }
    }
    PQclear(Result);
    return true;
#else
    (void)Client;
    return false;
#endif
}

/* Grava numa consulta so as missoes que mudaram. GREATEST: uma gravacao atrasada nunca diminui o progresso */
static Bool SeasonMissionFlush(ClientContextRef Client) {
    if (!Client->SeasonMissionDirtyMask) return true;
#ifdef CABAL_DATABASE_POSTGRESQL
    Char Missions[SEASON_MISSION_MAX_MISSIONS * 12 + 3] = "{", Progress[SEASON_MISSION_MAX_MISSIONS * 12 + 3] = "{";
    size_t MissionLength = 1, ProgressLength = 1;
    for (Int32 Index = 0; Index < kMissionCount; Index++) {
        if (!(Client->SeasonMissionDirtyMask & (1ULL << Index))) continue;
        const Char* Separator = MissionLength > 1 ? "," : "";
        MissionLength += (size_t)snprintf(Missions + MissionLength, sizeof(Missions) - MissionLength, "%s%d",
            Separator, kMissions[Index].MissionID);
        ProgressLength += (size_t)snprintf(Progress + ProgressLength, sizeof(Progress) - ProgressLength, "%s%d",
            Separator, Client->SeasonMissionValue[Index]);
    }
    snprintf(Missions + MissionLength, sizeof(Missions) - MissionLength, "}");
    snprintf(Progress + ProgressLength, sizeof(Progress) - ProgressLength, "}");

    PGconn* DB = SeasonMissionDatabase();
    Bool Ok = false;
    if (DB) {
        Char Character[16], Season[16];
        snprintf(Character, sizeof(Character), "%d", Client->CharacterDatabaseID);
        snprintf(Season, sizeof(Season), "%d", kSeason.SeasonID);
        const char* Values[4] = { Character, Season, Missions, Progress };
        PGresult* Result = PQexecParams(DB,
            "INSERT INTO public.season_mission_progress AS saved (character_id, season_id, mission_id, value) "
            "SELECT $1::int, $2::int, mission, progress FROM unnest($3::int[], $4::int[]) AS changed(mission, progress) "
            "ON CONFLICT (character_id, season_id, mission_id) DO UPDATE SET "
            "value = GREATEST(saved.value, EXCLUDED.value), updated_at = now()",
            4, NULL, Values, NULL, NULL, 0);
        Ok = PQresultStatus(Result) == PGRES_COMMAND_OK;
        if (!Ok) LogMessageFormat(LOG_LEVEL_ERROR, "SEASON_MISSION: save error: %s", PQerrorMessage(DB));
        PQclear(Result);
    }
    if (!Ok) {
        LogMessageFormat(LOG_LEVEL_ERROR, "SEASON_MISSION progress not saved: character=%d", Client->CharacterDatabaseID);
        return false;
    }
    Client->SeasonMissionDirtyMask = 0;
    return true;
#else
    return false;
#endif
}

/* Marca os premios das missoes como recebidos: todos ou nenhum. Nao mexe em updated_at (a missao de login conta por ele) */
static Bool SeasonMissionSaveMissionClaims(ClientContextRef Client, const UInt8 Bits[SEASON_MISSION_MAX_MISSIONS]) {
#ifdef CABAL_DATABASE_POSTGRESQL
    Char Missions[SEASON_MISSION_MAX_MISSIONS * 12 + 3] = "{", Claims[SEASON_MISSION_MAX_MISSIONS * 12 + 3] = "{";
    size_t MissionLength = 1, ClaimLength = 1;
    Int32 Expected = 0;
    for (Int32 Index = 0; Index < kMissionCount; Index++) {
        if (!Bits[Index]) continue;
        const Char* Separator = Expected++ ? "," : "";
        MissionLength += (size_t)snprintf(Missions + MissionLength, sizeof(Missions) - MissionLength, "%s%d",
            Separator, kMissions[Index].MissionID);
        ClaimLength += (size_t)snprintf(Claims + ClaimLength, sizeof(Claims) - ClaimLength, "%s%d", Separator, (Int32)Bits[Index]);
    }
    snprintf(Missions + MissionLength, sizeof(Missions) - MissionLength, "}");
    snprintf(Claims + ClaimLength, sizeof(Claims) - ClaimLength, "}");

    PGconn* DB = SeasonMissionDatabase();
    if (!DB || !Expected) return false;
    PGresult* Result = PQexec(DB, "BEGIN");
    Bool Ok = PQresultStatus(Result) == PGRES_COMMAND_OK;
    PQclear(Result);
    if (!Ok) return false;

    Char Character[16], Season[16];
    snprintf(Character, sizeof(Character), "%d", Client->CharacterDatabaseID);
    snprintf(Season, sizeof(Season), "%d", kSeason.SeasonID);
    const char* Values[4] = { Character, Season, Missions, Claims };
    Result = PQexecParams(DB,
        "UPDATE public.season_mission_progress AS saved SET claimed = (saved.claimed | request.bits)::smallint "
        "FROM unnest($3::int[], $4::int[]) AS request(mission, bits) "
        "WHERE saved.character_id = $1::int AND saved.season_id = $2::int AND saved.mission_id = request.mission "
        "AND (saved.claimed & request.bits) = 0",
        4, NULL, Values, NULL, NULL, 0);
    Ok = PQresultStatus(Result) == PGRES_COMMAND_OK && atoi(PQcmdTuples(Result)) == Expected;
    if (!Ok) LogMessageFormat(LOG_LEVEL_ERROR, "SEASON_MISSION: claim not saved: %s", PQerrorMessage(DB));
    PQclear(Result);

    /* COMMIT de uma transacao com erro volta como sucesso, mas com o comando "ROLLBACK" */
    Result = PQexec(DB, Ok ? "COMMIT" : "ROLLBACK");
    Ok = Ok && PQresultStatus(Result) == PGRES_COMMAND_OK && strcmp(PQcmdStatus(Result), "COMMIT") == 0;
    PQclear(Result);
    return Ok;
#else
    (void)Client; (void)Bits;
    return false;
#endif
}

/* Marca premios da barra de temporada como recebidos e/ou liga o Premium. false = erro ou premio ja recebido */
static Bool SeasonMissionSaveState(ClientContextRef Client, UInt8 Bits, Bool Premium) {
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = SeasonMissionDatabase();
    if (!DB) return false;
    Char Character[16], Season[16], Claims[8];
    snprintf(Character, sizeof(Character), "%d", Client->CharacterDatabaseID);
    snprintf(Season, sizeof(Season), "%d", kSeason.SeasonID);
    snprintf(Claims, sizeof(Claims), "%d", (Int32)Bits);
    const char* Values[4] = { Character, Season, Claims, Premium ? "true" : "false" };
    PGresult* Result = PQexecParams(DB,
        "INSERT INTO public.season_mission_state AS saved (character_id, season_id, claimed, premium) "
        "VALUES ($1::int, $2::int, $3::smallint, $4::boolean) "
        "ON CONFLICT (character_id, season_id) DO UPDATE SET claimed = saved.claimed | EXCLUDED.claimed, "
        "premium = saved.premium OR EXCLUDED.premium, updated_at = now() "
        "WHERE (saved.claimed & EXCLUDED.claimed) = 0",
        4, NULL, Values, NULL, NULL, 0);
    Bool Ok = PQresultStatus(Result) == PGRES_COMMAND_OK && atoi(PQcmdTuples(Result)) == 1;
    if (!Ok) LogMessageFormat(LOG_LEVEL_ERROR, "SEASON_MISSION: state not saved: %s", PQerrorMessage(DB));
    PQclear(Result);
    return Ok;
#else
    (void)Client; (void)Bits; (void)Premium;
    return false;
#endif
}

/* ---------- contagem ---------- */

/* Inicio do "dia" atual: vira as 10:00 de Brasilia, como as missoes do EventPass */
static Int64 SeasonMissionCurrentDay(Void) {
    Int64 Elapsed = (Int64)time(NULL) - SEASON_MISSION_RESET_OFFSET_SECONDS;
    return Elapsed - Elapsed % SEASON_MISSION_DAY_SECONDS + SEASON_MISSION_RESET_OFFSET_SECONDS;
}

/* As missoes contam do inicio ao fim do periodo; no prazo de resgate o progresso ja nao sobe */
static Bool SeasonMissionRunning(Void) {
    Int64 Now = (Int64)time(NULL);
    return kEnabled && Now >= kSeason.StartTime && Now < kSeason.MissionEndTime;
}

static Void SeasonMissionAdd(ClientContextRef Client, Int32 Index, UInt64 Amount) {
    Int32 Target = kMissions[Index].Target, Value = Client->SeasonMissionValue[Index];
    if (!Amount || Value >= Target) return;
    Client->SeasonMissionValue[Index] = Amount >= (UInt64)(Target - Value) ? Target : Value + (Int32)Amount;
    Client->SeasonMissionDirtyMask |= 1ULL << Index;
    Client->SeasonMissionNotifyMask |= 1ULL << Index;
    if (Client->SeasonMissionValue[Index] == Target) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "SEASON_MISSION mission complete: character=%d mission=%d type=%d target=%d",
            Client->CharacterDatabaseID, kMissions[Index].MissionID, kMissions[Index].Type, Target);
    }
}

Void SeasonMissionCount(ClientContextRef Client, UInt32 Type, UInt64 Amount) {
    if (!Client || !Client->SeasonMissionLoaded || !SeasonMissionRunning()) return;
    for (Int32 Index = 0; Index < kMissionCount; Index++) {
        if ((UInt32)kMissions[Index].Type == Type) SeasonMissionAdd(Client, Index, Amount);
    }
}

/* O AP muda em muitos lugares: conta a subida desde a ultima volta */
static Void SeasonMissionCountAP(ServerContextRef Server, ClientContextRef Client, Bool Baseline) {
    RTCharacterRef Character = Server->Runtime ? RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity) : NULL;
    if (!Character) return;
    Int64 Point = (Int64)Character->Info.Ability.Point;
    if (!Baseline && Point > Client->SeasonMissionLastAP) {
        SeasonMissionCount(Client, EVENT_PASS_MISSION_GAIN_AP, (UInt64)(Point - Client->SeasonMissionLastAP));
    }
    Client->SeasonMissionLastAP = Point;
}

static Void SeasonMissionClear(ClientContextRef Client) {
    Client->SeasonMissionLoaded = false;
    Client->SeasonMissionReady = false;
    Client->SeasonMissionPremium = false;
    Client->SeasonMissionSeasonClaimed = 0;
    Client->SeasonMissionDirtyMask = 0;
    Client->SeasonMissionNotifyMask = 0;
    memset(Client->SeasonMissionValue, 0, sizeof(Client->SeasonMissionValue));
    memset(Client->SeasonMissionClaimed, 0, sizeof(Client->SeasonMissionClaimed));
}

/* Le o progresso salvo e conta o login do dia nas missoes que ainda nao o contaram */
static Bool SeasonMissionStart(ServerContextRef Server, ClientContextRef Client) {
    Int64 UpdatedAt[SEASON_MISSION_MAX_MISSIONS];
    SeasonMissionClear(Client);
    if (!SeasonMissionReadProgress(Client, UpdatedAt)) {
        SeasonMissionClear(Client);
        LogMessageFormat(LOG_LEVEL_ERROR, "SEASON_MISSION progress not readable, retrying: character=%d", Client->CharacterDatabaseID);
        return false;
    }
    Client->SeasonMissionLoaded = true;
    SeasonMissionCountAP(Server, Client, true);
    Client->SeasonMissionLoginDay = SeasonMissionCurrentDay();
    for (Int32 Index = 0; SeasonMissionRunning() && Index < kMissionCount; Index++) {
        if (kMissions[Index].Type == EVENT_PASS_MISSION_LOGIN && UpdatedAt[Index] < Client->SeasonMissionLoginDay) SeasonMissionAdd(Client, Index, 1);
    }
    return true;
}

/* ---------- envio ---------- */

/* SocketSend desconecta quando o pacote nao cabe no buffer de envio */
static Bool SeasonMissionFits(SocketConnectionRef Connection, Int32 Length) {
    return Length <= SOCKET_MAX_PACKET_SIZE - (Int32)Connection->WriteBufferOffset;
}

static Void SeasonMissionSendList(ServerContextRef Server, ClientContextRef Client) {
    SeasonMissionListPacket* Packet = (SeasonMissionListPacket*)_PacketInit((Int32)sizeof(SeasonMissionListPacket), false);
    Packet->Command = SEASON_MISSION_OPCODE_LIST;
    Packet->Seasons[0] = kSeason;
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

static Int32 SeasonMissionDefinitionsLength(Void) {
    return (Int32)(sizeof(SeasonMissionDefinitionsPacket) + sizeof(SeasonMissionMissionWire) * (size_t)kMissionCount);
}

static Void SeasonMissionSendDefinitions(ServerContextRef Server, ClientContextRef Client) {
    SeasonMissionDefinitionsPacket* Packet = (SeasonMissionDefinitionsPacket*)_PacketInit(SeasonMissionDefinitionsLength(), false);
    Packet->Command = SEASON_MISSION_OPCODE_DEFINITIONS;
    Packet->Season = kSeason;
    Packet->MissionCount = kMissionCount;
    memcpy(Packet->Missions, kMissions, sizeof(SeasonMissionMissionWire) * (size_t)kMissionCount);
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

static Int32 SeasonMissionProgressLength(Void) {
    return (Int32)(sizeof(SeasonMissionProgressPacket) + sizeof(SeasonMissionProgressWire) * (size_t)kMissionCount);
}

static Void SeasonMissionWriteProgress(ClientContextRef Client, Int32 Index, SeasonMissionProgressWire* Out) {
    Out->Key = kSeason.Key;
    Out->SeasonID = kSeason.SeasonID;
    Out->MissionID = kMissions[Index].MissionID;
    Out->Value = Client->SeasonMissionValue[Index];
    for (Int32 Bit = 0; Bit < SEASON_MISSION_PAGE_REWARD_COUNT; Bit++) {
        Out->Claimed[Bit] = (UInt8)((Client->SeasonMissionClaimed[Index] >> Bit) & 1);
    }
}

/* O cliente calcula a porcentagem pelas missoes desta lista: vao todas, inclusive as zeradas */
static Void SeasonMissionSendProgress(ServerContextRef Server, ClientContextRef Client) {
    SeasonMissionProgressPacket* Packet = (SeasonMissionProgressPacket*)_PacketInit(SeasonMissionProgressLength(), false);
    Packet->Command = SEASON_MISSION_OPCODE_PROGRESS;
    Packet->State.Key = kSeason.Key;
    Packet->State.SeasonID = kSeason.SeasonID;
    Packet->State.Premium = Client->SeasonMissionPremium ? 1 : 0;
    for (Int32 Bit = 0; Bit < SEASON_MISSION_SEASON_REWARD_COUNT; Bit++) {
        Packet->State.Claimed[Bit] = (UInt8)((Client->SeasonMissionSeasonClaimed >> Bit) & 1);
    }
    Packet->MissionCount = kMissionCount;
    for (Int32 Index = 0; Index < kMissionCount; Index++) SeasonMissionWriteProgress(Client, Index, &Packet->Missions[Index]);
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
    Client->SeasonMissionNotifyMask = 0;
    Client->SeasonMissionReady = true;
}

/* S2C 3122: uma missao por pacote; o que nao couber no buffer fica para a proxima volta */
static Void SeasonMissionSendChanges(ServerContextRef Server, ClientContextRef Client) {
    for (Int32 Index = 0; Index < kMissionCount && Client->SeasonMissionNotifyMask; Index++) {
        UInt64 Bit = 1ULL << Index;
        if (!(Client->SeasonMissionNotifyMask & Bit)) continue;
        if (!SeasonMissionFits(Client->Connection, (Int32)sizeof(SeasonMissionChangePacket))) return;
        SeasonMissionChangePacket* Packet = (SeasonMissionChangePacket*)_PacketInit((Int32)sizeof(SeasonMissionChangePacket), false);
        Packet->Command = SEASON_MISSION_OPCODE_CHANGE;
        SeasonMissionWriteProgress(Client, Index, &Packet->Mission);
        SocketSend(Server->ClientSocket, Client->Connection, Packet);
        Client->SeasonMissionNotifyMask &= ~Bit;
    }
}

Void SeasonMissionOnCharacterLogin(ServerContextRef Server, ClientContextRef Client) {
    if (!Client) return;
    SeasonMissionClear(Client);
    Client->SeasonMissionPending = 0;
    if (!Server || !SeasonMissionVisible()) return;
    Timestamp Now = GetMonotonicMilliseconds();
    Bool Started = SeasonMissionStart(Server, Client);
    Client->SeasonMissionPending = SEASON_MISSION_SEND_LIST;
    Client->SeasonMissionSendTimestamp = Now + SEASON_MISSION_LOGIN_DELAY_MS;
    Client->SeasonMissionNotifyTimestamp = Now;
    Client->SeasonMissionFlushTimestamp = Now + (Started ? SEASON_MISSION_FLUSH_MS : SEASON_MISSION_RETRY_MS);
}

Void SeasonMissionOnCharacterLeave(ServerContextRef Server, ClientContextRef Client) {
    if (!Server || !Client) return;
    if (Client->SeasonMissionLoaded) {
        SeasonMissionCountAP(Server, Client, false);
        SeasonMissionFlush(Client);
    }
    SeasonMissionClear(Client);
    Client->SeasonMissionPending = 0;
}

Void SeasonMissionRequest(ClientContextRef Client, Int32 Key, Int32 SeasonID, UInt8 SendMask) {
    if (!Client || !SeasonMissionVisible() || Key != kSeason.Key || SeasonID != kSeason.SeasonID) return;
    Client->SeasonMissionPending |= SendMask;
}

/* ---------- resgate ---------- */

/* Coloca o premio no slot pedido: vazio, ou pilha do mesmo item onde a quantidade inteira caiba */
static Bool SeasonMissionPlaceReward(RTRuntimeRef Runtime, RTCharacterRef Character, const SeasonMissionRewardWire* Reward, UInt16 SlotIndex) {
    if (SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) return false;
    RTItemDataRef Item = RTRuntimeGetItemDataByIndex(Runtime, (Int32)((UInt32)Reward->ItemID & RUNTIME_ITEM_MASK_INDEX));
    if (!Item) return false;

    struct _RTItemSlot New;
    memset(&New, 0, sizeof(New));
    New.SlotIndex = SlotIndex;
    New.Item.Serial = Reward->ItemID;
    New.ItemOptions = RTItemNormalizeOptions(Item, Reward->ItemOptions);
    New.ItemDuration.Serial = Reward->Duration > 0 ? RTItemDurationWord(Reward->Duration, 0) : 0;

    RTItemSlotRef Existing = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex);
    if (!Existing) return RTInventorySetSlot(Runtime, &Character->InventoryInfo, &New);
    return Item->MaxStackSize > 1 && Existing->Item.Serial == New.Item.Serial &&
        Existing->ItemDuration.Serial == New.ItemDuration.Serial && RTItemMergeStackOptions(Item, &New, Existing) &&
        RTItemGetStackCount(Item->ItemType, New.ItemOptions) == 0;
}

/* Marco da barra de temporada (4 por faixa): 25%, 50%, 75% e 100% das missoes completas */
static Bool SeasonMissionSeasonRewardUnlocked(ClientContextRef Client, Int32 RewardIndex) {
    Int32 Completed = 0;
    for (Int32 Index = 0; Index < kMissionCount; Index++) {
        if (Client->SeasonMissionValue[Index] >= kMissions[Index].Target) Completed++;
    }
    return Completed * 4 >= kMissionCount * (RewardIndex % 4 + 1);
}

/* Valida e coloca no inventario todos os premios do pedido, juntando em MissionBits/SeasonBits o que sera marcado como recebido.
 * Devolve o motivo da recusa ou NULL */
static const Char* SeasonMissionPlaceClaims(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character, Bool Missions,
    const UInt8* Entries, Int32 Count, UInt16* Slots, UInt8* MissionBits, UInt8* SeasonBits) {
    for (Int32 Entry = 0; Entry < Count; Entry++) {
        const SeasonMissionRewardWire* Reward = NULL;
        Int32 Key, SeasonID, RewardIndex;
        if (Missions) {
            const SeasonMissionMissionClaimWire* Claim = (const SeasonMissionMissionClaimWire*)Entries + Entry;
            Key = Claim->Key;
            SeasonID = Claim->SeasonID;
            RewardIndex = Claim->RewardIndex;
            Slots[Entry] = Claim->SlotIndex;
            Int32 Mission = 0;
            while (Mission < kMissionCount && kMissions[Mission].MissionID != Claim->MissionID) Mission++;
            if (Mission >= kMissionCount || RewardIndex >= SEASON_MISSION_PAGE_REWARD_COUNT) return "unknown_reward";
            if (Client->SeasonMissionValue[Mission] < kMissions[Mission].Target) return "not_completed";
            if (RewardIndex > 0 && !Client->SeasonMissionPremium) return "not_premium";
            UInt8 Bit = (UInt8)(1U << RewardIndex);
            if ((Client->SeasonMissionClaimed[Mission] | MissionBits[Mission]) & Bit) return "already_claimed";
            MissionBits[Mission] |= Bit;
            Reward = &kMissions[Mission].Rewards[RewardIndex];
        } else {
            const SeasonMissionSeasonClaimWire* Claim = (const SeasonMissionSeasonClaimWire*)Entries + Entry;
            Key = Claim->Key;
            SeasonID = Claim->SeasonID;
            RewardIndex = Claim->RewardIndex;
            Slots[Entry] = Claim->SlotIndex;
            if (RewardIndex >= SEASON_MISSION_SEASON_REWARD_COUNT) return "unknown_reward";
            if (!SeasonMissionSeasonRewardUnlocked(Client, RewardIndex)) return "not_completed";
            if (RewardIndex >= 4 && !Client->SeasonMissionPremium) return "not_premium";
            UInt8 Bit = (UInt8)(1U << RewardIndex);
            if ((Client->SeasonMissionSeasonClaimed | *SeasonBits) & Bit) return "already_claimed";
            *SeasonBits |= Bit;
            Reward = &kSeason.Rewards[RewardIndex];
        }
        if (Key != kSeason.Key || SeasonID != kSeason.SeasonID) return "season";
        if (!Reward->ItemID) return "no_item";
        if (!SeasonMissionPlaceReward(Runtime, Character, Reward, Slots[Entry])) return "inventory";
    }
    return NULL;
}

static Void SeasonMissionSendClaimResult(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Bool Missions,
    Bool Success, const UInt16* Slots, Int32 Count) {
    Int32 Length = (Int32)(sizeof(SeasonMissionClaimPacket) + sizeof(SeasonMissionItemWire) * (size_t)Count);
    SeasonMissionClaimPacket* Packet = (SeasonMissionClaimPacket*)_PacketInit(Length, false);
    Packet->Command = Missions ? SEASON_MISSION_OPCODE_CLAIM_MISSIONS : SEASON_MISSION_OPCODE_CLAIM_SEASON;
    Packet->Success = Success ? 1 : 0;
    Packet->ItemCount = Count;
    for (Int32 Index = 0; Index < Count; Index++) {
        /* O cliente troca o conteudo do slot: vai o estado final, ja com a pilha somada */
        RTItemSlotRef Slot = RTInventoryGetSlot(Server->Runtime, &Character->InventoryInfo, Slots[Index]);
        Packet->Items[Index].ItemID = Slot->Item.Serial;
        Packet->Items[Index].ItemOptions = Slot->ItemOptions;
        Packet->Items[Index].SlotIndex = Slots[Index];
        Packet->Items[Index].ItemDuration = (UInt32)Slot->ItemDuration.Serial;
    }
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

/* No sucesso o cliente marca como recebido tudo o que pediu, sem olhar a resposta: ou entrega o pedido inteiro, ou nada */
Void SeasonMissionClaim(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Bool Missions,
    const UInt8* Entries, Int32 EntriesLength, Int32 Count) {
    static struct _RTCharacterInventoryInfo InventoryBackup;
    UInt16 Slots[SEASON_MISSION_MAX_CLAIMS];
    UInt8 MissionBits[SEASON_MISSION_MAX_MISSIONS] = { 0 };
    UInt8 SeasonBits = 0;
    const Char* Kind = Missions ? "missions" : "season";
    Int32 EntrySize = (Int32)(Missions ? sizeof(SeasonMissionMissionClaimWire) : sizeof(SeasonMissionSeasonClaimWire));

    /* "Receber Todos" manda sempre os dois pedidos, mesmo vazios */
    if (Count == 0 && EntriesLength == 0) {
        SeasonMissionSendClaimResult(Server, Client, Character, Missions, true, NULL, 0);
        return;
    }

    const Char* Refused = NULL;
    if (Count < 1 || Count > SEASON_MISSION_MAX_CLAIMS || EntriesLength != Count * EntrySize) Refused = "size";
    else if (!SeasonMissionVisible()) Refused = "closed";
    else if (!Client->SeasonMissionLoaded) Refused = "not_loaded";
    else if (!SeasonMissionFlush(Client)) Refused = "database"; /* a linha da missao precisa existir antes de marcar o premio */
    if (!Refused) {
        memcpy(&InventoryBackup, &Character->InventoryInfo, sizeof(InventoryBackup));
        Refused = SeasonMissionPlaceClaims(Server->Runtime, Client, Character, Missions, Entries, Count, Slots, MissionBits, &SeasonBits);
        if (!Refused && !(Missions ? SeasonMissionSaveMissionClaims(Client, MissionBits) : SeasonMissionSaveState(Client, SeasonBits, false))) {
            Refused = "database";
        }
        if (Refused) memcpy(&Character->InventoryInfo, &InventoryBackup, sizeof(InventoryBackup));
    }
    if (Refused) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "SEASON_MISSION claim refused: character=%d kind=%s count=%d reason=%s",
            Client->CharacterDatabaseID, Kind, Count, Refused);
        SeasonMissionSendClaimResult(Server, Client, Character, Missions, false, NULL, 0);
        Client->SeasonMissionPending |= SEASON_MISSION_SEND_PROGRESS;
        return;
    }

    for (Int32 Index = 0; Index < kMissionCount; Index++) Client->SeasonMissionClaimed[Index] |= MissionBits[Index];
    Client->SeasonMissionSeasonClaimed |= SeasonBits;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    for (Int32 Index = 0; Index < Count; Index++) {
        RTItemSlotRef Slot = RTInventoryGetSlot(Server->Runtime, &Character->InventoryInfo, Slots[Index]);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "SEASON_MISSION claim ok: character=%d kind=%s slot=%u item=%llu options=%llu",
            Client->CharacterDatabaseID, Kind, (unsigned)Slots[Index], (unsigned long long)Slot->Item.Serial,
            (unsigned long long)Slot->ItemOptions);
    }
    SeasonMissionSendClaimResult(Server, Client, Character, Missions, true, Slots, Count);
}

/* ---------- compra do Premium ---------- */

/* Gems da conta (editor_account_balances.force_gems), a mesma moeda da Loja Cash (OnGetCashBalance.c) */
extern Bool WalletSpendGems(Int32 AccountID, UInt64 Amount, UInt64* Balance);
extern Bool WalletAddGems(Int32 AccountID, UInt64 Amount, UInt64* Balance);

/* Resultados do S2C 2569 servico 43 (receptor EP42 0x140205D58): 0 liga o Premium no cliente, 3 = Gems insuficientes (msg 1759),
 * 49 = falha na compra (msg 2600) */
#define SEASON_MISSION_BUY_OK     0
#define SEASON_MISSION_BUY_GEMS   3
#define SEASON_MISSION_BUY_FAILED 49

static Void SeasonMissionReplyPremium(ServerContextRef Server, ClientContextRef Client, Int32 Result, UInt64 Gems) {
    S2C_DATA_PURCHASE_PREMIUM_SERVICE* Response = PacketInit(S2C_DATA_PURCHASE_PREMIUM_SERVICE);
    Response->Command = S2C_OVERLORD_MASTERY_RESET;
    Response->Result = Result;
    Response->ServiceType = SEASON_MISSION_PREMIUM_SERVICE;
    Response->ForceGemCount = Gems > 0x7fffffffULL ? 0x7fffffff : (Int32)Gems;
    SocketSend(Server->ClientSocket, Client->Connection, Response);
}

Void SeasonMissionPremiumBuy(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 SeasonID) {
    UInt64 Gems = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];
    if (!SeasonMissionVisible() || SeasonID != kSeason.SeasonID || !Client->SeasonMissionLoaded) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "SEASON_MISSION premium refused: character=%d season=%d reason=closed",
            Client->CharacterDatabaseID, SeasonID);
        SeasonMissionReplyPremium(Server, Client, SEASON_MISSION_BUY_FAILED, Gems);
        return;
    }
    if (Client->SeasonMissionPremium) {
        /* Ja comprado: so confirma, sem cobrar de novo */
        SeasonMissionReplyPremium(Server, Client, SEASON_MISSION_BUY_OK, Gems);
        return;
    }

    UInt64 Price = (UInt64)kSeason.PremiumPrice, Balance = 0;
    if (!WalletSpendGems(Client->Account.AccountID, Price, &Balance)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "SEASON_MISSION premium refused: account=%d price=%llu reason=gems",
            Client->Account.AccountID, (unsigned long long)Price);
        SeasonMissionReplyPremium(Server, Client, SEASON_MISSION_BUY_GEMS, Gems);
        return;
    }
    Bool Saved = SeasonMissionSaveState(Client, 0, true);
    if (!Saved) {
        UInt64 Back = 0;
        Bool Refunded = WalletAddGems(Client->Account.AccountID, Price, &Back);
        if (Refunded) Balance = Back;
        LogMessageFormat(LOG_LEVEL_ERROR, "SEASON_MISSION premium not saved: account=%d character=%d price=%llu refunded=%d",
            Client->Account.AccountID, Client->CharacterDatabaseID, (unsigned long long)Price, Refunded ? 1 : 0);
    }
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = Balance;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    if (Saved) {
        Client->SeasonMissionPremium = true;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "SEASON_MISSION premium bought: account=%d character=%d season=%d price=%llu gems_left=%llu",
            Client->Account.AccountID, Client->CharacterDatabaseID, kSeason.SeasonID, (unsigned long long)Price,
            (unsigned long long)Balance);
    }
    SeasonMissionReplyPremium(Server, Client, Saved ? SEASON_MISSION_BUY_OK : SEASON_MISSION_BUY_FAILED, Balance);
}

/* ---------- entrega do que sobrou no fim da temporada ---------- */

#ifdef CABAL_DATABASE_POSTGRESQL
/* Tabela de premios enviada ao banco como arrays: 3 por missao e os da barra de temporada (mission_id 0) */
enum {
    SEASON_REWARD_MISSION,
    SEASON_REWARD_NEEDED,    /* alvo da missao, ou missoes completas que o marco da barra pede */
    SEASON_REWARD_BIT,
    SEASON_REWARD_PREMIUM,
    SEASON_REWARD_ITEM,      /* 0 = sem premio (a linha ainda serve para contar as missoes completas) */
    SEASON_REWARD_AMOUNT,
    SEASON_REWARD_DURATION,
    SEASON_REWARD_STACK,     /* maior pilha do item; 0 = nao juntar com outros premios */
    SEASON_REWARD_COLUMNS
};

#define SEASON_REWARD_ROWS_MAX (SEASON_MISSION_MAX_MISSIONS * SEASON_MISSION_PAGE_REWARD_COUNT + SEASON_MISSION_SEASON_REWARD_COUNT)

typedef struct {
    Int32 Count;
    size_t Length[SEASON_REWARD_COLUMNS];
    Char Text[SEASON_REWARD_COLUMNS][SEASON_REWARD_ROWS_MAX * 21 + 3];
} SeasonMissionRewardTable;

static Void SeasonMissionRewardTableAdd(RTRuntimeRef Runtime, SeasonMissionRewardTable* Table, Int32 MissionID, Int32 Needed,
    Int32 RewardIndex, Bool Premium, const SeasonMissionRewardWire* Reward) {
    RTItemDataRef Item = Reward->ItemID ? RTRuntimeGetItemDataByIndex(Runtime, (Int32)((UInt32)Reward->ItemID & RUNTIME_ITEM_MASK_INDEX)) : NULL;
    if (Reward->ItemID && !Item) {
        LogMessageFormat(LOG_LEVEL_ERROR, "SEASON_MISSION delivery: unknown item=%llu mission=%d reward=%d",
            (unsigned long long)Reward->ItemID, MissionID, RewardIndex);
    }
    /* So junta quando as opcoes do item sao a propria quantidade */
    Int64 Stack = 0;
    if (Item && Item->MaxStackSize > 1 && !RTItemTypeHasEventCount(Item->ItemType) &&
        RTItemNormalizeOptions(Item, Reward->ItemOptions) == Reward->ItemOptions) {
        Stack = (Int64)RTItemStackCountLimit(Item);
        if ((Int64)Reward->ItemOptions > Stack) Stack = 0;
    }

    Int64 Values[SEASON_REWARD_COLUMNS];
    Values[SEASON_REWARD_MISSION] = MissionID;
    Values[SEASON_REWARD_NEEDED] = Needed;
    Values[SEASON_REWARD_BIT] = 1LL << RewardIndex;
    Values[SEASON_REWARD_PREMIUM] = Premium ? 1 : 0;
    Values[SEASON_REWARD_ITEM] = Item ? (Int64)Reward->ItemID : 0;
    Values[SEASON_REWARD_AMOUNT] = (Int64)Reward->ItemOptions;
    Values[SEASON_REWARD_DURATION] = Reward->Duration > 0 ? Reward->Duration : 31; /* 31 = permanente no Inventario Cash */
    Values[SEASON_REWARD_STACK] = Stack;
    for (Int32 Column = 0; Column < SEASON_REWARD_COLUMNS; Column++) {
        Table->Length[Column] += (size_t)snprintf(Table->Text[Column] + Table->Length[Column],
            sizeof(Table->Text[Column]) - Table->Length[Column], "%c%lld", Table->Count ? ',' : '{', (long long)Values[Column]);
    }
    Table->Count++;
}

static Bool SeasonMissionCommand(PGconn* DB, const Char* Query, const Char* ExpectedStatus) {
    PGresult* Result = PQexec(DB, Query);
    Bool Ok = PQresultStatus(Result) == PGRES_COMMAND_OK && strcmp(PQcmdStatus(Result), ExpectedStatus) == 0;
    if (!Ok) LogMessageFormat(LOG_LEVEL_ERROR, "SEASON_MISSION: %s error: %s", ExpectedStatus, PQerrorMessage(DB));
    PQclear(Result);
    return Ok;
}

/* Acha em todos os personagens (conectados ou nao) os premios conquistados e nao resgatados, marca como recebidos e poe no Inventario
 * Cash, com um correio de aviso. E uma consulta so: entrega e marcacao valem juntas, e rodar de novo nao entrega nada em dobro */
static Bool SeasonMissionDeliverUnclaimed(ServerContextRef Server) {
    static SeasonMissionRewardTable Table;
    memset(&Table, 0, sizeof(Table));
    for (Int32 Index = 0; Index < kMissionCount; Index++) {
        for (Int32 Reward = 0; Reward < SEASON_MISSION_PAGE_REWARD_COUNT; Reward++) {
            SeasonMissionRewardTableAdd(Server->Runtime, &Table, kMissions[Index].MissionID, kMissions[Index].Target, Reward,
                Reward > 0, &kMissions[Index].Rewards[Reward]);
        }
    }
    for (Int32 Reward = 0; Reward < SEASON_MISSION_SEASON_REWARD_COUNT; Reward++) {
        /* Mesma conta de SeasonMissionSeasonRewardUnlocked, arredondada para cima */
        Int32 Needed = (kMissionCount * (Reward % 4 + 1) + 3) / 4;
        SeasonMissionRewardTableAdd(Server->Runtime, &Table, 0, Needed, Reward, Reward >= 4, &kSeason.Rewards[Reward]);
    }

    Char Season[16], Lock[96], Body[320];
    snprintf(Season, sizeof(Season), "%d", kSeason.SeasonID);
    snprintf(Body, sizeof(Body), "A %s terminou. Os prêmios que você conquistou e não resgatou estão no Inventário Cash.", kSeason.Name);
    const char* Values[SEASON_REWARD_COLUMNS + 3];
    Values[0] = Season;
    for (Int32 Column = 0; Column < SEASON_REWARD_COLUMNS; Column++) {
        snprintf(Table.Text[Column] + Table.Length[Column], sizeof(Table.Text[Column]) - Table.Length[Column], "}");
        Values[Column + 1] = Table.Text[Column];
    }
    Values[SEASON_REWARD_COLUMNS + 1] = "Premios da Temporada";
    Values[SEASON_REWARD_COLUMNS + 2] = Body;

    PGconn* DB = SeasonMissionDatabase();
    if (!DB || !SeasonMissionCommand(DB, "BEGIN", "BEGIN")) return false;

    /* Todos os canais chegam aqui juntos: um por vez, e os seguintes ja encontram tudo marcado */
    snprintf(Lock, sizeof(Lock), "SELECT pg_advisory_xact_lock(%d, %d)", SEASON_MISSION_OPCODE_LIST, kSeason.SeasonID);
    PGresult* Result = PQexec(DB, Lock);
    Bool Ok = PQresultStatus(Result) == PGRES_TUPLES_OK;
    PQclear(Result);

    Int32 Characters = 0, Items = 0;
    if (Ok) {
        Result = PQexecParams(DB,
            "WITH reward AS MATERIALIZED ("
            "  SELECT mission_id, needed, claim_bit, premium <> 0 AS premium, item, amount, duration, stack "
            "  FROM unnest($2::int[], $3::int[], $4::int[], $5::int[], $6::bigint[], $7::bigint[], $8::int[], $9::bigint[]) "
            "    AS r(mission_id, needed, claim_bit, premium, item, amount, duration, stack)"
            "), completed AS ("
            "  SELECT p.character_id, count(*) AS missions FROM public.season_mission_progress p "
            "  JOIN (SELECT DISTINCT mission_id, needed FROM reward WHERE mission_id > 0) m ON m.mission_id = p.mission_id "
            "  WHERE p.season_id = $1::int AND p.value >= m.needed GROUP BY p.character_id"
            "), earned AS MATERIALIZED ("
            "  SELECT p.character_id, r.mission_id, r.claim_bit, r.item, r.amount, r.duration, r.stack "
            "  FROM public.season_mission_progress p JOIN reward r ON r.mission_id = p.mission_id "
            "  LEFT JOIN public.season_mission_state s ON s.character_id = p.character_id AND s.season_id = p.season_id "
            "  WHERE p.season_id = $1::int AND p.value >= r.needed AND r.item <> 0 AND (p.claimed & r.claim_bit) = 0 "
            "    AND (NOT r.premium OR COALESCE(s.premium, false)) "
            "  UNION ALL "
            "  SELECT c.character_id, r.mission_id, r.claim_bit, r.item, r.amount, r.duration, r.stack "
            "  FROM completed c JOIN reward r ON r.mission_id = 0 AND c.missions >= r.needed "
            "  LEFT JOIN public.season_mission_state s ON s.character_id = c.character_id AND s.season_id = $1::int "
            "  WHERE r.item <> 0 AND (COALESCE(s.claimed, 0) & r.claim_bit) = 0 AND (NOT r.premium OR COALESCE(s.premium, false))"
            "), marked_missions AS ("
            "  UPDATE public.season_mission_progress p SET claimed = (p.claimed | e.bits)::smallint "
            "  FROM (SELECT character_id, mission_id, bit_or(claim_bit) AS bits FROM earned WHERE mission_id > 0 GROUP BY character_id, mission_id) e "
            "  WHERE p.character_id = e.character_id AND p.season_id = $1::int AND p.mission_id = e.mission_id"
            "), marked_season AS ("
            "  INSERT INTO public.season_mission_state AS saved (character_id, season_id, claimed) "
            "  SELECT character_id, $1::int, bit_or(claim_bit)::smallint FROM earned WHERE mission_id = 0 GROUP BY character_id "
            "  ON CONFLICT (character_id, season_id) DO UPDATE SET claimed = saved.claimed | EXCLUDED.claimed, updated_at = now()"
            "), delivered AS ("
            "  INSERT INTO public.character_cash_item (character_id, item, item_options, duration_index, days) "
            "  SELECT t.character_id, t.item, LEAST(t.stack, t.amount - t.stack * part.n), t.duration, 0 "
            "  FROM (SELECT character_id, item, duration, stack, sum(amount)::bigint AS amount FROM earned WHERE stack > 0 "
            "    GROUP BY character_id, item, duration, stack) t "
            "  CROSS JOIN LATERAL generate_series(0::bigint, (t.amount - 1) / t.stack) AS part(n) "
            "  UNION ALL SELECT character_id, item, amount, duration, 0 FROM earned WHERE stack = 0 "
            "  RETURNING character_id"
            "), notified AS ("
            "  INSERT INTO public.character_mail (sender_id, sender_name, recipient_id, title, body) "
            "  SELECT 0, 'GM', e.character_id, $10::text, $11::text FROM (SELECT DISTINCT character_id FROM earned) e "
            "  WHERE (SELECT count(*) FROM public.character_mail m WHERE m.recipient_id = e.character_id AND NOT m.deleted "
            "    AND m.sent_at >= now() - interval '90 days') < 100"
            ") SELECT count(DISTINCT character_id), count(*) FROM delivered",
            SEASON_REWARD_COLUMNS + 3, NULL, Values, NULL, NULL, 0);
        Ok = PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1;
        if (Ok) {
            Characters = atoi(PQgetvalue(Result, 0, 0));
            Items = atoi(PQgetvalue(Result, 0, 1));
        } else {
            LogMessageFormat(LOG_LEVEL_ERROR, "SEASON_MISSION delivery error: %s", PQerrorMessage(DB));
        }
        PQclear(Result);
    }
    if (!Ok) {
        SeasonMissionCommand(DB, "ROLLBACK", "ROLLBACK");
        return false;
    }
    if (!SeasonMissionCommand(DB, "COMMIT", "COMMIT")) return false;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "SEASON_MISSION unclaimed rewards delivered: season=%d characters=%d items=%d",
        kSeason.SeasonID, Characters, Items);
    return true;
}
#else
static Bool SeasonMissionDeliverUnclaimed(ServerContextRef Server) { (void)Server; return true; }
#endif

/* Uma vez por processo, depois do prazo de resgate. A espera deixa os outros canais gravarem o progresso e terminarem os resgates */
static Void SeasonMissionDeliverAfterEnd(ServerContextRef Server, Timestamp Now) {
    static Bool Delivered = false;
    static Timestamp NextAttempt = 0;
    if (Delivered || Now < NextAttempt || (Int64)time(NULL) < kSeason.ClaimEndTime + SEASON_MISSION_DELIVERY_DELAY_SECONDS) return;
    Delivered = SeasonMissionDeliverUnclaimed(Server);
    if (!Delivered) NextAttempt = Now + SEASON_MISSION_DELIVERY_RETRY_MS;
}

Void SeasonMissionUpdate(ServerContextRef Server) {
    if (!kEnabled || !Server || !Server->ClientSocket) return;
    Timestamp Now = GetMonotonicMilliseconds();
    SeasonMissionDeliverAfterEnd(Server, Now);
    Bool Visible = SeasonMissionVisible();
    Int64 Today = SeasonMissionCurrentDay();
    for (Int32 ConnectionIndex = 0; ConnectionIndex < Server->ClientSocket->Connections.Count; ConnectionIndex += 1) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, ConnectionIndex);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client) continue;
        if ((Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) || Client->CharacterDatabaseID < 1 ||
            Client->CharacterEntity.Serial < 1) {
            Client->SeasonMissionPending = 0; /* o progresso e gravado pelo SeasonMissionOnCharacterLeave */
            continue;
        }

        Bool Periodic = Now >= Client->SeasonMissionFlushTimestamp;
        if (Periodic) Client->SeasonMissionFlushTimestamp = Now + SEASON_MISSION_FLUSH_MS;
        if (!Client->SeasonMissionLoaded) {
            if (Visible && Periodic) SeasonMissionStart(Server, Client);
            if (!Client->SeasonMissionLoaded) continue;
        }
        SeasonMissionCountAP(Server, Client, false);
        if (Today > Client->SeasonMissionLoginDay) {
            /* Virou o dia com o personagem no mundo: conta o login do dia novo */
            Client->SeasonMissionLoginDay = Today;
            SeasonMissionCount(Client, EVENT_PASS_MISSION_LOGIN, 1);
        }
        if (Periodic) SeasonMissionFlush(Client);

        if (!Visible) {
            Client->SeasonMissionPending = 0;
            continue;
        }
        if (Now < Client->SeasonMissionSendTimestamp) continue;

        /* O que nao couber no buffer fica marcado para a proxima volta; a ordem lista, definicoes, progresso e mantida */
        if (Client->SeasonMissionPending & SEASON_MISSION_SEND_LIST) {
            if (!SeasonMissionFits(Connection, (Int32)sizeof(SeasonMissionListPacket))) continue;
            SeasonMissionSendList(Server, Client);
            Client->SeasonMissionPending &= (UInt8)~SEASON_MISSION_SEND_LIST;
            LogMessageFormat(LOG_LEVEL_CONNECTION, "SEASON_MISSION list sent: character=%d season=%d",
                Client->CharacterDatabaseID, kSeason.SeasonID);
        }
        if (Client->SeasonMissionPending & SEASON_MISSION_SEND_DEFINITIONS) {
            if (!SeasonMissionFits(Connection, SeasonMissionDefinitionsLength())) continue;
            SeasonMissionSendDefinitions(Server, Client);
            Client->SeasonMissionPending &= (UInt8)~SEASON_MISSION_SEND_DEFINITIONS;
            LogMessageFormat(LOG_LEVEL_CONNECTION, "SEASON_MISSION definitions sent: character=%d missions=%d",
                Client->CharacterDatabaseID, kMissionCount);
        }
        if (Client->SeasonMissionPending & SEASON_MISSION_SEND_PROGRESS) {
            if (!SeasonMissionFits(Connection, SeasonMissionProgressLength())) continue;
            SeasonMissionSendProgress(Server, Client);
            Client->SeasonMissionPending &= (UInt8)~SEASON_MISSION_SEND_PROGRESS;
            LogMessageFormat(LOG_LEVEL_CONNECTION, "SEASON_MISSION progress sent: character=%d", Client->CharacterDatabaseID);
        }

        /* O cliente redesenha a janela a cada 3122: no maximo uma leva por segundo */
        if (Client->SeasonMissionReady && Client->SeasonMissionNotifyMask && Now >= Client->SeasonMissionNotifyTimestamp) {
            SeasonMissionSendChanges(Server, Client);
            Client->SeasonMissionNotifyTimestamp = Now + SEASON_MISSION_NOTIFY_MS;
        }
    }
}
