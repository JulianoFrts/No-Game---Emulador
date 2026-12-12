#include "Tools/DungeonBot/BotWorld.h"
#include "WorldSvr/ClientProtocol.h"
#include <assert.h>
#include <string.h>

static Int32 BuildMobSpawn(UInt8* Buffer, Int32 Count, const UInt16* Indices, const UInt16* X, const UInt16* Y) {
    memset(Buffer, 0, 4096);
    S2C_DATA_MOBS_SPAWN* Packet = (S2C_DATA_MOBS_SPAWN*)Buffer;
    Packet->Signature.Magic = 0xB7E2;
    Packet->Command = S2C_MOBS_SPAWN;
    Packet->Count = (UInt8)Count;
    for (Int32 Index = 0; Index < Count; Index++) {
        Packet->Data[Index].Entity.EntityIndex = Indices[Index];
        Packet->Data[Index].Entity.WorldIndex = 43;
        Packet->Data[Index].Entity.EntityType = 2;
        Packet->Data[Index].PositionEnd.X = X[Index];
        Packet->Data[Index].PositionEnd.Y = Y[Index];
        Packet->Data[Index].MobSpeciesID = (UInt16)(1360 + Index);
        Packet->Data[Index].CurrentHP = 100;
    }
    Int32 Length = (Int32)(sizeof(S2C_DATA_MOBS_SPAWN) + Count * sizeof(S2C_DATA_MOBS_SPAWN_INDEX));
    Packet->Signature.Length = (UInt16)Length;
    return Length;
}

static void TestSpawnDespawnAndNearest(void) {
    static BotWorld World;
    BotWorldReset(&World, 43, 40, 60);
    BotGrid Grid;
    assert(BotGridInit(&Grid, 256, 256));

    UInt8 Buffer[4096];
    UInt16 Indices[2] = { 21, 22 }, X[2] = { 42, 44 }, Y[2] = { 62, 90 };
    Int32 Length = BuildMobSpawn(Buffer, 2, Indices, X, Y);
    BotWorldApplyPacket(&World, Buffer, Length);
    assert(BotWorldAliveMobCount(&World) == 2);

    BotMob* Nearest = BotWorldNearestAliveMob(&World, &Grid);
    assert(Nearest && Nearest->EntityIndex == 21 && Nearest->Species == 1360);

    S2C_DATA_MOBS_DESPAWN Despawn = { 0 };
    Despawn.Signature.Magic = 0xB7E2;
    Despawn.Signature.Length = sizeof(Despawn);
    Despawn.Command = S2C_MOBS_DESPAWN;
    Despawn.Entity = ((S2C_DATA_MOBS_SPAWN*)Buffer)->Data[0].Entity;
    BotWorldApplyPacket(&World, (UInt8*)&Despawn, sizeof(Despawn));
    assert(BotWorldAliveMobCount(&World) == 1);
    Nearest = BotWorldNearestAliveMob(&World, &Grid);
    assert(Nearest && Nearest->EntityIndex == 22);
    BotGridFree(&Grid);
}

/* An event object that never dies (species 646, boss:2) must not hold the bot forever. */
static void TestUnkillableTargetIsIgnoredAfterAttackLimit(void) {
    static BotWorld World;
    BotWorldReset(&World, 43, 40, 60);
    BotGrid Grid;
    assert(BotGridInit(&Grid, 256, 256));
    UInt8 Buffer[4096];
    UInt16 Indices[2] = { 13, 14 }, X[2] = { 41, 50 }, Y[2] = { 60, 60 };
    BotWorldApplyPacket(&World, Buffer, BuildMobSpawn(Buffer, 2, Indices, X, Y));

    BotMob* Object = BotWorldNearestAliveMob(&World, &Grid);
    assert(Object && Object->EntityIndex == 13);
    for (Int32 Hit = 1; Hit < BOT_WORLD_MAX_ATTACKS_PER_MOB; Hit++) assert(!BotWorldNoteAttack(Object));
    assert(BotWorldNoteAttack(Object));
    assert(BotWorldNearestAliveMob(&World, &Grid)->EntityIndex == 14);
    assert(BotWorldAliveMobCount(&World) == 1);

    /* A gate immune while its guard lives: the guard's death gives the ignored target another chance. */
    S2C_DATA_MOBS_DESPAWN Despawn = { 0 };
    Despawn.Signature.Magic = 0xB7E2;
    Despawn.Signature.Length = sizeof(Despawn);
    Despawn.Command = S2C_MOBS_DESPAWN;
    Despawn.Entity = ((S2C_DATA_MOBS_SPAWN*)Buffer)->Data[1].Entity;
    BotWorldApplyPacket(&World, (UInt8*)&Despawn, sizeof(Despawn));
    BotMob* Retry = BotWorldNearestAliveMob(&World, &Grid);
    assert(Retry && Retry->EntityIndex == 13 && Retry->Attacks == 0);
    BotGridFree(&Grid);
}

/* Golpe recusado (MISS sem dano: portao imune enquanto o guarda vive) larga o alvo em 3, nao em 30; um golpe aceito zera. */
static void TestRefusedHitsDropTargetEarly(void) {
    BotMob Mob = { 0 };
    Mob.Alive = true;
    assert(!BotWorldNoteAttackResult(&Mob, true));
    assert(!BotWorldNoteAttackResult(&Mob, false) && Mob.Refused == 0);
    for (Int32 Hit = 1; Hit < BOT_WORLD_MAX_REFUSED_ATTACKS; Hit++) assert(!BotWorldNoteAttackResult(&Mob, true));
    assert(BotWorldNoteAttackResult(&Mob, true) && Mob.Ignored);
}

static void TestMovementUpdatesPositionAndUnreachableIsSkipped(void) {
    static BotWorld World;
    BotWorldReset(&World, 43, 10, 10);
    BotGrid Grid;
    assert(BotGridInit(&Grid, 64, 64));
    for (Int32 Y = 0; Y < 64; Y++) BotGridSetBlocked(&Grid, 30, Y, true);

    UInt8 Buffer[4096];
    UInt16 Indices[2] = { 5, 6 }, X[2] = { 40, 20 }, Y[2] = { 10, 50 };
    Int32 Length = BuildMobSpawn(Buffer, 2, Indices, X, Y);
    BotWorldApplyPacket(&World, Buffer, Length);

    BotMob* Nearest = BotWorldNearestAliveMob(&World, &Grid);
    assert(Nearest && Nearest->EntityIndex == 6);

    S2C_DATA_MOB_MOVEMENT_END Moved = { 0 };
    Moved.Signature.Magic = 0xB7E2;
    Moved.Signature.Length = sizeof(Moved);
    Moved.Command = S2C_MOB_MOVEMENT_END;
    Moved.Entity = ((S2C_DATA_MOBS_SPAWN*)Buffer)->Data[1].Entity;
    Moved.Position.X = 12;
    Moved.Position.Y = 12;
    BotMob* Mob = BotWorldFindMob(&World, Moved.Entity.Serial);
    for (Int32 Hit = 0; Hit < 10; Hit++) BotWorldNoteAttack(Mob);
    BotWorldApplyPacket(&World, (UInt8*)&Moved, sizeof(Moved));
    assert(Mob && Mob->X == 12 && Mob->Y == 12);
    assert(Mob->Attacks == 0); /* a mob that moves is not an unkillable object: missed hits do not count */
    BotGridFree(&Grid);
}

static void TestItemSpawnAndDespawn(void) {
    static BotWorld World;
    BotWorldReset(&World, 43, 10, 10);
    UInt8 Buffer[512] = { 0 };
    S2C_DATA_NFY_SPAWN_ITEM* Packet = (S2C_DATA_NFY_SPAWN_ITEM*)Buffer;
    Packet->Signature.Magic = 0xB7E2;
    Packet->Command = S2C_NFY_SPAWN_ITEM;
    Packet->Count = 1;
    Packet->Data[0].Entity.Serial = 0x03000099;
    Packet->Data[0].ItemID = 3150;
    Packet->Data[0].UniqueKey = 77;
    Packet->Data[0].X = 11;
    Packet->Data[0].Y = 13;
    Packet->Signature.Length = (UInt16)(sizeof(*Packet) + sizeof(Packet->Data[0]));
    BotWorldApplyPacket(&World, Buffer, Packet->Signature.Length);
    assert(World.ItemCount == 1 && World.Items[0].UniqueKey == 77 && World.Items[0].ItemID == 3150);

    S2C_DATA_ITEM_DESPAWN Gone = { 0 };
    Gone.Signature.Magic = 0xB7E2;
    Gone.Signature.Length = sizeof(Gone);
    Gone.Command = S2C_ITEM_DESPAWN;
    Gone.Entity.Serial = 0x03000099;
    BotWorldApplyPacket(&World, (UInt8*)&Gone, sizeof(Gone));
    assert(World.ItemCount == 0);
}

static void TestMarkerSpecies646AndChaseMovementReset(void) {
    static BotWorld World;
    BotWorldReset(&World, 43, 10, 10);
    BotGrid Grid;
    assert(BotGridInit(&Grid, 64, 64));

    UInt8 Buffer[4096];
    UInt16 Indices[2] = { 5, 6 }, X[2] = { 11, 20 }, Y[2] = { 10, 20 };
    Int32 Length = BuildMobSpawn(Buffer, 2, Indices, X, Y);
    S2C_DATA_MOBS_SPAWN* Spawn = (S2C_DATA_MOBS_SPAWN*)Buffer;
    Spawn->Data[0].MobSpeciesID = 646;
    BotWorldApplyPacket(&World, Buffer, Length);

    assert(BotWorldAliveMobCount(&World) == 1);
    BotMob* Nearest = BotWorldNearestAliveMob(&World, &Grid);
    assert(Nearest && Nearest->EntityIndex == 6);

    for (Int32 Hit = 0; Hit < 3; Hit++) BotWorldNoteAttackResult(Nearest, true);
    assert(Nearest->Ignored && Nearest->Refused == 3);

    S2C_DATA_MOB_MOVEMENT_END ChaseEnd = { 0 };
    ChaseEnd.Signature.Magic = 0xB7E2;
    ChaseEnd.Signature.Length = sizeof(ChaseEnd);
    ChaseEnd.Command = S2C_MOB_CHASE_END;
    ChaseEnd.Entity = Spawn->Data[1].Entity;
    ChaseEnd.Position.X = 14;
    ChaseEnd.Position.Y = 16;
    BotWorldApplyPacket(&World, (UInt8*)&ChaseEnd, sizeof(ChaseEnd));
    assert(Nearest->X == 14 && Nearest->Y == 16);
    assert(!Nearest->Ignored && Nearest->Refused == 0 && Nearest->Attacks == 0);

    for (Int32 Hit = 0; Hit < 3; Hit++) BotWorldNoteAttackResult(Nearest, true);
    assert(Nearest->Ignored && Nearest->Refused == 3);
    S2C_DATA_MOB_MOVEMENT_BEGIN ChaseBegin = { 0 };
    ChaseBegin.Signature.Magic = 0xB7E2;
    ChaseBegin.Signature.Length = sizeof(ChaseBegin);
    ChaseBegin.Command = S2C_MOB_CHASE_BEGIN;
    ChaseBegin.Entity = Spawn->Data[1].Entity;
    ChaseBegin.PositionEnd.X = 18;
    ChaseBegin.PositionEnd.Y = 19;
    BotWorldApplyPacket(&World, (UInt8*)&ChaseBegin, sizeof(ChaseBegin));
    assert(Nearest->X == 18 && Nearest->Y == 19);
    assert(!Nearest->Ignored && Nearest->Refused == 0 && Nearest->Attacks == 0);

    BotGridFree(&Grid);
}

int main(void) {
    TestUnkillableTargetIsIgnoredAfterAttackLimit();
    TestRefusedHitsDropTargetEarly();
    TestSpawnDespawnAndNearest();
    TestMovementUpdatesPositionAndUnreachableIsSkipped();
    TestItemSpawnAndDespawn();
    TestMarkerSpecies646AndChaseMovementReset();
    return 0;
}
