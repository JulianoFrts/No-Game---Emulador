#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdlib.h>

static Void event(RTRuntimeRef r,RTEventRef e,Void *u){(void)r;(void)e;(void)u;}
static Void walk(RTRuntimeRef r,RTCharacterRef c) {
    RTMovementInitialize(r,&c->Movement,100,100,RUNTIME_MOVEMENT_SPEED_BASE,RUNTIME_WORLD_TILE_WALL);
    c->Movement.IsMoving=true;c->Movement.PositionEnd.X=120;
    c->Movement.Waypoints[0].X=100;c->Movement.Waypoints[0].Y=100;
    c->Movement.Waypoints[1].X=120;c->Movement.Waypoints[1].Y=100;c->Movement.WaypointCount=2;
}

static void TestDungeonGateMovement(RTRuntimeRef Runtime, RTWorldRef World, RTCharacterRef Character) {
    World->DungeonID = 4365;
    World->Type = RUNTIME_WORLD_TYPE_DUNGEON;
    World->Active = true;
    World->Tiles[104 + 100 * RUNTIME_WORLD_SIZE] = RUNTIME_WORLD_TILE_WALL;
    RTMovementInitialize(Runtime, &Character->Movement, 100, 100, RUNTIME_MOVEMENT_SPEED_BASE, RUNTIME_WORLD_TILE_WALL);
    assert(!RTCharacterMovementBegin(Runtime, Character, 2, 100, 100, 106, 100, 106, 100));
    assert(RTCharacterMovementBegin(Runtime, Character, 2, 100, 100, 103, 100, 106, 100));
    assert(!RTCharacterMovementChangeWaypoints(Runtime, Character, 103, 100, 106, 100));
    assert(!RTCharacterMovementEnd(Runtime, Character, 106, 100));
    World->Tiles[104 + 100 * RUNTIME_WORLD_SIZE] = 0;
    assert(RTCharacterMovementChangeWaypoints(Runtime, Character, 103, 100, 106, 100));
    assert(RTCharacterMovementEnd(Runtime, Character, 106, 100));
    World->Active = false;
    World->Type = RUNTIME_WORLD_TYPE_GLOBAL;
    World->DungeonID = 0;
}

int main(void) {
    RTRuntimeRef runtime=RTRuntimeCreate(event,NULL);
    RTWorldIndex index=RTRuntimeCreateWorld(runtime);RTWorldRef world=&runtime->Worlds[index];world->WorldIndex=2;
    world->Tiles=calloc(RUNTIME_WORLD_SIZE*RUNTIME_WORLD_SIZE,sizeof(UInt32));assert(world->Tiles);
    RTCharacterRef c=RTRuntimeCreateCharacter(runtime);c->Info.Position.WorldID=2;
    c->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=100;
    RTWorldSpawnCharacter(runtime, world, c->ID);
    TestDungeonGateMovement(runtime, world, c);
    RTMovementInitialize(runtime,&c->Movement,100,100,RUNTIME_MOVEMENT_SPEED_BASE,RUNTIME_WORLD_TILE_WALL);
    /* A stop arriving after combat already ended movement is an idempotent ACK. */
    assert(RTCharacterMovementEnd(runtime,c,100,100));
    assert(!RTCharacterMovementEnd(runtime,c,107,100));
    walk(runtime,c);assert(RTCharacterPrepareCombatPosition(runtime,c,106,100));
    assert(!c->Movement.IsMoving&&!c->Movement.IsDeadReckoning);
    assert(c->Movement.PositionBegin.X==106&&c->Movement.PositionCurrent.X==106&&c->Movement.PositionEnd.X==106);
    assert(RTCharacterMovementEnd(runtime,c,106,100));
    /* Repeated attacks cannot use the moving tolerance while stationary. */
    assert(!RTCharacterPrepareCombatPosition(runtime,c,112,100));assert(c->Movement.PositionCurrent.X==106);
    /* Stationary: one tile in any direction, diagonal included (log 07/11, Tecnica Combo: client (110,129), server
     * (111,130) refused every hit and the combo was cancelled). Two tiles stay refused. */
    assert(RTCharacterPrepareCombatPosition(runtime,c,107,101));assert(c->Movement.PositionCurrent.X==107&&c->Movement.PositionCurrent.Y==101);
    assert(!RTCharacterPrepareCombatPosition(runtime,c,109,102));
    assert(RTCharacterPrepareCombatPosition(runtime,c,106,100));
    /* Skill de investida (Carga, movemethod 3, alcance 4; log 07/11: cliente (38,120), servidor (36,119) e todos os golpes
     * seguintes recusados ate o Combo cair): o servidor leva o personagem ao alvo e aceita uma vez o pouso do cliente. */
    assert(RTCharacterApplyCombatDash(runtime,c,110,100,109,100,4));
    assert(c->Movement.PositionCurrent.X==109&&c->Movement.PositionCurrent.Y==100);
    assert(RTCharacterPrepareCombatPosition(runtime,c,108,102)); /* pouso do cliente um pouco antes do alvo */
    assert(!RTCharacterPrepareCombatPosition(runtime,c,111,105)); /* tolerancia usada so uma vez */
    assert(!RTCharacterApplyCombatDash(runtime,c,120,100,112,102,4));
    assert(c->Movement.PositionCurrent.X==108&&c->Movement.PositionCurrent.Y==102);
    assert(!RTCharacterPrepareCombatPosition(runtime,c,111,102));

    /* The first Troop boss died on a diagonal charge. A tile past the landing
       point must not keep the caster at (209,55) and reject the chest attack. */
    RTMovementInitialize(runtime,&c->Movement,209,55,RUNTIME_MOVEMENT_SPEED_BASE,RUNTIME_WORLD_TILE_WALL);
    world->Tiles[222+57*RUNTIME_WORLD_SIZE]=RUNTIME_WORLD_TILE_WALL;
    assert(RTCharacterApplyCombatDash(runtime,c,222,57,220,57,12));
    assert(RTCharacterPrepareCombatPosition(runtime,c,220,57));
    world->Tiles[222+57*RUNTIME_WORLD_SIZE]=0;

    world->Tiles[215+56*RUNTIME_WORLD_SIZE]=RUNTIME_WORLD_TILE_WALL;
    assert(!RTWorldTraceMovement(runtime,world,209,55,220,57,NULL,NULL,RUNTIME_WORLD_TILE_WALL,0));
    world->Tiles[215+56*RUNTIME_WORLD_SIZE]=0;
    RTMovementInitialize(runtime,&c->Movement,118,215,RUNTIME_MOVEMENT_SPEED_BASE,RUNTIME_WORLD_TILE_WALL);
    assert(RTCharacterApplyCombatDash(runtime,c,122,212,120,213,12));
    assert(c->Movement.PositionCurrent.X==120&&c->Movement.PositionCurrent.Y==213);
    c->CombatDashTolerance=0;
    RTMovementInitialize(runtime,&c->Movement,199,51,RUNTIME_MOVEMENT_SPEED_BASE,RUNTIME_WORLD_TILE_WALL);
    assert(!RTCharacterPrepareCombatPosition(runtime,c,212,58));
    assert(!RTCharacterMovementChange(runtime,c,3,212,58,220,57,220,57));
    world->Tiles[212+58*RUNTIME_WORLD_SIZE]=RUNTIME_WORLD_TILE_WALL;
    assert(!RTCharacterMovementChange(runtime,c,2,212,58,220,57,220,57));
    world->Tiles[212+58*RUNTIME_WORLD_SIZE]=0;
    assert(RTCharacterMovementChange(runtime,c,2,212,58,220,57,220,57));
    assert(RTCharacterMovementEnd(runtime,c,220,57));
    assert(RTCharacterPrepareCombatPosition(runtime,c,220,57));
    RTMovementInitialize(runtime,&c->Movement,106,100,RUNTIME_MOVEMENT_SPEED_BASE,RUNTIME_WORLD_TILE_WALL);
    struct _RTMobData TargetData = {0};
    struct _RTMob Target = {0};
    Target.Data = &TargetData;
    TargetData.Radius = 1.1f;
    Target.Movement.PositionCurrent.X = 110;
    Target.Movement.PositionCurrent.Y = 102;
    assert(RTIsMobWithinAttackReach(3,106,100,&Target));
    assert(!RTIsMobWithinAttackReach(2,106,100,&Target));
    assert(!RTIsMobWithinAttackReach(1,106,100,&Target));
    assert(RTIsMobWithinAttackReach(1,108,100,&Target));
    /* An attack that reports the authoritative current tile does not cross a
     * blocked tile and must not be rejected by the collision trace. */
    world->Tiles[106+100*RUNTIME_WORLD_SIZE]=RUNTIME_WORLD_TILE_WALL;
    assert(RTCharacterPrepareCombatPosition(runtime,c,106,100));
    world->Tiles[106+100*RUNTIME_WORLD_SIZE]=0;
    walk(runtime,c);assert(!RTCharacterPrepareCombatPosition(runtime,c,107,100));assert(c->Movement.IsMoving);
    walk(runtime,c);assert(!RTCharacterPrepareCombatPosition(runtime,c,106,101)); /* Euclidean bound */
    walk(runtime,c);world->Tiles[103+100*RUNTIME_WORLD_SIZE]=RUNTIME_WORLD_TILE_WALL;
    assert(!RTCharacterPrepareCombatPosition(runtime,c,106,100));assert(c->Movement.PositionCurrent.X==100&&c->Movement.IsMoving);
    world->Tiles[103+100*RUNTIME_WORLD_SIZE]=0;
    /* 20/11 (canal 5): a estimativa chegou ao fim do trecho (120,100) e o cliente seguiu andando; o golpe aceita a posicao do
       cliente ate o que daria para andar desde entao (+2) e recusa alem disso. Aqui: 30 tiles de tempo, 20 ja no trecho = 10. */
    walk(runtime,c);c->Movement.PositionCurrent.X=120;c->Movement.Base=20;
    c->Movement.TickCount=GetMonotonicMilliseconds()-(Timestamp)(30.0f/c->Movement.Speed*1000.0f);
    assert(!RTCharacterPrepareCombatPosition(runtime,c,135,100));assert(c->Movement.PositionCurrent.X==120);
    walk(runtime,c);c->Movement.PositionCurrent.X=120;c->Movement.Base=20;
    c->Movement.TickCount=GetMonotonicMilliseconds()-(Timestamp)(30.0f/c->Movement.Speed*1000.0f);
    assert(RTCharacterPrepareCombatPosition(runtime,c,130,100));assert(c->Movement.PositionCurrent.X==130 && !c->Movement.IsMoving);
    /* Reinicio do trecho (MOVEMENT_WAYPOINTS): comeca na esquina e anda desde ja */
    walk(runtime,c);c->Movement.PositionCurrent.X=120;c->Movement.Waypoints[0].X=120;c->Movement.Waypoints[1].X=140;
    c->Movement.Base=20;RTMovementRestartDeadReckoning(runtime,&c->Movement);
    assert(c->Movement.Base==0 && c->Movement.IsDeadReckoning);
    c->Movement.TickCount-=(Timestamp)(5.0f/c->Movement.Speed*1000.0f);RTMovementUpdateDeadReckoning(runtime,&c->Movement);
    assert(c->Movement.PositionCurrent.X>=124 && c->Movement.PositionCurrent.X<=126);
    assert(!RTCharacterPrepareCombatPosition(runtime,c,-1,100));assert(!RTCharacterPrepareCombatPosition(runtime,c,RUNTIME_WORLD_SIZE,100));
    c->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=0;assert(!RTCharacterPrepareCombatPosition(runtime,c,100,100));
    free(world->Tiles);world->Tiles=NULL;RTRuntimeDestroy(runtime);return 0;
}
