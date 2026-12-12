#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

/* Mobs "teleportando" (07/11): o servidor sorteava o destino em toda a area de spawn e mandava so inicio e fim de um caminho
 * com curvas; o cliente anda em linha reta e saltava para a posicao do servidor no fim. Oficial (captura 20261107-103531,
 * S2C 213/214): passeios curtos (3 a 5 quadrados) em linha reta, cada um comecando onde o anterior terminou. */
int main(void) {
    /* 1. Destino do passeio: ate 5 quadrados da posicao atual, dentro da area de spawn */
    struct _RTMob mob = { 0 };
    mob.Spawn.AreaX = 40; mob.Spawn.AreaY = 40; mob.Spawn.AreaWidth = 60; mob.Spawn.AreaHeight = 60;
    mob.Movement.PositionCurrent.X = 42; mob.Movement.PositionCurrent.Y = 98;
    Int32 seed = 1234;
    for (Int32 i = 0; i < 500; i++) {
        Int32 x = 0, y = 0;
        RTMobWanderTarget(&mob, &seed, &x, &y);
        assert(abs(x - 42) <= RUNTIME_MOB_WANDER_RADIUS && abs(y - 98) <= RUNTIME_MOB_WANDER_RADIUS);
        assert(x >= 40 && x <= 100 && y >= 40 && y <= 100);
    }

    /* 1b. Spawn pontual (Width=Height=1, 41 mil mobs de dungeon): passeia ate 5 quadrados em volta do home, nao so 1 tile */
    struct _RTMob point = { 0 };
    point.Spawn.AreaX = 30; point.Spawn.AreaY = 30; point.Spawn.AreaWidth = 1; point.Spawn.AreaHeight = 1;
    point.Home.X = 30; point.Home.Y = 30;
    point.Movement.PositionCurrent.X = 30; point.Movement.PositionCurrent.Y = 30;
    Bool Far = false;
    for (Int32 i = 0; i < 500; i++) {
        Int32 x = 0, y = 0;
        RTMobWanderTarget(&point, &seed, &x, &y);
        assert(abs(x - 30) <= RUNTIME_MOB_WANDER_RADIUS && abs(y - 30) <= RUNTIME_MOB_WANDER_RADIUS);
        Far |= abs(x - 30) >= 3 || abs(y - 30) >= 3;
    }
    assert(Far);

    /* 2. So o primeiro trecho reto vai para o cliente; o resto do caminho fica para o proximo ciclo */
    struct _RTMovement m = { 0 };
    m.Waypoints[0].X = 10; m.Waypoints[0].Y = 10; m.Waypoints[1].X = 14; m.Waypoints[1].Y = 10;
    m.Waypoints[2].X = 14; m.Waypoints[2].Y = 16; m.WaypointCount = 3; m.PositionEnd.X = 14; m.PositionEnd.Y = 16;
    RTMovementKeepFirstSegment(&m);
    assert(m.WaypointCount == 2 && m.PositionEnd.X == 14 && m.PositionEnd.Y == 10);
    struct _RTMovement straight = { 0 };
    straight.Waypoints[1].X = 3; straight.WaypointCount = 2; straight.PositionEnd.X = 3;
    RTMovementKeepFirstSegment(&straight);
    assert(straight.WaypointCount == 2 && straight.PositionEnd.X == 3);

    static struct _RTRuntime runtime;
    static struct _RTWorld world;
    static UInt32 tiles[RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE];
    static struct _RTMobData data;
    world.Tiles = (void*)tiles;
    data.CanMove = true;
    data.HP = 100;
    data.MoveSpeed = 2.5f;
    data.MoveInterval = 100;
    mob.Data = &data;
    mob.Spawn.AreaX = mob.Spawn.AreaY = 40;
    mob.Spawn.AreaWidth = mob.Spawn.AreaHeight = 0;
    tiles[40 + 40 * RUNTIME_WORLD_SIZE] = RUNTIME_WORLD_TILE_WALL;
    RTWorldSpawnMob(&runtime, &world, &mob);
    assert(!RTWorldIsTileColliding(&runtime, &world, mob.Movement.PositionCurrent.X,
        mob.Movement.PositionCurrent.Y, RUNTIME_WORLD_TILE_WALL));

    tiles[40 + 40 * RUNTIME_WORLD_SIZE] = 0;
    RTWorldSpawnMob(&runtime, &world, &mob);
    assert(mob.Movement.Speed == 2.5f);
    mob.Movement.PositionCurrent.X = 53;
    mob.IsChasing = true;
    mob.RemainingFindCount = 4;
    runtime.MovementDistanceCache[5] = 5;
    Timestamp wander_before = GetMonotonicMilliseconds();
    RTMobUpdate(&runtime, &world, &mob);
    assert(mob.Movement.IsMoving && !mob.IsChasing);
    assert(mob.Movement.PositionCurrent.X == 53);
    assert(mob.Movement.PositionEnd.X < 53 && mob.Movement.PositionEnd.X >= 48);
    assert(mob.Movement.Speed == 2.5f);
    assert(mob.NextTimestamp >= wander_before + data.MoveInterval);
    for (Int32 y = 0; y < RUNTIME_WORLD_SIZE; y++) tiles[50 + y * RUNTIME_WORLD_SIZE] = RUNTIME_WORLD_TILE_WALL;
    mob.Movement.IsMoving = mob.Movement.IsDeadReckoning = false;
    assert(mob.Movement.Speed == 2.5f);
    mob.Movement.PositionCurrent.X = 53;
    mob.IsReturning = true;
    mob.NextTimestamp = 0;
    runtime.MovementDistanceCache[2] = 2;
    RTMobUpdate(&runtime, &world, &mob);
    assert(mob.Movement.IsMoving && mob.Movement.PositionEnd.X == 51);
    assert(mob.Movement.PositionCurrent.X == 53);

    /* Idle wander (not chasing, not returning) pauses >= 2500ms instead of looping every MoveInterval. */
    memset(tiles, 0, sizeof(tiles));
    mob.Movement.IsMoving = mob.Movement.IsDeadReckoning = false;
    mob.Movement.PositionCurrent.X = mob.Movement.PositionBegin.X = mob.Movement.PositionEnd.X = 40;
    mob.Movement.PositionCurrent.Y = mob.Movement.PositionBegin.Y = mob.Movement.PositionEnd.Y = 40;
    mob.Home.X = 40; mob.Home.Y = 40;
    mob.IsReturning = false;
    mob.IsChasing = false;
    mob.RemainingFindCount = 0;
    mob.NextTimestamp = 0;
    Timestamp idle_before = GetMonotonicMilliseconds();
    RTMobUpdate(&runtime, &world, &mob);
    assert(mob.NextTimestamp >= idle_before + 2500);
    printf("PASS mob wander\n");
    return 0;
}
