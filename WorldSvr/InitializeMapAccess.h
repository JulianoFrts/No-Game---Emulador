#pragma once
#include "ClientProtocol.h"

static inline Bool InitializeCharacterMapAccess(S2C_DATA_INITIALIZE *Response,
    const struct _RTDataMapCode *Maps,Int32 Count,Int32 Level) {
    Response->WarpMask=0;Response->MapsMask=0;
    if (!Maps || Count<0 || Count>16 || Level<0) return false;
    for (Int32 Index=0;Index<Count;Index++) {
        if (Maps[Index].EntryLevel>=0 && Maps[Index].EntryLevel<=Level) {
            Response->MapsMask|=UINT32_C(1)<<Index;
            Int32 WorldID=Maps[Index].WorldID;
            if (WorldID>0 && WorldID<=32) Response->MapsMask|=UINT32_C(1)<<(WorldID-1);
            /* 681 renderer 0x1407113ac tests character+0xaa60 by WorldID.
             * INITIALIZE +0x22c supplies that field. Entitlement is checked
             * independently by the client and the server's GPS warp path. */
            if (WorldID>0 && WorldID<=31 && Maps[Index].WarpIndex>0)
                Response->WarpMask|=UINT32_C(1)<<(WorldID-1);
        }
    }
    return true;
}
