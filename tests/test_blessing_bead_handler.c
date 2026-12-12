#define CABAL_DATABASE_POSTGRESQL
#include "../WorldSvr/BlessingBeadService.c"
#include "../WorldSvr/OnPremiumBenefits.c"
#include <assert.h>

struct pg_conn { ConnStatusType status; };
struct pg_result { ExecStatusType status; };
static struct pg_conn db = { CONNECTION_OK };
static struct pg_result rows_use = { PGRES_TUPLES_OK };
static struct pg_result rows_load = { PGRES_TUPLES_OK };
static unsigned calls_use = 0, calls_load = 0, sends = 0, disconnects = 0;
static UInt8 use_result = 255;
static UInt16 use_command = 0;
static unsigned benefits = 0;

const ServerOptions* ServerOptionsGet(void) {
    static ServerOptions o; o.SaveAckTimeoutMs = 5000; return &o;
}

PGconn* PQconnectdbParams(const char* const* k, const char* const* v, int e) {
    (void)k; (void)v; (void)e; return &db;
}
ConnStatusType PQstatus(const PGconn* p) { return p->status; }
void PQfinish(PGconn* p) { (void)p; }

PGresult* PQexecParams(PGconn* c, const char* q, int n, const Oid* t, const char* const* v, const int* l, const int* f, int fmt) {
    (void)c; (void)t; (void)fmt;
    if (strstr(q, "blessing_bead_use_item")) {
        calls_use++;
        assert(n == 5);
        assert(!strcmp(v[0], "42") && !strcmp(v[1], "73") && !strcmp(v[2], "9"));
        assert(f[3] == 1 && f[4] == 1 && l[3] == 15364 && l[4] == 15364);
        const struct _RTCharacterInventoryInfo *before = (const void*)v[3], *after = (const void*)v[4];
        assert(before->Count == 2 && after->Count == 1 && after->Slots[0].SlotIndex == 10);
        return &rows_use;
    }
    if (strstr(q, "account_blessing_beads")) {
        calls_load++;
        assert(n == 1 && !strcmp(v[0], "42"));
        return &rows_load;
    }
    return NULL;
}

ExecStatusType PQresultStatus(const PGresult* r) { return r->status; }
int PQntuples(const PGresult* r) {
    if (r == &rows_use) return 1;
    if (r == &rows_load) return 2; // 2 active beads
    return 0;
}
int PQnfields(const PGresult* r) {
    if (r == &rows_use) return 5;
    if (r == &rows_load) return 4;
    return 0;
}
int PQgetisnull(const PGresult* r, int i, int j) { (void)r; (void)i; (void)j; return 0; }
char* PQgetvalue(const PGresult* r, int i, int j) {
    (void)r;
    static char* values_use[] = { "2", "1", "10", "1000", "4102444800" };
    static char* values_load[2][4] = {
        { "2", "1", "10", "4102444800" }, // Bead 2 (EXP 10%)
        { "4", "2", "25", "4102444800" }  // Bead 4 (Skill EXP 25%)
    };
    if (r == &rows_use) return values_use[j];
    if (r == &rows_load) return values_load[i][j];
    return "";
}
void PQclear(PGresult* r) { (void)r; }

Void SocketSend(SocketRef s, SocketConnectionRef c, Void* p) {
    (void)s; (void)c; sends++;
    UInt16 command; memcpy(&command, (UInt8*)p + 4, 2);
    if (((PacketRef)p)->Magic == 0xc8f3) {
        const S2C_DATA_PREMIUM_BENEFITS *info = p;
        assert(info->Command == 999 && info->Result == 0);
        if (info->BeadCount > 0) {
            assert(info->BeadCount == 2);
            const UInt8 *bead_bytes = (const UInt8*)p + 13 + (info->ServiceCount ? 175 : 0);
            UInt16 id0, wc0, id1, wc1;
            memcpy(&id0, bead_bytes, 2);
            memcpy(&wc0, bead_bytes + 2, 2);
            memcpy(&id1, bead_bytes + 4, 2);
            memcpy(&wc1, bead_bytes + 6, 2);
            assert(id0 == 2 && wc0 == 0);
            assert(id1 == 4 && wc1 == 0);
        }
        benefits++;
        return;
    }
    if (command == 285) {
        use_command = command;
        use_result = ((S2C_DATA_USE_ITEM*)p)->Result;
        assert(((PacketRef)p)->Length == 7);
    }
}
Void SocketDisconnect(SocketRef s, SocketConnectionRef c) { (void)s; (void)c; disconnects++; }

int main(void) {
    static struct _ServerContext server;
    static struct _ClientContext client;
    static struct _RTCharacter character;
    static struct _SocketConnection connection;
    client.Connection = &connection;
    client.ClientVersion = 681;
    client.Account.AccountID = 42;
    client.CharacterDatabaseID = 73;

    character.InventoryInfo.Count = 2;
    character.InventoryInfo.Slots[0].SlotIndex = 9;
    character.InventoryInfo.Slots[0].Item.ID = 916; // Bead EXP 10%
    character.InventoryInfo.Slots[1].SlotIndex = 10;
    character.InventoryInfo.Slots[1].Item.ID = 777;

    // Test 1: Queue item use
    assert(BlessingBeadServiceQueue(&client, &character, 9));
    assert(client.BlessingBeadUsePending);
    assert(client.BlessingBeadUseSlot == 9);

    // Test 2: Process item use
    BlessingBeadServiceProcess(&server, &client, &character);
    assert(calls_use == 1);
    assert(calls_load == 1);
    assert(use_command == 285);
    assert(use_result == 0);
    assert(!client.BlessingBeadUsePending);
    assert(character.InventoryInfo.Count == 1);
    assert(character.BlessingBeadCount == 2);

    // Test 3: Check bonuses
    Timestamp now = GetTimestamp();
    UInt32 exp_bonus = RTCharacterGetBlessingBeadBonus(&character, BLESSING_BEAD_EFFECT_EXP, now);
    assert(exp_bonus == 10);
    UInt32 skill_bonus = RTCharacterGetBlessingBeadBonus(&character, BLESSING_BEAD_EFFECT_SKILL_EXP, now);
    assert(skill_bonus == 25);
    UInt32 drop_bonus = RTCharacterGetBlessingBeadBonus(&character, BLESSING_BEAD_EFFECT_DROP_RATE, now);
    assert(drop_bonus == 0);

    // Test 4: S2C 999 benefits packet delivery
    unsigned old_benefits = benefits;
    PremiumServiceSendBenefits(&server, &client, &character);
    assert(benefits == old_benefits + 1);

    return 0;
}
