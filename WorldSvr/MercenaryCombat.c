#include "MercenaryCombat.h"
#include "MercenaryProtocol.h"
#include "Server.h"
#include "Notification.h"
#include "ClientSocket.h"
#include "PartyExp.h"
#include "EventPass.h"

enum {
    MERCENARY_OWNER_TARGET_LEASE_MS = 3000,
    MERCENARY_DEFENSE_TARGET_LEASE_MS = 5000,
};

/* Defensive only: a player-issued target lease or the mob that most recently hit the owner.
   Aggro alone is insufficient because mercenary damage is attributed to the owner for loot/EXP. */
static Bool Attackable(ServerContextRef server,RTWorldRef world,RTCharacterRef owner,RTMobRef mob) {
    if (!mob || !mob->Data || !RTMobIsAlive(mob) || mob->IsWall || mob->IsReturning) return false;
    if (mob->Data->IsObstacle || mob->Data->IsLootChest || mob->Data->Property == 3 || mob->Spawn.MissionGate > 0) return false;
    if (RTDungeonChaosEntranceBlocksAttack(world->DungeonID, mob->ID.EntityIndex, owner->Movement.PositionCurrent.X)) return false;
    if (RTWorldMobIsImmune(server->Runtime, world, mob)) return false;
    if (RTMobIsWarAlly(mob, owner->Nation)) return false;
    return true;
}
static Void SendStop(ServerContextRef server,RTWorldRef world,RTCharacterRef owner,struct _RTMercenaryActiveSlot* active) {
    UInt8 bytes[18];MercenaryBuildStop(bytes,sizeof bytes,owner->CharacterIndex,active->ID,active->X,active->Y);
    BroadcastToWorld(server,world,kEntityNull,active->X,active->Y,bytes);
    active->Movement.PositionBegin=active->Movement.PositionCurrent;
    active->Movement.PositionEnd=active->Movement.PositionCurrent;
    active->Movement.IsMoving=false;active->Movement.IsDeadReckoning=false;
}
static Void TeleportToOwner(ServerContextRef server,RTWorldRef world,RTCharacterRef owner,struct _RTMercenaryActiveSlot* active) {
    Int32 ownerX = owner->Movement.PositionCurrent.X;
    Int32 ownerY = owner->Movement.PositionCurrent.Y;
    Int32 targetX = ownerX;
    Int32 targetY = ownerY;
    Bool found = false;

    for (Int32 r = 1; r <= 3 && !found; r++) {
        for (Int32 dy = -r; dy <= r && !found; dy++) {
            for (Int32 dx = -r; dx <= r && !found; dx++) {
                Int32 tx = ownerX + dx;
                Int32 ty = ownerY + dy;
                if (tx >= 0 && tx < RUNTIME_WORLD_SIZE && ty >= 0 && ty < RUNTIME_WORLD_SIZE) {
                    if (!world->Tiles || !RTWorldIsTileColliding(server->Runtime, world, tx, ty, RUNTIME_WORLD_TILE_WALL)) {
                        targetX = tx;
                        targetY = ty;
                        found = true;
                    }
                }
            }
        }
    }

    RTDataMercenaryDefinitionRef def = server->Runtime->Context
        ? RTRuntimeDataMercenaryDefinitionGet(server->Runtime->Context, (Int32)active->ID) : NULL;
    Int32 speed = def ? MAX(1, def->MovementSpeed) : 1;

    active->X = (UInt16)targetX;
    active->Y = (UInt16)targetY;
    RTMovementInitialize(server->Runtime, &active->Movement, targetX, targetY, speed, RUNTIME_WORLD_TILE_WALL);
    active->MovementReady = true;

    UInt8 bytes[18];
    if (MercenaryBuildStop(bytes, sizeof bytes, owner->CharacterIndex, active->ID, (UInt16)targetX, (UInt16)targetY)) {
        BroadcastToWorld(server, world, kEntityNull, -1, -1, bytes);
    }
}
static Bool MoveTo(ServerContextRef server,RTWorldRef world,RTCharacterRef owner,struct _RTMercenaryActiveSlot* active,Int32 targetX,Int32 targetY) {
    if (!world->Tiles || targetX < 0 || targetY < 0 || targetX >= RUNTIME_WORLD_SIZE || targetY >= RUNTIME_WORLD_SIZE) return false;
    RTMovementRef movement = &active->Movement;
    movement->PositionBegin = movement->PositionCurrent;
    movement->PositionEnd = (RTPosition){ targetX, targetY };
    Bool path = RTMovementFindPath(server->Runtime, world, movement);
    if (!path && movement->WaypointCount != 2) return false;
    RTMovementKeepFirstSegment(movement);
    if (movement->WaypointCount < 2 || (movement->PositionEnd.X == active->X && movement->PositionEnd.Y == active->Y)) return false;
    RTMovementStartDeadReckoning(server->Runtime, movement);
    UInt8 bytes[22];
    MercenaryBuildMove(bytes, sizeof bytes, owner->CharacterIndex, active->ID, active->X, active->Y,
        (UInt16)movement->PositionEnd.X, (UInt16)movement->PositionEnd.Y);
    BroadcastToWorld(server, world, kEntityNull, active->X, active->Y, bytes);
    return true;
}
static Void OnKilled(ServerContextRef server,RTWorldRef world,RTCharacterRef owner,RTMobRef mob) {
    ClientContextRef client=ServerGetClientByEntity(server,owner->ID);
    if (client && client->MercenaryTargetEntity.Serial == mob->ID.Serial) {
        client->MercenaryTargetEntity = kEntityNull;
        client->MercenaryTargetTimestamp = 0;
    }
    if (owner->LastMobAttackerForMercenary.Serial == mob->ID.Serial) {
        owner->LastMobAttackerForMercenary = kEntityNull;
        owner->LastMobAttackForMercenaryAt = 0;
    }
    mob->DropOwner=owner->ID;
    EventPassCountKill(server,client,world,mob);
    if (RTCharacterIncrementQuestMobCounter(server->Runtime,owner,mob->Spawn.MobSpeciesID) && client) {
        S2C_DATA_NFY_QUEST_MOB_KILL* packet=PacketInit(S2C_DATA_NFY_QUEST_MOB_KILL);
        packet->Command=S2C_NFY_QUEST_MOB_KILL;packet->MobSpeciesID=(UInt16)mob->Spawn.MobSpeciesID;packet->SkillIndex=0;
        SocketSend(server->ClientSocket,client->Connection,packet);
    }
    UInt16 quest=0;Bool completed=false;
    if (RTWorldIncrementPartyQuestMobCounter(server->Runtime,world,mob->Spawn.MobSpeciesID,&quest,&completed)) {
        S2C_DATA_NFY_PARTY_QUEST_MOB_KILL* packet=PacketInit(S2C_DATA_NFY_PARTY_QUEST_MOB_KILL);
        packet->Command=S2C_NFY_PARTY_QUEST_MOB_KILL;packet->QuestIndex=quest;packet->SpeciesIndex=(UInt16)mob->Spawn.MobSpeciesID;
        BroadcastToWorld(server,world,kEntityNull,-1,-1,packet);
    }
}
static Void Attack(ServerContextRef server,RTWorldRef world,RTCharacterRef owner,struct _RTMercenaryActiveSlot* active,
    RTDataMercenaryAttackLevelRef data,RTMobRef primary,Timestamp now) {
    UInt8 variant=active->AttackVariant;
    if (variant && data->Attack2Delay<=0) variant=0;
    Int32 delay=variant ? data->Attack2Delay : data->Attack1Delay;
    if (delay<=0 || !Attackable(server,world,owner,primary)) return;

    /* Defensive posture: hit only the player's leased target or the mob that just attacked the owner.
       Never apply an area attack to nearby, uninvolved mobs. */
    if (!RTWorldTraceMovement(server->Runtime,world,active->X,active->Y,primary->Movement.PositionCurrent.X,
            primary->Movement.PositionCurrent.Y,NULL,NULL,RUNTIME_WORLD_TILE_WALL,0)) return;
    struct _RTMercenaryHit hit;
    if (!RTMercenaryRollDamage(data,(UInt32)RandomRange(&world->Seed,0,99),(UInt32)RandomRange(&world->Seed,0,99),&hit)) return;
    Int32 hpBefore=primary->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
    if (hit.Damage) RTMobApplyDamage(server->Runtime,world,primary,owner->ID,(Int32)hit.Damage);
    struct _RTMercenaryTargetHit result={primary->ID.Serial,hit.Type,hit.Damage,
        (UInt64)MAX(0,primary->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT])};

    UInt64 removed=(UInt64)(hpBefore-primary->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
    if (removed && primary->Attributes.Values[RUNTIME_ATTRIBUTE_EXP]>0) {
        UInt64 raw=removed*(UInt32)primary->Attributes.Values[RUNTIME_ATTRIBUTE_EXP]/
            (UInt32)MAX(1,primary->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX]);
        UInt64 multiplier=server->Runtime->Config.ExpMultiplier;
        raw=multiplier && raw>(UInt64)INT32_MAX/multiplier ? INT32_MAX : raw*multiplier;
        ServerDistributeMonsterExp(server,ServerGetClientByEntity(server,owner->ID),owner,(Int64)MIN(raw,(UInt64)INT32_MAX),0,0,false); /* sem penalidade de nivel */
    }
    if (hpBefore>0 && primary->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]==0) OnKilled(server,world,owner,primary);

    UInt8 bytes[23+17*RUNTIME_MERCENARY_MAX_HIT_TARGETS];
    size_t size=MercenaryBuildAttack(bytes,sizeof bytes,owner->CharacterIndex,active->ID,active->ID,variant,&result,1);
    if (size) BroadcastToWorld(server,world,kEntityNull,active->X,active->Y,bytes);
    active->NextAttackAt=now+(UInt32)delay;active->AttackVariant=variant ? 0 : 1;
}
Void MercenaryCombatUpdate(ServerContextRef server,RTCharacterRef owner,RTWorldRef world,Timestamp now) {
    if (!server || !server->Runtime || !owner || !world || world->Closed ||
        (world->Type!=RUNTIME_WORLD_TYPE_DUNGEON && world->Type!=RUNTIME_WORLD_TYPE_QUEST_DUNGEON) ||
        owner->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]<=0 ||
        owner->MercenaryActive.Count>RUNTIME_MERCENARY_MAX_ACTIVE) return;
    for (UInt32 i=0;i<owner->MercenaryActive.Count;i++) {
        struct _RTMercenaryActiveSlot* active=&owner->MercenaryActive.Slots[i];
        if (active->World!=world || active->ExpiresAt<=now) continue;
        RTDataMercenaryDefinitionRef def=RTRuntimeDataMercenaryDefinitionGet(server->Runtime->Context,(Int32)active->ID);
        if (!def) continue;
        if (!active->MovementReady) {
            RTMovementInitialize(server->Runtime,&active->Movement,active->X,active->Y,MAX(1,def->MovementSpeed),RUNTIME_WORLD_TILE_WALL);
            active->MovementReady=true;
        }
        Bool moving=active->Movement.IsDeadReckoning;
        RTMovementUpdateDeadReckoning(server->Runtime,&active->Movement);
        active->X=(UInt16)active->Movement.PositionCurrent.X;active->Y=(UInt16)active->Movement.PositionCurrent.Y;
        if (moving && !active->Movement.IsDeadReckoning) SendStop(server,world,owner,active);
        if (now<active->NextThinkAt) continue;active->NextThinkAt=now+200;
        RTMovementUpdateDeadReckoning(server->Runtime,&owner->Movement);
        RTDataMercenaryAttackLevelRef attack=RTMercenaryGetAttack(server->Runtime->Context,active);

        Int32 ownerX = owner->Movement.PositionCurrent.X;
        Int32 ownerY = owner->Movement.PositionCurrent.Y;
        Int32 ownerDist = RTCalculateDistance(active->X, active->Y, ownerX, ownerY);
        ClientContextRef client = ServerGetClientByEntity(server, owner->ID);

        if (ownerDist > 15) {
            TeleportToOwner(server, world, owner, active);
            continue;
        }

        RTMobRef target = NULL;
        if (attack) {
            /* Priority 1: the target the owner actually attacked, for 3 seconds after the last attack packet. */
            if (client && client->MercenaryTargetEntity.Serial != 0) {
                Bool Fresh = client->MercenaryTargetTimestamp && now >= client->MercenaryTargetTimestamp &&
                    now - client->MercenaryTargetTimestamp <= MERCENARY_OWNER_TARGET_LEASE_MS;
                RTMobRef mob = Fresh ? RTWorldGetMobByID(server->Runtime, world, client->MercenaryTargetEntity) : NULL;
                if (mob && Attackable(server, world, owner, mob) &&
                    RTCalculateDistance(ownerX, ownerY, mob->Movement.PositionCurrent.X, mob->Movement.PositionCurrent.Y) <= 20) {
                    target = mob;
                } else {
                    client->MercenaryTargetEntity = kEntityNull;
                    client->MercenaryTargetTimestamp = 0;
                }
            }

            /* Priority 2: only the living mob that most recently attacked the owner, for 5 seconds. */
            if (!target && owner->LastMobAttackerForMercenary.Serial && owner->LastMobAttackForMercenaryAt &&
                now >= owner->LastMobAttackForMercenaryAt &&
                now - owner->LastMobAttackForMercenaryAt <= MERCENARY_DEFENSE_TARGET_LEASE_MS) {
                RTMobRef mob = RTWorldGetMobByID(server->Runtime, world, owner->LastMobAttackerForMercenary);
                if (mob && Attackable(server, world, owner, mob) &&
                    RTIsMobWithinAttackReach(16, ownerX, ownerY, mob)) target = mob;
            }
        }

        if (target && attack) {
            Int32 reach = active->AttackVariant && attack->Attack2Delay > 0 && attack->Attack2Reach > 0 ? attack->Attack2Reach : attack->Attack1Reach;
            Int32 targetX = target->Movement.PositionCurrent.X;
            Int32 targetY = target->Movement.PositionCurrent.Y;
            Bool clear = RTWorldTraceMovement(server->Runtime, world, active->X, active->Y, targetX, targetY,
                NULL, NULL, RUNTIME_WORLD_TILE_WALL, 0);

            if (clear && RTIsMobWithinAttackReach(MAX(0, reach), active->X, active->Y, target)) {
                if (active->Movement.IsDeadReckoning) SendStop(server, world, owner, active);
                if (now >= active->NextAttackAt) Attack(server, world, owner, active, attack, target, now);
            } else {
                Bool needMove = true;
                if (active->Movement.IsDeadReckoning) {
                    Int32 destDist = RTCalculateDistance(active->Movement.PositionEnd.X, active->Movement.PositionEnd.Y, targetX, targetY);
                    if (destDist <= 2) needMove = false;
                }
                if (needMove) {
                    MoveTo(server, world, owner, active, targetX, targetY);
                }
            }
        } else {
            // No target: Follow owner
            if (ownerDist > 15) {
                TeleportToOwner(server, world, owner, active);
            } else if (ownerDist <= 2) {
                if (active->Movement.IsDeadReckoning) {
                    SendStop(server, world, owner, active);
                }
            } else if (ownerDist > 3) {
                Bool needMove = true;
                if (active->Movement.IsDeadReckoning) {
                    Int32 destDist = RTCalculateDistance(active->Movement.PositionEnd.X, active->Movement.PositionEnd.Y, ownerX, ownerY);
                    if (destDist <= 2) needMove = false;
                }
                if (needMove) {
                    if (!MoveTo(server, world, owner, active, ownerX, ownerY)) {
                        TeleportToOwner(server, world, owner, active);
                    }
                }
            }
        }
    }
}
