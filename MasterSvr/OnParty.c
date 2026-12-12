#include "IPCProcs.h"
#include "Server.h"
#include "PartyService.h"

static Void DeliverPartyPacket(Void* Context, UInt8 WorldID, UInt32 CharacterIndex, UInt64 Session, const Void* Data) {
    ServerContextRef Server = Context;
    ClientContextRef World = ServerGetWorld(Server, WorldID);
    const struct _PacketSignature* Source = Data;
    if (!World || Source->Length > PARTY_DELIVERY_MAX) return;
    IPC_DATA_WORLD_PARTY_DELIVERY* Notice = PacketInit(IPC_DATA_WORLD_PARTY_DELIVERY);
    Notice->Command = IPC_WORLD_PARTY_DELIVERY;
    Notice->CharacterIndex = CharacterIndex; Notice->Session = Session;
    Notice->PacketLength = Source->Length; memcpy(Notice->Data, Data, Source->Length);
    SocketSend(Server->WorldSocket, World->Connection, Notice);
}
static PartyService* GetParties(ServerContextRef Server) {
    if (!Server->Parties) {
        Server->Parties = PartyServiceCreate(DeliverPartyPacket, Server);
        if (!Server->Parties) FatalError("Party service allocation failed");
    }
    return Server->Parties;
}
IPC_PROCEDURE_BINDING(OnPartyPresence, IPC_WORLD_PARTY_PRESENCE, IPC_DATA_WORLD_PARTY_PRESENCE) {
    if (!Client || !(Client->Flags & CLIENT_FLAGS_WORLD_INITIALIZED) || Packet->Signature.Length != sizeof(*Packet)) return;
    if (PartyServicePresence(GetParties(Server), Client->World.WorldID, Packet->CharacterIndex,
        Packet->Session, Packet->Mode, Packet->Status, GetMonotonicMilliseconds()))
        PartyServiceSetMercenaries(GetParties(Server), Packet->CharacterIndex,
            Packet->Mode == PARTY_PRESENCE_ENTER || Packet->Mode == PARTY_PRESENCE_UPDATE ? Packet->Mercenaries : 0);
}
IPC_PROCEDURE_BINDING(OnPartyRequest, IPC_WORLD_PARTY_REQUEST, IPC_DATA_WORLD_PARTY_REQUEST) {
    if (!Client || !(Client->Flags & CLIENT_FLAGS_WORLD_INITIALIZED) || Packet->Signature.Length != sizeof(*Packet)) return;
    PartyServiceRequest(GetParties(Server), Client->World.WorldID, Packet->CharacterIndex,
        Packet->Session, Packet->Data, Packet->PacketLength, GetMonotonicMilliseconds());
}
IPC_PROCEDURE_BINDING(OnPartyLootNotice, IPC_WORLD_PARTY_LOOT_NOTICE, IPC_DATA_WORLD_PARTY_LOOT_NOTICE) {
    if (!Client || !(Client->Flags & CLIENT_FLAGS_WORLD_INITIALIZED) || Packet->Signature.Length != sizeof(*Packet)) return;
    PartyServiceLootNotice(GetParties(Server), Client->World.WorldID, Packet->CharacterIndex,
        Packet->Session, Packet->Data, Packet->PacketLength, GetMonotonicMilliseconds());
}
