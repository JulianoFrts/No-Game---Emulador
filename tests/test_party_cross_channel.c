#include "Shared/PartyService.h"
#include "WorldSvr/ClientProtocol.h"
#include <NetLib/PacketSignature.h>
#include <assert.h>
#include <stdio.h>

typedef struct { UInt8 World; UInt32 Character; UInt64 Session; UInt16 Command; UInt8 Bytes[1200]; } Delivery;
static Delivery Sent[128];
static Int32 SentCount;
static UInt8 Status[163];
static Void sendPacket(Void* Context, UInt8 World, UInt32 Character, UInt64 Session, const Void* Data) {
    (void)Context;
    const struct _PacketSignature* Packet = Data;
    assert(SentCount < 128 && Packet->Length <= 1200);
    Delivery* D = &Sent[SentCount++]; D->World = World; D->Character = Character; D->Session = Session;
    memcpy(D->Bytes, Data, Packet->Length); memcpy(&D->Command, D->Bytes + 4, 2);
}
static Delivery* find(UInt32 Character, UInt16 Command) {
    for (Int32 I = 0; I < SentCount; I++) if (Sent[I].Character == Character && Sent[I].Command == Command) return &Sent[I];
    return NULL;
}
static UInt32 value(Delivery* D, Int32 Offset) { UInt32 V; assert(D); memcpy(&V, D->Bytes + Offset, 4); return V; }
static Void reset(Void) { SentCount = 0; }
static Bool presence(PartyService* S, UInt8 World, UInt32 Character, UInt64 Session, UInt8 Mode, Timestamp Now) {
    memset(Status, 0, sizeof(Status)); memcpy(Status, &Character, 4); Status[16] = World; Status[18] = 1;
    Status[38] = 2; Status[39] = 'A' + Character / 16 - 1; Status[91] = 1;
    UInt64 HP = 1000 + Character, MaxHP = 2000;
    memcpy(Status + 95, &HP, 8); memcpy(Status + 103, &MaxHP, 8);
    return PartyServicePresence(S, World, Character, Session, Mode, Status, Now);
}
static Void invite(PartyService* S, UInt32 From, UInt32 To, Timestamp Now) {
    C2S_DATA_PARTY_INVITE P = {0}; P.Signature.Length = sizeof(P); P.Command = C2S_PARTY_INVITE; P.Action = 1; P.TargetIndex = To;
    assert(PartyServiceRequest(S, 2, From, From, &P, sizeof(P), Now));
}
static Void partyAccept(PartyService* S, UInt32 Who, UInt32 From, Timestamp Now) {
    C2S_DATA_PARTY_RESPOND P = {0}; P.Signature.Length = sizeof(P); P.Command = C2S_PARTY_RESPOND; P.InviterIndex = From; P.Accept = 1;
    assert(PartyServiceRequest(S, 2, Who, Who, &P, sizeof(P), Now));
}
static Void form(PartyService* S) {
    for (UInt32 C = 16; C <= 48; C += 16) assert(presence(S, 2, C, C, PARTY_PRESENCE_ENTER, 0));
    invite(S, 16, 32, 0); partyAccept(S, 32, 16, 0); invite(S, 16, 48, 0); partyAccept(S, 48, 16, 0); reset();
}
int main(void) {
    /* Health is a view of the receiver's channel, never a mutation of presence. */
    PartyService* Health = PartyServiceCreate(sendPacket, NULL); assert(Health); form(Health);
    assert(presence(Health, 2, 48, 48, PARTY_PRESENCE_TRANSFER, 1000));
    assert(presence(Health, 3, 48, 300, PARTY_PRESENCE_ENTER, 1100));
    reset(); PartyServiceAdvance(Health, 2000);
    assert(value(find(16, 2028), 10 + 2 * 163 + 95) == 0);
    assert(value(find(16, 2028), 10 + 163 + 95) == 1032);
    assert(value(find(48, 2028), 10 + 95) == 0);
    assert(value(find(48, 2028), 10 + 2 * 163 + 95) == 1048);
    assert(value(find(16, 2028), 10 + 2 * 163 + 103) == 0);
    assert(value(find(48, 2028), 10 + 103) == 0);
    assert(value(find(48, 2028), 10 + 2 * 163 + 103) == 2000);
    S2C_DATA_PARTY_LOOT_ITEM_NOTIFY Loot = {0};
    Loot.Signature.Length = sizeof(Loot); Loot.Command = S2C_PARTY_LOOT_ITEM_NOTIFY;
    Loot.TargetCharacterIndex = 16; Loot.ItemID = 101;
    reset(); assert(PartyServiceLootNotice(Health, 2, 16, 16, &Loot, sizeof(Loot), 2001));
    assert(find(48, 2036) && find(48, 2036)->World == 3);
    assert(!find(16, 2036) && !find(32, 2036)); /* source channel already notified */
    assert(memcmp(find(48, 2036)->Bytes, &Loot, sizeof(Loot)) == 0);
    reset(); assert(!PartyServiceLootNotice(Health, 3, 16, 16, &Loot, sizeof(Loot), 2002));
    assert(!PartyServiceLootNotice(Health, 2, 16, 999, &Loot, sizeof(Loot), 2002));
    Loot.TargetCharacterIndex = 48;
    assert(!PartyServiceLootNotice(Health, 2, 16, 16, &Loot, sizeof(Loot), 2002)); /* never grant remotely */
    Loot.TargetCharacterIndex = 999;
    assert(!PartyServiceLootNotice(Health, 2, 16, 16, &Loot, sizeof(Loot), 2002));
    assert(SentCount == 0);
    assert(presence(Health, 3, 48, 300, PARTY_PRESENCE_TRANSFER, 2100));
    assert(presence(Health, 2, 48, 400, PARTY_PRESENCE_ENTER, 2200));
    reset(); PartyServiceAdvance(Health, 4000);
    assert(value(find(16, 2028), 10 + 2 * 163 + 95) == 1048);
    assert(value(find(16, 2028), 10 + 2 * 163 + 103) == 2000);
    assert(value(find(48, 2028), 10 + 95) == 1016);
    PartyServiceDestroy(Health); reset();
    PartyService* S = PartyServiceCreate(sendPacket, NULL); assert(S); form(S);
    /* Wrong channel preserves identity and rules, but does not clear the absence. */
    C2S_DATA_PARTY_LOOT_RULE Rule = {0}; Rule.Signature.Length = sizeof(Rule); Rule.Command = C2S_PARTY_LOOT_RULE; Rule.ItemRule = 3; Rule.BoundItemRule = 2;
    assert(PartyServiceRequest(S, 2, 16, 16, &Rule, sizeof(Rule), 0));
    assert(presence(S, 2, 48, 48, PARTY_PRESENCE_OFFLINE, 1000));
    reset(); assert(presence(S, 3, 48, 300, PARTY_PRESENCE_ENTER, 1100));
    Delivery* List = find(48, 2016); assert(List && List->World == 3); UInt32 PartyID = value(List, 6);
    assert(value(List, 10) == 16 && List->Bytes[19] == 3 && List->Bytes[20] == 2 && List->Bytes[21] == 3);
    /* Old channel cannot disconnect or refresh the new session. */
    assert(!presence(S, 2, 48, 48, PARTY_PRESENCE_OFFLINE, 1200));
    assert(!presence(S, 2, 48, 48, PARTY_PRESENCE_UPDATE, 1300));
    assert(!presence(S, 2, 48, 48, PARTY_PRESENCE_ENTER, 1400));
    C2S_DATA_PARTY_LEAVE Leave = {0}; Leave.Signature.Length = sizeof(Leave); Leave.Command = C2S_PARTY_LEAVE;
    assert(!PartyServiceRequest(S, 2, 48, 48, &Leave, sizeof(Leave), 1500));
    /* A second wrong channel, then DC, must retain the original deadline. */
    assert(presence(S, 3, 48, 300, PARTY_PRESENCE_OFFLINE, 400000));
    assert(presence(S, 4, 48, 400, PARTY_PRESENCE_ENTER, 400100));
    assert(presence(S, 4, 48, 400, PARTY_PRESENCE_OFFLINE, 800000));
    reset(); PartyServiceAdvance(S, 900999); assert(!find(16, 2022));
    reset(); assert(presence(S, 2, 48, 500, PARTY_PRESENCE_ENTER, 901000));
    assert(find(16, 2022) && value(find(16, 2022), 6) == 48 && !find(48, 2016));
    PartyServiceDestroy(S);

    S = PartyServiceCreate(sendPacket, NULL); assert(S); reset(); form(S);
    assert(presence(S, 2, 48, 48, PARTY_PRESENCE_OFFLINE, 1000));
    assert(presence(S, 3, 48, 300, PARTY_PRESENCE_ENTER, 1100));
    assert(presence(S, 3, 48, 300, PARTY_PRESENCE_OFFLINE, 899000));
    reset(); assert(presence(S, 2, 48, 500, PARTY_PRESENCE_ENTER, 900000));
    assert(value(find(48, 2016), 6) == PartyID);
    reset(); PartyServiceAdvance(S, 901000); assert(!find(16, 2022));
    /* IPC loss marks only that world's members offline. Reconnect within grace
       restores the same party; stale pre-reconnect updates cannot act. */
    PartyServiceWorldOffline(S, 2, 902000);
    reset(); assert(presence(S, 3, 16, 600, PARTY_PRESENCE_ENTER, 903000));
    assert(find(16, 2016) && value(find(16, 2016), 6) == PartyID);
    assert(!presence(S, 2, 16, 16, PARTY_PRESENCE_UPDATE, 904000));
    reset(); assert(presence(S, 3, 32, 700, PARTY_PRESENCE_ENTER, 905000));
    assert(find(32, 2016));
    reset(); assert(presence(S, 3, 48, 800, PARTY_PRESENCE_ENTER, 906000));
    assert(find(48, 2016));
    /* Delegating leadership changes the anchor channel, then clears only
       absences that became eligible on that channel. */
    assert(presence(S, 3, 48, 800, PARTY_PRESENCE_OFFLINE, 907000));
    assert(presence(S, 4, 48, 900, PARTY_PRESENCE_ENTER, 908000));
    C2S_DATA_PARTY_DELEGATE Delegate = {0}; Delegate.Signature.Length = sizeof(Delegate); Delegate.Command = C2S_PARTY_DELEGATE; Delegate.NewLeaderIndex = 48;
    reset(); assert(PartyServiceRequest(S, 3, 16, 600, &Delegate, sizeof(Delegate), 909000));
    assert(find(48, 2024) && find(48, 2024)->World == 4);
    assert(presence(S, 3, 16, 600, PARTY_PRESENCE_OFFLINE, 910000));
    assert(presence(S, 4, 16, 1000, PARTY_PRESENCE_ENTER, 911000));
    assert(presence(S, 3, 32, 700, PARTY_PRESENCE_OFFLINE, 912000));
    assert(presence(S, 4, 32, 1100, PARTY_PRESENCE_ENTER, 913000));
    reset(); PartyServiceAdvance(S, 1810000); assert(!find(16, 2022) && !find(48, 2022));
    /* Strict framing, invalid rules and wrong sessions cannot mutate a party. */
    assert(!PartyServiceRequest(S, 4, 16, 600, &Rule, sizeof(Rule), 1810001));
    assert(!PartyServiceRequest(S, 4, 16, 1000, &Rule, sizeof(Rule)-1, 1810001));
    PartyServiceDestroy(S);
    /* An announced channel handoff preserves the leader. A real DC still
       delegates to the next online member; failed handoffs are bounded. */
    S = PartyServiceCreate(sendPacket, NULL); assert(S); reset(); form(S);
    reset(); assert(presence(S, 2, 16, 16, PARTY_PRESENCE_TRANSFER, 1000));
    assert(!find(32, 2024));
    reset(); assert(presence(S, 3, 16, 300, PARTY_PRESENCE_ENTER, 1100));
    assert(value(find(16, 2016), 10) == 16 && !find(32, 2024));
    assert(presence(S, 2, 32, 32, PARTY_PRESENCE_TRANSFER, 1200));
    assert(presence(S, 3, 32, 400, PARTY_PRESENCE_ENTER, 1300));
    reset(); assert(presence(S, 3, 16, 300, PARTY_PRESENCE_OFFLINE, 1400));
    assert(value(find(32, 2024), 6) == 32);
    /* 30 s is the existing channel-transfer timeout, not the 15 min member grace. */
    reset(); assert(presence(S, 3, 32, 400, PARTY_PRESENCE_TRANSFER, 1500));
    reset(); PartyServiceAdvance(S, 31499); assert(!find(48, 2024));
    reset(); PartyServiceAdvance(S, 31500); assert(value(find(48, 2024), 6) == 48);
    PartyServiceDestroy(S);
    /* Mercenarios ocupam vagas: 3 jogadores + 4 mercenarios = 7, ninguem entra; com 3 mercenarios cabe mais um */
    S = PartyServiceCreate(sendPacket, NULL); assert(S); reset(); form(S);
    assert(presence(S, 2, 64, 64, PARTY_PRESENCE_ENTER, 0));
    PartyServiceSetMercenaries(S, 16, 3); PartyServiceSetMercenaries(S, 32, 1);
    reset(); invite(S, 16, 64, 0); assert(!find(64, 2012));
    PartyServiceSetMercenaries(S, 32, 0);
    reset(); invite(S, 16, 64, 0); assert(find(64, 2012));
    PartyServiceSetMercenaries(S, 32, 1); /* encheu antes de aceitar: o convite nao admite */
    reset(); partyAccept(S, 64, 16, 0); assert(!find(16, 2015));
    PartyServiceSetMercenaries(S, 32, 0);
    reset(); invite(S, 16, 64, 0); partyAccept(S, 64, 16, 0); assert(find(16, 2015));
    PartyServiceDestroy(S); puts("Cross-channel identity, continuous grace, stale events, leadership and mercenary slots: PASS"); return 0;
}
