#include "PartyService.h"
#include "Constants.h"
#include "WorldSvr/ClientProtocol.h"
#include <NetLib/PacketBuilder.h>

/* Protocol builders extracted from OnParty.c; canonical state lives in Master.
   See captures 20261101-114327/170908 and party_official_sequence_by_receiver. */
#define PARTY_MAX_PARTIES 512
#define PARTY_MAX_MEMBERS 7
#define PARTY_INVITE_TIMEOUT_SEC ServerOptionsGet()->PartyInviteTimeoutSeconds

#define PARTY_RECORD_SIZE 91
#define PARTY_STATUS_RECORD_SIZE 163
#define PARTY_STATUS_INTERVAL_SEC 2
#define PARTY_ABSENCE_TIMEOUT_MS ((Timestamp)ServerOptionsGet()->PartyAbsenceTimeoutMs)
#define PARTY_ID_BASE 0x1000

typedef struct {
    Bool InUse;
    UInt32 ID;
    UInt32 Members[PARTY_MAX_MEMBERS]; /* character indexes, in the order they joined */
    UInt8 Records[PARTY_MAX_MEMBERS][PARTY_RECORD_SIZE]; /* last known member records, a member out of the game keeps showing his */
    Timestamp AbsentSince[PARTY_MAX_MEMBERS];
    Bool AbsenceTracked[PARTY_MAX_MEMBERS]; /* separate flag: monotonic zero is a valid timestamp */
    Int32 Count;
    UInt32 LeaderIndex;
    Bool LeaderOnlyInvite; /* menu "Regra de Convite": only the leader invites, and the requests to join go to him */
    UInt8 ItemRule; /* window "Opções de Grupo", normal items: 1 free, 2 in order, 3 leader only. Shown and synchronized, drops do not use it yet */
    UInt8 BoundItemRule; /* bound items: 1 dice, 2 immediate agreement */
} PartyEntry;

typedef struct {
    UInt32 InviterIndex; /* who asked: the inviter, or the player that asks to join a party */
    UInt32 TargetIndex;  /* who gets the invite window: the invited player, or the leader of the party that was asked to join */
    time_t Expires;
    Bool JoinRequest;    /* the inviter is outside a party and invited a member: the leader decides and the inviter joins his party */
} PartyInvite;


#define PARTY_PRESENCE_CAPACITY 4096
typedef struct {
    UInt32 CharacterIndex; UInt64 Session; UInt8 WorldID; Bool Online;
    Bool Transferring; Timestamp TransferSince;
    UInt8 Status[PARTY_MEMBER_STATUS_SIZE]; Char CharacterName[17];
    UInt8 Mercenaries; /* invocados agora; cada um ocupa uma vaga do grupo */
} PartyPresence;
struct _PartyService {
    PartyEntry Parties[PARTY_MAX_PARTIES]; PartyInvite Invites[64];
    PartyPresence Presence[PARTY_PRESENCE_CAPACITY];
    Timestamp Now, LastStatus; UInt32 NextID;
    PartyDelivery Deliver; Void* Context;
};
_Static_assert(sizeof(C2S_DATA_PARTY_INVITE) == 38, "C2S 2011 size");
_Static_assert(sizeof(S2C_DATA_PARTY_INVITE) == 34, "S2C 2011 size");
_Static_assert(sizeof(S2C_DATA_PARTY_INVITE_NOTIFY) == 33, "S2C 2012 size");
_Static_assert(sizeof(C2S_DATA_PARTY_RESPOND) == 19, "C2S 2013 size");
_Static_assert(sizeof(S2C_DATA_PARTY_RESPOND) == 7, "S2C 2013 size");
_Static_assert(sizeof(S2C_DATA_PARTY_ANSWER) == 10, "S2C 2014 size");
_Static_assert(sizeof(S2C_DATA_PARTY_MEMBERS) == 662, "S2C 2016 size");
_Static_assert(sizeof(S2C_DATA_PARTY_MEMBER_LEFT) == 10, "S2C 2020 size");
_Static_assert(sizeof(S2C_DATA_PARTY_MEMBER_JOINED) == 97, "S2C 2015 size");
_Static_assert(sizeof(C2S_DATA_PARTY_LOOT_RULE) == 18, "C2S 2033 size");
_Static_assert(sizeof(S2C_DATA_PARTY_LOOT_RULE_NOTIFY) == 14, "S2C 2034 size");


static PartyPresence* PartyLookupPresence(PartyService* Server, UInt32 CharacterIndex) {
    for (Int32 I = 0; I < PARTY_PRESENCE_CAPACITY; I++) if (Server->Presence[I].CharacterIndex == CharacterIndex) return &Server->Presence[I];
    return NULL;
}
static PartyPresence* PartyFindClient(PartyService* Server, UInt32 CharacterIndex) {
    PartyPresence* P = PartyLookupPresence(Server, CharacterIndex);
    return P && P->Online ? P : NULL;
}
static PartyEntry* PartyOf(PartyService* Server, UInt32 CharacterIndex) {
    for (Int32 I = 0; I < PARTY_MAX_PARTIES; I++) {
        PartyEntry* Party = &Server->Parties[I];
        if (!Party->InUse) continue;
        for (Int32 M = 0; M < Party->Count; M++) if (Party->Members[M] == CharacterIndex) return Party;
    }
    return NULL;
}
static UInt32 PartyClassOf(PartyPresence* P) { return P->Status[17]; }
static UInt32 PartyLevelOf(PartyPresence* P) { UInt32 Level; memcpy(&Level, P->Status + 4, 4); return Level; }
static Void PartyEmit(PartyService* Server, PartyPresence* Receiver, const Void* Packet) {
    if (Receiver && Receiver->Online && Server->Deliver) Server->Deliver(Server->Context, Receiver->WorldID, Receiver->CharacterIndex, Receiver->Session, Packet);
}

static Void PartyFillName(Char* Destination, UInt32 Capacity, CString Name, UInt8* Length) {
    memset(Destination, 0, Capacity);
    UInt32 NameLength = (UInt32)strnlen(Name, Capacity - 1);
    memcpy(Destination, Name, NameLength);
    *Length = (UInt8)(NameLength + 1);
}

_Static_assert(sizeof(S2C_DATA_PARTY_STATUS) == 1151, "S2C 2028 size");

/* Vagas ocupadas: membros + mercenarios invocados pelos membros em jogo (Mr. Wormy: 5 jogadores + 2 mercenarios = grupo cheio) */
static Int32 PartyOccupancy(PartyService* Server, PartyEntry* Party) {
    if (!Party) return 0;
    Int32 Total = Party->Count;
    for (Int32 M = 0; M < Party->Count; M++) {
        PartyPresence* Member = PartyFindClient(Server, Party->Members[M]);
        if (Member) Total += Member->Mercenaries;
    }
    return Total;
}
/* Cabe mais um jogador (com os mercenarios dele)? Sem grupo ainda: o lider sozinho conta como grupo de 1 */
static Bool PartyHasRoom(PartyService* Server, PartyEntry* Party, PartyPresence* Leader, PartyPresence* Joiner) {
    Int32 Occupied = Party ? PartyOccupancy(Server, Party) : 1 + (Leader ? Leader->Mercenaries : 0);
    return Occupied + 1 + (Joiner ? Joiner->Mercenaries : 0) <= PARTY_MAX_MEMBERS;
}

static Int32 PartyMemberPosition(PartyEntry* Party, UInt32 CharacterIndex) {
    for (Int32 Member = 0; Member < Party->Count; Member += 1) if (Party->Members[Member] == CharacterIndex) return Member;
    return -1;
}

// The 91-byte member record shared by S2C 2015, 2016 and 2028. Online it is rebuilt from the character; otherwise the last one is kept, marked as out of the game.

static UInt8* PartyRefreshRecord(PartyService* Server, PartyEntry* Party, Int32 Position) {
    UInt8* Record = Party->Records[Position];
    UInt32 CharacterIndex = Party->Members[Position];
    PartyPresence* Member = PartyFindClient(Server, CharacterIndex);
    if (Member) memcpy(Record, Member->Status, PARTY_RECORD_SIZE);
    else { memcpy(Record, &CharacterIndex, 4); memset(Record + 8, 0, 4); Record[16] = 0; Record[18] = 2; } /* +8: fora do jogo, fora do calabouco */
    return Record;
}

// The packet already built goes to every member in the game
static Void PartySendToMembers(PartyService* Server, PartyEntry* Party, Void* Packet, UInt32 ExceptIndex) {
    for (Int32 Member = 0; Member < Party->Count; Member += 1) {
        if (Party->Members[Member] == ExceptIndex) continue;
        PartyPresence* Receiver = PartyFindClient(Server, Party->Members[Member]);
        if (Receiver) PartyEmit(Server, Receiver, Packet);
    }
}

// 2016: the whole party, for who joins or comes back
static Void PartySendMembers(PartyService* Server, PartyEntry* Party, PartyPresence* Receiver) {
    S2C_DATA_PARTY_MEMBERS* Response = PacketInit(S2C_DATA_PARTY_MEMBERS);
    Response->Command = S2C_PARTY_MEMBERS;
    UInt8* Data = Response->Data;
    memset(Data, 0, sizeof(Response->Data));
    UInt32 PartyID = Party->ID;
    memcpy(Data, &PartyID, 4);
    memcpy(Data + 4, &Party->LeaderIndex, 4);
    // Client receiver 0x1408E2AAC: +8 invite rule, +9 u32 party search, +13/+14 loot rules, +15 u32 member count, +19 records
    Data[8] = Party->LeaderOnlyInvite ? 1 : 0;
    Data[13] = Party->ItemRule;
    Data[14] = Party->BoundItemRule;
    Data[15] = (UInt8)Party->Count;
    for (Int32 Member = 0; Member < Party->Count; Member += 1) {
        memcpy(Data + 19 + PARTY_RECORD_SIZE * Member, PartyRefreshRecord(Server, Party, Member), PARTY_RECORD_SIZE);
        /* No 2016 o cliente usa +8 com a etapa do calabouco (+12), que nao mandamos: iria zerar a etapa dele. O 2028 informa o calabouco. */
        memset(Data + 19 + PARTY_RECORD_SIZE * Member + 8, 0, 4);
    }
    PartyEmit(Server, Receiver, Response);
}

static Void PartySendLeader(PartyService* Server, PartyEntry* Party) {
    S2C_DATA_PARTY_LEADER_NOTIFY* Notice = PacketInit(S2C_DATA_PARTY_LEADER_NOTIFY);
    Notice->Command = S2C_PARTY_LEADER_NOTIFY;
    Notice->LeaderIndex = Party->LeaderIndex;
    PartySendToMembers(Server, Party, Notice, 0);
}

// The leadership goes to the next member in the game (official capture: the one out of the game is skipped)
static Void PartyPassLeadership(PartyService* Server, PartyEntry* Party) {
    for (Int32 Member = 0; Member < Party->Count; Member += 1) {
        if (!PartyFindClient(Server, Party->Members[Member])) continue;
        Party->LeaderIndex = Party->Members[Member];
        PartySendLeader(Server, Party);
        return;
    }
}

// 2028: HP/MP and position of every member

static Void PartySendStatus(PartyService* Server, PartyEntry* Party) {
    S2C_DATA_PARTY_STATUS* Status = PacketInit(S2C_DATA_PARTY_STATUS);
    Status->Command = S2C_PARTY_STATUS; Status->Count = (UInt32)Party->Count;
    for (Int32 M = 0; M < Party->Count; M++) {
        UInt8* Record = Status->Records + PARTY_STATUS_RECORD_SIZE * M;
        PartyPresence* Member = PartyFindClient(Server, Party->Members[M]);
        if (Member) memcpy(Record, Member->Status, PARTY_STATUS_RECORD_SIZE);
        memcpy(Record, PartyRefreshRecord(Server, Party, M), PARTY_RECORD_SIZE);
    }
    for (Int32 R = 0; R < Party->Count; R++) {
        PartyPresence* Receiver = PartyFindClient(Server, Party->Members[R]);
        if (!Receiver) continue;
        for (Int32 M = 0; M < Party->Count; M++) {
            PartyPresence* Member = PartyFindClient(Server, Party->Members[M]);
            UInt8* Record = Status->Records + PARTY_STATUS_RECORD_SIZE * M;
            /* Only the outbound view is masked. Restore from canonical presence
               for each receiver so another channel cannot zero real health. */
            if (Member && Member->WorldID == Receiver->WorldID) memcpy(Record + 95, Member->Status + 95, 16);
            else memset(Record + 95, 0, 16);
        }
        PartyEmit(Server, Receiver, Status);
    }
}

static Void PartyDropMember(PartyEntry* Party, Int32 Position);

// Evaluate expiry before accepting a returning member. Entry can happen before
// the next periodic update, and must neither bypass expiry nor keep an old timer.

static Void PartyUpdateAbsences(PartyService* Server, PartyEntry* Party, Timestamp Now) {
    PartyPresence* Leader = PartyLookupPresence(Server, Party->LeaderIndex);
    Bool Handoff = Leader && Leader->Transferring && Now - Leader->TransferSince < SERVER_CHARACTER_TRANSFER_TIMEOUT;
    if ((!Leader || !Leader->Online) && !Handoff) PartyPassLeadership(Server, Party);
    Leader = PartyLookupPresence(Server, Party->LeaderIndex);
    UInt8 LeaderWorld = Leader ? Leader->WorldID : 0;
    Bool LeaderRemoved = false;
    for (Int32 Member = Party->Count - 1; Member >= 0; Member--) {
        if (Party->AbsenceTracked[Member] && Now - Party->AbsentSince[Member] >= PARTY_ABSENCE_TIMEOUT_MS) {
            UInt32 CharacterIndex = Party->Members[Member];
            S2C_DATA_PARTY_MEMBER_KICKED* Notice = PacketInit(S2C_DATA_PARTY_MEMBER_KICKED);
            Notice->Command = S2C_PARTY_MEMBER_KICKED; Notice->MemberIndex = CharacterIndex;
            PartySendToMembers(Server, Party, Notice, 0);
            LeaderRemoved |= Party->LeaderIndex == CharacterIndex;
            PartyDropMember(Party, Member);
            if (Party->Count <= 1) { memset(Party, 0, sizeof(*Party)); return; }
            continue;
        }
        PartyPresence* P = PartyFindClient(Server, Party->Members[Member]);
        if (P && P->WorldID == LeaderWorld) { Party->AbsenceTracked[Member] = false; Party->AbsentSince[Member] = 0; }
        else if (!Party->AbsenceTracked[Member]) { Party->AbsenceTracked[Member] = true; Party->AbsentSince[Member] = Now; }
    }
    if (LeaderRemoved) PartyPassLeadership(Server, Party);
}


static Void PartyReconcile(PartyService* Server, Timestamp Now) {
    if (!Server) return;
    Server->Now = Now;
    for (Int32 I = 0; I < PARTY_MAX_PARTIES; I++) {
        PartyEntry* Party = &Server->Parties[I]; if (!Party->InUse) continue;
        PartyUpdateAbsences(Server, Party, Now);
    }
}

Void PartyServiceAdvance(PartyService* Server, Timestamp Now) {
    PartyReconcile(Server, Now);
    if (!Server || Now - Server->LastStatus < (Timestamp)ServerOptionsGet()->PartyStatusIntervalMs) return;
    Server->LastStatus = Now;
    for (Int32 I = 0; I < PARTY_MAX_PARTIES; I++) if (Server->Parties[I].InUse) PartySendStatus(Server, &Server->Parties[I]);
}

static Void PartyDropMember(PartyEntry* Party, Int32 Position) {
    for (Int32 Member = Position; Member + 1 < Party->Count; Member += 1) {
        Party->Members[Member] = Party->Members[Member + 1];
        memcpy(Party->Records[Member], Party->Records[Member + 1], PARTY_RECORD_SIZE);
        Party->AbsentSince[Member] = Party->AbsentSince[Member + 1];
        Party->AbsenceTracked[Member] = Party->AbsenceTracked[Member + 1];
    }
    Party->Count -= 1;
    memset(Party->Records[Party->Count], 0, PARTY_RECORD_SIZE);
    Party->Members[Party->Count] = 0;
    Party->AbsentSince[Party->Count] = 0;
    Party->AbsenceTracked[Party->Count] = false;
}

static Void PartyRemoveMember(PartyService* Server, UInt32 CharacterIndex) {
    PartyEntry* Party = PartyOf(Server, CharacterIndex);
    if (!Party) return;

    PartyDropMember(Party, PartyMemberPosition(Party, CharacterIndex));
    S2C_DATA_PARTY_MEMBER_LEFT* Left = PacketInit(S2C_DATA_PARTY_MEMBER_LEFT);
    Left->Command = S2C_PARTY_MEMBER_LEFT;
    Left->MemberIndex = CharacterIndex;
    PartySendToMembers(Server, Party, Left, 0);
    if (Party->Count <= 1) {
        memset(Party, 0, sizeof(*Party));
        return;
    }
    if (Party->LeaderIndex == CharacterIndex) PartyPassLeadership(Server, Party);
}

// Who was accepted: 2016 to him and 2015 to the ones already in the party; a party that was just formed gets 2016 on both sides
static Void PartyAdmitMember(PartyService* Server, PartyEntry* Party, UInt32 CharacterIndex) {
    Bool JustFormed = Party->Count == 1;
    Int32 Position = Party->Count;
    Party->Members[Position] = CharacterIndex;
    memset(Party->Records[Position], 0, PARTY_RECORD_SIZE);
    Party->AbsentSince[Position] = 0;
    Party->AbsenceTracked[Position] = false;
    Party->Count += 1;
    PartyPresence* Joined = PartyFindClient(Server, CharacterIndex);
    if (JustFormed) {
        PartyPresence* Leader = PartyFindClient(Server, Party->LeaderIndex);
        if (Leader) PartySendMembers(Server, Party, Leader);
    } else {
        S2C_DATA_PARTY_MEMBER_JOINED* Notice = PacketInit(S2C_DATA_PARTY_MEMBER_JOINED);
        Notice->Command = S2C_PARTY_MEMBER_JOINED;
        memcpy(Notice->Record, PartyRefreshRecord(Server, Party, Position), PARTY_RECORD_SIZE);
        PartySendToMembers(Server, Party, Notice, CharacterIndex);
    }
    if (Joined) PartySendMembers(Server, Party, Joined);
}

static Void Engine_PARTY_INVITE(PartyService* Server, PartyPresence* Client, const C2S_DATA_PARTY_INVITE* Packet) {
    PartyPresence* Character = Client;
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet) || Packet->Action != 1) return;

    PartyPresence* Target = PartyFindClient(Server, Packet->TargetIndex);
    PartyPresence* TargetCharacter = Target;

    S2C_DATA_PARTY_INVITE* Response = PacketInit(S2C_DATA_PARTY_INVITE);
    Response->Command = S2C_PARTY_INVITE;
    Response->TargetIndex = Packet->TargetIndex;
    PartyEntry* InviterParty = PartyOf(Server, Client->CharacterIndex);
    PartyEntry* TargetParty = Target ? PartyOf(Server, Packet->TargetIndex) : NULL;
    // A player outside a party that invites a member asks to join: the request goes to the leader of that party, even when a normal member was clicked
    Bool JoinRequest = !InviterParty && TargetParty;
    Bool NotAllowed = InviterParty && InviterParty->LeaderOnlyInvite && InviterParty->LeaderIndex != Client->CharacterIndex;
    if (!Target || Target->WorldID != Client->WorldID || !TargetCharacter || Target == Client || NotAllowed || (TargetParty && InviterParty) ||
        (InviterParty && !PartyHasRoom(Server, InviterParty, NULL, Target)) || (TargetParty && !PartyHasRoom(Server, TargetParty, NULL, Client)) ||
        (!InviterParty && !TargetParty && !PartyHasRoom(Server, NULL, Client, Target))) {
        // Result codes other than 0 were not captured yet: 1 for "cannot invite" (target gone, both in a party, or the party is full)
        Response->Result = 1;
        return PartyEmit(Server, Client, Response);
    }
    PartyPresence* Receiver = Target;
    // A request to join always goes to the leader (whatever the invite rule is), and only he sees the window
    if (JoinRequest) {
        Receiver = PartyFindClient(Server, TargetParty->LeaderIndex);
        if (!Receiver) {
            Response->Result = 1;
            return PartyEmit(Server, Client, Response);
        }
    }

    Response->Unknown1 = Client->WorldID;
    Response->Class = (UInt8)PartyClassOf(TargetCharacter);
    Response->Level = PartyLevelOf(TargetCharacter);
    PartyFillName(Response->Name, sizeof(Response->Name), Target->CharacterName, &Response->NameLength);
    PartyEmit(Server, Client, Response);

    time_t Now = (time_t)(Server->Now / 1000);
    Int32 Slot = -1;
    for (Int32 Index = 0; Index < 64; Index += 1) {
        if (Server->Invites[Index].TargetIndex == Receiver->CharacterIndex || Server->Invites[Index].Expires < Now) { Slot = Index; break; }
    }
    if (Slot < 0) Slot = 0;
    Server->Invites[Slot].InviterIndex = Client->CharacterIndex;
    Server->Invites[Slot].TargetIndex = Receiver->CharacterIndex;
    Server->Invites[Slot].Expires = Now + PARTY_INVITE_TIMEOUT_SEC;
    Server->Invites[Slot].JoinRequest = JoinRequest;

    S2C_DATA_PARTY_INVITE_NOTIFY* Notify = PacketInit(S2C_DATA_PARTY_INVITE_NOTIFY);
    Notify->Command = S2C_PARTY_INVITE_NOTIFY;
    Notify->InviterIndex = Client->CharacterIndex;
    Notify->Unknown1 = Client->WorldID;
    Notify->Class = (UInt8)PartyClassOf(Character);
    Notify->Level = PartyLevelOf(Character);
    PartyFillName(Notify->Name, sizeof(Notify->Name), Client->CharacterName, &Notify->NameLength);
    PartyEmit(Server, Receiver, Notify);
}

static Void Engine_PARTY_RESPOND(PartyService* Server, PartyPresence* Client, const C2S_DATA_PARTY_RESPOND* Packet) {
    PartyPresence* Character = Client;
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) return;

    Int32 Slot = -1;
    time_t Now = (time_t)(Server->Now / 1000);
    for (Int32 Index = 0; Index < 64; Index += 1) {
        if (Server->Invites[Index].TargetIndex == Client->CharacterIndex && Server->Invites[Index].InviterIndex == Packet->InviterIndex &&
            Server->Invites[Index].Expires >= Now) { Slot = Index; break; }
    }

    S2C_DATA_PARTY_RESPOND* Response = PacketInit(S2C_DATA_PARTY_RESPOND);
    Response->Command = S2C_PARTY_RESPOND;
    PartyPresence* Inviter = PartyFindClient(Server, Packet->InviterIndex);
    if (Slot < 0 || !Inviter) {
        Response->Result = 1;
        return PartyEmit(Server, Client, Response);
    }
    Bool JoinRequest = Server->Invites[Slot].JoinRequest;
    memset(&Server->Invites[Slot], 0, sizeof(Server->Invites[Slot]));
    PartyEmit(Server, Client, Response);

    S2C_DATA_PARTY_ANSWER* Answer = PacketInit(S2C_DATA_PARTY_ANSWER);
    Answer->Command = S2C_PARTY_ANSWER;
    Answer->Accepted = Packet->Accept ? 1 : 0;
    PartyEmit(Server, Inviter, Answer);
    if (!Packet->Accept) return;

    if (JoinRequest) {
        // The leader accepted: the player that asked joins the party of the leader (the one who answered)
        PartyEntry* LeaderParty = PartyOf(Server, Client->CharacterIndex);
        if (!LeaderParty || !PartyHasRoom(Server, LeaderParty, NULL, Inviter) || PartyOf(Server, Packet->InviterIndex)) return;
        PartyAdmitMember(Server, LeaderParty, Packet->InviterIndex);
        return;
    }

    PartyEntry* Party = PartyOf(Server, Packet->InviterIndex);
    if (!Party) {
        for (Int32 Index = 0; Index < PARTY_MAX_PARTIES && !Party; Index += 1) if (!Server->Parties[Index].InUse) Party = &Server->Parties[Index];
        if (!Party) return;
        Party->InUse = true;
        Party->ID = Server->NextID++;
        Party->Members[0] = Packet->InviterIndex;
        Party->LeaderIndex = Packet->InviterIndex;
        Party->ItemRule = 1;
        Party->BoundItemRule = 1;
        Party->Count = 1;
    }
    if (!PartyHasRoom(Server, Party, NULL, Client) || PartyOf(Server, Client->CharacterIndex)) return;
    PartyAdmitMember(Server, Party, Client->CharacterIndex);
}

static Void Engine_PARTY_INVITE_RULE(PartyService* Server, PartyPresence* Client, const C2S_DATA_PARTY_INVITE_RULE* Packet) {
    PartyPresence* Character = Client;
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) return;

    PartyEntry* Party = PartyOf(Server, Client->CharacterIndex);
    if (Party && Party->LeaderIndex == Client->CharacterIndex) {
        Party->LeaderOnlyInvite = Packet->LeaderOnly != 0;
        S2C_DATA_PARTY_INVITE_RULE_NOTIFY* Notice = PacketInit(S2C_DATA_PARTY_INVITE_RULE_NOTIFY);
        Notice->Command = S2C_PARTY_INVITE_RULE_NOTIFY;
        Notice->LeaderOnly = Party->LeaderOnlyInvite ? 1 : 0;
        PartySendToMembers(Server, Party, Notice, 0);
    }

    S2C_DATA_PARTY_INVITE_RULE* Response = PacketInit(S2C_DATA_PARTY_INVITE_RULE);
    Response->Command = S2C_PARTY_INVITE_RULE;
    Response->Result = (Party && Party->LeaderIndex == Client->CharacterIndex) ? 1 : 0;
    PartyEmit(Server, Client, Response);
}

static Void Engine_PARTY_LOOT_RULE(PartyService* Server, PartyPresence* Client, const C2S_DATA_PARTY_LOOT_RULE* Packet) {
    PartyPresence* Character = Client;
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) return;

    PartyEntry* Party = PartyOf(Server, Client->CharacterIndex);
    Bool ValidRule = Packet->ItemRule >= 1 && Packet->ItemRule <= 3 && Packet->BoundItemRule >= 1 && Packet->BoundItemRule <= 2;
    if (!Party || Party->LeaderIndex != Client->CharacterIndex || !ValidRule) {
        S2C_DATA_PARTY_LOOT_RULE* Refused = PacketInit(S2C_DATA_PARTY_LOOT_RULE);
        Refused->Command = S2C_PARTY_LOOT_RULE;
        Refused->Result = (Party && Party->LeaderIndex == Client->CharacterIndex) ? 1 : 8; /* 8 = not the leader; any other non-zero only closes the request */
        return PartyEmit(Server, Client, Refused);
    }

    Party->ItemRule = (UInt8)Packet->ItemRule;
    Party->BoundItemRule = (UInt8)Packet->BoundItemRule;
    S2C_DATA_PARTY_LOOT_RULE_NOTIFY* Notice = PacketInit(S2C_DATA_PARTY_LOOT_RULE_NOTIFY);
    Notice->Command = S2C_PARTY_LOOT_RULE_NOTIFY;
    Notice->ItemRule = Packet->ItemRule;
    Notice->BoundItemRule = Packet->BoundItemRule;
    PartySendToMembers(Server, Party, Notice, 0);

    S2C_DATA_PARTY_INVITE_RULE* Response = PacketInit(S2C_DATA_PARTY_INVITE_RULE);
    Response->Command = S2C_PARTY_INVITE_RULE;
    Response->Result = 1;
    PartyEmit(Server, Client, Response);
}

static Void Engine_PARTY_CANCEL(PartyService* Server, PartyPresence* Client, const C2S_DATA_PARTY_CANCEL* Packet) {
    PartyPresence* Character = Client;
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) return;

    S2C_DATA_PARTY_CANCEL* Response = PacketInit(S2C_DATA_PARTY_CANCEL);
    Response->Command = S2C_PARTY_CANCEL;
    Response->Result = 0;
    time_t Now = (time_t)(Server->Now / 1000);
    for (Int32 Index = 0; Index < 64; Index += 1) {
        // A request to join goes to the leader, not to the member that was clicked: any pending invite of this player is the one
        if (Server->Invites[Index].InviterIndex != Client->CharacterIndex || Server->Invites[Index].Expires < Now) continue;
        PartyPresence* Receiver = PartyFindClient(Server, Server->Invites[Index].TargetIndex);
        if (Receiver) {
            S2C_DATA_PARTY_CANCEL_NOTIFY* Notice = PacketInit(S2C_DATA_PARTY_CANCEL_NOTIFY);
            Notice->Command = S2C_PARTY_CANCEL_NOTIFY;
            Notice->InviterIndex = Client->CharacterIndex;
            PartyEmit(Server, Receiver, Notice);
        }
        memset(&Server->Invites[Index], 0, sizeof(Server->Invites[Index]));
        Response->Result = 1;
    }
    PartyEmit(Server, Client, Response);
}

static Void Engine_PARTY_DELEGATE(PartyService* Server, PartyPresence* Client, const C2S_DATA_PARTY_DELEGATE* Packet) {
    PartyPresence* Character = Client;
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) return;

    PartyEntry* Party = PartyOf(Server, Client->CharacterIndex);
    Bool Allowed = Party && Party->LeaderIndex == Client->CharacterIndex && Packet->NewLeaderIndex != Client->CharacterIndex &&
        PartyMemberPosition(Party, Packet->NewLeaderIndex) >= 0 && PartyFindClient(Server, Packet->NewLeaderIndex);
    if (Allowed) {
        Party->LeaderIndex = Packet->NewLeaderIndex;
        PartySendLeader(Server, Party);
    }

    S2C_DATA_PARTY_DELEGATE* Response = PacketInit(S2C_DATA_PARTY_DELEGATE);
    Response->Command = S2C_PARTY_DELEGATE;
    Response->Result = Allowed ? 1 : 0;
    PartyEmit(Server, Client, Response);
}

static Void Engine_PARTY_KICK(PartyService* Server, PartyPresence* Client, const C2S_DATA_PARTY_KICK* Packet) {
    PartyPresence* Character = Client;
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) return;

    PartyEntry* Party = PartyOf(Server, Client->CharacterIndex);
    Bool Allowed = Party && Party->LeaderIndex == Client->CharacterIndex && Packet->MemberIndex != Client->CharacterIndex &&
        PartyOf(Server, Packet->MemberIndex) == Party;
    if (Allowed) {
        S2C_DATA_PARTY_MEMBER_KICKED* Notice = PacketInit(S2C_DATA_PARTY_MEMBER_KICKED);
        Notice->Command = S2C_PARTY_MEMBER_KICKED;
        Notice->MemberIndex = Packet->MemberIndex;
        PartySendToMembers(Server, Party, Notice, 0);
        PartyDropMember(Party, PartyMemberPosition(Party, Packet->MemberIndex));
        if (Party->Count <= 1) memset(Party, 0, sizeof(*Party));
    }

    S2C_DATA_PARTY_KICK* Response = PacketInit(S2C_DATA_PARTY_KICK);
    Response->Command = S2C_PARTY_KICK;
    Response->Result = Allowed ? 1 : 0;
    PartyEmit(Server, Client, Response);
}

static Void Engine_PARTY_LEAVE(PartyService* Server, PartyPresence* Client, const C2S_DATA_PARTY_LEAVE* Packet) {
    PartyPresence* Character = Client;
    if (!Character || !Client) return;
    PartyRemoveMember(Server, Client->CharacterIndex);

    S2C_DATA_PARTY_LEAVE* Response = PacketInit(S2C_DATA_PARTY_LEAVE);
    Response->Command = S2C_PARTY_LEAVE;
    Response->Result = 1;
    PartyEmit(Server, Client, Response);
}

PartyService* PartyServiceCreate(PartyDelivery Deliver, Void* Context) {
    PartyService* S = calloc(1, sizeof(*S));
    if (S) { S->Deliver = Deliver; S->Context = Context; S->NextID = PARTY_ID_BASE; }
    return S;
}
Void PartyServiceDestroy(PartyService* S) { free(S); }
Bool PartyServicePresence(PartyService* Server, UInt8 World, UInt32 Index, UInt64 Session, UInt8 Mode, const UInt8* Status, Timestamp Now) {
    if (!Server || !World || !Index || !Session || Mode > PARTY_PRESENCE_TRANSFER ||
        ((Mode == PARTY_PRESENCE_ENTER || Mode == PARTY_PRESENCE_UPDATE) && !Status)) return false;
    PartyPresence* P = PartyLookupPresence(Server, Index);
    if (Mode != PARTY_PRESENCE_ENTER && (!P || P->WorldID != World || P->Session != Session)) return false;
    if (Mode == PARTY_PRESENCE_ENTER && P && P->Online && (P->WorldID != World || P->Session != Session)) return false;
    Bool ExpiredOnEntry = false;
    PartyEntry* PreviousParty = PartyOf(Server, Index);
    if (Mode == PARTY_PRESENCE_ENTER && PreviousParty) {
        Int32 Position = PartyMemberPosition(PreviousParty, Index);
        ExpiredOnEntry = PreviousParty->AbsenceTracked[Position] && Now - PreviousParty->AbsentSince[Position] >= PARTY_ABSENCE_TIMEOUT_MS;
    }
    Server->Now = Now;
    if (PreviousParty) PartyUpdateAbsences(Server, PreviousParty, Now);
    if (!P) {
        for (Int32 I = 0; I < PARTY_PRESENCE_CAPACITY; I++) {
            PartyPresence* Candidate = &Server->Presence[I];
            if (!Candidate->CharacterIndex || (!Candidate->Online && !PartyOf(Server, Candidate->CharacterIndex))) { P = Candidate; memset(P, 0, sizeof(*P)); break; }
        }
        if (!P) return false;
    }
    P->CharacterIndex = Index; P->WorldID = World; P->Session = Session;
    P->Online = Mode == PARTY_PRESENCE_ENTER || Mode == PARTY_PRESENCE_UPDATE;
    P->Transferring = Mode == PARTY_PRESENCE_TRANSFER;
    if (P->Transferring) P->TransferSince = Now;
    if (P->Online) {
        memcpy(P->Status, Status, PARTY_MEMBER_STATUS_SIZE);
        memcpy(P->Status, &Index, 4); P->Status[16] = World; P->Status[18] = 1;
        memcpy(P->CharacterName, P->Status + 39, 16); P->CharacterName[16] = 0;
    }
    if (ExpiredOnEntry) {
        S2C_DATA_PARTY_MEMBER_KICKED* Notice = PacketInit(S2C_DATA_PARTY_MEMBER_KICKED);
        Notice->Command = S2C_PARTY_MEMBER_KICKED; Notice->MemberIndex = Index;
        PartyEmit(Server, P, Notice);
    }
    PartyEntry* Party = PartyOf(Server, Index);
    if (Party) {
        PartyUpdateAbsences(Server, Party, Now);
        if (Party->InUse && Mode == PARTY_PRESENCE_ENTER) PartySendMembers(Server, Party, P);
    }
    return true;
}
Void PartyServiceWorldOffline(PartyService* Server, UInt8 World, Timestamp Now) {
    if (!Server) return;
    PartyReconcile(Server, Now);
    for (Int32 I = 0; I < PARTY_PRESENCE_CAPACITY; I++) if (Server->Presence[I].WorldID == World) {
        Server->Presence[I].Online = false; Server->Presence[I].Transferring = false;
    }
    for (Int32 I = 0; I < PARTY_MAX_PARTIES; I++) if (Server->Parties[I].InUse) PartyUpdateAbsences(Server, &Server->Parties[I], Now);
}
Bool PartyServiceLootNotice(PartyService* Server, UInt8 World, UInt32 Index, UInt64 Session, const Void* Data, UInt16 Length, Timestamp Now) {
    if (!Server || !Data || Length != sizeof(S2C_DATA_PARTY_LOOT_ITEM_NOTIFY)) return false;
    const S2C_DATA_PARTY_LOOT_ITEM_NOTIFY* Notice = Data;
    if (Notice->Signature.Length != Length || Notice->Command != S2C_PARTY_LOOT_ITEM_NOTIFY) return false;
    PartyPresence* Source = PartyFindClient(Server, Index);
    if (!Source || Source->WorldID != World || Source->Session != Session) return false;
    PartyReconcile(Server, Now);
    PartyEntry* Party = PartyOf(Server, Index);
    PartyPresence* Target = PartyFindClient(Server, Notice->TargetCharacterIndex);
    /* 2036 installs an item when its target is the receiving character. Remote
       deliveries are notices only: allocation stays in the source World. */
    if (!Party || !Target || Target->WorldID != World || PartyOf(Server, Target->CharacterIndex) != Party) return false;
    for (Int32 M = 0; M < Party->Count; M++) {
        PartyPresence* Receiver = PartyFindClient(Server, Party->Members[M]);
        if (Receiver && Receiver->WorldID != World) PartyEmit(Server, Receiver, Notice);
    }
    return true;
}

Bool PartyServiceRequest(PartyService* Server, UInt8 World, UInt32 Index, UInt64 Session, const Void* Data, UInt16 Length, Timestamp Now) {
    if (!Server || !Data || Length < 10 || Length > PARTY_REQUEST_MAX) return false;
    UInt16 Declared, Command; memcpy(&Declared, (const UInt8*)Data + 2, 2); memcpy(&Command, (const UInt8*)Data + 8, 2);
    if (Declared != Length) return false;
    PartyPresence* P = PartyFindClient(Server, Index);
    if (!P || P->WorldID != World || P->Session != Session) return false;
    PartyReconcile(Server, Now);
    switch (Command) {
#define HANDLE(NAME) case C2S_##NAME: if (Length != sizeof(C2S_DATA_##NAME)) return false; Engine_##NAME(Server, P, Data); break
        HANDLE(PARTY_INVITE); HANDLE(PARTY_RESPOND); HANDLE(PARTY_LEAVE); HANDLE(PARTY_KICK);
        HANDLE(PARTY_CANCEL); HANDLE(PARTY_DELEGATE); HANDLE(PARTY_INVITE_RULE); HANDLE(PARTY_LOOT_RULE);
#undef HANDLE
        default: return false;
    }
    PartyEntry* Party = PartyOf(Server, Index);
    if (Party) PartyUpdateAbsences(Server, Party, Now);
    return true;
}

Void PartyServiceSetMercenaries(PartyService* Server, UInt32 CharacterIndex, UInt8 Mercenaries) {
    PartyPresence* P = Server ? PartyLookupPresence(Server, CharacterIndex) : NULL;
    if (P) P->Mercenaries = Mercenaries;
}
