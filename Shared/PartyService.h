#pragma once
#include <CoreLib/CoreLib.h>

/* Canonical state is owned by a single MasterSvr event loop. Worlds report
   authenticated presence and forward requests; no independent party writers. */
typedef struct _PartyService PartyService;
enum { PARTY_PRESENCE_OFFLINE = 0, PARTY_PRESENCE_UPDATE = 1, PARTY_PRESENCE_ENTER = 2, PARTY_PRESENCE_TRANSFER = 3 };
enum { PARTY_MEMBER_RECORD_SIZE = 91, PARTY_MEMBER_STATUS_SIZE = 163, PARTY_REQUEST_MAX = 64, PARTY_DELIVERY_MAX = 1200 };
typedef Void (*PartyDelivery)(Void* Context, UInt8 WorldID, UInt32 CharacterIndex, UInt64 Session, const Void* Packet);
PartyService* PartyServiceCreate(PartyDelivery Deliver, Void* Context);
Void PartyServiceDestroy(PartyService* Service);
Void PartyServiceAdvance(PartyService* Service, Timestamp Now);
Bool PartyServicePresence(PartyService* Service, UInt8 WorldID, UInt32 CharacterIndex, UInt64 Session,
    UInt8 Mode, const UInt8 Status[PARTY_MEMBER_STATUS_SIZE], Timestamp Now);
/* Mercenarios invocados pelo personagem (cada um ocupa uma vaga do grupo); vale ate a proxima presenca */
Void PartyServiceSetMercenaries(PartyService* Service, UInt32 CharacterIndex, UInt8 Mercenaries);
Void PartyServiceWorldOffline(PartyService* Service, UInt8 WorldID, Timestamp Now);
Bool PartyServiceLootNotice(PartyService* Service, UInt8 WorldID, UInt32 CharacterIndex, UInt64 Session,
    const Void* Packet, UInt16 Length, Timestamp Now);
Bool PartyServiceRequest(PartyService* Service, UInt8 WorldID, UInt32 CharacterIndex, UInt64 Session,
    const Void* Packet, UInt16 Length, Timestamp Now);
