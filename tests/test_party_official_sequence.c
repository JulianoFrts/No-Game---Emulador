/* Party packets by receiver, in the order of the official capture 20261101-170908 (3 clients). */
#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/Notification.h"
#include "WorldSvr/Server.h"
#include "RuntimeLib/Runtime.h"
#include "WorldSvr/IPCProcs.h"
#include "Shared/PartyService.h"
#include <assert.h>
#include <stdlib.h>
enum { A, B, C, COUNT };
static struct _ClientContext clients[COUNT];
static struct _Socket clientSocket;
static RTEntity entities[COUNT];
typedef struct { Int32 Receiver; UInt16 Command; UInt32 Length; UInt8 Bytes[1200]; } Sent;
static Sent sent[64];
static Int32 sentCount;
static time_t now = 1000;
static PartyService* partyService;
static struct _ServerContext* server;
time_t __wrap_time(time_t *t) { if (t) *t = now; return now; }
Timestamp __wrap_GetMonotonicMilliseconds(void) { return (Timestamp)now * 1000; }
Void SocketSend(SocketRef s, SocketConnectionRef c, Void *p) {
 (void)s; PacketRef packet = p; assert(sentCount < 64); assert(packet->Length <= sizeof(sent[0].Bytes));
 Sent *e = &sent[sentCount++]; e->Receiver = -1;
 for (Int32 i = 0; i < COUNT; i++) if (clients[i].Connection == c) e->Receiver = i;
 assert(e->Receiver >= 0); e->Length = packet->Length; memcpy(e->Bytes, p, packet->Length); memcpy(&e->Command, e->Bytes + 4, 2);
}
Void SocketDisconnect(SocketRef s, SocketConnectionRef c) { (void)s; (void)c; assert(!"Unexpected disconnect"); }
static Void event(RTRuntimeRef r, RTEventRef e, Void *u) { (void)r; (void)e; (void)u; }
static Void reset(Void) { sentCount = 0; }
static Sent *find(Int32 receiver, UInt16 command) { for (Int32 i = 0; i < sentCount; i++) if (sent[i].Receiver == receiver && sent[i].Command == command) return &sent[i]; return NULL; }
static UInt32 u32(Sent *e, Int32 offset) { UInt32 v; assert(e); memcpy(&v, e->Bytes + offset, 4); return v; }
static Int32 countOf(UInt16 command) { Int32 n = 0; for (Int32 i = 0; i < sentCount; i++) if (sent[i].Command == command) n += 1; return n; }
static RTRuntimeRef runtime;
static RTCharacterRef characters[COUNT];
static Void deliver(Void* Context, UInt8 World, UInt32 Index, UInt64 Session, const Void* Data) {
 (void)Context; (void)World; const struct _PacketSignature* Source = Data;
 IPC_DATA_WORLD_PARTY_DELIVERY P = {0}; P.Signature.Length = sizeof(P); P.Command = IPC_WORLD_PARTY_DELIVERY;
 P.CharacterIndex = Index; P.Session = Session; P.PacketLength = Source->Length; memcpy(P.Data, Data, Source->Length);
 OnPartyDelivery(server, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &P);
}
Void SocketSendAll(SocketRef Socket, Void* Data) {
 (void)Socket; UInt16 Command; memcpy(&Command, (UInt8*)Data + 6, 2);
 if (Command == IPC_WORLD_PARTY_PRESENCE) {
  IPC_DATA_WORLD_PARTY_PRESENCE* P = Data;
  assert(PartyServicePresence(partyService, 13, P->CharacterIndex, P->Session, P->Mode, P->Status, (Timestamp)now*1000));
 } else {
  assert(Command == IPC_WORLD_PARTY_REQUEST); IPC_DATA_WORLD_PARTY_REQUEST* P = Data;
  assert(PartyServiceRequest(partyService, 13, P->CharacterIndex, P->Session, P->Data, P->PacketLength, (Timestamp)now*1000));
 }
}
static Void tick(Void) { ServerUpdateParties(server); PartyServiceAdvance(partyService, (Timestamp)now*1000); }
static Void invite(Int32 from, Int32 to) {
 C2S_DATA_PARTY_INVITE p = {0}; p.Signature.Length = sizeof(p); p.Action = 1; p.TargetIndex = clients[to].CharacterIndex;
 PROC_PARTY_INVITE(server, &clientSocket, &clients[from], clients[from].Connection, runtime, characters[from], &p);
}
static Void respond(Int32 from, Int32 inviter, Bool accept) {
 C2S_DATA_PARTY_RESPOND p = {0}; p.Signature.Length = sizeof(p); p.InviterIndex = clients[inviter].CharacterIndex; p.Accept = accept;
 PROC_PARTY_RESPOND(server, &clientSocket, &clients[from], clients[from].Connection, runtime, characters[from], &p);
}
int main(void) {
 runtime = RTRuntimeCreate(event, NULL); RTWorldRef w = &runtime->Worlds[RTRuntimeCreateWorld(runtime)]; w->WorldIndex = 2;
 server = calloc(1, sizeof(*server)); assert(server); server->Runtime = runtime;
 static struct _Socket masterSocket; server->MasterSocket = &masterSocket; server->Flags = SERVER_FLAGS_MASTER_CONNECTED;
 partyService = PartyServiceCreate(deliver, NULL); assert(partyService);
 static struct _Config config; config.WorldSvr.WorldID = 13; server->Config = &config;
 ArrayInitializeEmpty(&clientSocket.Connections, sizeof(struct _SocketConnection), COUNT);
 server->ClientSocket = &clientSocket;
 for (Int32 i = 0; i < COUNT; i++) {
  RTCharacterRef c = characters[i] = RTRuntimeCreateCharacter(runtime); c->Info.Position.WorldID = 2; c->CharacterIndex = 16 * (i + 1);
  c->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 100 + i; c->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level = 50; c->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level = 69;
  c->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 1000; c->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 900;
  RTMovementInitialize(runtime, &c->Movement, 40 + i, 50, RUNTIME_MOVEMENT_SPEED_BASE, 0);
  SocketConnectionRef connection = ArrayAppendUninitializedElement(&clientSocket.Connections); memset(connection, 0, sizeof(*connection)); connection->Userdata = &clients[i];
  clients[i].Connection = connection; clients[i].CharacterIndex = c->CharacterIndex; clients[i].CharacterEntity = entities[i] = c->ID;
  strcpy(clients[i].CharacterName, i == A ? "Ana" : i == B ? "Bia" : "Caio");
 }
 reset(); ServerPartyResync(server);
 /* First accept: S2C 2016 to both, no 2015. The channel goes in the invite and in the member record. */
 reset(); invite(A, B); assert(find(A, 2011) && find(B, 2012)); assert(find(A, 2011)->Bytes[11] == 13 && find(B, 2012)->Bytes[10] == 13);
 reset(); respond(B, A, true); assert(find(B, 2013) && find(A, 2014) && find(A, 2016) && find(B, 2016) && countOf(2015) == 0);
 Sent *members = find(B, 2016);
 assert(u32(members, 10) == 16); assert(members->Bytes[14] == 0); assert(members->Bytes[19] == 1 && members->Bytes[20] == 1); assert(members->Bytes[21] == 2);
 assert(clients[A].PartyID == 0x1000 && clients[B].PartyID == 0x1000 && clients[C].PartyID == 0);
 assert(clients[A].PartyLeaderIndex == 16 && clients[B].PartyLeaderIndex == 16);
 UInt8 *record = members->Bytes + 25; assert(record[16] == 13 && record[18] == 1 && record[37] == 69); assert(record[22] == 50 && record[39] == 'A');
 /* A new member: S2C 2015 to the ones already there and 2016 only to him. */
 reset(); invite(A, C); respond(C, A, true);
 assert(find(A, 2015) && find(B, 2015) && !find(C, 2015)); assert(find(A, 2015)->Length == 97); assert(find(A, 2015)->Bytes[6 + 39] == 'C');
 assert(find(C, 2016) && !find(A, 2016) && !find(B, 2016)); assert(find(C, 2016)->Bytes[21] == 3);
 assert(clients[C].PartyID == 0x1000);
 /* Loot rule: S2C 2034 to everyone and 1 in 2025 to the leader; a member that is not the leader is refused with 8 in 2033. */
 C2S_DATA_PARTY_LOOT_RULE loot = {0}; loot.Signature.Length = sizeof(loot); loot.ItemRule = 2; loot.BoundItemRule = 1;
 reset(); PROC_PARTY_LOOT_RULE(server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], &loot);
 for (Int32 i = 0; i < COUNT; i++) { assert(find(i, 2034)); assert(find(i, 2034)->Length == 14 && u32(find(i, 2034), 6) == 2 && u32(find(i, 2034), 10) == 1); }
 assert(u32(find(A, 2025), 6) == 1 && countOf(2025) == 1 && countOf(2033) == 0);
 for (Int32 i = 0; i < COUNT; i++) assert(clients[i].PartyItemRule == 2 && clients[i].PartyBoundItemRule == 1);
 reset(); PROC_PARTY_LOOT_RULE(server, &clientSocket, &clients[B], clients[B].Connection, runtime, characters[B], &loot);
 assert(u32(find(B, 2033), 6) == 8 && countOf(2034) == 0);
 loot.ItemRule = 4; reset(); PROC_PARTY_LOOT_RULE(server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], &loot);
 assert(find(A, 2033) && u32(find(A, 2033), 6) != 0 && countOf(2034) == 0);
 /* Invite rule: S2C 2026 to everyone, 1 in 2025 to the leader, even when the rule goes back to every member. */
 C2S_DATA_PARTY_INVITE_RULE rule = {0}; rule.Signature.Length = sizeof(rule); rule.LeaderOnly = 1;
 reset(); PROC_PARTY_INVITE_RULE(server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], &rule);
 for (Int32 i = 0; i < COUNT; i++) assert(u32(find(i, 2026), 6) == 1);
 assert(u32(find(A, 2025), 6) == 1);
 rule.LeaderOnly = 0; reset(); PROC_PARTY_INVITE_RULE(server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], &rule);
 for (Int32 i = 0; i < COUNT; i++) assert(u32(find(i, 2026), 6) == 0);
 assert(u32(find(A, 2025), 6) == 1);
 /* Delegate: S2C 2024 to everyone, the requester included, 1 in 2023, and no party list. */
 C2S_DATA_PARTY_DELEGATE delegate = {0}; delegate.Signature.Length = sizeof(delegate); delegate.NewLeaderIndex = clients[C].CharacterIndex;
 reset(); PROC_PARTY_DELEGATE(server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], &delegate);
 for (Int32 i = 0; i < COUNT; i++) assert(u32(find(i, 2024), 6) == 48);
 assert(u32(find(A, 2023), 6) == 1 && countOf(2016) == 0);
 for (Int32 i = 0; i < COUNT; i++) assert(clients[i].PartyLeaderIndex == 48);
 /* Kick: S2C 2022 to everyone, the removed one included, 1 in 2021; no 2019 or 2020. */
 C2S_DATA_PARTY_KICK kick = {0}; kick.Signature.Length = sizeof(kick); kick.MemberIndex = clients[B].CharacterIndex;
 reset(); PROC_PARTY_KICK(server, &clientSocket, &clients[C], clients[C].Connection, runtime, characters[C], &kick);
 for (Int32 i = 0; i < COUNT; i++) assert(u32(find(i, 2022), 6) == 32);
 assert(u32(find(C, 2021), 6) == 1 && countOf(2019) == 0 && countOf(2020) == 0);
 assert(clients[B].PartyID == 0 && clients[A].PartyID == 0x1000 && clients[C].PartyID == 0x1000);
 /* Any member invites with the default rule; the list order does not follow the leader and keeps the rules. */
 reset(); invite(A, B); respond(B, A, true);
 members = find(B, 2016); assert(u32(members, 10) == 48); assert(members->Bytes[19] == 2 && members->Bytes[20] == 1); assert(u32(members, 25) == 16);
 assert(find(A, 2015) && find(C, 2015));
 /* A member out of the game stays in the party, without S2C 2020. */
 memset(&clients[A].CharacterEntity, 0, sizeof(RTEntity));
 now += 2; reset(); tick();
 assert(countOf(2020) == 0 && find(B, 2028) && find(C, 2028) && !find(A, 2028));
 Sent *status = find(B, 2028); assert(u32(status, 6) == 3);
 UInt8 *offline = status->Bytes + 10; assert(u32(status, 10) == 16 && offline[16] == 0 && offline[18] == 2 && offline[39] == 'A'); assert(u32(status, 10 + 91) == 0);
 UInt8 *online = status->Bytes + 10 + 163; assert(online[16] == 13 && online[18] == 1); assert(u32(status, 10 + 163 + 91) == 1);
 assert(u32(status, 10 + 163 + 127) == 0);
 /* The status goes every 2 seconds. */
 now += 1; reset(); tick(); assert(countOf(2028) == 0);
 now += 1; reset(); tick(); assert(countOf(2028) == 2);
 /* The leader out of the game: S2C 2024 with the next one online, only to the ones online. */
 memset(&clients[C].CharacterEntity, 0, sizeof(RTEntity));
 now += 1; reset(); tick(); assert(u32(find(B, 2024), 6) == 32 && !find(A, 2024) && !find(C, 2024));
 /* Coming back gets the party, nobody else gets a list. */
 clients[A].CharacterEntity = entities[A];
 reset(); ServerSendPartyOnEntry(server, &clients[A]); assert(find(A, 2016) && sentCount == 1); assert(u32(find(A, 2016), 10) == 32);
 /* A member is retained at 899 seconds, and is removed at exactly 900. */
 clients[C].CharacterEntity = entities[C];
 now += 2; reset(); tick();
 memset(&clients[C].CharacterEntity, 0, sizeof(RTEntity));
 now += 2; reset(); tick();
 now += 899; reset(); tick();
 assert(countOf(2022) == 0 && u32(find(A, 2028), 6) == 3);
 now += 1; reset(); tick();
 assert(countOf(2022) == 2);
 assert(u32(find(A, 2022), 6) == 48 && u32(find(B, 2022), 6) == 48);
 clients[C].CharacterEntity = entities[C];
 reset(); ServerSendPartyOnEntry(server, &clients[C]); assert(sentCount == 0);
 /* Returning before the deadline clears the old absence, including at entry
    before the periodic update. A subsequent DC starts a fresh interval. */
 reset(); invite(A, C); respond(C, A, true); assert(find(C, 2016));
 memset(&clients[C].CharacterEntity, 0, sizeof(RTEntity));
 now += 2; reset(); tick();
 now += 899; clients[C].CharacterEntity = entities[C];
 reset(); ServerSendPartyOnEntry(server, &clients[C]); assert(find(C, 2016));
 memset(&clients[C].CharacterEntity, 0, sizeof(RTEntity));
 now += 1; reset(); tick();
 now += 899; reset(); tick(); assert(countOf(2022) == 0);
 /* Reconnecting at the deadline cannot evade expiry between server ticks. */
 now += 1; clients[C].CharacterEntity = entities[C];
 reset(); ServerSendPartyOnEntry(server, &clients[C]);
 assert(!find(C, 2016) && find(C, 2022) && find(A, 2022) && find(B, 2022));
 reset(); invite(A, C); respond(C, A, true); assert(find(C, 2016));
 /* Removing the first slot must move the later member's absence timer with
    his record, instead of resetting it or expiring the wrong character. */
 memset(&clients[A].CharacterEntity, 0, sizeof(RTEntity));
 now += 2; reset(); tick();
 memset(&clients[C].CharacterEntity, 0, sizeof(RTEntity));
 now += 100; reset(); tick();
 now += 800; reset(); tick();
 assert(u32(find(B, 2022), 6) == 16);
 now += 99; reset(); tick(); assert(countOf(2022) == 0);
 now += 1; reset(); tick();
 assert(u32(find(B, 2022), 6) == 48);
 clients[A].CharacterEntity = entities[A]; clients[C].CharacterEntity = entities[C];
 reset(); ServerSendPartyOnEntry(server, &clients[A]); ServerSendPartyOnEntry(server, &clients[C]);
 reset(); ServerSendPartyOnEntry(server, &clients[B]); assert(sentCount == 0);
 reset(); invite(B, A); respond(A, B, true);
 reset(); invite(B, C); respond(C, B, true); assert(find(C, 2016));
 /* Leaving through the menu: 1 in 2019 to him and 2020 to the others; the leader leaving hands the party over. */
 C2S_DATA_PARTY_LEAVE leave = {0}; leave.Signature.Length = sizeof(leave);
 reset(); PROC_PARTY_LEAVE(server, &clientSocket, &clients[B], clients[B].Connection, runtime, characters[B], &leave);
 assert(u32(find(B, 2019), 6) == 1 && u32(find(A, 2020), 6) == 32 && u32(find(A, 2024), 6) == 16);
 /* Nobody online: a short outage must not destroy the party. */
 memset(&clients[A].CharacterEntity, 0, sizeof(RTEntity));
 memset(&clients[C].CharacterEntity, 0, sizeof(RTEntity));
 now += 2; reset(); tick(); assert(sentCount == 0);
 now += 899;
 clients[A].CharacterEntity = entities[A];
 reset(); ServerSendPartyOnEntry(server, &clients[A]); assert(find(A, 2016));
 /* Let both absences expire together. No ghost group may reappear. */
 clients[C].CharacterEntity = entities[C];
 reset(); ServerSendPartyOnEntry(server, &clients[C]); assert(find(C, 2016));
 memset(&clients[A].CharacterEntity, 0, sizeof(RTEntity));
 memset(&clients[C].CharacterEntity, 0, sizeof(RTEntity));
 now += 2; reset(); tick(); assert(sentCount == 0);
 now += 900; reset(); tick(); assert(sentCount == 0);
 clients[A].CharacterEntity = entities[A];
 reset(); ServerSendPartyOnEntry(server, &clients[A]); assert(sentCount == 0);
 clients[B].CharacterEntity = entities[B]; clients[C].CharacterEntity = entities[C];
 PartyServiceDestroy(partyService); ArrayDeinitialize(&clientSocket.Connections); RTRuntimeDestroy(runtime); free(server); return 0;
}
