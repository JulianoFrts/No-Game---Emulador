#include "DatabaseConnection.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "CashShopData.h"
#include "CashShopQuantity.h"
#include "WarehouseState.h"
#include "CashShopReply.h"
#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
#include <stdlib.h>

/* Declarado em OnMail.c: lista os itens nao-claimados do inventario cash */
extern Int32 CashAppendList(Int32 CharacterID);

/* The eCoin balance belongs to the account and lives in editor_account_wallet (the web panel edits the same row).
 * The client asks for it with C2S 2181 and receives it as a UInt32 in S2C 2182. */
static PGconn* WalletConnection;

static Bool WalletConnectionReady(Void) {
    if (WalletConnection && PQstatus(WalletConnection) == CONNECTION_OK) return true;
    if (WalletConnection) { PQfinish(WalletConnection); WalletConnection = NULL; }
    WalletConnection = ServerOptionsConnectDatabase("cabal-wallet");
    return WalletConnection && PQstatus(WalletConnection) == CONNECTION_OK;
}

static Bool WalletReadECoin(Int32 AccountID, UInt32* Amount) {
    *Amount = 0;
    if (!WalletConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", AccountID);
    const char* Params[1] = {Id};
    PGresult* Result = PQexecParams(WalletConnection, "SELECT ecoin::text FROM editor_account_wallet WHERE account_id=$1::int", 1, NULL, Params, NULL, NULL, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_TUPLES_OK;
    if (Ok && PQntuples(Result) == 1) {
        unsigned long long Value = strtoull(PQgetvalue(Result, 0, 0), NULL, 10);
        *Amount = Value > 0xffffffffULL ? 0xffffffffU : (UInt32)Value;
    }
    if (!Ok) LogMessageFormat(LOG_LEVEL_ERROR, "Wallet read failed for account %d", AccountID);
    PQclear(Result);
    return Ok;
}

/* Adds eCoins to the account wallet (a gift card was used); returns the new balance */
Bool WalletAddECoin(Int32 AccountID, UInt64 Amount, UInt32* Balance) {
    *Balance = 0;
    if (!WalletConnectionReady()) return false;
    char Id[16], Add[24];
    snprintf(Id, sizeof(Id), "%d", AccountID);
    snprintf(Add, sizeof(Add), "%llu", (unsigned long long)Amount);
    const char* Params[2] = {Id, Add};
    PGresult* Result = PQexecParams(WalletConnection,
        "INSERT INTO editor_account_wallet(account_id, ecoin) VALUES($1::int, $2::numeric) ON CONFLICT (account_id) DO UPDATE SET ecoin = editor_account_wallet.ecoin + $2::numeric RETURNING ecoin::text",
        2, NULL, Params, NULL, NULL, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1;
    if (Ok) {
        unsigned long long Value = strtoull(PQgetvalue(Result, 0, 0), NULL, 10);
        *Balance = Value > 0xffffffffULL ? 0xffffffffU : (UInt32)Value;
    }
    PQclear(Result);
    return Ok;
}

/* Arcane Gems belong to the account too (editor_account_balances.force_gems, the same value the web panel shows), so they
 * survive logging out and are the same for every character of the account. Returns false when the account has no row. */
Bool WalletReadGems(Int32 AccountID, UInt64* Gems) {
    if (!WalletConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", AccountID);
    const char* Params[1] = {Id};
    PGresult* Result = PQexecParams(WalletConnection, "SELECT force_gems::text FROM editor_account_balances WHERE account_id=$1::int", 1, NULL, Params, NULL, NULL, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1;
    if (Ok) *Gems = strtoull(PQgetvalue(Result, 0, 0), NULL, 10);
    PQclear(Result);
    return Ok;
}

/* Adds gems (gem package used) to the account balance and returns the new total */
Bool WalletAddGems(Int32 AccountID, UInt64 Amount, UInt64* Balance) {
    *Balance = 0;
    if (!WalletConnectionReady()) return false;
    char Id[16], Add[24];
    snprintf(Id, sizeof(Id), "%d", AccountID);
    snprintf(Add, sizeof(Add), "%llu", (unsigned long long)Amount);
    const char* Params[2] = {Id, Add};
    PGresult* Result = PQexecParams(WalletConnection,
        "INSERT INTO editor_account_balances(account_id, force_gems) VALUES($1::int, $2::numeric) ON CONFLICT (account_id) DO UPDATE SET force_gems = editor_account_balances.force_gems + $2::numeric RETURNING force_gems::text",
        2, NULL, Params, NULL, NULL, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1;
    if (Ok) *Balance = strtoull(PQgetvalue(Result, 0, 0), NULL, 10);
    PQclear(Result);
    return Ok;
}

/* Takes gems from the account balance when it has enough (cash shop purchase); returns the new total */
Bool WalletSpendGems(Int32 AccountID, UInt64 Amount, UInt64* Balance) {
    *Balance = 0;
    if (!WalletConnectionReady()) return false;
    char Id[16], Sub[24];
    snprintf(Id, sizeof(Id), "%d", AccountID);
    snprintf(Sub, sizeof(Sub), "%llu", (unsigned long long)Amount);
    const char* Params[2] = {Id, Sub};
    PGresult* Result = PQexecParams(WalletConnection,
        "UPDATE editor_account_balances SET force_gems = force_gems - $2::numeric WHERE account_id=$1::int AND force_gems >= $2::numeric RETURNING force_gems::text",
        2, NULL, Params, NULL, NULL, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1;
    if (Ok) *Balance = strtoull(PQgetvalue(Result, 0, 0), NULL, 10);
    PQclear(Result);
    return Ok;
}
#else
Bool WalletSpendGems(Int32 AccountID, UInt64 Amount, UInt64* Balance) { (void)AccountID; (void)Amount; *Balance = 0; return false; }
Bool WalletReadGems(Int32 AccountID, UInt64* Gems) { (void)AccountID; (void)Gems; return false; }
Bool WalletAddGems(Int32 AccountID, UInt64 Amount, UInt64* Balance) { (void)AccountID; (void)Amount; *Balance = 0; return false; }
static Bool WalletReadECoin(Int32 AccountID, UInt32* Amount) { (void)AccountID; *Amount = 999; return true; }
Bool WalletAddECoin(Int32 AccountID, UInt64 Amount, UInt32* Balance) { (void)AccountID; (void)Amount; *Balance = 0; return false; }
#endif


/* Cash shop catalog. The six tabs, their products (records of the official S2C 2565 list) and the packages are kept in the database
 * (cashshop_tab, cashshop_product, cashshop_package; edited from the web editor). When the database cannot be read the captured static
 * data of CashShopData.h is used, so the shop never goes empty because of a database problem. */
#define CASHSHOP_RECORD_SIZE 321
#define CASHSHOP_MAX_PRODUCTS 128
#define CASHSHOP_PACKAGE_MAX 8192

typedef struct {
    UInt8 Record[CASHSHOP_RECORD_SIZE];
    UInt16 Slot;
    UInt32 Limit;
    UInt32 Price;
    UInt32 PackageID;
    Int64 SaleStart;
    Int64 SaleEnd;
    Int32 ProductID;
} CashShopProductData;

typedef struct {
    UInt8 ID;
    Bool Enabled;
    Char Name[20];
} CashShopTabData;

/* Writes the editable fields over the 321 byte record: slot +0, item +2, options +10, duration type +18, price in gems +42, package id +314 / +318 */
static Void CashShopFillRecord(CashShopProductData* Product, UInt64 Item, UInt64 Options, UInt32 DurationType) {
    memcpy(Product->Record, &Product->Slot, 2);
    memcpy(Product->Record + 2, &Item, 8);
    memcpy(Product->Record + 10, &Options, 8);
    memcpy(Product->Record + 18, &DurationType, 4);
    memcpy(Product->Record + 42, &Product->Price, 4);
    if (Product->PackageID) {
        memcpy(Product->Record + 314, &Product->PackageID, 4);
        memcpy(Product->Record + 318, &Product->PackageID, 4);
    }
}

#ifdef CABAL_DATABASE_POSTGRESQL
static Int32 CashShopHexByte(char Character) {
    if (Character >= '0' && Character <= '9') return Character - '0';
    if (Character >= 'a' && Character <= 'f') return Character - 'a' + 10;
    if (Character >= 'A' && Character <= 'F') return Character - 'A' + 10;
    return 0;
}

static Int32 CashShopDecodeHex(const char* Text, UInt8* Out, Int32 Capacity) {
    Int32 Length = (Int32)strlen(Text) / 2;
    if (Length > Capacity) Length = Capacity;
    for (Int32 Index = 0; Index < Length; Index++) Out[Index] = (UInt8)(CashShopHexByte(Text[Index * 2]) * 16 + CashShopHexByte(Text[Index * 2 + 1]));
    return Length;
}

/* Products of a tab page in slot order; -1 when the database cannot be read */
static Int32 CashShopDBProducts(UInt16 Tab, UInt16 Page, CashShopProductData* Out) {
    if (!WalletConnectionReady()) return -1;
    char TabText[8], PageText[8];
    snprintf(TabText, sizeof(TabText), "%u", Tab);
    snprintf(PageText, sizeof(PageText), "%u", Page);
    const char* Params[2] = {TabText, PageText};
    PGresult* Result = PQexecParams(WalletConnection,
        "SELECT p.slot, encode(p.raw,'hex'), p.item::text, p.item_options::text, p.duration_type, p.price_gems::text, COALESCE(p.package_id,0), "
        "p.purchase_limit, COALESCE(EXTRACT(EPOCH FROM p.sale_start)::bigint,0), COALESCE(EXTRACT(EPOCH FROM p.sale_end)::bigint,0), p.id "
        "FROM cashshop_product p JOIN cashshop_tab t ON t.tab_id = p.tab_id "
        "WHERE p.tab_id=$1::int AND p.page=$2::int AND p.enabled AND t.enabled ORDER BY p.slot LIMIT 128",
        2, NULL, Params, NULL, NULL, 0);
    if (!Result || PQresultStatus(Result) != PGRES_TUPLES_OK) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Cash shop products read failed for tab %u", Tab);
        PQclear(Result);
        return -1;
    }
    Int32 Count = PQntuples(Result);
    if (Count > CASHSHOP_MAX_PRODUCTS) Count = CASHSHOP_MAX_PRODUCTS;
    for (Int32 Row = 0; Row < Count; Row++) {
        CashShopProductData* Product = &Out[Row];
        memset(Product, 0, sizeof(*Product));
        CashShopDecodeHex(PQgetvalue(Result, Row, 1), Product->Record, CASHSHOP_RECORD_SIZE);
        Product->Slot = (UInt16)atoi(PQgetvalue(Result, Row, 0));
        UInt64 Item = (UInt64)strtoll(PQgetvalue(Result, Row, 2), NULL, 10);
        UInt64 Options = (UInt64)strtoll(PQgetvalue(Result, Row, 3), NULL, 10);
        UInt32 DurationType = (UInt32)atoi(PQgetvalue(Result, Row, 4));
        unsigned long long Price = strtoull(PQgetvalue(Result, Row, 5), NULL, 10);
        Product->Price = Price > 0xffffffffULL ? 0xffffffffU : (UInt32)Price;
        Product->PackageID = (UInt32)atoi(PQgetvalue(Result, Row, 6));
        Product->Limit = (UInt32)atoi(PQgetvalue(Result, Row, 7));
        Product->SaleStart = strtoll(PQgetvalue(Result, Row, 8), NULL, 10);
        Product->SaleEnd = strtoll(PQgetvalue(Result, Row, 9), NULL, 10);
        Product->ProductID = atoi(PQgetvalue(Result, Row, 10));
        CashShopFillRecord(Product, Item, Options, DurationType);
    }
    PQclear(Result);
    return Count;
}

static Void CashShopDBTabs(CashShopTabData Tabs[6]) {
    if (!WalletConnectionReady()) return;
    PGresult* Result = PQexec(WalletConnection,
        "SELECT tab_id, name, enabled::int FROM cashshop_tab ORDER BY COALESCE(display_order,tab_id),tab_id");
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 6) {
        for (Int32 Row = 0; Row < 6; Row++) {
            Tabs[Row].ID = (UInt8)atoi(PQgetvalue(Result, Row, 0));
            Tabs[Row].Enabled = atoi(PQgetvalue(Result, Row, 2)) != 0;
            strncpy(Tabs[Row].Name, PQgetvalue(Result, Row, 1), sizeof(Tabs[Row].Name) - 1);
        }
    }
    PQclear(Result);
}

/* Package detail (S2C 2622 body) by package id */
static Int32 CashShopDBPackage(UInt32 PackageID, UInt8* Out) {
    if (!WalletConnectionReady()) return -1;
    char IdText[16];
    snprintf(IdText, sizeof(IdText), "%u", PackageID);
    const char* Params[1] = {IdText};
    PGresult* Result = PQexecParams(WalletConnection, "SELECT encode(detail,'hex') FROM cashshop_package WHERE package_id=$1::int", 1, NULL, Params, NULL, NULL, 0);
    Int32 Length = -1;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK) Length = PQntuples(Result) == 1 ? CashShopDecodeHex(PQgetvalue(Result, 0, 0), Out, CASHSHOP_PACKAGE_MAX) : 0;
    PQclear(Result);
    return Length;
}

/* Package info (S2C 2576 body: id, name, description) kept by the web editor */
static Int32 CashShopDBPackageInfo(UInt32 PackageID, UInt8* Out) {
    if (!WalletConnectionReady()) return -1;
    char IdText[16];
    snprintf(IdText, sizeof(IdText), "%u", PackageID);
    const char* Params[1] = {IdText};
    PGresult* Result = PQexecParams(WalletConnection, "SELECT encode(info,'hex') FROM cashshop_package WHERE package_id=$1::int AND info IS NOT NULL", 1, NULL, Params, NULL, NULL, 0);
    Int32 Length = -1;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK) Length = PQntuples(Result) == 1 ? CashShopDecodeHex(PQgetvalue(Result, 0, 0), Out, CASHSHOP_PACKAGE_MAX) : 0;
    PQclear(Result);
    return Length;
}
/* Units of a product the account already bought (purchase limit) */
static UInt32 CashShopDBPurchased(Int32 AccountID, Int32 ProductID) {
    if (!WalletConnectionReady()) return 0;
    char Account[16], Product[16];
    snprintf(Account, sizeof(Account), "%d", AccountID);
    snprintf(Product, sizeof(Product), "%d", ProductID);
    const char* Params[2] = {Account, Product};
    PGresult* Result = PQexecParams(WalletConnection, "SELECT COALESCE(SUM(items),0)::text FROM cashshop_purchase WHERE account_id=$1::int AND product_id=$2::int", 2, NULL, Params, NULL, NULL, 0);
    UInt32 Total = 0;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) Total = (UInt32)strtoul(PQgetvalue(Result, 0, 0), NULL, 10);
    PQclear(Result);
    return Total;
}

static Void CashShopDBRecordPurchase(Int32 AccountID, Int32 CharacterID, Int32 ProductID, UInt64 Price, Int32 Items) {
    if (!WalletConnectionReady()) return;
    char Account[16], Character[16], Product[16], PriceText[24], ItemsText[16];
    snprintf(Account, sizeof(Account), "%d", AccountID);
    snprintf(Character, sizeof(Character), "%d", CharacterID);
    snprintf(Product, sizeof(Product), "%d", ProductID);
    snprintf(PriceText, sizeof(PriceText), "%llu", (unsigned long long)Price);
    snprintf(ItemsText, sizeof(ItemsText), "%d", Items);
    const char* Params[5] = {Account, Character, Product, PriceText, ItemsText};
    PGresult* Result = PQexecParams(WalletConnection,
        "INSERT INTO cashshop_purchase(account_id, character_id, product_id, price_gems, items) VALUES ($1::int, $2::int, NULLIF($3::int,0), $4::bigint, $5::int)",
        5, NULL, Params, NULL, NULL, 0);
    PQclear(Result);
}
#else
static Int32 CashShopDBProducts(UInt16 Tab, UInt16 Page, CashShopProductData* Out) { (void)Tab; (void)Page; (void)Out; return -1; }
static Void CashShopDBTabs(CashShopTabData Tabs[6]) { (void)Tabs; }
static Int32 CashShopDBPackage(UInt32 PackageID, UInt8* Out) { (void)PackageID; (void)Out; return -1; }
static Int32 CashShopDBPackageInfo(UInt32 PackageID, UInt8* Out) { (void)PackageID; (void)Out; return -1; }
static UInt32 CashShopDBPurchased(Int32 AccountID, Int32 ProductID) { (void)AccountID; (void)ProductID; return 0; }
static Void CashShopDBRecordPurchase(Int32 AccountID, Int32 CharacterID, Int32 ProductID, UInt64 Price, Int32 Items) { (void)AccountID; (void)CharacterID; (void)ProductID; (void)Price; (void)Items; }
#endif

// Static fallback (official captures): product limits of the package tab, by slot
static const UInt32 kCashShopStaticLimits[] = { 30, 1, 1, 50, 50, 60, 60 };

static Int32 CashShopStaticProducts(UInt16 Tab, UInt16 Page, CashShopProductData* Out) {
    const unsigned char* Data = NULL;
    Int32 Length = 0;
    if (Page == 0) {
        if (Tab == 0) { Data = kCashShopItems_tab0; Length = (Int32)sizeof(kCashShopItems_tab0); }
        else if (Tab == 1) { Data = kCashShopItems_tab1; Length = (Int32)sizeof(kCashShopItems_tab1); }
        else if (Tab == 5) { Data = kCashShopItems_tab5; Length = (Int32)sizeof(kCashShopItems_tab5); }
    }
    if (!Data) return 0;
    Int32 Count = Data[4] | (Data[5] << 8);
    Int32 Result = 0;
    for (Int32 Index = 0; Index < Count && Result < CASHSHOP_MAX_PRODUCTS && 6 + (Index + 1) * CASHSHOP_RECORD_SIZE <= Length; Index++) {
        CashShopProductData* Product = &Out[Result++];
        memset(Product, 0, sizeof(*Product));
        memcpy(Product->Record, Data + 6 + Index * CASHSHOP_RECORD_SIZE, CASHSHOP_RECORD_SIZE);
        Product->Slot = (UInt16)(Product->Record[0] | (Product->Record[1] << 8));
        memcpy(&Product->Price, Product->Record + 42, 4);
        if (Tab == 0) {
            memcpy(&Product->PackageID, Product->Record + 314, 4);
            if (Product->Slot < sizeof(kCashShopStaticLimits) / sizeof(kCashShopStaticLimits[0])) Product->Limit = kCashShopStaticLimits[Product->Slot];
        }
    }
    return Result;
}

/* Products of a tab page: from the database, or the static data when the database cannot be read */
static Int32 CashShopProducts(UInt16 Tab, UInt16 Page, CashShopProductData* Out) {
    Int32 Count = CashShopDBProducts(Tab, Page, Out);
    return Count >= 0 ? Count : CashShopStaticProducts(Tab, Page, Out);
}

/* Package detail by id into Out (CASHSHOP_PACKAGE_MAX bytes); length or 0 */
static Int32 CashShopPackage(UInt32 PackageID, UInt8* Out) {
    Int32 Length = CashShopDBPackage(PackageID, Out);
    if (Length > 0) return Length;
    if (Length == 0) return 0;
    for (Int32 Index = 0; Index < (Int32)(sizeof(kCashShopPackageDetails) / sizeof(kCashShopPackageDetails[0])); Index++) {
        const unsigned char* Candidate = kCashShopPackageDetails[Index].Data;
        if ((UInt32)(Candidate[2] | (Candidate[3] << 8)) == PackageID) {
            memcpy(Out, Candidate, kCashShopPackageDetails[Index].Length);
            return (Int32)kCashShopPackageDetails[Index].Length;
        }
    }
    return 0;
}

// Item duration types (caz.enc.xml <item_duration>): type, days. 31 = permanent. The package entries carry days, the products a type.
static const struct { Int32 Type; Int32 Days; } kCashShopDurations[] = {
    { 9, 1 }, { 10, 3 }, { 11, 5 }, { 12, 7 }, { 13, 10 }, { 14, 14 }, { 15, 15 }, { 16, 20 }, { 17, 30 },
    { 18, 45 }, { 19, 60 }, { 20, 90 }, { 21, 100 }, { 22, 120 }, { 23, 180 }, { 24, 270 }, { 25, 365 },
};
/* Dias fora da tabela (6, 8, 9...) usam o menor tipo que cobre os dias; antes viravam 31 (permanente) com data de validade
   e travavam o inventario (07/11) - RTItemDurationIndexForDays */
static Int32 CashShopTypeForDays(Int32 Days) {
    for (Int32 Index = 0; Index < (Int32)(sizeof(kCashShopDurations) / sizeof(kCashShopDurations[0])); Index++) if (kCashShopDurations[Index].Days == Days) return kCashShopDurations[Index].Type;
    return RTItemDurationIndexForDays(Days);
}
static Int32 CashShopDaysForType(Int32 Type) {
    for (Int32 Index = 0; Index < (Int32)(sizeof(kCashShopDurations) / sizeof(kCashShopDurations[0])); Index++) if (kCashShopDurations[Index].Type == Type) return kCashShopDurations[Index].Days;
    return 0;
}
static Int32 CashShopEnabledTabs(CashShopTabData Tabs[6]) {
    CashShopDBTabs(Tabs);
    // A tab without products stays hidden: the client only redraws a tab when a list arrives, so an empty one would show the previous tab's panel
    static CashShopProductData Probe[CASHSHOP_MAX_PRODUCTS];
    Int32 Count = 0;
    for (Int32 Index = 0; Index < 6; Index++) {
        if (Tabs[Index].Enabled && CashShopProducts(Tabs[Index].ID, 0, Probe) > 0) Count++;
        else Tabs[Index].Enabled = false;
    }
    if (Count == 0) {
        for (Int32 Index = 0; Index < 6; Index++) if (Tabs[Index].ID == 0) Tabs[Index].Enabled = true;
        Count = 1;
    }
    return Count;
}

static Int32 CashShopRealTab(ClientContextRef Client, UInt32 Displayed) {
    return Client && Displayed < Client->CashShopTabCount ? Client->CashShopTabs[Displayed] : -1;
}

// Buying uses the same slot numbers as the page sent to this connection.
static UInt64 CashShopPageOrder(const CashShopProductData* Products, Int32 Count) {
    UInt64 Hash = 14695981039346656037ULL;
    for (Int32 Index = 0; Index < Count; Index++) {
        UInt64 Entry = ((UInt64)(UInt32)Products[Index].ProductID << 16) | Products[Index].Slot;
        Hash = (Hash ^ Entry) * 1099511628211ULL;
    }
    return Count > 0 ? Hash | 1ULL : 0;
}

CLIENT_PROCEDURE_BINDING(OPEN_CASHSHOP) {
    if (!Character) return SocketDisconnect(Socket, Connection);

    // Opcode 2243 in CabalMain.exe is the craft request / amity response (string 434: "Você conseguiu aumentar seu nível de criação").
    // Official Cash Shop opening does not use S2C 2243; it is driven entirely by C2S 2627 (GET_CASHSHOP_LIST) and balance packets.
}

CLIENT_PROCEDURE_BINDING(GET_CASHSHOP_LIST) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    CashShopTabData Tabs[6] = {
        {0, true, "Pacote"}, {1, true, "Suporte"}, {2, true, "Troca"},
        {3, true, "Equipamento"}, {4, true, "Aprimoramento"}, {5, true, "Especial"}
    };
    Client->CashShopTabCount = (UInt8)CashShopEnabledTabs(Tabs);
    memset(Client->CashShopPageOrder, 0, sizeof(Client->CashShopPageOrder));

    S2C_DATA_GET_CASHSHOP_LIST* Response = PacketInit(S2C_DATA_GET_CASHSHOP_LIST);
    Response->Command = S2C_GET_CASHSHOP_LIST;
    Response->Result = 1;
    Response->Count = Client->CashShopTabCount;
    Int32 Position = 0;
    for (Int32 Index = 0; Index < 6; Index++) {
        if (!Tabs[Index].Enabled) continue;
        S2C_DATA_GET_CASHSHOP_LIST_INDEX* Tab = PacketAppendStruct(S2C_DATA_GET_CASHSHOP_LIST_INDEX);
        Client->CashShopTabs[Position] = Tabs[Index].ID;
        Tab->TabID = (UInt8)Position++;
        strncpy(Tab->Name, Tabs[Index].Name, sizeof(Tab->Name) - 1);
    }
    // The official packet is 171 bytes: one trailing byte after the last record.
    PacketAppendMemoryCopy("\0", 1);
    SocketSend(Socket, Connection, Response);

    // Then one tab definition per tab (S2C 2628, 62 bytes each, captured); the name starts at byte 11
    Position = 0;
    for (Int32 Index = 0; Index < 6; Index++) {
        if (!Tabs[Index].Enabled) continue;
        UInt8 Definition[sizeof(kCashShopTabs[0])];
        memcpy(Definition, kCashShopTabs[Tabs[Index].ID], sizeof(Definition));
        Definition[3] = (UInt8)Position++;
        memset(Definition + 11, 0, 20);
        memcpy(Definition + 11, Tabs[Index].Name, strlen(Tabs[Index].Name));
        S2C_DATA_CASHSHOP_REFRESH* Packet2628 = PacketInit(S2C_DATA_CASHSHOP_REFRESH);
        Packet2628->Command = S2C_CASHSHOP_REFRESH;
        PacketAppendMemoryCopy(Definition, (Int32)sizeof(Definition));
        SocketSend(Socket, Connection, Packet2628);
    }
}

// Sends the item list of a tab page (S2C 2565); nothing when the page has no products
static Void CashShopSendItems(SocketRef Socket, SocketConnectionRef Connection, ClientContextRef Client,
                              UInt16 Tab, UInt16 Page, const CashShopProductData* Products, Int32 Count) {
    if (Page < sizeof(Client->CashShopPageOrder[0]) / sizeof(Client->CashShopPageOrder[0][0]))
        Client->CashShopPageOrder[Tab][Page] = CashShopPageOrder(Products, Count);
    if (Count <= 0) return;

    S2C_DATA_GET_CASHSHOP_ITEMS* Items = PacketInit(S2C_DATA_GET_CASHSHOP_ITEMS);
    Items->Command = S2C_GET_CASHSHOP_ITEMS;
    UInt16 Header[3] = { Tab, Page, (UInt16)Count };
    PacketAppendMemoryCopy(Header, (Int32)sizeof(Header));
    for (Int32 Index = 0; Index < Count; Index++) PacketAppendMemoryCopy(Products[Index].Record, CASHSHOP_RECORD_SIZE);
    SocketSend(Socket, Connection, Items);
}

CLIENT_PROCEDURE_BINDING(GET_CASHSHOP_TAB) {
    if (!Character) return SocketDisconnect(Socket, Connection);

    static CashShopProductData Products[CASHSHOP_MAX_PRODUCTS];
    UInt32 Tab = Packet->TabID;
    Int32 RealTab = CashShopRealTab(Client, Tab);
    Int32 Count = RealTab < 0 ? 0 : CashShopProducts((UInt16)RealTab, 0, Products);
    // The sale window defaults to open (the official windows had expired and the client shows "Vencido(a)")
    Int64 Now = (Int64)time(NULL);

    // The official server sends the item list of the tab first
    if (RealTab >= 0) CashShopSendItems(Socket, Connection, Client, (UInt16)Tab, 0, Products, Count);

    static const UInt16 kLists[] = { 2629, 2630, 2631, 2632, 2633, 2634, 2636, 2637, 2638, 2639 };
    for (Int32 List = 0; List < (Int32)(sizeof(kLists) / sizeof(kLists[0])); List++) {
        UInt16 Command = kLists[List];
        // All ten messages share the same header layout, only the command differs.
        S2C_DATA_CASHSHOP_LIST_2629* Response = PacketInit(S2C_DATA_CASHSHOP_LIST_2629);
        Response->Command = Command;
        Response->TabID = Tab;
        Response->Count = 0;
        if (Command == 2629 && Count > 0) {
            // Sale period of each product: 23 bytes (UInt32 0, UInt16 slot, UInt8 0, UInt64 start, UInt64 end)
            Response->Count = (UInt16)Count;
            for (Int32 Index = 0; Index < Count; Index++) {
                UInt64 SaleStart = Products[Index].SaleStart > 0 ? (UInt64)Products[Index].SaleStart : (UInt64)(Now - 86400);
                UInt64 SaleEnd = Products[Index].SaleEnd > 0 ? (UInt64)Products[Index].SaleEnd : (UInt64)(Now + 365LL * 86400);
                UInt8* Record = PacketAppendMemory(23);
                memset(Record, 0, 23);
                memcpy(Record + 4, &Products[Index].Slot, 2);
                memcpy(Record + 7, &SaleStart, 8);
                memcpy(Record + 15, &SaleEnd, 8);
            }
        } else if (Command == 2633 && Count > 0) {
            // Purchase limit per account: 11 bytes (UInt32 0, UInt16 slot, UInt8 0, UInt32 limit), only for limited products
            UInt16 Limited = 0;
            for (Int32 Index = 0; Index < Count; Index++) if (Products[Index].Limit) Limited++;
            Response->Count = Limited;
            for (Int32 Index = 0; Index < Count; Index++) {
                if (!Products[Index].Limit) continue;
                UInt8* Record = PacketAppendMemory(11);
                memset(Record, 0, 11);
                memcpy(Record + 4, &Products[Index].Slot, 2);
                memcpy(Record + 7, &Products[Index].Limit, 4);
            }
        }
        SocketSend(Socket, Connection, Response);
    }

    // The official server follows the package tab lists with one detail message per package.
    static UInt8 Detail[CASHSHOP_PACKAGE_MAX];
    for (Int32 Index = 0; Index < Count; Index++) {
        if (!Products[Index].PackageID) continue;
        Bool Duplicate = false;
        for (Int32 Previous = 0; Previous < Index; Previous++) if (Products[Previous].PackageID == Products[Index].PackageID) Duplicate = true;
        Int32 Length = Duplicate ? 0 : CashShopPackage(Products[Index].PackageID, Detail);
        if (Length <= 0) continue;
        S2C_DATA_CASHSHOP_PACKAGE* Package = PacketInit(S2C_DATA_CASHSHOP_PACKAGE);
        Package->Command = S2C_CASHSHOP_PACKAGE;
        PacketAppendMemoryCopy(Detail, Length);
        SocketSend(Socket, Connection, Package);
    }
}

// Item list of a tab page (C2S 2565)
CLIENT_PROCEDURE_BINDING(GET_CASHSHOP_ITEMS) {
    if (!Character) return SocketDisconnect(Socket, Connection);

    Int32 RealTab = CashShopRealTab(Client, Packet->TabID);
    if (RealTab < 0) return;
    static CashShopProductData Products[CASHSHOP_MAX_PRODUCTS];
    Int32 Count = CashShopProducts((UInt16)RealTab, Packet->Page, Products);
    CashShopSendItems(Socket, Connection, Client, Packet->TabID, Packet->Page, Products, Count);
}

// Package info for the panel under the package picture (name and description); asked by the client when a package is selected
CLIENT_PROCEDURE_BINDING(GET_CASHSHOP_PACKAGE_INFO) {
    if (!Character) return SocketDisconnect(Socket, Connection);

    static UInt8 Info[CASHSHOP_PACKAGE_MAX];
    Int32 Length = CashShopDBPackageInfo(Packet->PackageID, Info);
    if (Length <= 0) return;
    S2C_DATA_GET_CASHSHOP_PACKAGE_INFO* Response = PacketInit(S2C_DATA_GET_CASHSHOP_PACKAGE_INFO);
    Response->Command = S2C_GET_CASHSHOP_PACKAGE_INFO;
    PacketAppendMemoryCopy(Info, Length);
    SocketSend(Socket, Connection, Response);
}
/* Resposta de compra concluida: S2C 2567 (Item = 0, o item fica so no Inventario Cash e vai para o inventario com CASH_INVENTORY_RECEIVE),
   a lista do Inventario Cash e o eCoin (S2C 2182 e o campo de eCoin do cliente; a compra nao o altera, as Gems ficam no banco) */
static Void CashShopSendBuyReply(SocketRef Socket, SocketConnectionRef Connection, Int32 AccountID, Int32 CharacterID) {
    S2C_DATA_CASHSHOP_BUY* Response = PacketInit(S2C_DATA_CASHSHOP_BUY);
    Response->Command = S2C_CASHSHOP_BUY;
    Response->Result = 0;
    Response->Item = 0;
    Response->ItemOptions = 0;
    Response->ItemDuration = 0;
    SocketSend(Socket, Connection, Response);

    S2C_DATA_CASH_INVENTORY_LIST* ListResponse = PacketInit(S2C_DATA_CASH_INVENTORY_LIST);
    ListResponse->Command = S2C_CASH_INVENTORY_LIST;
    ListResponse->Result = 0;
    ListResponse->Count = (UInt16)CashAppendList(CharacterID);
    SocketSend(Socket, Connection, ListResponse);

    UInt32 ECoin = 0;
    WalletReadECoin(AccountID, &ECoin);
    S2C_DATA_GET_CASH_BALANCE* BalanceResponse = PacketInit(S2C_DATA_GET_CASH_BALANCE);
    BalanceResponse->Command = S2C_GET_CASH_BALANCE;
    BalanceResponse->Amount = ECoin;
    SocketSend(Socket, Connection, BalanceResponse);
}

/* Atraso da resposta: o ChatSvr confere as Gems a cada 250 ms (ChatSvr/OnMail.c), entao 700 ms cobre a leitura e o envio do 2068.
   O cliente trava a loja ate a resposta chegar, entao nao ha segunda compra no meio. */
#define CASHSHOP_REPLY_DELAY_MS 700
#define CASHSHOP_PENDING_MAX 64

typedef struct {
    Bool Used;
    Int32 ConnectionID;
    Int32 AccountID;
    Int32 CharacterID;
    Timestamp DueAt;
} CashShopPendingReply;

static CashShopPendingReply kCashShopPending[CASHSHOP_PENDING_MAX];

/* false quando a fila esta cheia (a resposta e enviada na hora) */
static Bool CashShopQueueReply(Int32 ConnectionID, Int32 AccountID, Int32 CharacterID) {
    for (Int32 Index = 0; Index < CASHSHOP_PENDING_MAX; Index++) {
        CashShopPendingReply* Pending = &kCashShopPending[Index];
        if (Pending->Used) continue;
        Pending->Used = true;
        Pending->ConnectionID = ConnectionID;
        Pending->AccountID = AccountID;
        Pending->CharacterID = CharacterID;
        Pending->DueAt = GetMonotonicMilliseconds() + CASHSHOP_REPLY_DELAY_MS;
        return true;
    }
    return false;
}

Void CashShopFlushPendingReplies(ServerContextRef Server) {
    Timestamp Now = GetMonotonicMilliseconds();
    for (Int32 Index = 0; Index < CASHSHOP_PENDING_MAX; Index++) {
        CashShopPendingReply* Pending = &kCashShopPending[Index];
        if (!Pending->Used || Now < Pending->DueAt) continue;
        Pending->Used = false;
        // The purchase is already in the database; a client that left gets the items in the cash inventory on the next login
        SocketConnectionRef Connection = SocketGetConnection(Server->ClientSocket, Pending->ConnectionID);
        if (Connection) CashShopSendBuyReply(Server->ClientSocket, Connection, Pending->AccountID, Pending->CharacterID);
    }
}

// Purchase (C2S 2567). The product record gives the item, options, duration type and the price in gems; packages put every item of the
// package in the cash inventory, other products go into the inventory slot the client picked. The reply layout comes from the client
// receiver 0x1408f5fcc (the official reply was never captured). Enabled with Features.CashShopBuy=1.
CLIENT_PROCEDURE_BINDING(CASHSHOP_BUY) {
    if (!Character) return SocketDisconnect(Socket, Connection);

    if (!ServerOptionsGet()->CashShopBuy || !Client) {
        S2C_DATA_CASHSHOP_BUY* Response = PacketInit(S2C_DATA_CASHSHOP_BUY);
        Response->Command = S2C_CASHSHOP_BUY;
        Response->Result = 5;
        return SocketSend(Socket, Connection, Response);
    }

    LogMessageFormat(LOG_LEVEL_CONNECTION, "CASHSHOP_BUY request: account=%d tab=%u page=%u index=%u slots=%u length=%u",
        Client->Account.AccountID, (UInt32)Packet->TabID, (UInt32)Packet->Page, (UInt32)Packet->Index,
        (UInt32)Packet->SlotCount, (UInt32)Packet->Signature.Length);
    static CashShopProductData Products[CASHSHOP_MAX_PRODUCTS];
    Int32 RealTab = CashShopRealTab(Client, Packet->TabID);
    Int32 Count = RealTab < 0 ? 0 : CashShopProducts((UInt16)RealTab, Packet->Page, Products);
    CashShopProductData* Product = NULL;
    for (Int32 Index = 0; Index < Count; Index++) if (Products[Index].Slot == Packet->Index) { Product = &Products[Index]; break; }

    S2C_DATA_CASHSHOP_BUY* Response = PacketInit(S2C_DATA_CASHSHOP_BUY);
    Response->Command = S2C_CASHSHOP_BUY;
    Response->Result = 5;
    if (!Product || Packet->Page >= sizeof(Client->CashShopPageOrder[0]) / sizeof(Client->CashShopPageOrder[0][0]) ||
        Client->CashShopPageOrder[Packet->TabID][Packet->Page] != CashShopPageOrder(Products, Count))
        return SocketSend(Socket, Connection, Response);

    /* QTD da janela = SlotCount (o cliente reserva um slot do inventario por unidade; log 20261107 00:48). */
    Int32 Quantity = CashShopBuyQuantity(Packet->SlotCount);
    UInt64 TotalPrice = 0;
    if (Quantity < 1 || !CashShopBuyTotal(Product->Price, Quantity, &TotalPrice)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "CASHSHOP_BUY refused: invalid quantity %u", (UInt32)Packet->SlotCount);
        return SocketSend(Socket, Connection, Response);
    }

    // Purchase limit per account (counts the units of this purchase)
    if (Product->Limit && Product->ProductID &&
        !CashShopBuyWithinLimit(Product->Limit, CashShopDBPurchased(Client->Account.AccountID, Product->ProductID), Quantity)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "CASHSHOP_BUY refused: purchase limit %u for product %d (quantity %d)", Product->Limit, Product->ProductID, Quantity);
        return SocketSend(Socket, Connection, Response);
    }

    UInt64 ItemValue = 0, Options = 0;
    UInt32 DurationType = 0;
    memcpy(&ItemValue, Product->Record + 2, 8);
    memcpy(&Options, Product->Record + 10, 8);
    memcpy(&DurationType, Product->Record + 18, 4);

    // Packages: the detail (2622 body) has the item count at byte 1 and 22 byte entries from byte 105: days (UInt16), item, options, duration type
    static UInt8 Detail[CASHSHOP_PACKAGE_MAX];
    Bool IsPackage = RealTab == 0 && Product->PackageID;
    if (IsPackage) {
        Int32 Length = CashShopPackage(Product->PackageID, Detail);
        if (Length < 105 || Length < 105 + 22 * Detail[1]) return SocketSend(Socket, Connection, Response);
    }

    // Everything goes to the cash inventory (never straight into the inventory); the client receives it with C2S 419
    // Compra paga com Gems/Diamantes (moeda azul do personagem)
    UInt64 Balance = 0;
    if (TotalPrice) {
        /* Deduz as Gems no banco de dados (editor_account_balances.force_gems) e obtém o novo saldo */
        if (!WalletSpendGems(Client->Account.AccountID, TotalPrice, &Balance)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "CASHSHOP_BUY refused: insufficient gems in wallet for account %d",
                Client->Account.AccountID);
            return SocketSend(Socket, Connection, Response);
        }
        /* Sincroniza o personagem com o saldo do banco */
        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = Balance;
    }

    Int32 Delivered = 0, Added = 0;
    for (Int32 Unit = 0; Unit < Quantity; Unit++) {
        Bool UnitOk = false;
        if (IsPackage) {
            for (Int32 Index = 0; Index < Detail[1]; Index++) {
                const UInt8* Entry = Detail + 105 + Index * 22;
                UInt16 Days = (UInt16)(Entry[0] | (Entry[1] << 8));
                UInt64 EntryItem = 0, EntryOptions = 0;
                memcpy(&EntryItem, Entry + 2, 8);
                memcpy(&EntryOptions, Entry + 10, 8);
                Int32 DurationIndex = Days == 0 ? 31 : CashShopTypeForDays(Days);
                if (CashAddItem(Client->CharacterDatabaseID, EntryItem, EntryOptions, DurationIndex, Days)) { Added++; UnitOk = true; }
            }
        } else {
            Int32 DurationIndex = DurationType ? (Int32)DurationType : 31;
            Int32 Days = CashShopDaysForType(DurationIndex);
            UInt64 DeliveredOptions = Options;
            RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, (UInt32)(ItemValue & RUNTIME_ITEM_MASK_INDEX));
            if (ItemData && (ItemData->ItemType == RUNTIME_ITEM_TYPE_POTION_SPECIAL ||
                             ItemData->ItemType == RUNTIME_ITEM_TYPE_QUEST_S ||
                             ItemData->ItemType == RUNTIME_ITEM_TYPE_QUEST_N)) {
                UInt64 Mask = RTItemStackCountMask(ItemData->ItemType);
                UInt64 Count = DeliveredOptions & Mask;
                if (Count < 1) Count = 1;
                if (ItemData->MaxStackSize > 1 && Count > (UInt64)ItemData->MaxStackSize) Count = (UInt64)ItemData->MaxStackSize;
                DeliveredOptions = RTItemNormalizeOptions(ItemData, (DeliveredOptions & ~Mask) | Count);
            } else if (ItemData && ItemData->MaxStackSize > 1) {
                if (DeliveredOptions > (UInt64)ItemData->MaxStackSize) {
                    DeliveredOptions = (UInt64)ItemData->MaxStackSize;
                }
            }
            const Int32 Loose = ItemData ? CashShopLooseUnits(ItemData->ItemType, RTItemClientMaxStackSize(ItemData), Options) : 1;
            if (Loose > 1) DeliveredOptions = 0;
            for (Int32 Index = 0; Index < Loose; Index++) {
                if (CashAddItem(Client->CharacterDatabaseID, ItemValue, DeliveredOptions, DurationIndex, Days)) { Added++; UnitOk = true; }
            }
        }
        if (!UnitOk) break;
        Delivered++;
    }

    // Units that could not be delivered are refunded (all of them when nothing was delivered)
    if (Delivered < Quantity && Product->Price) {
        UInt64 Back = 0;
        if (WalletAddGems(Client->Account.AccountID, (UInt64)Product->Price * (UInt64)(Quantity - Delivered), &Back)) {
            Balance = Back;
            Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = Balance;
        }
    }
    if (Delivered == 0) return SocketSend(Socket, Connection, Response);

    if (Product->Price) Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = Balance;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    CashShopDBRecordPurchase(Client->Account.AccountID, Client->CharacterDatabaseID, Product->ProductID,
        (UInt64)Product->Price * (UInt64)Delivered, Delivered);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "CASHSHOP_BUY ok: product=%d quantity=%d delivered=%d items=%d to the cash inventory, price=%llu gems=%llu",
        Product->ProductID, Quantity, Delivered, Added, (unsigned long long)((UInt64)Product->Price * (UInt64)Delivered), (unsigned long long)Balance);
    /* O receptor do 2567 so desconta as Gems na tela por item posto no inventario (Item = 0 aqui, entao nada) e redesenha o contador da
       loja com o valor que tiver. O valor novo chega pelo ChatSvr (S2C 2068, so tratado na conexao do Chat; ChatSvr/OnForceGem.c), entao a
       resposta e adiada ate o 2068 passar: sem isso a loja ficava uma compra atrasada (14/11). */
    if (!CashShopQueueReply(Connection->ID, Client->Account.AccountID, Client->CharacterDatabaseID))
        CashShopSendBuyReply(Socket, Connection, Client->Account.AccountID, Client->CharacterDatabaseID);
    return;
}


CLIENT_PROCEDURE_BINDING(GET_CASH_BALANCE) {
    if (!Character || !Client) goto error;

    /* S2C 2182 preenche o campo de eCoin do cliente: devolve o eCoin da conta (editor_account_wallet), nao as Gems */
    UInt32 Amount = 0;
    WalletReadECoin(Client->Account.AccountID, &Amount);

    S2C_DATA_GET_CASH_BALANCE* Response = PacketInit(S2C_DATA_GET_CASH_BALANCE);
    Response->Command = S2C_GET_CASH_BALANCE;
    Response->Amount = Amount;
	return SocketSend(Socket, Connection, Response);

error:
	return SocketDisconnect(Socket, Connection);
}
