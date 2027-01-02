#include "PlatinumBuff.h"
#include "ClientProtocol.h"
#include "DatabaseConnection.h"
#include "PremiumService.h"
#include "Server.h"
#include <CoreLib/Archive.h>
#include <CoreLib/ParsePrimitives.h>
#include <CoreLib/ServerDataArchive.h>
#include <stdlib.h>
#include <string.h>

#define PLATINUM_BUFF_MAX_SERVICES 16
#define PLATINUM_BUFF_MAX_DAY_OPTIONS 10
#define PLATINUM_BUFF_MAX_DAYS 999 /* limite do cliente (0x1402D9118) */
#define PLATINUM_BUFF_MAX_PRICE 100000
#define PLATINUM_BUFF_DAY_SECONDS 86400
#define PLATINUM_BUFF_CLOCK_TOLERANCE 120 /* s de diferenca aceitos entre o relogio do cliente e o do servidor */

enum { PLATINUM_BUFF_MODE_BUY = 1, PLATINUM_BUFF_MODE_UPGRADE = 2, PLATINUM_BUFF_MODE_EXTEND = 3 };

/* Result do S2C 2569 e a mensagem que o cliente mostra (0x1408A7374) */
enum {
    PLATINUM_BUFF_OK = 0,
    PLATINUM_BUFF_FAILED = 1,           /* 1727 */
    PLATINUM_BUFF_NO_GEMS = 3,          /* 1759 */
    PLATINUM_BUFF_PREMIUM_EXPIRED = 21, /* 1908 */
    PLATINUM_BUFF_UNKNOWN = 24,         /* 1909 */
    PLATINUM_BUFF_PRICE_MISMATCH = 25   /* 1910 */
};

_Static_assert(sizeof(S2C_DATA_PLATINUM_BUFF_CATALOG) == 14, "S2C 2766 header");
_Static_assert(sizeof(S2C_DATA_PLATINUM_BUFF_CATALOG_ROW) == 21, "S2C 2766 row");
_Static_assert(sizeof(S2C_DATA_PLATINUM_BUFF_STATE) == 14, "S2C 2767");

static struct { Int32 SkillID; Int32 Price; } kGrades[PLATINUM_BUFF_GRADE_MAX + 1]; /* SkillID 0 = grau fora da tabela */
static Int32 kServices[PLATINUM_BUFF_MAX_SERVICES];
static Int32 kServiceCount = 0;
static Int32 kDayOptions[PLATINUM_BUFF_MAX_DAY_OPTIONS];
static Int32 kDayOptionCount = 0;
static Int32 kDiscount = 0;

/* Le os numeros de um atributo ate o primeiro que nao for positivo */
static Int32 PlatinumBuffReadList(Archive* Data, Int32 Node, CString Name, Int32* Out, Int32 Capacity) {
    if (!ParseAttributeInt32Array(Data, Node, Name, Out, Capacity, ',')) return 0;
    Int32 Count = 0;
    while (Count < Capacity && Out[Count] > 0) Count++;
    return Count;
}

Void PlatinumBuffLoadData(ServerContextRef Server) {
    memset(kGrades, 0, sizeof(kGrades));
    memset(kServices, 0, sizeof(kServices));
    memset(kDayOptions, 0, sizeof(kDayOptions));
    kServiceCount = kDayOptionCount = kDiscount = 0;

    Char FilePath[MAX_PATH] = { 0 };
    PathCombine(Server->Config->WorldSvr.ServerDataPath, "platinum_buff.xml", FilePath);
    Archive Data = { 0 };
    if (!ServerDataArchiveExists(FilePath) || !ServerDataLoadArchive(&Data, FilePath, false)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "PLATINUM_BUFF disabled: file missing or invalid: %s", FilePath);
        return;
    }

    Int32 GradeCount = 0;
    const Int32 Root = ArchiveNodeGetChildByPath(&Data, -1, "platinum_buff");
    ArchiveIterator* It = Root >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Root, "grade") : NULL;
    for (; It; It = ArchiveQueryNodeIteratorNext(&Data, It)) {
        Int32 Grade = 0, SkillID = 0, Price = -1;
        ParseAttributeInt32(&Data, It->Index, "id", &Grade);
        ParseAttributeInt32(&Data, It->Index, "skill", &SkillID);
        ParseAttributeInt32(&Data, It->Index, "price", &Price);
        RTCharacterSkillDataRef Skill = SkillID > 0 ? RTRuntimeGetCharacterSkillDataByID(Server->Runtime, SkillID) : NULL;
        if (Grade < PLATINUM_BUFF_GRADE_NORMAL || Grade > PLATINUM_BUFF_GRADE_MAX || kGrades[Grade].SkillID || !Skill ||
            Skill->ValueCount < 1 || Price > PLATINUM_BUFF_MAX_PRICE || (Grade == PLATINUM_BUFF_GRADE_NORMAL ? Price != 0 : Price < 1)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "PLATINUM_BUFF grade ignored: id=%d skill=%d price=%d", Grade, SkillID, Price);
            continue;
        }
        kGrades[Grade].SkillID = SkillID;
        kGrades[Grade].Price = Price;
        GradeCount++;
    }
    if (Root >= 0) {
        kServiceCount = PlatinumBuffReadList(&Data, Root, "services", kServices, PLATINUM_BUFF_MAX_SERVICES);
        kDayOptionCount = PlatinumBuffReadList(&Data, Root, "days", kDayOptions, PLATINUM_BUFF_MAX_DAY_OPTIONS);
        ParseAttributeInt32(&Data, Root, "discount", &kDiscount);
    }
    ArchiveUnload(&Data);

    Bool Valid = kGrades[PLATINUM_BUFF_GRADE_NORMAL].SkillID && kServiceCount > 0 && kDayOptionCount > 0 && kDiscount >= 0 && kDiscount < 100;
    for (Int32 Index = 0; Index < kDayOptionCount; Index++) if (kDayOptions[Index] > PLATINUM_BUFF_MAX_DAYS) Valid = false;
    if (!Valid) {
        kServiceCount = 0;
        LogMessageFormat(LOG_LEVEL_ERROR, "PLATINUM_BUFF disabled: invalid table in %s", FilePath);
        return;
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "PLATINUM_BUFF loaded: grades=%d services=%d days=%d discount=%d", GradeCount, kServiceCount,
        kDayOptionCount, kDiscount);
}

static Bool PlatinumBuffPremiumIsActive(RTCharacterRef Character, Timestamp Now) {
    if (!Character->PremiumServiceType || Character->PremiumExpiredAt < Now) return false;
    for (Int32 Index = 0; Index < kServiceCount; Index++) if ((UInt32)kServices[Index] == Character->PremiumServiceType) return true;
    return false;
}

/* Grau que vale agora: 0 sem Premium, 1 = Normal, 2 a 6 = pago */
static Int32 PlatinumBuffCurrentGrade(RTCharacterRef Character, Timestamp Now) {
    if (!PlatinumBuffPremiumIsActive(Character, Now)) return 0;
    const Int32 Grade = Character->PlatinumBuffGrade;
    return Grade > PLATINUM_BUFF_GRADE_NORMAL && Character->PlatinumBuffExpiredAt > Now && kGrades[Grade].SkillID
        ? Grade : PLATINUM_BUFF_GRADE_NORMAL;
}

/* Troca a tecnica que soma os bonus; true quando mudou */
static Bool PlatinumBuffSelectSkill(RTCharacterRef Character, Timestamp Now) {
    const Int32 SkillID = kGrades[PlatinumBuffCurrentGrade(Character, Now)].SkillID; /* grau 0: SkillID 0 */
    if (Character->PlatinumBuffSkillID == SkillID) return false;
    Character->PlatinumBuffSkillID = SkillID;
    return true;
}

/* Ended: um grau pago ou o Premium acabou. O cliente avisa o fim do buff quando o grau muda com prazo 0 (0x1408E97D0). */
static Void PlatinumBuffSendState(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Bool Ended) {
    const Timestamp Now = GetTimestamp();
    const Int32 Grade = PlatinumBuffCurrentGrade(Character, Now);
    Timestamp ExpiredAt = Grade > PLATINUM_BUFF_GRADE_NORMAL ? Character->PlatinumBuffExpiredAt : Character->PremiumExpiredAt;
    if (!Grade || Ended) ExpiredAt = 0;
    S2C_DATA_PLATINUM_BUFF_STATE* State = PacketInit(S2C_DATA_PLATINUM_BUFF_STATE);
    State->Command = S2C_PLATINUM_BUFF_STATE;
    State->Grade = Grade;
    State->ExpiredAt = ExpiredAt > INT32_MAX ? INT32_MAX : (Int32)ExpiredAt;
    SocketSend(Server->ClientSocket, Client->Connection, State);
}

Void PlatinumBuffSendLogin(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    if (Client->ClientVersion != 681 || !kServiceCount) return;
    S2C_DATA_PLATINUM_BUFF_CATALOG* Catalog = PacketInit(S2C_DATA_PLATINUM_BUFF_CATALOG);
    Catalog->Command = S2C_PLATINUM_BUFF_CATALOG;
    Catalog->DayCount = kDayOptionCount;
    for (Int32 Service = 0; Service < kServiceCount; Service++) {
        for (Int32 Grade = PLATINUM_BUFF_GRADE_NORMAL; Grade <= PLATINUM_BUFF_GRADE_MAX; Grade++) {
            if (!kGrades[Grade].SkillID) continue;
            S2C_DATA_PLATINUM_BUFF_CATALOG_ROW* Row = PacketAppendStruct(S2C_DATA_PLATINUM_BUFF_CATALOG_ROW);
            Row->ServiceType = kServices[Service];
            Row->Grade = Grade;
            Row->SkillID = kGrades[Grade].SkillID;
            Row->SkillLevel = 1;
            Row->PricePerDay = kGrades[Grade].Price;
            Row->Selectable = Grade > PLATINUM_BUFF_GRADE_NORMAL;
            Catalog->RowCount++;
        }
    }
    PacketAppendMemoryCopy(kDayOptions, kDayOptionCount * (Int32)sizeof(Int32));
    PacketAppendMemoryCopy(&kDiscount, (Int32)sizeof(kDiscount));
    SocketSend(Server->ClientSocket, Client->Connection, Catalog);

    if (Character->PlatinumBuffSkillID) PlatinumBuffSendState(Server, Client, Character, false);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "PLATINUM_BUFF login: character=%d premium=%u skill=%d paid_grade=%d paid_until=%llu",
        Client->CharacterDatabaseID, Character->PremiumServiceType, Character->PlatinumBuffSkillID, Character->PlatinumBuffGrade,
        (unsigned long long)Character->PlatinumBuffExpiredAt);
}

Void PlatinumBuffPremiumChanged(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    if (Client->ClientVersion != 681 || !kServiceCount) return;
    if (PlatinumBuffSelectSkill(Character, GetTimestamp())) RTCharacterRefreshEquipmentAttributes(Server->Runtime, Character);
    if (Character->PlatinumBuffSkillID) PlatinumBuffSendState(Server, Client, Character, false);
}

Void PlatinumBuffUpdate(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    if (Client->ClientVersion != 681) return;
    const Timestamp Now = GetTimestamp();
    if (Character->PremiumServiceType && Character->PremiumExpiredAt < Now) {
        /* O proximo Premium da fila comeca 1 s depois do fim do atual (premium_activate) */
        if (Now <= Character->PremiumExpiredAt + 1) return;
        PremiumServiceLoad(Client, Character);
        PremiumServiceSendBenefits(Server, Client, Character);
        PremiumServiceSendState(Server, Client, Character);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Premium ended: character=%d next_service=%u", Client->CharacterDatabaseID, Character->PremiumServiceType);
    }
    const Int32 PreviousSkillID = Character->PlatinumBuffSkillID;
    if (!PlatinumBuffSelectSkill(Character, Now)) return;
    RTCharacterRefreshEquipmentAttributes(Server->Runtime, Character);
    PlatinumBuffSendState(Server, Client, Character, PreviousSkillID != 0);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "PLATINUM_BUFF changed: character=%d skill=%d previous=%d", Client->CharacterDatabaseID,
        Character->PlatinumBuffSkillID, PreviousSkillID);
}

/* Preco de um prazo quebrado, para cima, com a mesma conta em float do cliente (0x1402D92A4) */
static Int32 PlatinumBuffProratedPrice(Int64 Seconds, Int32 PricePerDay) {
    const Float32 Exact = (Float32)(Int32)Seconds / (Float32)PLATINUM_BUFF_DAY_SECONDS * (Float32)PricePerDay;
    const Int32 Whole = (Int32)Exact;
    return Exact > (Float32)Whole ? Whole + 1 : Whole;
}

/* 0x1402D91F0 */
static Int32 PlatinumBuffDiscounted(Int32 Price) {
    return Price - kDiscount * (Price / 100) - kDiscount * (Price % 100) / 100;
}

/* 1 = comprado; 0 = recusado (*Result diz por que); -1 = sem resposta do banco: pode ter cobrado ou nao */
static Int32 PlatinumBuffCommit(ClientContextRef Client, Int32 CurrentGrade, Int64 CurrentEnd, Int32 Grade, Int64 End, Int32 Price,
    UInt64* Balance, Int32* Result);

Void PlatinumBuffBuy(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const UInt8* Data, Int32 Length) {
    const Int64 Now = (Int64)GetTimestamp();
    Int32 Fields[4] = { 0 }; /* modo, [grau], [dias], preco */
    Int32 Result = PLATINUM_BUFF_FAILED, Grade = 0, Days = 0, ClientPrice = 0, Price = 0;
    Int64 End = 0;
    UInt64 Balance = 0;

    if (Length >= (Int32)sizeof(Int32)) memcpy(Fields, Data, sizeof(Int32));
    const Int32 Mode = Fields[0];
    const Int32 FieldCount = Mode == PLATINUM_BUFF_MODE_BUY ? 4 : 3;
    if (Mode < PLATINUM_BUFF_MODE_BUY || Mode > PLATINUM_BUFF_MODE_EXTEND || Length != FieldCount * (Int32)sizeof(Int32)) goto reply;
    memcpy(Fields, Data, (size_t)Length);
    ClientPrice = Fields[FieldCount - 1];
    if (Mode != PLATINUM_BUFF_MODE_EXTEND) Grade = Fields[1];
    if (Mode != PLATINUM_BUFF_MODE_UPGRADE) Days = Fields[FieldCount - 2];

    const Int32 Current = PlatinumBuffCurrentGrade(Character, (Timestamp)Now);
    if (!Current) {
        Result = PLATINUM_BUFF_PREMIUM_EXPIRED;
        goto reply;
    }
    const Bool HasPaid = Current > PLATINUM_BUFF_GRADE_NORMAL;
    const Int64 PremiumEnd = (Int64)Character->PremiumExpiredAt;
    const Int64 CurrentEnd = HasPaid ? (Int64)Character->PlatinumBuffExpiredAt : 0;
    /* Compra so a partir do Normal; subir e estender so com um grau pago */
    if (HasPaid == (Mode == PLATINUM_BUFF_MODE_BUY)) goto reply;
    if (Mode == PLATINUM_BUFF_MODE_EXTEND) Grade = Current;
    if (Grade <= PLATINUM_BUFF_GRADE_NORMAL || Grade > PLATINUM_BUFF_GRADE_MAX || !kGrades[Grade].SkillID ||
        (Mode == PLATINUM_BUFF_MODE_UPGRADE && Grade <= Current)) {
        Result = PLATINUM_BUFF_UNKNOWN;
        goto reply;
    }

    Int32 PricePerDay = kGrades[Grade].Price;
    if (Mode == PLATINUM_BUFF_MODE_UPGRADE) {
        PricePerDay -= kGrades[Current].Price;
        End = CurrentEnd;
        Price = PlatinumBuffProratedPrice(End - Now, PricePerDay);
    } else {
        Bool Offered = false;
        for (Int32 Index = 0; Index < kDayOptionCount; Index++) if (kDayOptions[Index] == Days) Offered = true;
        if (!Offered) goto reply;
        const Int64 Start = HasPaid ? CurrentEnd : Now;
        End = Start + (Int64)Days * PLATINUM_BUFF_DAY_SECONDS;
        Price = PricePerDay * Days;
        /* Nao passa do Premium: cobra so ate la */
        if (End >= PremiumEnd || (End - Now) / PLATINUM_BUFF_DAY_SECONDS > PLATINUM_BUFF_MAX_DAYS) {
            End = PremiumEnd;
            Price = PlatinumBuffProratedPrice(End - Start, PricePerDay);
        }
    }
    if (End <= Now || Price < 1) goto reply;
    Price = PlatinumBuffDiscounted(Price);

    /* Prazo quebrado: o preco muda com os segundos. Vale o que o cliente mostrou, se estiver perto. */
    const Int32 Tolerance = 1 + PlatinumBuffProratedPrice(PLATINUM_BUFF_CLOCK_TOLERANCE, PricePerDay);
    if (ClientPrice < 1 || abs(ClientPrice - Price) > Tolerance) {
        Result = PLATINUM_BUFF_PRICE_MISMATCH;
        goto reply;
    }

    const Int32 Committed = PlatinumBuffCommit(Client, HasPaid ? Current : 0, CurrentEnd, Grade, End, ClientPrice, &Balance, &Result);
    if (Committed < 0) {
        LogMessageFormat(LOG_LEVEL_ERROR, "PLATINUM_BUFF uncertain purchase, reconnect required: character=%d", Client->CharacterDatabaseID);
        SocketDisconnect(Server->ClientSocket, Client->Connection);
        return;
    }
    if (!Committed) goto reply;

    Result = PLATINUM_BUFF_OK;
    Character->PlatinumBuffGrade = Grade;
    Character->PlatinumBuffExpiredAt = (Timestamp)End;
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = Balance;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    if (PlatinumBuffSelectSkill(Character, (Timestamp)Now)) RTCharacterRefreshEquipmentAttributes(Server->Runtime, Character);

reply:
    LogMessageFormat(Result ? LOG_LEVEL_ERROR : LOG_LEVEL_CONNECTION,
        "PLATINUM_BUFF buy: character=%d result=%d mode=%d grade=%d days=%d client_price=%d price=%d until=%lld length=%d",
        Client->CharacterDatabaseID, Result, Mode, Grade, Days, ClientPrice, Price, (long long)End, Length);
    const UInt64 Gems = (UInt64)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];
    S2C_DATA_PURCHASE_PREMIUM_SERVICE* Response = PacketInit(S2C_DATA_PURCHASE_PREMIUM_SERVICE);
    Response->Command = S2C_OVERLORD_MASTERY_RESET;
    Response->Result = Result;
    Response->ServiceType = PLATINUM_BUFF_SERVICE;
    Response->ForceGemCount = Gems > INT32_MAX ? INT32_MAX : (Int32)Gems;
    SocketSend(Server->ClientSocket, Client->Connection, Response);
    if (Result == PLATINUM_BUFF_OK) PlatinumBuffSendState(Server, Client, Character, false);
}

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* PlatinumBuffDatabase(Void) {
    static PGconn* DB;
    if (DB && PQstatus(DB) != CONNECTION_OK) { PQfinish(DB); DB = NULL; }
    if (!DB) DB = ServerOptionsConnectDatabase("cabal-platinum-buff");
    return DB && PQstatus(DB) == CONNECTION_OK ? DB : NULL;
}

static Int32 PlatinumBuffCommit(ClientContextRef Client, Int32 CurrentGrade, Int64 CurrentEnd, Int32 Grade, Int64 End, Int32 Price,
    UInt64* Balance, Int32* Result) {
    PGconn* DB = PlatinumBuffDatabase();
    if (!DB) return 0;
    char Account[16], OldGrade[16], OldEnd[24], NewGrade[16], NewEnd[24], PriceText[16];
    snprintf(Account, sizeof(Account), "%d", Client->Account.AccountID);
    snprintf(OldGrade, sizeof(OldGrade), "%d", CurrentGrade);
    snprintf(OldEnd, sizeof(OldEnd), "%lld", (long long)CurrentEnd);
    snprintf(NewGrade, sizeof(NewGrade), "%d", Grade);
    snprintf(NewEnd, sizeof(NewEnd), "%lld", (long long)End);
    snprintf(PriceText, sizeof(PriceText), "%d", Price);
    const char* Values[6] = { Account, OldGrade, OldEnd, NewGrade, NewEnd, PriceText };
    PGresult* Rows = PQexecParams(DB, "SELECT platinum_buff_buy($1::int, $2::int, $3::bigint, $4::int, $5::bigint, $6::bigint)::text",
        6, NULL, Values, NULL, NULL, 0);
    Int32 Committed = 0;
    if (!Rows || PQstatus(DB) != CONNECTION_OK) {
        Committed = -1;
    } else if (PQresultStatus(Rows) != PGRES_TUPLES_OK || PQntuples(Rows) != 1 || PQgetisnull(Rows, 0, 0)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "PLATINUM_BUFF purchase failed (migration 0090 required): %s", PQerrorMessage(DB));
    } else if (PQgetvalue(Rows, 0, 0)[0] == '-') {
        *Result = atoi(PQgetvalue(Rows, 0, 0)) == -1 ? PLATINUM_BUFF_NO_GEMS : PLATINUM_BUFF_FAILED;
    } else {
        *Balance = strtoull(PQgetvalue(Rows, 0, 0), NULL, 10);
        Committed = 1;
    }
    PQclear(Rows);
    return Committed;
}

static Bool PlatinumBuffReadPaid(ClientContextRef Client, RTCharacterRef Character) {
    PGconn* DB = PlatinumBuffDatabase();
    if (!DB) return false;
    char Account[16];
    snprintf(Account, sizeof(Account), "%d", Client->Account.AccountID);
    const char* Values[1] = { Account };
    PGresult* Rows = PQexecParams(DB, "SELECT grade, expired_at FROM account_platinum_buff WHERE account_id = $1::int",
        1, NULL, Values, NULL, NULL, 0);
    const Bool Ok = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK;
    if (Ok && PQntuples(Rows) == 1) {
        const Int32 Grade = atoi(PQgetvalue(Rows, 0, 0));
        const Timestamp ExpiredAt = (Timestamp)strtoull(PQgetvalue(Rows, 0, 1), NULL, 10);
        if (Grade > PLATINUM_BUFF_GRADE_NORMAL && Grade <= PLATINUM_BUFF_GRADE_MAX && ExpiredAt > GetTimestamp()) {
            Character->PlatinumBuffGrade = Grade;
            Character->PlatinumBuffExpiredAt = ExpiredAt;
        }
    }
    PQclear(Rows);
    return Ok;
}
#else
static Int32 PlatinumBuffCommit(ClientContextRef Client, Int32 CurrentGrade, Int64 CurrentEnd, Int32 Grade, Int64 End, Int32 Price,
    UInt64* Balance, Int32* Result) {
    (void)Client; (void)CurrentGrade; (void)CurrentEnd; (void)Grade; (void)End; (void)Price; (void)Balance; (void)Result;
    return 0;
}
static Bool PlatinumBuffReadPaid(ClientContextRef Client, RTCharacterRef Character) { (void)Client; (void)Character; return false; }
#endif

Bool PlatinumBuffLoad(ClientContextRef Client, RTCharacterRef Character) {
    Character->PlatinumBuffGrade = 0;
    Character->PlatinumBuffExpiredAt = 0;
    Character->PlatinumBuffSkillID = 0;
    if (Client->ClientVersion != 681 || !kServiceCount) return true;
    const Bool Ok = PlatinumBuffReadPaid(Client, Character);
    PlatinumBuffSelectSkill(Character, GetTimestamp());
    return Ok;
}
