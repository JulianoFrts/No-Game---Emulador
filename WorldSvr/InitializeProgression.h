#pragma once
#include "ClientProtocol.h"

/* Runtime CharacterInfo has a level/EXP pair for ForceWing, but no grade or
 * training storage. A positive legacy level represents the initial grade.
 * Do not infer completed higher grades, mastery points or training records. */
static inline Bool InitializeCharacterProgression(S2C_DATA_INITIALIZE *Response,
                                                  const struct _RTCharacterInfo *Info) {
    const struct _RTCharacterLevel *Overlord=&Info->Level[RUNTIME_CHARACTER_LEVEL_OVERLORD];
    const struct _RTCharacterLevel *Wing=&Info->Level[RUNTIME_CHARACTER_LEVEL_FORCEWING];
    Bool Valid=Overlord->Level<=100 && Wing->Level<=100;
    Response->OverlordLevel=0;Response->OverlordExp=0;Response->OverlordPoint=0;
    memset(&Response->ForceWingInfo, 0, sizeof(Response->ForceWingInfo));
    if (Overlord->Level<=100) {
        Response->OverlordLevel=Overlord->Level;
        Response->OverlordExp=Overlord->Exp;
    }
    if (Wing->Level>0 && Wing->Level<=100) {
        Response->ForceWingInfo.Grade=1;
        Response->ForceWingInfo.Level=Wing->Level;
        Response->ForceWingInfo.Exp=Wing->Exp;
    }
    return Valid;
}
