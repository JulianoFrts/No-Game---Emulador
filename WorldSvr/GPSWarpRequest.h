#pragma once
#include "ClientProtocol.h"

/* Client 681 sender 0x1408ffd18: 42-byte C2S244, NPC61 at +10,
 * selected one-based warp point u16 at +17. The legacy +35 field is zero. */
static inline Bool GPSWarpRequestIndex(const C2S_DATA_WARP *Packet,Int32 *Index) {
    if (!Packet || !Index || Packet->Signature.Length!=42 || Packet->NpcID!=RUNTIME_NPC_ID_NAVIGATION)
        return false;
    UInt16 Point=0;memcpy(&Point,(const UInt8*)Packet+17,sizeof(Point));
    if (!Point) return false;
    *Index=Point;return true;
}

Void WarpFormatEp42Response(
    RTCharacterRef Character,
    RTWorldRef DestinationWorld,
    S2C_DATA_WARP* Response,
    Bool Success
);
