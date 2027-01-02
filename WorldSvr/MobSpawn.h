#pragma once
#include "Context.h"
#include "ClientProtocol.h"
#include "Combat.h"

/* S2C202 receiver 0x140907104 advances 0x58 bytes plus optional blocks.
 * Complete official packets confirm 7+Count*88 for empty optional blocks.
 * EP35 emits 59-byte records; keeping that stride corrupts the next species ID. */
static inline UInt32 Ep42TranslateMobSpawn(const S2C_DATA_MOBS_SPAWN *Source, UInt32 Length,
                                          UInt8 *Destination, UInt32 Capacity) {
    _Static_assert(sizeof(S2C_DATA_MOBS_SPAWN_INDEX)==59,"EP35 mob stride");
    _Static_assert(sizeof(S2C_DATA_MOBS_SPAWN)==7,"mob packet prefix");
    if (Length<7 || Source->Signature.Length!=Length || Source->Command!=202 ||
        Length!=7U+59U*Source->Count) return 0;
    UInt32 ResultLength=7U+88U*Source->Count;
    if (Capacity<ResultLength) return 0;
    memset(Destination,0,ResultLength);memcpy(Destination,Source,7);
    ((PacketRef)Destination)->Length=(UInt16)ResultLength;
    for (UInt32 i=0;i<Source->Count;i++) {
        const S2C_DATA_MOBS_SPAWN_INDEX *Mob=&Source->Data[i];
        UInt8 *Out=Destination+7+88*i;
        /* Entity, positions, species, MaxHP and CurrentHP retain their offsets. */
        memcpy(Out,Mob,30);
        Out[0x1e]=Mob->IsChasing;
        UInt16 Level=Mob->Level;memcpy(Out+0x1f,&Level,2);
        Out[0x21]=Mob->UnknownNation;
        /* Extra EP42 appearance, event and attribute blocks are absent in our
         * runtime notifications. Their counters at 0x52/0x53/0x54 remain zero. */
    }
    return ResultLength;
}

static inline Void ServerSendProfiledNotification(ServerContextRef Server,ClientContextRef Client,Void *Packet) {
    S2C_DATA_MOBS_SPAWN *Header=Packet;
    /* The implemented assistant wire is EP42. No legacy translation has
     * been established for its rank/level, buff or hit records. */
    if (Client->ClientVersion!=681 && Header->Command>=2149 && Header->Command<=2154) return;
    _Static_assert(sizeof(S2C_DATA_ITEM_DESPAWN_EP42) == 16, "EP42 item despawn frame");
    if (Header->Command == S2C_ITEM_DESPAWN &&
        Header->Signature.Length == sizeof(S2C_DATA_ITEM_DESPAWN_EP42) && Client->ClientVersion != 681) {
        S2C_DATA_ITEM_DESPAWN Legacy;
        memcpy(&Legacy, Packet, sizeof(Legacy));
        Legacy.Signature.Length = sizeof(Legacy);
        return SocketSend(Server->ClientSocket, Client->Connection, &Legacy);
    }
    if (Client->ClientVersion!=681 || Header->Signature.Magic!=0xb7e2 ||
        (Header->Command!=202 && Header->Command!=174)) {
        return SocketSend(Server->ClientSocket,Client->Connection,Packet);
    }
    UInt32 Capacity=Header->Command==202 ? 7U+88U*Header->Count : Header->Signature.Length+5U;
    UInt8 *Translated=malloc(Capacity);
    if (!Translated) FatalError("Memory allocation failed!");
    UInt32 Length=Header->Command==202
        ? Ep42TranslateMobSpawn(Header,Header->Signature.Length,Translated,Capacity)
        : Ep42TranslateSkillToMob(Packet,Header->Signature.Length,Translated,Capacity);
    if (!Length) {
        // Used to disconnect the client silently. Log why the packet was refused and keep the connection.
        UInt32 SourceLength=Header->Signature.Length;
        LogMessageFormat(LOG_LEVEL_ERROR,"EP42 translation refused: command=%u length=%u count=%u remainder39=%u",
            (UInt32)Header->Command,SourceLength,(UInt32)Header->Count,SourceLength>=98U?(SourceLength-98U)%39U:0xffffffffU);
        free(Translated);
        return;
    }
    /* SocketSend copies into the connection queue. Keep the original broadcast
     * immutable even when EP35 and EP42 clients share the same world. */
    SocketSend(Server->ClientSocket,Client->Connection,Translated);
    free(Translated);
}
