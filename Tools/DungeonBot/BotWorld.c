#include "BotWorld.h"
#include "BotAuth.h"
#include "WorldSvr/ClientProtocol.h"
#include <stdlib.h>
#include <string.h>

#define BOT_WORLD_ATTACK_RANGE 1
#define BOT_WORLD_FAR_ATTACK_RANGE 2
#define BOT_WORLD_PATH_LIMIT 2048

Void BotWorldReset(BotWorld* World, Int32 MapID, Int32 X, Int32 Y) {
    memset(World, 0, sizeof(*World));
    World->MapID = MapID;
    World->X = X;
    World->Y = Y;
}

BotMob* BotWorldFindMob(BotWorld* World, UInt32 Serial) {
    for (Int32 Index = 0; Index < World->MobCount; Index++) {
        if (World->Mobs[Index].Serial == Serial) return &World->Mobs[Index];
    }
    return NULL;
}

static BotMob* BotWorldUpsertMob(BotWorld* World, UInt32 Serial) {
    BotMob* Mob = BotWorldFindMob(World, Serial);
    if (Mob) return Mob;
    for (Int32 Index = 0; Index < World->MobCount; Index++) {
        if (!World->Mobs[Index].Alive) {
            memset(&World->Mobs[Index], 0, sizeof(BotMob));
            World->Mobs[Index].Serial = Serial;
            return &World->Mobs[Index];
        }
    }
    if (World->MobCount >= BOT_WORLD_MAX_MOBS) return NULL;
    Mob = &World->Mobs[World->MobCount++];
    memset(Mob, 0, sizeof(*Mob));
    Mob->Serial = Serial;
    return Mob;
}

static Void BotWorldRemoveItem(BotWorld* World, UInt32 Serial) {
    for (Int32 Index = 0; Index < World->ItemCount; Index++) {
        if (World->Items[Index].Serial != Serial) continue;
        World->Items[Index] = World->Items[--World->ItemCount];
        return;
    }
}

Void BotWorldApplyPacket(BotWorld* World, const UInt8* Packet, Int32 Length) {
    if (Length < 6) return;
    UInt16 Command = BotPacketCommand(Packet);

    if (Command == S2C_MOBS_SPAWN && Length >= (Int32)sizeof(S2C_DATA_MOBS_SPAWN)) {
        const S2C_DATA_MOBS_SPAWN* Spawn = (const S2C_DATA_MOBS_SPAWN*)Packet;
        Int32 Count = Spawn->Count;
        if ((Int32)(sizeof(*Spawn) + Count * sizeof(S2C_DATA_MOBS_SPAWN_INDEX)) > Length) return;
        for (Int32 Index = 0; Index < Count; Index++) {
            const S2C_DATA_MOBS_SPAWN_INDEX* Data = &Spawn->Data[Index];
            BotMob* Mob = BotWorldUpsertMob(World, Data->Entity.Serial);
            if (!Mob) return;
            Mob->EntityIndex = Data->Entity.EntityIndex;
            Mob->Species = Data->MobSpeciesID;
            Mob->X = Data->PositionEnd.X;
            Mob->Y = Data->PositionEnd.Y;
            Mob->HP = (Int64)Data->CurrentHP;
            Mob->Alive = true;
        }
    } else if (Command == S2C_MOBS_DESPAWN && Length >= (Int32)sizeof(S2C_DATA_MOBS_DESPAWN)) {
        BotMob* Mob = BotWorldFindMob(World, ((const S2C_DATA_MOBS_DESPAWN*)Packet)->Entity.Serial);
        if (Mob) Mob->Alive = false;
        /* A death can lift a mission_immune (gate guarded by this mob): retry every ignored target. */
        for (Int32 Index = 0; Mob && Index < World->MobCount; Index++) {
            if (!World->Mobs[Index].Ignored) continue;
            World->Mobs[Index].Ignored = false;
            World->Mobs[Index].Attacks = 0;
            World->Mobs[Index].Refused = 0;
        }
    } else if ((Command == S2C_MOB_MOVEMENT_BEGIN || Command == S2C_MOB_CHASE_BEGIN) &&
               Length >= (Int32)sizeof(S2C_DATA_MOB_MOVEMENT_BEGIN)) {
        const S2C_DATA_MOB_MOVEMENT_BEGIN* Move = (const S2C_DATA_MOB_MOVEMENT_BEGIN*)Packet;
        BotMob* Mob = BotWorldFindMob(World, Move->Entity.Serial);
        if (Mob) {
            Mob->X = Move->PositionEnd.X;
            Mob->Y = Move->PositionEnd.Y;
            Mob->Attacks = 0;
            Mob->Refused = 0;
            Mob->Ignored = false;
        }
    } else if ((Command == S2C_MOB_MOVEMENT_END || Command == S2C_MOB_CHASE_END) &&
               Length >= (Int32)sizeof(S2C_DATA_MOB_MOVEMENT_END)) {
        const S2C_DATA_MOB_MOVEMENT_END* Move = (const S2C_DATA_MOB_MOVEMENT_END*)Packet;
        BotMob* Mob = BotWorldFindMob(World, Move->Entity.Serial);
        if (Mob) {
            Mob->X = Move->Position.X;
            Mob->Y = Move->Position.Y;
            Mob->Attacks = 0;
            Mob->Refused = 0;
            Mob->Ignored = false;
        }
    } else if (Command == S2C_NFY_SPAWN_ITEM && Length >= (Int32)sizeof(S2C_DATA_NFY_SPAWN_ITEM)) {
        const S2C_DATA_NFY_SPAWN_ITEM* Spawn = (const S2C_DATA_NFY_SPAWN_ITEM*)Packet;
        Int32 Count = Spawn->Count;
        if ((Int32)(sizeof(*Spawn) + Count * sizeof(S2C_DATA_NFY_SPAWN_ITEM_INDEX)) > Length) return;
        for (Int32 Index = 0; Index < Count && World->ItemCount < BOT_WORLD_MAX_ITEMS; Index++) {
            const S2C_DATA_NFY_SPAWN_ITEM_INDEX* Data = &Spawn->Data[Index];
            BotWorldRemoveItem(World, Data->Entity.Serial);
            World->Items[World->ItemCount++] = (BotItem){
                .Serial = Data->Entity.Serial, .UniqueKey = Data->UniqueKey, .ItemID = Data->ItemID,
                .X = Data->X, .Y = Data->Y };
        }
    } else if (Command == S2C_ITEM_DESPAWN && Length >= (Int32)sizeof(S2C_DATA_ITEM_DESPAWN)) {
        BotWorldRemoveItem(World, ((const S2C_DATA_ITEM_DESPAWN*)Packet)->Entity.Serial);
    }
}

#define BOT_WORLD_MARKER_SPECIES 646

Int32 BotWorldAliveMobCount(const BotWorld* World) {
    Int32 Count = 0;
    for (Int32 Index = 0; Index < World->MobCount; Index++) {
        const BotMob* Mob = &World->Mobs[Index];
        if (Mob->Alive && !Mob->Ignored && Mob->Species != BOT_WORLD_MARKER_SPECIES) Count++;
    }
    return Count;
}

Bool BotWorldNoteAttack(BotMob* Mob) {
    if (Mob->Ignored) return true;
    Mob->Attacks++;
    Mob->Ignored = Mob->Attacks >= BOT_WORLD_MAX_ATTACKS_PER_MOB;
    return Mob->Ignored;
}

Bool BotWorldNoteAttackResult(BotMob* Mob, Bool Refused) {
    Mob->Refused = Refused ? Mob->Refused + 1 : 0;
    if (Mob->Refused >= BOT_WORLD_MAX_REFUSED_ATTACKS) Mob->Ignored = true;
    return Mob->Ignored;
}

BotMob* BotWorldNearestAliveMob(BotWorld* World, const BotGrid* Grid) {
    static BotPoint Path[BOT_WORLD_PATH_LIMIT];
    Bool Tried[BOT_WORLD_MAX_MOBS] = { 0 };
    for (;;) {
        BotMob* Best = NULL;
        Int32 BestDistance = INT32_MAX, BestIndex = -1;
        for (Int32 Index = 0; Index < World->MobCount; Index++) {
            BotMob* Mob = &World->Mobs[Index];
            if (!Mob->Alive || Mob->Ignored || Mob->Species == BOT_WORLD_MARKER_SPECIES || Tried[Index]) continue;
            Int32 Distance = abs(Mob->X - World->X) + abs(Mob->Y - World->Y);
            if (Distance < BestDistance) {
                Best = Mob;
                BestDistance = Distance;
                BestIndex = Index;
            }
        }
        if (!Best) return NULL;
        Tried[BestIndex] = true;
        if (BotPathWithinRange(World->X, World->Y, Best->X, Best->Y, BOT_WORLD_ATTACK_RANGE) ||
            BotPathFind(Grid, World->X, World->Y, Best->X, Best->Y, BOT_WORLD_ATTACK_RANGE, Path, BOT_WORLD_PATH_LIMIT) > 0) {
            Best->Reach = BOT_WORLD_ATTACK_RANGE;
            return Best;
        }
        /* Portao de missao fica atras das proprias celulas (4284: centro em y=217, celulas em y=218, chao so ate y=219): so
           da para chegar a 2 tiles. Tenta atacar de ate 2 (o servidor aceita a 2 e recusa a 3, testado 21/11); se recusar, vira ignorado pelas 30 tentativas. */
        if (BotPathWithinRange(World->X, World->Y, Best->X, Best->Y, BOT_WORLD_FAR_ATTACK_RANGE) ||
            BotPathFind(Grid, World->X, World->Y, Best->X, Best->Y, BOT_WORLD_FAR_ATTACK_RANGE, Path, BOT_WORLD_PATH_LIMIT) > 0) {
            Best->Reach = BOT_WORLD_FAR_ATTACK_RANGE;
            return Best;
        }
    }
}
