#pragma once

#include "BotPath.h"

EXTERN_C_BEGIN

#define BOT_WORLD_MAX_MOBS 1024
#define BOT_WORLD_MAX_ITEMS 256
/* GM one-hit kills a normal mob: one that survives this many hits is an event object (species 646, boss:2). */
#define BOT_WORLD_MAX_ATTACKS_PER_MOB 30
/* Golpes seguidos recusados pelo servidor (MISS sem dano: imune de missao ou fora de alcance) antes de largar o alvo. */
#define BOT_WORLD_MAX_REFUSED_ATTACKS 3

typedef struct {
    UInt32 Serial;
    UInt16 EntityIndex;
    Int32 Species;
    Int32 X;
    Int32 Y;
    Int64 HP;
    Bool Alive;
    Int32 Attacks;
    Bool Ignored;
    Int32 Reach; /* alcance usado para atacar: 1, ou 2 quando so da para chegar perto (portao atras das proprias celulas) */
    Int32 Refused; /* golpes seguidos que voltaram MISS sem dano */
} BotMob;

typedef struct {
    UInt32 Serial;
    UInt16 UniqueKey;
    UInt64 ItemID;
    Int32 X;
    Int32 Y;
} BotItem;

/* What the bot sees of its current map, built only from S2C packets. */
typedef struct {
    Int32 MapID;
    Int32 X;
    Int32 Y;
    BotMob Mobs[BOT_WORLD_MAX_MOBS];
    Int32 MobCount;
    BotItem Items[BOT_WORLD_MAX_ITEMS];
    Int32 ItemCount;
} BotWorld;

Void BotWorldReset(BotWorld* World, Int32 MapID, Int32 X, Int32 Y);
/* MOBS_SPAWN 202, MOBS_DESPAWN 203, NFY_SPAWN_ITEM 204, ITEM_DESPAWN 205, MOB_MOVEMENT 213/214, MOB_CHASE 215. */
Void BotWorldApplyPacket(BotWorld* World, const UInt8* Packet, Int32 Length);
BotMob* BotWorldFindMob(BotWorld* World, UInt32 Serial);
Int32 BotWorldAliveMobCount(const BotWorld* World);
/* Counts a hit on Mob; true when it reached BOT_WORLD_MAX_ATTACKS_PER_MOB and is now ignored as a target. */
Bool BotWorldNoteAttack(BotMob* Mob);
/* Resposta do golpe: true quando o alvo acumulou BOT_WORLD_MAX_REFUSED_ATTACKS recusas seguidas e passa a ser ignorado
   (volta a valer quando algum mob morre, como os ignorados por golpes). */
Bool BotWorldNoteAttackResult(BotMob* Mob, Bool Refused);
/* Closest live mob the bot can walk next to (A* within attack range 1); NULL if none. */
BotMob* BotWorldNearestAliveMob(BotWorld* World, const BotGrid* Grid);

EXTERN_C_END
