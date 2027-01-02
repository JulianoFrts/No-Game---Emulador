#include "BlessingBeadService.h"
#include "ClientProtocol.h"
#include "DatabaseConnection.h"
#include "EventPass.h"
#include "Initialize.h"
#include "PremiumService.h"
#include "RuntimeLib/BlessingBeadProfile.h"
#include "BurnEvent.h"
#include "ForceGemPrices.h"
#include <CoreLib/Archive.h>
#include <CoreLib/ParsePrimitives.h>
#include <CoreLib/ServerDataArchive.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

_Static_assert(sizeof(S2C_DATA_NFY_ADD_BLESSING_BEAD) == 28, "EP42 bead activation packet");

static RTItemDuration BlessingBeadDuration(Timestamp ExpiresAt, Timestamp Now) {
    // Caz item_duration indices in increasing order of duration.
    static const UInt8 Indices[] = { 26,29,27,1,28,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25 };
    static const UInt32 Minutes[] = { 3,10,30,60,90,120,180,240,300,360,600,720,1440,4320,7200,
        10080,14400,20160,21600,28800,43200,64800,86400,129600,144000,172800,259200,388800,525600 };
    RTItemDuration Duration = { 0 };
    UInt64 Remaining = (ExpiresAt - Now + 59) / 60;
    size_t Index = 0;
    while (Index + 1 < sizeof(Indices) && Remaining > Minutes[Index]) Index++;
    time_t Expiry = (time_t)ExpiresAt + (Int32)ServerOptionsGet()->UtcOffsetHours * 3600;
    struct tm Local;
#ifdef _WIN32
    if (gmtime_s(&Local, &Expiry) != 0) return Duration;
#else
    if (!gmtime_r(&Expiry, &Local)) return Duration;
#endif
    if (Local.tm_year < 100 || Local.tm_year > 227) return Duration;
    Duration.DurationIndex = Indices[Index];
    Duration.Year = Local.tm_year - 100;
    Duration.Month = Local.tm_mon + 1;
    Duration.Day = Local.tm_mday;
    Duration.Hour = Local.tm_hour;
    Duration.Minute = Local.tm_min;
    return Duration;
}

UInt32 BlessingBeadServiceWriteInitialize(ServerContextRef Server, RTCharacterRef Character, UInt8 *Frame,
    UInt32 Length, UInt32 Capacity, UInt32 Offset) {
    if (Offset < EP42_INITIALIZE_PREFIX_SIZE || Offset > Length || Length > Capacity || Length > UINT16_MAX)
        return Length;
    struct _RTItemSlot Slots[RUNTIME_CHARACTER_MAX_BLESSING_BEADS] = { 0 };
    UInt32 Count = 0;
    Timestamp Now = GetTimestamp();
    for (UInt32 Index = 0; Index < Character->BlessingBeadCount &&
            Index < RUNTIME_CHARACTER_MAX_BLESSING_BEADS; Index++) {
        const RTActiveBlessingBead *Bead = &Character->BlessingBeads[Index];
        if (!Bead->ItemID || Bead->ExpiredAt <= Now || RTBlessingBeadItemIsUnused(Bead->ItemID)) continue;
        RTItemDuration Duration = BlessingBeadDuration(Bead->ExpiredAt, Now);
        if (!Duration.Serial) continue;
        Slots[Count].Item.ID = Bead->ItemID;
        Slots[Count].SlotIndex = Bead->BeadID;
        Slots[Count].ItemDuration = Duration;
        Count++;
    }

    if (Server) {
        struct _ConfigBurnEvent* Event = &Server->Config->BurnEvent;
        UInt64 Start = 0, End = 0;
        Int32 BurnActive = 0;
        BurnEventGetSchedule(Event->Enabled, Event->RecurringWeekend, Event->Start, Event->End,
            Event->UtcOffsetMinutes, (UInt64)Now, &Start, &End, &BurnActive);
        if (BurnActive && End > (UInt64)Now && Count < RUNTIME_CHARACTER_MAX_BLESSING_BEADS) {
            RTItemDuration Duration = BlessingBeadDuration((Timestamp)End, Now);
            if (Duration.Serial) {
                Slots[Count].Item.ID = 2407;
                Slots[Count].SlotIndex = BURN_EVENT_BEAD_ID;
                Slots[Count].ItemDuration = Duration;
                Count++;
            }
        }
    }

    UInt32 Bytes = Count * sizeof(Slots[0]);
    if (!Bytes || Bytes > Capacity - Length || Bytes > UINT16_MAX - Length) return Length;
    // EP42 INITIALIZE reader 0x14088e259 -> 0x14062d058 consumes 30 bytes per bead.
    memmove(Frame + Offset + Bytes, Frame + Offset, Length - Offset);
    memcpy(Frame + Offset, Slots, Bytes);
    Frame[0x3cf] = (UInt8)Count;
    ((PacketRef)Frame)->Length = (UInt16)(Length + Bytes);
    return Length + Bytes;
}

static Void BlessingBeadUseReply(ServerContextRef Server, ClientContextRef Client, UInt8 Result) {
    S2C_DATA_USE_ITEM *Response = PacketInit(S2C_DATA_USE_ITEM);
    Response->Command = S2C_USE_ITEM;
    Response->Result = Result;
    SocketSend(Server->ClientSocket, Client->Connection, Response);
}

Bool BlessingBeadServiceQueue(ClientContextRef Client, RTCharacterRef Character, UInt16 SlotIndex) {
    if (!Client || !Character || Client->ClientVersion != 681 || Client->Account.AccountID <= 0 ||
        Client->CharacterDatabaseID <= 0 || SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE ||
        Client->BlessingBeadUsePending || Character->InventoryInfo.Count > RUNTIME_INVENTORY_TOTAL_SIZE) return false;
    for (UInt32 I = 0; I < Character->InventoryInfo.Count; I++) {
        const struct _RTItemSlot *Slot = &Character->InventoryInfo.Slots[I];
        if (Slot->SlotIndex != SlotIndex) continue;
        Client->BlessingBeadUseSlot = SlotIndex;
        Client->BlessingBeadUseSerial = Slot->Item.Serial;
        Client->BlessingBeadUseOptions = Slot->ItemOptions;
        Client->BlessingBeadUseDeadline = GetMonotonicMilliseconds() + SERVER_DBSYNC_TIMEOUT_ACK;
        Client->BlessingBeadUsePending = true;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
        return true;
    }
    return false;
}

Void BlessingBeadServiceProcess(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    if (!Server || !Client || !Character || !Client->BlessingBeadUsePending) return;
    if (GetMonotonicMilliseconds() >= Client->BlessingBeadUseDeadline) goto failure;
    if (Character->SyncState.PendingMask || (Character->SyncMask & RUNTIME_CHARACTER_SYNC_INVENTORY)) return;
    if (!Character->InventoryInfo.Count || Character->InventoryInfo.Count > RUNTIME_INVENTORY_TOTAL_SIZE) goto failure;
    UInt32 Found = Character->InventoryInfo.Count;
    for (UInt32 I = 0; I < Character->InventoryInfo.Count; I++) {
        const struct _RTItemSlot *Slot = &Character->InventoryInfo.Slots[I];
        if (Slot->SlotIndex == Client->BlessingBeadUseSlot && Slot->Item.Serial == Client->BlessingBeadUseSerial &&
            Slot->ItemOptions == Client->BlessingBeadUseOptions) { Found = I; break; }
    }
    if (Found == Character->InventoryInfo.Count) goto failure;
#ifdef CABAL_DATABASE_POSTGRESQL
    struct _RTCharacterInventoryInfo *After = malloc(sizeof(*After));
    if (!After) goto failure;
    memcpy(After, &Character->InventoryInfo, sizeof(*After));
    if (Found + 1 < After->Count) {
        memmove(&After->Slots[Found], &After->Slots[Found + 1], (After->Count - Found - 1) * sizeof(After->Slots[0]));
    }
    After->Count--;
    static PGconn *DB;
    if (DB && PQstatus(DB) != CONNECTION_OK) { PQfinish(DB); DB = NULL; }
    if (!DB) DB = ServerOptionsConnectDatabase("cabal-blessing-bead-use");
    if (!DB || PQstatus(DB) != CONNECTION_OK) { free(After); goto failure; }
    char Account[16], CharacterID[16], SlotID[16];
    snprintf(Account, sizeof Account, "%d", Client->Account.AccountID);
    snprintf(CharacterID, sizeof CharacterID, "%d", Client->CharacterDatabaseID);
    snprintf(SlotID, sizeof SlotID, "%u", Client->BlessingBeadUseSlot);
    const char *Values[] = { Account, CharacterID, SlotID, (const char*)&Character->InventoryInfo, (const char*)After };
    Oid Types[] = { 23, 23, 23, 17, 17 };
    int Lengths[] = { 0, 0, 0, sizeof(*After), sizeof(*After) };
    int Formats[] = { 0, 0, 0, 1, 1 };
    PGresult *Rows = PQexecParams(DB,
        "WITH activated AS MATERIALIZED ("
        "    SELECT blessing_bead_use_item($1::int,$2::int,$3::int,$4::bytea,$5::bytea,gen_random_uuid()) AS r"
        ") "
        "SELECT r->>'bead_id', r->>'item_id', r->>'expired_at' FROM activated",
        5, Types, Values, Lengths, Formats, 0);
    if (!Rows || PQstatus(DB) != CONNECTION_OK) {
        PQclear(Rows); free(After); Client->BlessingBeadUsePending = false;
        SocketDisconnect(Server->ClientSocket, Client->Connection); return;
    }
    Bool Ok = PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1 && PQnfields(Rows) == 3;
    if (!Ok) {
        const char *State = PQresultErrorField(Rows, PG_DIAG_SQLSTATE);
        const char *Reason = PQresultErrorField(Rows, PG_DIAG_MESSAGE_PRIMARY);
        LogMessageFormat(LOG_LEVEL_WARNING,
            "Blessing bead database rejected: account=%d character=%d slot=%u sqlstate=%s reason=%s",
            Client->Account.AccountID, Client->CharacterDatabaseID, Client->BlessingBeadUseSlot,
            State ? State : "unknown", Reason ? Reason : "unexpected_result");
        PQclear(Rows);
        free(After);
        goto failure;
    }
    UInt16 BeadID = (UInt16)atoi(PQgetvalue(Rows, 0, 0));
    UInt32 ItemID = (UInt32)strtoul(PQgetvalue(Rows, 0, 1), NULL, 10);
    Timestamp ExpiresAt = (Timestamp)strtoll(PQgetvalue(Rows, 0, 2), NULL, 10);
    PQclear(Rows);
    memcpy(&Character->InventoryInfo, After, sizeof(*After));
    free(After);
    Client->BlessingBeadUsePending = false;
    if (!BlessingBeadServiceLoad(Client, Character))
        LogMessage(LOG_LEVEL_WARNING, "Blessing bead state reload failed after activation");
    LogMessageFormat(LOG_LEVEL_INFO, "Blessing bead activated: account=%d character=%d slot=%u",
        Client->Account.AccountID, Client->CharacterDatabaseID, Client->BlessingBeadUseSlot);
    BlessingBeadUseReply(Server, Client, 0);
    /* EventPass "Usar Item": a Perola nao passa pela contagem de OnUseItem.c */
    EventPassCount(Server, Client, EVENT_PASS_MISSION_USE_ITEM, ItemID & (UInt32)RUNTIME_ITEM_MASK_INDEX, 1);
    Timestamp Now = GetTimestamp();
    if (ItemID && BeadID && ExpiresAt > Now) {
        S2C_DATA_NFY_ADD_BLESSING_BEAD *Update = PacketInit(S2C_DATA_NFY_ADD_BLESSING_BEAD);
        Update->Command = S2C_NFY_ADD_BLESSING_BEAD;
        Update->ItemKind = ItemID;
        Update->ItemOptions = 0;
        Update->SlotIndex = BeadID;
        Update->Duration = BlessingBeadDuration(ExpiresAt, Now).Serial;
        SocketSend(Server->ClientSocket, Client->Connection, Update);
    }
    PremiumServiceSendBenefits(Server, Client, Character);
    return;
#endif
failure:
    Client->BlessingBeadUsePending = false;
    LogMessageFormat(LOG_LEVEL_INFO, "Blessing bead use rejected: account=%d character=%d slot=%u",
        Client->Account.AccountID, Client->CharacterDatabaseID, Client->BlessingBeadUseSlot);
    BlessingBeadUseReply(Server, Client, 1);
}

/* Customizacao da Perola: linhas, percentuais e precos de ServerData/bead_customizing.xml. As linhas 1 a 6 tem percentual e as 7 a 10
   sao pacotes. O cliente recebe tudo no S2C 2644 (receptor EP42 0x1408A5A3C), apos o cabecalho: u8, u8, u8 n1, u8 n2, u8 n3, u16 n4,
   u16 n5, u8 n6, u8 n7 e as listas:
   1) n1 x {u8 linha, u16 preco de cada 10%}                 2) n2 x {u16 percentual, u8 desconto%}
   3) n3 x {u8 linha, u16 percentual minimo, u16 maximo}     4) n4 x {u8 linha, u8 duracao, u16 preco}
   5) n5 x {u8 linha, u8, u16 desconto% da duracao}          6) n6 x {u8 linhas escolhidas, u8 desconto%}
   7) n7 x {u8 linha, u8 0 = percentual ou 1 = pacote, u8 posicao na janela}
   Preco no cliente (0x14008E138): lista 4 x (preco base do servico 12 do S2C 2571 + lista 1 x percentual / 10). Sem descontos.
   No pedido, a duracao sai da posicao na lista da linha 1: todas as linhas precisam das mesmas duracoes, na mesma ordem. */
#define BEAD_CUSTOMIZING_PATH "ServerData/bead_customizing.xml"
#define BEAD_CUSTOMIZING_SERVICE 12
#define BEAD_CUSTOMIZING_ROWS 11
#define BEAD_CUSTOMIZING_FIRST_PACKAGE 7
#define BEAD_CUSTOMIZING_MAX_DURATIONS 24

typedef struct { UInt32 Position, UnitPrice, Minimum, Maximum; } BeadCustomizingRow;
typedef struct { UInt32 ID; UInt32 Price[BEAD_CUSTOMIZING_ROWS]; } BeadCustomizingDuration;
static BeadCustomizingRow kBeadRows[BEAD_CUSTOMIZING_ROWS];
static BeadCustomizingDuration kBeadDurations[BEAD_CUSTOMIZING_MAX_DURATIONS];
static Int32 kBeadDurationCount = 0;
static UInt8 kBeadCustomizing[2048];
static Int32 kBeadCustomizingLength = -1;

/* Le o XML; NULL ou o nome da parte invalida */
static const Char* BeadCustomizingParse(Archive* Xml) {
    static const struct { Int32 Row; const Char* Name; } Packages[] = { { 7, "superior" }, { 8, "extra" }, { 9, "suprema" }, { 10, "extrema" } };
    Int32 Root = ArchiveNodeGetChildByPath(Xml, -1, "bead_customizing");
    if (Root < 0) return "bead_customizing";
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Xml, Root, "row"); It; It = ArchiveQueryNodeIteratorNext(Xml, It)) {
        UInt32 Number = 0;
        BeadCustomizingRow Row = { 0 };
        if (!ParseAttributeUInt32(Xml, It->Index, "number", &Number) || Number < 1 || Number >= BEAD_CUSTOMIZING_ROWS ||
            kBeadRows[Number].Position || !ParseAttributeUInt32(Xml, It->Index, "position", &Row.Position) ||
            Row.Position < 1 || Row.Position >= BEAD_CUSTOMIZING_ROWS) return "row";
        if (Number < BEAD_CUSTOMIZING_FIRST_PACKAGE &&
            (!ParseAttributeUInt32(Xml, It->Index, "min", &Row.Minimum) || !ParseAttributeUInt32(Xml, It->Index, "max", &Row.Maximum) ||
             !ParseAttributeUInt32(Xml, It->Index, "unit_price", &Row.UnitPrice) || Row.Minimum < 10 || Row.Minimum % 10 ||
             Row.Maximum < Row.Minimum || Row.Maximum > 1000 || Row.Maximum % 10 || Row.UnitPrice > 10000)) return "row percent";
        kBeadRows[Number] = Row;
    }
    /* A linha 1 e a referencia das duracoes no cliente */
    if (!kBeadRows[1].Position) return "row 1";
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Xml, Root, "duration"); It; It = ArchiveQueryNodeIteratorNext(Xml, It)) {
        BeadCustomizingDuration Entry = { 0 };
        UInt32 Percent = 0;
        /* 1 a 25: de 1 hora a 1 ano; 26 a 29 sao minutos e o cliente nao mostra */
        if (kBeadDurationCount == BEAD_CUSTOMIZING_MAX_DURATIONS || !ParseAttributeUInt32(Xml, It->Index, "id", &Entry.ID) ||
            Entry.ID < 1 || Entry.ID > 25 || !ParseAttributeUInt32(Xml, It->Index, "percent", &Percent) || Percent < 1 || Percent > 10000) return "duration";
        for (Int32 Index = 0; Index < kBeadDurationCount; Index++) if (kBeadDurations[Index].ID == Entry.ID) return "duration";
        for (Int32 Row = 1; Row < BEAD_CUSTOMIZING_FIRST_PACKAGE; Row++) Entry.Price[Row] = Percent;
        for (size_t Index = 0; Index < sizeof(Packages) / sizeof(Packages[0]); Index++) {
            UInt32 Price = 0;
            if (!ParseAttributeUInt32(Xml, It->Index, (CString)Packages[Index].Name, &Price) || Price < 1 || Price > 0xFFFFU) return "duration price";
            Entry.Price[Packages[Index].Row] = Price;
        }
        kBeadDurations[kBeadDurationCount++] = Entry;
    }
    return kBeadDurationCount > 0 ? NULL : "duration";
}

static UInt8* BeadCustomizingAppend(Int32 Size) {
    if (kBeadCustomizingLength + Size > (Int32)sizeof(kBeadCustomizing)) return NULL;
    UInt8* Record = kBeadCustomizing + kBeadCustomizingLength;
    kBeadCustomizingLength += Size;
    return Record;
}

static Void BeadCustomizingWrite16(UInt8* Target, UInt32 Value) {
    Target[0] = (UInt8)Value;
    Target[1] = (UInt8)(Value >> 8);
}

/* Monta o corpo do S2C 2644 com o que foi lido */
static Bool BeadCustomizingBuild(Void) {
    UInt8* Header = BeadCustomizingAppend(11);
    UInt8* Record;
    UInt32 Prices = 0;
    for (Int32 Row = 1; Row < BEAD_CUSTOMIZING_FIRST_PACKAGE; Row++) {
        if (!kBeadRows[Row].Position) continue;
        if (!(Record = BeadCustomizingAppend(3))) return false;
        Record[0] = (UInt8)Row;
        BeadCustomizingWrite16(Record + 1, kBeadRows[Row].UnitPrice);
        Header[2]++;
    }
    for (Int32 Row = 1; Row < BEAD_CUSTOMIZING_FIRST_PACKAGE; Row++) {
        if (!kBeadRows[Row].Position) continue;
        if (!(Record = BeadCustomizingAppend(5))) return false;
        Record[0] = (UInt8)Row;
        BeadCustomizingWrite16(Record + 1, kBeadRows[Row].Minimum);
        BeadCustomizingWrite16(Record + 3, kBeadRows[Row].Maximum);
        Header[4]++;
    }
    for (Int32 Row = 1; Row < BEAD_CUSTOMIZING_ROWS; Row++) {
        if (!kBeadRows[Row].Position) continue;
        for (Int32 Index = 0; Index < kBeadDurationCount; Index++) {
            if (!(Record = BeadCustomizingAppend(4))) return false;
            Record[0] = (UInt8)Row;
            Record[1] = (UInt8)kBeadDurations[Index].ID;
            BeadCustomizingWrite16(Record + 2, kBeadDurations[Index].Price[Row]);
            Prices++;
        }
    }
    BeadCustomizingWrite16(Header + 5, Prices);
    /* Lista 5: uma entrada (desconto 0) para cada preco, porque o cliente le pela posicao da duracao sem conferir o tamanho */
    for (Int32 Row = 1; Row < BEAD_CUSTOMIZING_ROWS; Row++) {
        if (!kBeadRows[Row].Position) continue;
        for (Int32 Index = 0; Index < kBeadDurationCount; Index++) {
            if (!(Record = BeadCustomizingAppend(4))) return false;
            Record[0] = (UInt8)Row;
        }
    }
    BeadCustomizingWrite16(Header + 7, Prices);
    for (Int32 Row = 1; Row < BEAD_CUSTOMIZING_ROWS; Row++) {
        if (!kBeadRows[Row].Position) continue;
        if (!(Record = BeadCustomizingAppend(3))) return false;
        Record[0] = (UInt8)Row;
        Record[1] = Row >= BEAD_CUSTOMIZING_FIRST_PACKAGE ? 1 : 0;
        Record[2] = (UInt8)kBeadRows[Row].Position;
        Header[10]++;
    }
    return true;
}

Int32 BlessingBeadCustomizingData(const UInt8** Data) {
    if (kBeadCustomizingLength < 0) {
        kBeadCustomizingLength = 0;
        Archive Xml = { 0 };
        const Char* Invalid = "file";
        if (ServerDataArchiveExists(BEAD_CUSTOMIZING_PATH) && ServerDataLoadArchive(&Xml, BEAD_CUSTOMIZING_PATH, false)) {
            Invalid = BeadCustomizingParse(&Xml);
            ArchiveUnload(&Xml);
            if (!Invalid && !BeadCustomizingBuild()) Invalid = "size";
        }
        if (Invalid) {
            kBeadCustomizingLength = 0;
            kBeadDurationCount = 0;
            memset(kBeadRows, 0, sizeof(kBeadRows));
            LogMessageFormat(LOG_LEVEL_ERROR, "Bead customizing disabled: invalid <%s> in %s", Invalid, BEAD_CUSTOMIZING_PATH);
        } else {
            LogMessageFormat(LOG_LEVEL_CONNECTION, "Bead customizing data: bytes=%d durations=%d", kBeadCustomizingLength, kBeadDurationCount);
        }
    }
    if (Data) *Data = kBeadCustomizing;
    return kBeadCustomizingLength;
}

Int32 BlessingBeadCustomizingPrice(Int32 Row, Int32 DurationID, Int32 Percent) {
    if (BlessingBeadCustomizingData(NULL) <= 0 || Row < 1 || Row >= BEAD_CUSTOMIZING_ROWS || !kBeadRows[Row].Position || Percent < 0) return -1;
    Int32 Base = -1;
    for (size_t Index = 0; Index < sizeof(kForceGemPrices) / sizeof(kForceGemPrices[0]); Index++) {
        if (kForceGemPrices[Index].Pool == BEAD_CUSTOMIZING_SERVICE && kForceGemPrices[Index].Index == Row) Base = kForceGemPrices[Index].Price;
    }
    if (Base < 0) return -1;
    Int32 Units = Row < BEAD_CUSTOMIZING_FIRST_PACKAGE ? Percent / 10 : 0;
    for (Int32 Index = 0; Index < kBeadDurationCount; Index++) {
        if (kBeadDurations[Index].ID != (UInt32)DurationID) continue;
        Int64 Price = (Int64)kBeadDurations[Index].Price[Row] * (Base + (Int64)Units * kBeadRows[Row].UnitPrice);
        return Price > 0 && Price <= INT32_MAX ? (Int32)Price : -1;
    }
    return -1;
}

Bool BlessingBeadCustomizingPercentRange(Int32 Row, Int32* Minimum, Int32* Maximum) {
    if (BlessingBeadCustomizingData(NULL) <= 0 || Row < 1 || Row >= BEAD_CUSTOMIZING_FIRST_PACKAGE || !kBeadRows[Row].Position) return false;
    *Minimum = (Int32)kBeadRows[Row].Minimum;
    *Maximum = (Int32)kBeadRows[Row].Maximum;
    return true;
}

Bool BlessingBeadServiceBuy(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, UInt32 ItemID, Int64 Seconds, Int32 Percent) {
    if (!Server || !Client || !Character || Client->Account.AccountID <= 0 || !ItemID || Seconds <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    static PGconn *DB;
    if (DB && PQstatus(DB) != CONNECTION_OK) { PQfinish(DB); DB = NULL; }
    if (!DB) DB = ServerOptionsConnectDatabase("cabal-blessing-bead-buy");
    if (!DB || PQstatus(DB) != CONNECTION_OK) return false;
    char Account[16], CharacterID[16], Item[24], SecondsText[24], PercentText[16];
    snprintf(Account, sizeof Account, "%d", Client->Account.AccountID);
    snprintf(CharacterID, sizeof CharacterID, "%d", Client->CharacterDatabaseID);
    snprintf(Item, sizeof Item, "%u", ItemID);
    snprintf(SecondsText, sizeof SecondsText, "%lld", (long long)Seconds);
    snprintf(PercentText, sizeof PercentText, "%d", Percent);
    const char *Values[] = { Account, CharacterID, Item, SecondsText, PercentText };
    /* Por personagem (migracao 0047): respeita a remocao feita pelo painel (character_blessing_beads) */
    PGresult *Rows = PQexecParams(DB,
        "SELECT r->>'bead_id', r->>'expired_at' FROM (SELECT blessing_bead_buy($1::int, $2::int, $3::bigint, $4::bigint, $5::int) AS r) AS bought",
        5, NULL, Values, NULL, NULL, 0);
    if (!Rows || PQresultStatus(Rows) != PGRES_TUPLES_OK || PQntuples(Rows) != 1 || PQnfields(Rows) != 2) {
        const char *Reason = Rows ? PQresultErrorField(Rows, PG_DIAG_MESSAGE_PRIMARY) : NULL;
        LogMessageFormat(LOG_LEVEL_ERROR, "Blessing bead buy rejected by database: account=%d item=%u reason=%s",
            Client->Account.AccountID, ItemID, Reason ? Reason : "unexpected_result");
        PQclear(Rows);
        return false;
    }
    UInt16 BeadID = (UInt16)atoi(PQgetvalue(Rows, 0, 0));
    Timestamp ExpiresAt = (Timestamp)strtoll(PQgetvalue(Rows, 0, 1), NULL, 10);
    PQclear(Rows);
    if (!BlessingBeadServiceLoad(Client, Character))
        LogMessage(LOG_LEVEL_WARNING, "Blessing bead state reload failed after purchase");
    RTCharacterInitializeAttributes(Server->Runtime, Character);
    Timestamp Now = GetTimestamp();
    if (BeadID && ExpiresAt > Now) {
        S2C_DATA_NFY_ADD_BLESSING_BEAD *Update = PacketInit(S2C_DATA_NFY_ADD_BLESSING_BEAD);
        Update->Command = S2C_NFY_ADD_BLESSING_BEAD;
        Update->ItemKind = ItemID;
        Update->ItemOptions = 0;
        Update->SlotIndex = BeadID;
        Update->Duration = BlessingBeadDuration(ExpiresAt, Now).Serial;
        SocketSend(Server->ClientSocket, Client->Connection, Update);
    }
    return true;
#else
    return false;
#endif
}

Bool BlessingBeadServiceLoad(ClientContextRef Client, RTCharacterRef Character) {
    if (!Client || !Character || Client->Account.AccountID <= 0 || Client->CharacterDatabaseID <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    static PGconn *DB;
    if (DB && PQstatus(DB) != CONNECTION_OK) { PQfinish(DB); DB = NULL; }
    if (!DB) DB = ServerOptionsConnectDatabase("cabal-blessing-bead-state");
    if (!DB || PQstatus(DB) != CONNECTION_OK) return false;
    char Account[16], CharacterID[16];
    snprintf(Account, sizeof Account, "%d", Client->Account.AccountID);
    snprintf(CharacterID, sizeof CharacterID, "%d", Client->CharacterDatabaseID);
    const char *Values[] = { Account, CharacterID };
    PGresult *Rows = PQexecParams(DB,
        "SELECT bead_id, effect_type, percent, expired_at, item_id "
        "FROM effective_blessing_beads($1::int, $2::int) "
        "WHERE expired_at > unix_timestamp() ORDER BY bead_id ASC", 2, NULL, Values, NULL, NULL, 0);
    if (!Rows || PQresultStatus(Rows) != PGRES_TUPLES_OK || PQnfields(Rows) != 5) {
        PQclear(Rows); return false;
    }
    int Count = PQntuples(Rows);
    if (Count > RUNTIME_CHARACTER_MAX_BLESSING_BEADS) Count = RUNTIME_CHARACTER_MAX_BLESSING_BEADS;
    for (int i = 0; i < Count; i++) {
        Character->BlessingBeads[i].BeadID = (UInt16)atoi(PQgetvalue(Rows, i, 0));
        Character->BlessingBeads[i].EffectType = (UInt16)atoi(PQgetvalue(Rows, i, 1));
        Character->BlessingBeads[i].Percent = (UInt32)atoi(PQgetvalue(Rows, i, 2));
        Character->BlessingBeads[i].ExpiredAt = (Timestamp)strtoll(PQgetvalue(Rows, i, 3), NULL, 10);
        Character->BlessingBeads[i].ItemID = (UInt32)strtoul(PQgetvalue(Rows, i, 4), NULL, 10);
    }
    Character->BlessingBeadCount = (UInt32)Count;
    PQclear(Rows);
    return true;
#else
    return false;
#endif
}
