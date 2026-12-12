/* Taking Alz and items out of a mail, as the client receivers read it: 0x1408DB310 (S2C 2120) and 0x1408DB4A8 (S2C 2122). The database is simulated. */
#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/Server.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <libpq-fe.h>
#include <stdlib.h>
static UInt8 frame[1024];
static UInt32 frameLength, sends;
static char itemRows[4][64], alzText[32];
static Int32 itemCount;
static Int32 resultRows;
static const char *resultValue;
Void SocketSend(SocketRef s, SocketConnectionRef c, Void *p) { (void)s; (void)c; frameLength = ((PacketRef)p)->Length; assert(frameLength <= sizeof(frame)); memcpy(frame, p, frameLength); sends++; }
Void SocketDisconnect(SocketRef s, SocketConnectionRef c) { (void)s; (void)c; assert(!"Unexpected disconnect"); }
static Void event(RTRuntimeRef r, RTEventRef e, Void *u) { (void)r; (void)e; (void)u; }
PGconn *PQconnectdbParams(const char *const *k, const char *const *v, int e) { (void)k; (void)v; (void)e; return (PGconn *)1; }
ConnStatusType PQstatus(const PGconn *c) { (void)c; return CONNECTION_OK; }
void PQfinish(PGconn *c) { (void)c; }
char *PQerrorMessage(const PGconn *c) { (void)c; return ""; }
PGresult *PQexec(PGconn *c, const char *q) { (void)c; (void)q; resultRows = 0; return (PGresult *)1; }
PGresult *PQexecParams(PGconn *c, const char *q, int n, const Oid *t, const char *const *v, const int *l, const int *f, int r) {
 (void)c; (void)n; (void)t; (void)v; (void)l; (void)f; (void)r; resultValue = NULL; resultRows = 0;
 if (strstr(q, "encode(i.slot")) resultRows = itemCount;
 else if (strstr(q, "WITH gone")) { resultRows = itemCount; itemCount = 0; }
 else if (strstr(q, "WITH old")) { resultRows = alzText[0] ? 1 : 0; resultValue = alzText; }
 return (PGresult *)1;
}
ExecStatusType PQresultStatus(const PGresult *r) { (void)r; return PGRES_TUPLES_OK; }
int PQntuples(const PGresult *r) { (void)r; return resultRows; }
char *PQgetvalue(const PGresult *r, int row, int column) { (void)r; (void)column; return resultValue ? (char *)resultValue : itemRows[row]; }
int PQgetisnull(const PGresult *r, int row, int column) { (void)r; (void)row; (void)column; return 0; }
char *PQcmdTuples(PGresult *r) { (void)r; return "0"; }
void PQclear(PGresult *r) { (void)r; }
static Void addItem(UInt64 serial, UInt64 options) {
 struct _RTItemSlot slot; memset(&slot, 0, sizeof(slot)); slot.Item.Serial = serial; slot.ItemOptions = options; slot.SlotIndex = (UInt16)itemCount;
 UInt8 *raw = (UInt8 *)&slot; char *out = itemRows[itemCount++];
 for (UInt32 i = 0; i < sizeof(slot); i++) sprintf(out + i * 2, "%02x", raw[i]);
}
static UInt64 read64(const UInt8 *p) { UInt64 v; memcpy(&v, p, 8); return v; }
static UInt32 read32(const UInt8 *p) { UInt32 v; memcpy(&v, p, 4); return v; }
int main(void) {
 assert(sizeof(struct _RTItemSlot) == 30);
 RTRuntimeRef r = RTRuntimeCreate(event, NULL); RTWorldRef w = &r->Worlds[RTRuntimeCreateWorld(r)]; w->WorldIndex = 2;
 RTCharacterRef c = RTRuntimeCreateCharacter(r); c->Info.Position.WorldID = 2; c->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 1000;
 struct _ServerContext *s = calloc(1, sizeof(*s)); assert(s); s->Runtime = r;
 struct _ClientContext client; memset(&client, 0, sizeof(client)); client.CharacterDatabaseID = 7; client.CharacterEntity = c->ID;
 /* S2C 2120: the client replaces its Alz by +14 and shows +14 minus the old value, so +14 is the new total. */
 C2S_DATA_MAIL_RECEIVE_ALZ alz; memset(&alz, 0, sizeof(alz)); alz.MailID = 55; strcpy(alzText, "5000");
 PROC_MAIL_RECEIVE_ALZ(s, NULL, &client, NULL, r, c, &alz);
 assert(frameLength == 22 && read32(frame + 6) == 0 && read32(frame + 10) == 55);
 assert(c->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 6000);
 assert(read64(frame + 14) == 6000);
 alzText[0] = 0; PROC_MAIL_RECEIVE_ALZ(s, NULL, &client, NULL, r, c, &alz);
 assert(read32(frame + 6) == 1 && c->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 6000);
 /* S2C 2122: the client always walks 4 slots of 30 bytes from +18 (official frame of 138 bytes), a zero item is skipped. */
 C2S_DATA_MAIL_RECEIVE_ITEMS items; memset(&items, 0, sizeof(items)); items.MailID = 56; items.Slots[0] = 20; items.Slots[1] = 21; items.Slots[2] = 22; items.Slots[3] = 23;
 addItem(0x13d, 7);
 PROC_MAIL_RECEIVE_ITEMS(s, NULL, &client, NULL, r, c, &items);
 assert(read32(frame + 6) == 0 && read32(frame + 14) == 1);
 assert(frameLength == 138);
 assert(read64(frame + 18) == 0x13d && read64(frame + 18 + 16) == 7); assert(frame[18 + 24] == 20);
 for (UInt32 i = 18 + 30; i < frameLength; i++) assert(frame[i] == 0);
 /* Four items keep the same size. */
 items.Slots[0] = 30; items.Slots[1] = 31; items.Slots[2] = 32; items.Slots[3] = 33;
 addItem(0x13d, 1); addItem(0x5, 2); addItem(0x6, 3); addItem(0x7, 4);
 PROC_MAIL_RECEIVE_ITEMS(s, NULL, &client, NULL, r, c, &items);
 assert(frameLength == 138 && read32(frame + 14) == 4); assert(read64(frame + 18 + 90) == 0x7 && frame[18 + 90 + 24] == 33);
 /* A refusal only has the result. */
 itemCount = 0; PROC_MAIL_RECEIVE_ITEMS(s, NULL, &client, NULL, r, c, &items);
 assert(read32(frame + 6) == 1 && frameLength == 18);
 RTRuntimeDestroy(r); free(s); return 0;
}
