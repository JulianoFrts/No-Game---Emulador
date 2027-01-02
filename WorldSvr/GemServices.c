#include "GemServices.h"
#include "ClientProtocol.h"
#include "DailyDungeon.h"
#include "DatabaseConnection.h"
#include "ForceGemPrices.h"
#include "NationWar.h"
#include "Server.h"
#include <stdlib.h>
#include <string.h>

#define GEM_TELEPORT_DURATION 17 /* indice de duracao do cliente: 43200 min */
#define GEM_TELEPORT_SECONDS (30 * 86400)
#define GEM_POINT_DURATION 5 /* indice de duracao do cliente: 300 min */
#define GEM_POINT_SECONDS (300 * 60)
#define GEM_POINT_MAX_DISTANCE 5 /* folga entre a posicao do cliente e a do servidor */
#define GEM_MEMBER_TIMEOUT_MS 10000

enum { GEM_REVIVE_NORMAL = 0, GEM_REVIVE_FULL = 1, GEM_REVIVE_ENHANCED = 2 };

/* Result do S2C 2569 e a mensagem que o cliente mostra (0x1408A7374) */
enum {
    GEM_SERVICE_OK = 0,
    GEM_SERVICE_FAILED = 1,    /* 1727 */
    GEM_SERVICE_NO_GEMS = 3,   /* 1759 */
    GEM_SERVICE_NOT_HERE = 5,  /* 1760 */
    GEM_SERVICE_ALREADY = 6,   /* 1761 */
    GEM_SERVICE_MAXIMUM = 8    /* 1763 */
};

_Static_assert(sizeof(S2C_DATA_PURCHASE_PREMIUM_SERVICE) == 22, "S2C 2569");
_Static_assert(sizeof(S2C_DATA_GEM_SERVICE_ENDED) == 14, "S2C 2570");
_Static_assert(sizeof(S2C_DATA_NFY_PLAYER_REQUEST_EXECUTE) == 18, "S2C 2095");

/* Tipos do S2C 2095 */
#define PLAYER_REQUEST_RESURRECTION 1
#define PLAYER_REQUEST_MOVE 2 /* Value = x | y << 16; o cliente pede o WARP 69 (0x1409DA33C) */

extern Bool WalletSpendGems(Int32 AccountID, UInt64 Amount, UInt64* OutBalance);

static Int32 GemServicePrice(Int32 Service, Int32 Index) {
    for (Int32 Row = 0; Row < (Int32)(sizeof(kForceGemPrices) / sizeof(kForceGemPrices[0])); Row++) {
        if (kForceGemPrices[Row].Pool == Service && kForceGemPrices[Row].Index == Index) return kForceGemPrices[Row].Price;
    }
    return -1;
}

static Void GemServiceCharged(RTCharacterRef Character, UInt64 Balance) {
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = Balance;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
}

/* Extra: campo em +18, que so alguns servicos leem */
static Void GemServiceReply(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 Service, Int32 Result, Int32 Extra) {
    const UInt64 Gems = (UInt64)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];
    S2C_DATA_PURCHASE_PREMIUM_SERVICE* Response = PacketInit(S2C_DATA_PURCHASE_PREMIUM_SERVICE);
    Response->Command = S2C_OVERLORD_MASTERY_RESET;
    Response->Result = Result;
    Response->ServiceType = Service;
    Response->ForceGemCount = Gems > INT32_MAX ? INT32_MAX : (Int32)Gems;
    Response->Unknown1 = Extra;
    SocketSend(Server->ClientSocket, Client->Connection, Response);
}

Bool GemServiceCanPay(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 Service, Int32 Index) {
    const Int32 Price = GemServicePrice(Service, Index);
    if (Price < 1) return false;
    if ((UInt64)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] >= (UInt64)Price) return true;
    GemServiceReply(Server, Client, Character, Service, GEM_SERVICE_NO_GEMS, 0);
    return false;
}

Bool GemServiceSpend(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 Service, Int32 Index) {
    const Int32 Price = GemServicePrice(Service, Index);
    UInt64 Balance = 0;
    const Bool Paid = Price >= 1 && WalletSpendGems(Client->Account.AccountID, (UInt64)Price, &Balance);
    if (Paid) GemServiceCharged(Character, Balance);
    LogMessageFormat(Paid ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR, "GEM_SERVICE spend: character=%d service=%d index=%d price=%d paid=%d",
        Client->CharacterDatabaseID, Service, Index, Price, Paid);
    GemServiceReply(Server, Client, Character, Service, Paid ? GEM_SERVICE_OK : GEM_SERVICE_NO_GEMS, 0);
    return Paid;
}

Void GemServiceRevive(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const UInt8* Data, Int32 Length) {
    Int32 Result = GEM_SERVICE_FAILED, Type = -1;
    UInt64 Balance = 0;
    if (Length >= (Int32)sizeof(Type)) memcpy(&Type, Data, sizeof(Type));
    const Int32 Price = GemServicePrice(GEM_SERVICE_REVIVE, Type);
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);

    /* GEM_REVIVE_ENHANCED: qual e a "melhoria adicional" ainda nao se sabe. Funciona igual a GEM_REVIVE_FULL, pelo preco dela (decisao do
     * usuario em 02/01/2027): recusada, quem a escolhia ficava preso morto. */
    if (Price < 1 || (Type != GEM_REVIVE_NORMAL && Type != GEM_REVIVE_FULL && Type != GEM_REVIVE_ENHANCED) || RTCharacterIsAlive(Server->Runtime, Character)) goto reply;
    if (!World || World->Mandarat.Enabled) {
        Result = GEM_SERVICE_NOT_HERE;
        goto reply;
    }
    if (!WalletSpendGems(Client->Account.AccountID, (UInt64)Price, &Balance)) {
        Result = GEM_SERVICE_NO_GEMS;
        goto reply;
    }
    GemServiceCharged(Character, Balance);
    /* As recusas do runtime ja foram conferidas antes de cobrar */
    RTCharacterReviveInPlace(Server->Runtime, Character, 100, Type == GEM_REVIVE_FULL || Type == GEM_REVIVE_ENHANCED);
    Result = GEM_SERVICE_OK;

reply:
    LogMessageFormat(Result ? LOG_LEVEL_ERROR : LOG_LEVEL_CONNECTION, "GEM_SERVICE revive: character=%d result=%d type=%d price=%d world=%d length=%d",
        Client->CharacterDatabaseID, Result, Type, Price, World ? World->WorldIndex : -1, Length);
    GemServiceReply(Server, Client, Character, GEM_SERVICE_REVIVE, Result, 0);
}

static Void GemServiceExecute(ServerContextRef Server, ClientContextRef Client, Int32 RequestType, UInt32 Source, UInt32 Value) {
    S2C_DATA_NFY_PLAYER_REQUEST_EXECUTE* Execute = PacketInit(S2C_DATA_NFY_PLAYER_REQUEST_EXECUTE);
    Execute->Command = S2C_NFY_PLAYER_REQUEST_EXECUTE;
    Execute->RequestType = RequestType;
    Execute->SourceCharacterIndex = Source;
    Execute->Value = Value;
    SocketSend(Server->ClientSocket, Client->Connection, Execute);
}

Void GemServiceReviveStandUp(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    if (Character->ClientVersion != 681) return;
    GemServiceExecute(Server, Client, PLAYER_REQUEST_RESURRECTION, (UInt32)Character->CharacterIndex, 0);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "REVIVE stand up sent: character=%d", Client->CharacterDatabaseID);
}

static ClientContextRef GemFindPartyMember(ServerContextRef Server, ClientContextRef Client, UInt32 CharacterIndex) {
    if (!Client->PartyID || CharacterIndex == Client->CharacterIndex) return NULL;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Member = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Member || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) || !Member->CharacterEntity.Serial) continue;
        if (Member->PartyID == Client->PartyID && Member->CharacterIndex == CharacterIndex) return Member;
    }
    return NULL;
}

static Bool GemMeetsMapLevel(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 WorldID) {
    if (!Runtime->Context) return true;
    for (Int32 Index = 0; Index < Runtime->Context->MapCodeCount; Index++) {
        const RTDataMapCodeRef Map = &Runtime->Context->MapCodeList[Index];
        if (Map->WorldID == WorldID && (Int32)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < Map->EntryLevel) return false;
    }
    return true;
}

/* Confere tudo antes de cobrar. So entre mapas abertos: calabouco e guerra tem entrada propria */
Void GemServiceMemberBuy(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const UInt8* Data, Int32 Length) {
    RTRuntimeRef Runtime = Server->Runtime;
    Int32 Result = GEM_SERVICE_FAILED, PriceIndex = -1;
    UInt32 TargetIndex = 0;
    UInt64 Balance = 0;
    RTPosition Position = { 0 };
    RTWorldRef Destination = NULL;
    if (Length >= (Int32)(sizeof(PriceIndex) + sizeof(TargetIndex))) {
        memcpy(&PriceIndex, Data, sizeof(PriceIndex));
        memcpy(&TargetIndex, Data + sizeof(PriceIndex), sizeof(TargetIndex));
    }
    const Int32 Price = GemServicePrice(GEM_SERVICE_MEMBER, PriceIndex);
    if (Price < 1 || !RTCharacterIsAlive(Runtime, Character) || Client->PendingGemTeleport.Deadline > GetMonotonicMilliseconds()) goto reply;

    ClientContextRef Member = GemFindPartyMember(Server, Client, TargetIndex);
    RTCharacterRef Target = Member ? RTRuntimeGetCharacter(Runtime, Member->CharacterEntity) : NULL;
    RTWorldRef Origin = RTRuntimeGetWorldByCharacter(Runtime, Character);
    Destination = Target ? RTRuntimeGetWorldByCharacter(Runtime, Target) : NULL;
    if (!Origin || Origin->Type != RUNTIME_WORLD_TYPE_GLOBAL || !Destination || Destination->Type != RUNTIME_WORLD_TYPE_GLOBAL ||
        !GemMeetsMapLevel(Runtime, Character, Destination->WorldIndex)) {
        Result = GEM_SERVICE_NOT_HERE;
        goto reply;
    }
    Position = Target->Movement.PositionCurrent;
    if (!WalletSpendGems(Client->Account.AccountID, (UInt64)Price, &Balance)) {
        Result = GEM_SERVICE_NO_GEMS;
        goto reply;
    }
    GemServiceCharged(Character, Balance);
    Client->PendingGemTeleport.WorldID = Destination->WorldIndex;
    Client->PendingGemTeleport.X = Position.X;
    Client->PendingGemTeleport.Y = Position.Y;
    Client->PendingGemTeleport.Deadline = GetMonotonicMilliseconds() + GEM_MEMBER_TIMEOUT_MS;
    Result = GEM_SERVICE_OK;

reply:
    LogMessageFormat(Result ? LOG_LEVEL_ERROR : LOG_LEVEL_CONNECTION,
        "GEM_SERVICE member: character=%d result=%d price=%d party=%u target=%u world=%d position=(%d,%d)",
        Client->CharacterDatabaseID, Result, Price, Client->PartyID, TargetIndex, Destination ? Destination->WorldIndex : -1, Position.X, Position.Y);
    GemServiceReply(Server, Client, Character, GEM_SERVICE_MEMBER, Result, 0);
    if (!Result) GemServiceExecute(Server, Client, PLAYER_REQUEST_MOVE, TargetIndex, (UInt32)Position.X | ((UInt32)Position.Y << 16));
}

Bool GemServiceMemberWarp(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    const Bool InTime = Client->PendingGemTeleport.Deadline >= GetMonotonicMilliseconds();
    Client->PendingGemTeleport.Deadline = 0;
    RTWorldRef Origin = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);
    RTWorldRef Destination = RTRuntimeGetWorldByID(Server->Runtime, Client->PendingGemTeleport.WorldID);
    const Bool Warped = InTime && Origin && Origin->Type == RUNTIME_WORLD_TYPE_GLOBAL &&
        Destination && Destination->Type == RUNTIME_WORLD_TYPE_GLOBAL &&
        RTRuntimeWarpCharacterDirect(Server->Runtime, Client->CharacterEntity, Destination,
            Client->PendingGemTeleport.X, Client->PendingGemTeleport.Y, true);
    LogMessageFormat(Warped ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR, "GEM_SERVICE member warp: character=%d result=%d in_time=%d world=%d position=(%d,%d)",
        Client->CharacterDatabaseID, Warped, InTime, Client->PendingGemTeleport.WorldID, Client->PendingGemTeleport.X, Client->PendingGemTeleport.Y);
    return Warped;
}

static Int32 GemPointCommit(ClientContextRef Client, const RTGemPoint* Point, Int32 Price, UInt64* Balance, Int32* Result);

Void GemServicePointBuy(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const UInt8* Data, Int32 Length) {
    RTRuntimeRef Runtime = Server->Runtime;
    Int32 Result = GEM_SERVICE_FAILED, Duration = -1;
    UInt64 Balance = 0;
    RTGemPoint Point = { 0 };
    if (Length >= (Int32)(sizeof(Duration) + sizeof(Point.Key))) {
        memcpy(&Duration, Data, sizeof(Duration));
        memcpy(&Point.Key, Data + sizeof(Duration), sizeof(Point.Key));
    }
    const Int32 Price = GemServicePrice(GEM_SERVICE_POINT, Duration);
    const Int32 X = Point.Key & 0xFF, Y = (Point.Key >> 8) & 0xFF;
    const RTPosition Current = Character->Movement.PositionCurrent;
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (Duration != GEM_POINT_DURATION || Price < 1 || Point.Key <= 0 || !RTCharacterIsAlive(Runtime, Character)) goto reply;
    if (!World || World->Type != RUNTIME_WORLD_TYPE_GLOBAL || (Point.Key >> 16) != World->WorldIndex ||
        abs(X - Current.X) > GEM_POINT_MAX_DISTANCE || abs(Y - Current.Y) > GEM_POINT_MAX_DISTANCE ||
        (World->Tiles && RTWorldIsTileColliding(Runtime, World, X, Y, RUNTIME_WORLD_TILE_WALL))) {
        Result = GEM_SERVICE_NOT_HERE;
        goto reply;
    }
    if (Character->GemPointCount >= RUNTIME_CHARACTER_MAX_GEM_POINTS) {
        Result = GEM_SERVICE_MAXIMUM;
        goto reply;
    }

    Point.ExpiredAt = GetTimestamp() + GEM_POINT_SECONDS;
    Point.ClientEnd = RTItemDurationWord(GEM_POINT_DURATION, 0);
    const Int32 Committed = GemPointCommit(Client, &Point, Price, &Balance, &Result);
    if (Committed < 0) {
        LogMessageFormat(LOG_LEVEL_ERROR, "GEM_SERVICE point uncertain purchase, reconnect required: character=%d", Client->CharacterDatabaseID);
        SocketDisconnect(Server->ClientSocket, Client->Connection);
        return;
    }
    if (!Committed) goto reply;
    GemServiceCharged(Character, Balance);
    Character->GemPoints[Character->GemPointCount++] = Point;
    Result = GEM_SERVICE_OK;

reply:
    LogMessageFormat(Result ? LOG_LEVEL_ERROR : LOG_LEVEL_CONNECTION,
        "GEM_SERVICE point: character=%d result=%d duration=%d price=%d point=%d (%d,%d) world=%d position=(%d,%d) count=%d",
        Client->CharacterDatabaseID, Result, Duration, Price, Point.Key, X, Y, World ? World->WorldIndex : -1, Current.X, Current.Y,
        Character->GemPointCount);
    GemServiceReply(Server, Client, Character, GEM_SERVICE_POINT, Result, Result ? 0 : (Int32)Point.ClientEnd);
}

/* O cliente so deixa usar um ponto do mapa em que esta */
Bool GemServicePointWarp(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const C2S_DATA_WARP* Packet) {
    enum { POINT_OFFSET = 13 };
    Int32 Key = 0;
    if (Packet->Signature.Length >= POINT_OFFSET + sizeof(Key)) memcpy(&Key, (const UInt8*)Packet + POINT_OFFSET, sizeof(Key));
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);
    Bool Registered = false;
    for (Int32 Index = 0; Index < Character->GemPointCount; Index++) {
        if (Character->GemPoints[Index].Key == Key && Character->GemPoints[Index].ExpiredAt > GetTimestamp()) Registered = true;
    }
    const Bool Warped = Registered && World && World->Type == RUNTIME_WORLD_TYPE_GLOBAL && (Key >> 16) == World->WorldIndex &&
        RTRuntimeWarpCharacterDirect(Server->Runtime, Client->CharacterEntity, World, Key & 0xFF, (Key >> 8) & 0xFF, true);
    LogMessageFormat(Warped ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR, "GEM_SERVICE point warp: character=%d result=%d point=%d registered=%d world=%d",
        Client->CharacterDatabaseID, Warped, Key, Registered, World ? World->WorldIndex : -1);
    return Warped;
}

/* 1 = comprado; 0 = recusado (*Result diz por que); -1 = sem resposta do banco: pode ter cobrado ou nao */
static Int32 GemTeleportCommit(ClientContextRef Client, Int64 ExpiredAt, Int32 Price, UInt64* Balance, Int32* Result);

Void GemServiceTeleportBuy(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const UInt8* Data, Int32 Length) {
    const Int64 Now = (Int64)GetTimestamp();
    const Int64 ExpiredAt = Now + GEM_TELEPORT_SECONDS;
    Int32 Result = GEM_SERVICE_FAILED, Duration = -1;
    UInt64 Balance = 0;
    if (Length >= (Int32)sizeof(Duration)) memcpy(&Duration, Data, sizeof(Duration));
    const Int32 Price = GemServicePrice(GEM_SERVICE_TELEPORT, Duration);
    if (Duration != GEM_TELEPORT_DURATION || Price < 1 || (Int64)Character->GemGPSExpiredAt > Now) goto reply;

    const Int32 Committed = GemTeleportCommit(Client, ExpiredAt, Price, &Balance, &Result);
    if (Committed < 0) {
        LogMessageFormat(LOG_LEVEL_ERROR, "GEM_SERVICE teleport uncertain purchase, reconnect required: character=%d", Client->CharacterDatabaseID);
        SocketDisconnect(Server->ClientSocket, Client->Connection);
        return;
    }
    if (!Committed) goto reply;
    GemServiceCharged(Character, Balance);
    Character->GemGPSExpiredAt = (Timestamp)ExpiredAt;
    Result = GEM_SERVICE_OK;

reply:
    LogMessageFormat(Result ? LOG_LEVEL_ERROR : LOG_LEVEL_CONNECTION, "GEM_SERVICE teleport: character=%d result=%d duration=%d price=%d until=%llu",
        Client->CharacterDatabaseID, Result, Duration, Price, (unsigned long long)Character->GemGPSExpiredAt);
    GemServiceReply(Server, Client, Character, GEM_SERVICE_TELEPORT, Result, Result ? 0 : (Int32)ExpiredAt);
}

/* Int32 pacote, Int32 calabouco. O pacote e o indice do preco (18, 1 a 5) e de dungeon_charge */
Void GemServiceDungeonTimeBuy(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const UInt8* Data, Int32 Length) {
    Int32 Result = GEM_SERVICE_FAILED, Fields[2] = { 0 };
    UInt64 Balance = 0;
    Bool NoGems = false;
    DungeonTimeOffer Offer = { 0 };
    if (Length >= (Int32)sizeof(Fields)) memcpy(Fields, Data, sizeof(Fields));
    const Int32 Price = GemServicePrice(GEM_SERVICE_DUNGEON_TIME, Fields[0]);
    const Int32 Check = Price < 1 || Fields[1] <= 0 ? DUNGEON_CHARGE_INVALID :
        DungeonTimeChargeCheck(Server->Runtime, Character, Client->CharacterDatabaseID, (UInt32)Fields[1], Fields[0], &Offer);
    if (Check == DUNGEON_CHARGE_MAXIMUM) Result = GEM_SERVICE_MAXIMUM;
    if (Check == DUNGEON_CHARGE_OK) {
        const Int32 Committed = DungeonTimeCharge(Client->Account.AccountID, Client->CharacterDatabaseID, &Offer, Price, &Balance, &NoGems);
        if (Committed < 0) {
            LogMessageFormat(LOG_LEVEL_ERROR, "GEM_SERVICE dungeon time uncertain purchase, reconnect required: character=%d",
                Client->CharacterDatabaseID);
            SocketDisconnect(Server->ClientSocket, Client->Connection);
            return;
        }
        if (Committed) {
            GemServiceCharged(Character, Balance);
            Result = GEM_SERVICE_OK;
        } else if (NoGems) {
            Result = GEM_SERVICE_NO_GEMS;
        }
    }
    LogMessageFormat(Result ? LOG_LEVEL_ERROR : LOG_LEVEL_CONNECTION,
        "GEM_SERVICE dungeon time: character=%d result=%d index=%d dungeon=%d group=%d seconds=%d price=%d",
        Client->CharacterDatabaseID, Result, Fields[0], Fields[1], Offer.Group, Offer.Seconds, Price);
    GemServiceReply(Server, Client, Character, GEM_SERVICE_DUNGEON_TIME, Result, 0);
}

/* Int32 porcentagem (25, 40, 100 ou 200: o indice do preco), Int64 WEXP da janela. O valor do cliente nao e usado: o ganho da guerra fica
 * no servidor. No sucesso o cliente soma sozinho WEXP x porcentagem / 100. */
Void GemServiceWarExpBuy(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const UInt8* Data, Int32 Length) {
    Int32 Result = GEM_SERVICE_FAILED, Percent = 0;
    UInt64 Balance = 0;
    if (Length >= (Int32)sizeof(Percent)) memcpy(&Percent, Data, sizeof(Percent));
    const Int32 Price = GemServicePrice(GEM_SERVICE_WAR_EXP, Percent);
    const Int64 Amount = Price < 1 ? 0 : NationWarRosterBoostAmount(Client->CharacterDatabaseID, Character, Percent);
    if (Amount < 0) {
        Result = GEM_SERVICE_ALREADY;
    } else if (Amount > 0) {
        if (WalletSpendGems(Client->Account.AccountID, (UInt64)Price, &Balance)) {
            GemServiceCharged(Character, Balance);
            NationWarRosterBoostApply(Client->CharacterDatabaseID, Character, Amount);
            Result = GEM_SERVICE_OK;
        } else {
            Result = GEM_SERVICE_NO_GEMS;
        }
    }
    LogMessageFormat(Result ? LOG_LEVEL_ERROR : LOG_LEVEL_CONNECTION, "GEM_SERVICE war exp: character=%d result=%d percent=%d price=%d wexp=%lld",
        Client->CharacterDatabaseID, Result, Percent, Price, (long long)Amount);
    GemServiceReply(Server, Client, Character, GEM_SERVICE_WAR_EXP, Result, 0);
}

Void GemServiceRefuse(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 Service) {
    LogMessageFormat(LOG_LEVEL_ERROR, "GEM_SERVICE not supported, nothing charged: character=%d service=%d", Client->CharacterDatabaseID, Service);
    GemServiceReply(Server, Client, Character, Service, GEM_SERVICE_FAILED, 0);
}

static Void GemServiceEnded(ServerContextRef Server, ClientContextRef Client, Int32 Service, Int32 Value) {
    S2C_DATA_GEM_SERVICE_ENDED* Ended = PacketInit(S2C_DATA_GEM_SERVICE_ENDED);
    Ended->Command = S2C_GEM_SERVICE_ENDED;
    Ended->ServiceType = Service;
    Ended->Value = Value;
    SocketSend(Server->ClientSocket, Client->Connection, Ended);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "GEM_SERVICE ended: character=%d service=%d value=%d", Client->CharacterDatabaseID, Service, Value);
}

Void GemServicesUpdate(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    if (!Character->GemGPSExpiredAt && !Character->GemPointCount) return;
    const Timestamp Now = GetTimestamp();
    if (Character->GemGPSExpiredAt && Character->GemGPSExpiredAt <= Now) {
        Character->GemGPSExpiredAt = 0;
        GemServiceEnded(Server, Client, GEM_SERVICE_TELEPORT, 0);
    }
    for (Int32 Index = Character->GemPointCount - 1; Index >= 0; Index--) {
        if (Character->GemPoints[Index].ExpiredAt > Now) continue;
        const Int32 Key = Character->GemPoints[Index].Key;
        Character->GemPoints[Index] = Character->GemPoints[--Character->GemPointCount];
        GemServiceEnded(Server, Client, GEM_SERVICE_POINT, Key);
    }
}

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* GemServicesDatabase(Void) {
    static PGconn* DB;
    if (DB && PQstatus(DB) != CONNECTION_OK) { PQfinish(DB); DB = NULL; }
    if (!DB) DB = ServerOptionsConnectDatabase("cabal-gem-services");
    return DB && PQstatus(DB) == CONNECTION_OK ? DB : NULL;
}

/* Funcoes de compra (0091 e 0092): devolvem o saldo novo ou um codigo negativo, que vai para *Refusal */
static Int32 GemCommit(const char* Query, Int32 Count, const char* const* Values, UInt64* Balance, Int32* Refusal) {
    PGconn* DB = GemServicesDatabase();
    if (!DB) return 0;
    PGresult* Rows = PQexecParams(DB, Query, Count, NULL, Values, NULL, NULL, 0);
    Int32 Committed = 0;
    if (!Rows || PQstatus(DB) != CONNECTION_OK) {
        Committed = -1;
    } else if (PQresultStatus(Rows) != PGRES_TUPLES_OK || PQntuples(Rows) != 1 || PQgetisnull(Rows, 0, 0)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "GEM_SERVICE purchase failed (migrations 0091 and 0092 required): %s", PQerrorMessage(DB));
    } else if (PQgetvalue(Rows, 0, 0)[0] == '-') {
        *Refusal = atoi(PQgetvalue(Rows, 0, 0));
    } else {
        *Balance = strtoull(PQgetvalue(Rows, 0, 0), NULL, 10);
        Committed = 1;
    }
    PQclear(Rows);
    return Committed;
}

static Int32 GemPointCommit(ClientContextRef Client, const RTGemPoint* Point, Int32 Price, UInt64* Balance, Int32* Result) {
    char Account[16], CharacterID[16], Key[16], End[24], ClientEnd[16], PriceText[16], Maximum[16];
    snprintf(Account, sizeof(Account), "%d", Client->Account.AccountID);
    snprintf(CharacterID, sizeof(CharacterID), "%d", Client->CharacterDatabaseID);
    snprintf(Key, sizeof(Key), "%d", Point->Key);
    snprintf(End, sizeof(End), "%llu", (unsigned long long)Point->ExpiredAt);
    snprintf(ClientEnd, sizeof(ClientEnd), "%u", Point->ClientEnd);
    snprintf(PriceText, sizeof(PriceText), "%d", Price);
    snprintf(Maximum, sizeof(Maximum), "%d", RUNTIME_CHARACTER_MAX_GEM_POINTS);
    const char* Values[7] = { Account, CharacterID, Key, End, ClientEnd, PriceText, Maximum };
    Int32 Refusal = 0;
    const Int32 Committed = GemCommit("SELECT gem_point_buy($1::int, $2::int, $3::int, $4::bigint, $5::bigint, $6::bigint, $7::int)::text",
        7, Values, Balance, &Refusal);
    if (Refusal) *Result = Refusal == -1 ? GEM_SERVICE_NO_GEMS : Refusal == -2 ? GEM_SERVICE_ALREADY : GEM_SERVICE_MAXIMUM;
    return Committed;
}

Bool GemServicePointsLoad(Int32 CharacterID, RTGemPoint* Points, Int32* OutCount) {
    *OutCount = 0;
    PGconn* DB = GemServicesDatabase();
    if (!DB) return false;
    char ID[16], Maximum[16];
    snprintf(ID, sizeof(ID), "%d", CharacterID);
    snprintf(Maximum, sizeof(Maximum), "%d", RUNTIME_CHARACTER_MAX_GEM_POINTS);
    const char* Values[2] = { ID, Maximum };
    PGresult* Rows = PQexecParams(DB, "SELECT point_key, client_end, expired_at FROM character_gem_points WHERE character_id = $1::int "
        "AND expired_at > extract(epoch FROM now()) ORDER BY expired_at LIMIT $2::int", 2, NULL, Values, NULL, NULL, 0);
    const Bool Ok = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK;
    for (Int32 Row = 0; Ok && Row < PQntuples(Rows); Row++) {
        Points[Row].Key = atoi(PQgetvalue(Rows, Row, 0));
        Points[Row].ClientEnd = (UInt32)strtoul(PQgetvalue(Rows, Row, 1), NULL, 10);
        Points[Row].ExpiredAt = (Timestamp)strtoull(PQgetvalue(Rows, Row, 2), NULL, 10);
        *OutCount = Row + 1;
    }
    PQclear(Rows);
    return Ok;
}

static Int32 GemTeleportCommit(ClientContextRef Client, Int64 ExpiredAt, Int32 Price, UInt64* Balance, Int32* Result) {
    char Account[16], CharacterID[16], End[24], PriceText[16];
    snprintf(Account, sizeof(Account), "%d", Client->Account.AccountID);
    snprintf(CharacterID, sizeof(CharacterID), "%d", Client->CharacterDatabaseID);
    snprintf(End, sizeof(End), "%lld", (long long)ExpiredAt);
    snprintf(PriceText, sizeof(PriceText), "%d", Price);
    const char* Values[4] = { Account, CharacterID, End, PriceText };
    Int32 Refusal = 0;
    const Int32 Committed = GemCommit("SELECT gem_teleport_buy($1::int, $2::int, $3::bigint, $4::bigint)::text", 4, Values, Balance, &Refusal);
    if (Refusal) *Result = Refusal == -1 ? GEM_SERVICE_NO_GEMS : GEM_SERVICE_FAILED;
    return Committed;
}

Bool GemServiceTeleportLoad(Int32 CharacterID, Timestamp* OutExpiredAt) {
    *OutExpiredAt = 0;
    PGconn* DB = GemServicesDatabase();
    if (!DB) return false;
    char ID[16];
    snprintf(ID, sizeof(ID), "%d", CharacterID);
    const char* Values[1] = { ID };
    PGresult* Rows = PQexecParams(DB, "SELECT expired_at FROM character_gem_teleport WHERE character_id = $1::int", 1, NULL, Values, NULL, NULL, 0);
    const Bool Ok = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK;
    if (Ok && PQntuples(Rows) == 1) {
        const Timestamp ExpiredAt = (Timestamp)strtoull(PQgetvalue(Rows, 0, 0), NULL, 10);
        if (ExpiredAt > GetTimestamp()) *OutExpiredAt = ExpiredAt;
    }
    PQclear(Rows);
    return Ok;
}
#else
static Int32 GemTeleportCommit(ClientContextRef Client, Int64 ExpiredAt, Int32 Price, UInt64* Balance, Int32* Result) {
    (void)Client; (void)ExpiredAt; (void)Price; (void)Balance; (void)Result;
    return 0;
}
static Int32 GemPointCommit(ClientContextRef Client, const RTGemPoint* Point, Int32 Price, UInt64* Balance, Int32* Result) {
    (void)Client; (void)Point; (void)Price; (void)Balance; (void)Result;
    return 0;
}
Bool GemServiceTeleportLoad(Int32 CharacterID, Timestamp* OutExpiredAt) { (void)CharacterID; *OutExpiredAt = 0; return false; }
Bool GemServicePointsLoad(Int32 CharacterID, RTGemPoint* Points, Int32* OutCount) { (void)CharacterID; (void)Points; *OutCount = 0; return false; }
#endif
