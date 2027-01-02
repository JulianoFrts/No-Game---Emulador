#include "PartyOath.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "GemServices.h"
#include "Server.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(C2S_DATA_PLAYER_REQUEST) == 33 && sizeof(C2S_DATA_PLAYER_REQUEST_USE) == 33, "C2S 2092/2094");
_Static_assert(offsetof(C2S_DATA_PLAYER_REQUEST, InventorySlotIndex) == 27, "C2S 2092 slot");
_Static_assert(sizeof(C2S_DATA_PLAYER_REQUEST_ACCEPT) == 18, "C2S 2096/2098/2100");
_Static_assert(sizeof(S2C_DATA_PLAYER_REQUEST) == 18 && sizeof(S2C_DATA_PLAYER_REQUEST_USE) == 22, "S2C 2092/2094");
_Static_assert(sizeof(S2C_DATA_NFY_PARTY_OATH_END) == 14 && sizeof(S2C_DATA_NFY_ABILITY_EXP) == 16 &&
    sizeof(S2C_DATA_NFY_SACRIFICE_EXP) == 30, "S2C 2108/2524/2113");

#define PARTY_OATH_REQUEST_TIMEOUT_MS 30000
#define PARTY_OATH_UPDATE_MS 1000
#define PARTY_OATH_RESTORE_MS 5000 /* espera o cliente de quem voltou terminar de carregar */
#define PARTY_OATH_DEFAULT_DURATION 1 /* indice do item.enc dos tres itens: 60 min */
#define PARTY_OATH_MAX_LEVEL_DIFFERENCE 101 /* descricao de 2355 e 2356; o da Alma nao tem limite */

enum { PARTY_OATH_RESULT_FAILED = 0, PARTY_OATH_RESULT_OK = 1 };

/* Motivo do S2C 2108 (0x140908768): var_msg 688 e 689 */
enum { PARTY_OATH_END_EXPIRED = 2, PARTY_OATH_END_PARTY = 3 };

static Bool PartyOathIsKind(Int32 Kind) {
    return Kind >= PARTY_OATH_SACRIFICE && Kind <= PARTY_OATH_SOUL;
}

static struct _PartyOath* PartyOathOf(ClientContextRef Client, Int32 Kind) {
    return &Client->PartyOaths[Kind - PARTY_OATH_SACRIFICE];
}

static ClientContextRef PartyOathClientAt(ServerContextRef Server, Int32 Index) {
    SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
    ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
    if (!Client || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) || !Client->CharacterEntity.Serial) return NULL;
    return Client;
}

static ClientContextRef PartyOathFindMember(ServerContextRef Server, ClientContextRef Client, UInt32 CharacterIndex) {
    if (!Client->PartyID || CharacterIndex == Client->CharacterIndex) return NULL;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        ClientContextRef Member = PartyOathClientAt(Server, Index);
        if (Member && Member->PartyID == Client->PartyID && Member->CharacterIndex == CharacterIndex) return Member;
    }
    return NULL;
}

/* Quem tem um pedido aberto para Target. O indice que vem no pacote nao serve: numa recusa automatica ele e o do pedido anterior */
static ClientContextRef PartyOathFindRequester(ServerContextRef Server, ClientContextRef Target, Int32 Kind) {
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        ClientContextRef Client = PartyOathClientAt(Server, Index);
        if (Client && Client->PartyOathRequest.Kind == Kind && Client->PartyOathRequest.TargetIndex == Target->CharacterIndex) return Client;
    }
    return NULL;
}

/* O vinculo so vale com os dois lados apontando um para o outro */
static ClientContextRef PartyOathPartner(ServerContextRef Server, ClientContextRef Client, Int32 Kind) {
    const struct _PartyOath* Oath = PartyOathOf(Client, Kind);
    if (!Oath->PartnerIndex) return NULL;
    ClientContextRef Partner = PartyOathFindMember(Server, Client, Oath->PartnerIndex);
    return Partner && PartyOathOf(Partner, Kind)->PartnerIndex == Client->CharacterIndex ? Partner : NULL;
}

/* Parceiro ativo no papel pedido (Giver = Client foi quem usou), no mesmo mapa e vivo */
static RTCharacterRef PartyOathActive(ServerContextRef Server, ClientContextRef Client, Int32 Kind, Bool Giver, ClientContextRef* OutPartner) {
    const struct _PartyOath* Oath = PartyOathOf(Client, Kind);
    if (!Oath->PartnerIndex || Oath->Giver != Giver || Oath->EndsAt <= GetTimestamp()) return NULL;
    ClientContextRef Partner = PartyOathPartner(Server, Client, Kind);
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    RTCharacterRef Other = Partner ? RTRuntimeGetCharacter(Server->Runtime, Partner->CharacterEntity) : NULL;
    if (!Character || !Other || !RTCharacterIsAlive(Server->Runtime, Other)) return NULL;
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);
    if (!World || World != RTRuntimeGetWorldByCharacter(Server->Runtime, Other)) return NULL;
    if (OutPartner) *OutPartner = Partner;
    return Other;
}

ClientContextRef PartyOathReceiver(ServerContextRef Server, ClientContextRef Client, Int32 Kind) {
    ClientContextRef Partner = NULL;
    return Client && PartyOathActive(Server, Client, Kind, true, &Partner) ? Partner : NULL;
}

CString PartyOathReceiverState(ServerContextRef Server, ClientContextRef Client, Int32 Kind) {
    const struct _PartyOath* Oath = PartyOathOf(Client, Kind);
    if (!Oath->PartnerIndex) return "none";
    if (!Oath->Giver) return "receiver";
    if (Oath->EndsAt <= GetTimestamp()) return "expired";
    if (!PartyOathFindMember(Server, Client, Oath->PartnerIndex)) return "partner_absent";
    ClientContextRef Partner = PartyOathPartner(Server, Client, Kind);
    if (!Partner) return "not_linked";
    RTCharacterRef Other = RTRuntimeGetCharacter(Server->Runtime, Partner->CharacterEntity);
    if (!Other) return "partner_no_character";
    if (!RTCharacterIsAlive(Server->Runtime, Other)) return "partner_dead";
    return PartyOathReceiver(Server, Client, Kind) ? "ok" : "other_map";
}

RTCharacterRef PartyOathDamageGuard(RTRuntimeRef Runtime, RTCharacterRef Character) {
    ServerContextRef Server = (ServerContextRef)Runtime->UserData;
    ClientContextRef Client = ServerGetClientByEntity(Server, Character->ID);
    return Client ? PartyOathActive(Server, Client, PARTY_OATH_PROTECTION, false, NULL) : NULL;
}

Void PartyOathGiveExp(ServerContextRef Server, ClientContextRef Receiver, RTCharacterRef Character, UInt64 Exp) {
    if (!Exp) return;
    /* O aviso comum de EXP/OXP traria o total antes e o 2113 mostraria ganho 0 */
    const UInt64 Before = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
    Server->SacrificeReceiver = Character->ID;
    RTCharacterAddMonsterExp(Server->Runtime, Character, Exp);
    memset(&Server->SacrificeReceiver, 0, sizeof(Server->SacrificeReceiver));

    static Timestamp LastLogAt;
    const Timestamp Now = GetMonotonicMilliseconds();
    if (Now - LastLogAt >= 1000) {
        LastLogAt = Now;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "PARTY_OATH exp: receiver=%d level=%d given=%llu exp=%llu->%llu oxp=%llu mxp=%llu",
            Receiver->CharacterDatabaseID, (Int32)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level, (unsigned long long)Exp,
            (unsigned long long)Before, (unsigned long long)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp,
            (unsigned long long)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp, (unsigned long long)Character->MythInfo.Exp);
    }

    S2C_DATA_NFY_SACRIFICE_EXP* Notification = PacketInit(S2C_DATA_NFY_SACRIFICE_EXP);
    Notification->Command = S2C_NFY_SACRIFICE_EXP;
    Notification->Exp = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
    Notification->Oxp = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp;
    Notification->Mxp = Character->MythInfo.Exp;
    SocketSend(Server->ClientSocket, Receiver->Connection, Notification);
}

Void PartyOathSendAbilityExp(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    S2C_DATA_NFY_ABILITY_EXP* Notification = PacketInit(S2C_DATA_NFY_ABILITY_EXP);
    Notification->Command = S2C_NFY_ABILITY_EXP;
    Notification->AP = Character->Info.Ability.Point;
    Notification->AXP = Character->Info.Ability.Exp;
    SocketSend(Server->ClientSocket, Client->Connection, Notification);
}

/* ---- pacotes ---- */

/* 2092, 2096, 2098 e 2100 tem a mesma resposta */
static Void PartyOathReply(ServerContextRef Server, ClientContextRef Client, UInt16 Command, Int32 Kind, UInt32 Index, Int32 Result) {
    S2C_DATA_PLAYER_REQUEST* Response = PacketInit(S2C_DATA_PLAYER_REQUEST);
    Response->Command = Command;
    Response->RequestType = Kind;
    Response->CharacterIndex = Index;
    Response->Result = Result;
    SocketSend(Server->ClientSocket, Client->Connection, Response);
}

/* 2097, 2099, 2101, 2102 e 2103 */
static Void PartyOathNotify(ServerContextRef Server, ClientContextRef Client, UInt16 Command, Int32 Kind, UInt32 Index) {
    S2C_DATA_NFY_PLAYER_REQUEST_ACCEPT* Notification = PacketInit(S2C_DATA_NFY_PLAYER_REQUEST_ACCEPT);
    Notification->Command = Command;
    Notification->RequestType = Kind;
    Notification->CharacterIndex = Index;
    SocketSend(Server->ClientSocket, Client->Connection, Notification);
}

static Void PartyOathClearRequest(ClientContextRef Client) {
    memset(&Client->PartyOathRequest, 0, sizeof(Client->PartyOathRequest));
}

/* ---- regras ---- */

static Int32 PartyOathItemType(Int32 Kind) {
    switch (Kind) {
        case PARTY_OATH_SACRIFICE: return RUNTIME_ITEM_TYPE_YIELD_EXP_TO_PARTY;
        case PARTY_OATH_PROTECTION: return RUNTIME_ITEM_TYPE_ABSORB_DMG_FOR_PARTY;
        default: return RUNTIME_ITEM_TYPE_OATH_OF_SOUL;
    }
}

static Int32 PartyOathGemService(Int32 Kind) {
    switch (Kind) {
        case PARTY_OATH_SACRIFICE: return GEM_SERVICE_OATH_SACRIFICE;
        case PARTY_OATH_PROTECTION: return GEM_SERVICE_OATH_PROTECTION;
        default: return GEM_SERVICE_OATH_SOUL;
    }
}

/* Vinculo que impede um novo com Other: o que esta em uso, ou o que so espera Other voltar */
static Bool PartyOathIsTaken(ServerContextRef Server, ClientContextRef Client, Int32 Kind, UInt32 OtherIndex) {
    const UInt32 PartnerIndex = PartyOathOf(Client, Kind)->PartnerIndex;
    return PartnerIndex && (PartnerIndex == OtherIndex || PartyOathPartner(Server, Client, Kind));
}

static RTItemSlotRef PartyOathItem(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Kind, Int32 SlotIndex) {
    RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex);
    RTItemDataRef Data = Slot ? RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID) : NULL;
    return Data && Data->ItemType == PartyOathItemType(Kind) ? Slot : NULL;
}

/* NULL quando nao pode; Reason vai para o log */
static ClientContextRef PartyOathCheck(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 Kind,
    UInt32 TargetIndex, CString* Reason) {
    ClientContextRef Member = PartyOathFindMember(Server, Client, TargetIndex);
    RTCharacterRef Target = Member ? RTRuntimeGetCharacter(Server->Runtime, Member->CharacterEntity) : NULL;
    *Reason = "target is not a party member in this channel";
    if (!Target) return NULL;
    *Reason = "dead";
    if (!RTCharacterIsAlive(Server->Runtime, Character) || !RTCharacterIsAlive(Server->Runtime, Target)) return NULL;
    *Reason = "different map";
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);
    if (!World || World != RTRuntimeGetWorldByCharacter(Server->Runtime, Target)) return NULL;
    *Reason = "level difference";
    if (Kind != PARTY_OATH_SOUL && abs((Int32)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level -
        (Int32)Target->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level) > PARTY_OATH_MAX_LEVEL_DIFFERENCE) return NULL;
    /* O cliente guarda um vinculo de cada tipo, seja de quem usou ou de quem recebe */
    *Reason = "already active";
    if (PartyOathIsTaken(Server, Client, Kind, TargetIndex) || PartyOathIsTaken(Server, Member, Kind, Client->CharacterIndex)) return NULL;
    *Reason = "";
    return Member;
}

static Void PartyOathConsume(RTRuntimeRef Runtime, RTCharacterRef Character, RTItemSlotRef Slot) {
    RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
    const UInt64 Count = RTItemOptionsAreStackCount(Data, Slot->ItemOptions) ? RTItemGetStackCount(Data->ItemType, Slot->ItemOptions) : 1;
    if (Count > 1) Slot->ItemOptions = RTItemWithStackCount(Data->ItemType, Slot->ItemOptions, Count - 1);
    else RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Slot->SlotIndex);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
}

/* ---- pedidos do cliente ---- */

CLIENT_PROCEDURE_BINDING(PLAYER_REQUEST) {
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) return;
    const Int32 Kind = Packet->RequestType;
    const UInt32 TargetIndex = Packet->CharacterIndex;
    const Int32 Slot = Packet->InventorySlotIndex;
    CString Reason = "unsupported request";
    ClientContextRef Member = NULL;

    if (!PartyOathIsKind(Kind)) goto reply;
    if (Packet->UsesGems) {
        Reason = "gem price or balance";
        if (RTItemDurationMinutes((Int32)Packet->GemIndex) <= 0 ||
            !GemServiceCanPay(Server, Client, Character, PartyOathGemService(Kind), (Int32)Packet->GemIndex)) goto reply;
    } else {
        Reason = "item not found";
        if (!PartyOathItem(Runtime, Character, Kind, Slot)) goto reply;
    }
    Reason = "another request is open";
    if (Client->PartyOathRequest.Kind) goto reply;
    Member = PartyOathCheck(Server, Client, Character, Kind, TargetIndex, &Reason);
    if (Member && PartyOathFindRequester(Server, Member, Kind)) {
        Reason = "target has another request";
        Member = NULL;
    }

reply:
    LogMessageFormat(LOG_LEVEL_CONNECTION, "PARTY_OATH request: character=%d kind=%d target=%u slot=%d ok=%d %s",
        Client->CharacterDatabaseID, Kind, TargetIndex, Slot, Member ? 1 : 0, Reason);
    PartyOathReply(Server, Client, S2C_PLAYER_REQUEST, Kind, TargetIndex, Member ? PARTY_OATH_RESULT_OK : PARTY_OATH_RESULT_FAILED);
    if (!Member) return;

    Client->PartyOathRequest.Kind = Kind;
    Client->PartyOathRequest.TargetIndex = TargetIndex;
    Client->PartyOathRequest.Deadline = GetMonotonicMilliseconds() + PARTY_OATH_REQUEST_TIMEOUT_MS;
    S2C_DATA_NFY_PLAYER_REQUEST* Notification = PacketInit(S2C_DATA_NFY_PLAYER_REQUEST);
    Notification->Command = S2C_NFY_PLAYER_REQUEST;
    Notification->RequestType = Kind;
    Notification->CharacterIndex = Client->CharacterIndex;
    Notification->Value = 0;
    SocketSend(Socket, Member->Connection, Notification);
}

CLIENT_PROCEDURE_BINDING(PLAYER_REQUEST_ACCEPT) {
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) return;
    const Int32 Kind = Packet->RequestType;
    ClientContextRef Requester = PartyOathIsKind(Kind) ? PartyOathFindRequester(Server, Client, Kind) : NULL;
    PartyOathReply(Server, Client, S2C_PLAYER_REQUEST_ACCEPT, Kind, Packet->CharacterIndex,
        Requester ? PARTY_OATH_RESULT_OK : PARTY_OATH_RESULT_FAILED);
    if (!Requester) {
        PartyOathNotify(Server, Client, S2C_NFY_PLAYER_REQUEST_CLOSE, Kind, 0);
        return;
    }
    Requester->PartyOathRequest.Accepted = true;
    PartyOathNotify(Server, Requester, S2C_NFY_PLAYER_REQUEST_ACCEPT, Kind, Client->CharacterIndex);
}

CLIENT_PROCEDURE_BINDING(PLAYER_REQUEST_DECLINE) {
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) return;
    const Int32 Kind = Packet->RequestType;
    ClientContextRef Requester = PartyOathIsKind(Kind) ? PartyOathFindRequester(Server, Client, Kind) : NULL;
    PartyOathReply(Server, Client, S2C_PLAYER_REQUEST_DECLINE, Kind, Packet->CharacterIndex, PARTY_OATH_RESULT_OK);
    if (!Requester) return;
    PartyOathClearRequest(Requester);
    PartyOathNotify(Server, Requester, S2C_NFY_PLAYER_REQUEST_DECLINE, Kind, Client->CharacterIndex);
}

CLIENT_PROCEDURE_BINDING(PLAYER_REQUEST_CANCEL) {
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) return;
    const Int32 Kind = Packet->RequestType;
    PartyOathReply(Server, Client, S2C_PLAYER_REQUEST_CANCEL, Kind, Packet->CharacterIndex, PARTY_OATH_RESULT_OK);
    if (!Client->PartyOathRequest.Kind || Client->PartyOathRequest.Kind != Kind) return;
    ClientContextRef Member = PartyOathFindMember(Server, Client, Client->PartyOathRequest.TargetIndex);
    PartyOathClearRequest(Client);
    if (Member) PartyOathNotify(Server, Member, S2C_NFY_PLAYER_REQUEST_CANCEL, Kind, Client->CharacterIndex);
}

CLIENT_PROCEDURE_BINDING(PLAYER_REQUEST_USE) {
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) return;
    const Int32 Kind = Packet->RequestType;
    const UInt32 TargetIndex = Packet->CharacterIndex;
    const Bool Accepted = PartyOathIsKind(Kind) && Client->PartyOathRequest.Kind == Kind && Client->PartyOathRequest.Accepted &&
        Client->PartyOathRequest.TargetIndex == TargetIndex;
    CString Reason = "not accepted";
    ClientContextRef Member = Accepted ? PartyOathCheck(Server, Client, Character, Kind, TargetIndex, &Reason) : NULL;
    if (Accepted) PartyOathClearRequest(Client);

    /* Paga com o item ou com Gems; so depois de tudo conferido */
    Int32 Duration = 0;
    Bool Paid = false;
    if (Member && Packet->UsesGems) {
        Reason = "gem price or balance";
        Duration = (Int32)Packet->GemIndex;
        Paid = RTItemDurationMinutes(Duration) > 0 && GemServiceSpend(Server, Client, Character, PartyOathGemService(Kind), Duration);
    } else if (Member) {
        Reason = "item not found";
        RTItemSlotRef Slot = PartyOathItem(Runtime, Character, Kind, Packet->InventorySlotIndex);
        if (Slot) {
            Duration = (Int32)Slot->ItemDuration.DurationIndex;
            if (RTItemDurationMinutes(Duration) <= 0) Duration = PARTY_OATH_DEFAULT_DURATION;
            PartyOathConsume(Runtime, Character, Slot);
            Paid = true;
        }
    }

    UInt32 EndWord = 0;
    if (Paid) {
        const Timestamp EndsAt = GetTimestamp() + (Timestamp)RTItemDurationMinutes(Duration) * 60;
        EndWord = RTItemDurationWord(Duration, 0);
        *PartyOathOf(Client, Kind) = (struct _PartyOath){
            .PartnerIndex = TargetIndex, .EndsAt = EndsAt, .EndWord = EndWord, .Giver = true };
        *PartyOathOf(Member, Kind) = (struct _PartyOath){
            .PartnerIndex = Client->CharacterIndex, .EndsAt = EndsAt, .EndWord = EndWord, .Giver = false };
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "PARTY_OATH use: character=%d kind=%d target=%u gems=%d minutes=%d ok=%d %s",
        Client->CharacterDatabaseID, Kind, TargetIndex, (Int32)Packet->UsesGems, RTItemDurationMinutes(Duration), Paid ? 1 : 0,
        Paid ? "" : Reason);

    S2C_DATA_PLAYER_REQUEST_USE* Response = PacketInit(S2C_DATA_PLAYER_REQUEST_USE);
    Response->Command = S2C_PLAYER_REQUEST_USE;
    Response->RequestType = Kind;
    Response->CharacterIndex = TargetIndex;
    Response->Result = Paid ? PARTY_OATH_RESULT_OK : PARTY_OATH_RESULT_FAILED;
    Response->Value = EndWord;
    SocketSend(Socket, Connection, Response);
    if (!Paid) {
        /* O cliente so fecha a janela sozinho com Result 1 */
        PartyOathNotify(Server, Client, S2C_NFY_PLAYER_REQUEST_CLOSE, Kind, TargetIndex);
        return;
    }
    S2C_DATA_NFY_PLAYER_REQUEST_EXECUTE* Execute = PacketInit(S2C_DATA_NFY_PLAYER_REQUEST_EXECUTE);
    Execute->Command = S2C_NFY_PLAYER_REQUEST_EXECUTE;
    Execute->RequestType = Kind;
    Execute->SourceCharacterIndex = Client->CharacterIndex;
    Execute->Value = EndWord;
    SocketSend(Socket, Member->Connection, Execute);
}

static Void PartyOathEnd(ServerContextRef Server, ClientContextRef Client, Int32 Kind, Int32 Reason) {
    memset(PartyOathOf(Client, Kind), 0, sizeof(struct _PartyOath));
    S2C_DATA_NFY_PARTY_OATH_END* End = PacketInit(S2C_DATA_NFY_PARTY_OATH_END);
    End->Command = S2C_NFY_PARTY_OATH_END;
    End->RequestType = Kind;
    End->Reason = Reason;
    SocketSend(Server->ClientSocket, Client->Connection, End);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "PARTY_OATH end: character=%d kind=%d expired=%d", Client->CharacterDatabaseID, Kind,
        Reason == PARTY_OATH_END_EXPIRED);
}

Void PartyOathMemberLeft(ServerContextRef Server, ClientContextRef Client, UInt32 MemberIndex) {
    for (Int32 Kind = PARTY_OATH_SACRIFICE; Kind <= PARTY_OATH_SOUL; Kind++) {
        if (PartyOathOf(Client, Kind)->PartnerIndex == MemberIndex) PartyOathEnd(Server, Client, Kind, PARTY_OATH_END_PARTY);
    }
}

/* Client guardou o vinculo enquanto Partner esteve fora do canal: devolve a ele o papel e o tempo que restam */
static Void PartyOathRestore(ServerContextRef Server, ClientContextRef Client, ClientContextRef Partner, Int32 Kind) {
    const struct _PartyOath* Oath = PartyOathOf(Client, Kind);
    *PartyOathOf(Partner, Kind) = (struct _PartyOath){
        .PartnerIndex = Client->CharacterIndex, .EndsAt = Oath->EndsAt, .EndWord = Oath->EndWord, .Giver = !Oath->Giver };
    if (Oath->Giver) {
        S2C_DATA_NFY_PLAYER_REQUEST_EXECUTE* Execute = PacketInit(S2C_DATA_NFY_PLAYER_REQUEST_EXECUTE);
        Execute->Command = S2C_NFY_PLAYER_REQUEST_EXECUTE;
        Execute->RequestType = Kind;
        Execute->SourceCharacterIndex = Client->CharacterIndex;
        Execute->Value = Oath->EndWord;
        SocketSend(Server->ClientSocket, Partner->Connection, Execute);
    } else {
        S2C_DATA_PLAYER_REQUEST_USE* Response = PacketInit(S2C_DATA_PLAYER_REQUEST_USE);
        Response->Command = S2C_PLAYER_REQUEST_USE;
        Response->RequestType = Kind;
        Response->CharacterIndex = Client->CharacterIndex;
        Response->Result = PARTY_OATH_RESULT_OK;
        Response->Value = Oath->EndWord;
        SocketSend(Server->ClientSocket, Partner->Connection, Response);
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "PARTY_OATH restored: character=%d kind=%d partner=%u giver=%d",
        Partner->CharacterDatabaseID, Kind, Client->CharacterIndex, !Oath->Giver);
}

Void PartyOathUpdate(ServerContextRef Server) {
    static Timestamp NextUpdate;
    const Timestamp Now = GetMonotonicMilliseconds();
    if (Now < NextUpdate) return;
    NextUpdate = Now + PARTY_OATH_UPDATE_MS;

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        ClientContextRef Client = PartyOathClientAt(Server, Index);
        if (!Client) {
            /* Voltou para a selecao: o proximo personagem da mesma conexao comeca sem juramento */
            SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
            ClientContextRef Idle = Connection ? (ClientContextRef)Connection->Userdata : NULL;
            if (Idle) {
                memset(Idle->PartyOaths, 0, sizeof(Idle->PartyOaths));
                PartyOathClearRequest(Idle);
            }
            continue;
        }

        if (Client->PartyOathRequest.Kind && Now >= Client->PartyOathRequest.Deadline) {
            const Int32 Kind = Client->PartyOathRequest.Kind;
            ClientContextRef Member = PartyOathFindMember(Server, Client, Client->PartyOathRequest.TargetIndex);
            PartyOathClearRequest(Client);
            PartyOathNotify(Server, Client, S2C_NFY_PLAYER_REQUEST_TIMEOUT, Kind, 0);
            if (Member) PartyOathNotify(Server, Member, S2C_NFY_PLAYER_REQUEST_CLOSE, Kind, Client->CharacterIndex);
        }

        for (Int32 Kind = PARTY_OATH_SACRIFICE; Kind <= PARTY_OATH_SOUL; Kind++) {
            struct _PartyOath* Oath = PartyOathOf(Client, Kind);
            if (!Oath->PartnerIndex) continue;
            if (Oath->EndsAt <= GetTimestamp()) {
                PartyOathEnd(Server, Client, Kind, PARTY_OATH_END_EXPIRED);
                continue;
            }
            if (!Client->PartyID) {
                PartyOathEnd(Server, Client, Kind, PARTY_OATH_END_PARTY);
                continue;
            }
            /* Fora do canal (queda, relog): espera, com o tempo correndo. Sair do grupo encerra por PartyOathMemberLeft. */
            ClientContextRef Partner = PartyOathFindMember(Server, Client, Oath->PartnerIndex);
            const UInt32 PartnerLink = Partner ? PartyOathOf(Partner, Kind)->PartnerIndex : 0;
            if (!Partner || PartnerLink == Client->CharacterIndex) {
                Oath->RestoreAt = 0;
            } else if (PartnerLink) {
                PartyOathEnd(Server, Client, Kind, PARTY_OATH_END_PARTY); /* ele ja fez outro */
            } else if (!Oath->RestoreAt) {
                Oath->RestoreAt = Now + PARTY_OATH_RESTORE_MS;
            } else if (Now >= Oath->RestoreAt) {
                Oath->RestoreAt = 0;
                PartyOathRestore(Server, Client, Partner, Kind);
            }
        }
    }
}
