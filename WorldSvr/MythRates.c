#include "MythRates.h"
#include <openssl/rand.h>

Bool RTRuntimeDataContextLoadArchive(RTRuntimeDataContextRef Context, Archive* Archive);

static Bool MythSecureDraw(Void* Context, UInt32 Bound, UInt32* Ticket) {
    (void)Context;
    if (!Bound) return false;
    /* Rejection sampling: sem vies quando a soma dos pesos nao divide 2^32 */
    UInt32 Word, Threshold = (UInt32)(0u - Bound) % Bound;
    do {
        if (RAND_bytes((unsigned char*)&Word, sizeof(Word)) != 1) return false;
    } while (Word < Threshold);
    *Ticket = Word % Bound;
    return true;
}

Bool MythLoadRollPool(RTRuntimeRef Runtime, CString ServerDataPath) {
    if (!Runtime || !Runtime->Context || !ServerDataPath) return false;
    RTCharacterMythSetDraw(MythSecureDraw, NULL);

    Archive Archive = { 0 };
    RTRuntimeDataContextRef Rates = RTRuntimeDataContextCreate();
    Bool Loaded = ArchiveLoadFromFile(&Archive, PathCombineNoAlloc(ServerDataPath, "myth_option_pool.xml"), false);
    Bool Valid = Loaded && RTRuntimeDataContextLoadArchive(Rates, &Archive) &&
        RTCharacterMythValidateRollPool(Runtime->Context, Rates);
    if (Valid) {
        Runtime->Context->MythRollSlotCount = Rates->MythRollSlotCount;
        memcpy(Runtime->Context->MythRollSlotList, Rates->MythRollSlotList, sizeof(Rates->MythRollSlotList));
        Runtime->Context->MythRollPoolCount = Rates->MythRollPoolCount;
        memcpy(Runtime->Context->MythRollPoolList, Rates->MythRollPoolList, sizeof(Rates->MythRollPoolList));
        LogMessageFormat(LOG_LEVEL_INFO, "Myth option pool ready: slots=%d pools=%d (CabalOVA EP36 official rates)",
            Rates->MythRollSlotCount, Rates->MythRollPoolCount);
    } else {
        LogMessage(LOG_LEVEL_ERROR, "Myth option pool unavailable or incompatible with Myth.enc; slot learning will be refused");
    }
    if (Loaded) ArchiveUnload(&Archive);
    RTRuntimeDataContextDestroy(Rates);
    return Valid;
}

Bool MythLoadMxpDungeons(RTRuntimeRef Runtime, CString ServerDataPath) {
    if (!Runtime || !Runtime->Context || !ServerDataPath) return false;
    Archive Archive = { 0 };
    RTRuntimeDataContextRef Rates = RTRuntimeDataContextCreate();
    Bool Loaded = ArchiveLoadFromFile(&Archive, PathCombineNoAlloc(ServerDataPath, "myth_mxp_dungeons.xml"), false);
    Bool Valid = Loaded && RTRuntimeDataContextLoadArchive(Rates, &Archive) &&
        RTCharacterMythValidateMxpDungeons(Runtime->Context, Rates);
    if (Valid) {
        Runtime->Context->MythMxpDungeonCount = Rates->MythMxpDungeonCount;
        memcpy(Runtime->Context->MythMxpDungeonList, Rates->MythMxpDungeonList, sizeof(Rates->MythMxpDungeonList));
        LogMessageFormat(LOG_LEVEL_INFO, "Myth MXP dungeons ready: dungeons=%d (MXP = EXP x W_EXP / 100)", Rates->MythMxpDungeonCount);
    } else {
        Runtime->Context->MythMxpDungeonCount = 0;
        LogMessage(LOG_LEVEL_ERROR, "Myth MXP dungeons unavailable or incompatible with Myth.enc; monster kills will not grant MXP");
    }
    if (Loaded) ArchiveUnload(&Archive);
    RTRuntimeDataContextDestroy(Rates);
    return Valid;
}
