#include "Mob.h"

RTMobRef RTMobTableAppend(RTMobTableRef Table) {
    assert(Table->Count < RUNTIME_MEMORY_MAX_MOB_COUNT);
    if (Table->Count == Table->Capacity) {
        Int32 capacity = MIN(RUNTIME_MEMORY_MAX_MOB_COUNT, MAX(8, Table->Capacity * 2));
        RTMobRef mobs = realloc(Table->Mobs, sizeof(*mobs) * capacity);
        if (!mobs) FatalError("Mob table allocation failed");
        Table->Mobs = mobs;
        Table->Capacity = capacity;
    }
    RTMobRef mob = &Table->Mobs[Table->Count++];
    memset(mob, 0, sizeof(*mob));
    return mob;
}

Void RTMobTableCopy(RTMobTableRef Destination, RTMobTableRef Source) {
    if (Destination == Source) return;
    RTMobRef mobs = NULL;
    if (Source->Count) {
        mobs = malloc(sizeof(*mobs) * Source->Count);
        if (!mobs) FatalError("Mob table allocation failed");
        memcpy(mobs, Source->Mobs, sizeof(*mobs) * Source->Count);
    }
    free(Destination->Mobs);
    Destination->Mobs = mobs;
    Destination->Count = Source->Count;
    Destination->Capacity = Source->Count;
}

Void RTMobTableDestroy(RTMobTableRef Table) {
    free(Table->Mobs);
    memset(Table, 0, sizeof(*Table));
}
