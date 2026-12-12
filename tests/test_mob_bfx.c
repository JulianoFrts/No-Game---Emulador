#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

/* Efeitos de controle das skills do jogador nos mobs (skill.enc bfx_value): chance (a * Nv + b) / 10 %, duracao (a * Nv + b) ms.
 * Choque Arcano (68): atordoar 62, "10,650" -> 85% no Nv.20 (tooltip), 2 s. Carga (30): imobilizar 86, 30%, 2 s.
 * Golpe Letal (402): derrubar 64 -> tipo 2 no registro do S2C 174 (captura oficial 20261107-103531). Bosses nao sofrem. */
static Void event(RTRuntimeRef r, RTEventRef e, Void* u) { (void)r; (void)e; (void)u; }

int main(void) {
    RTRuntimeRef runtime = RTRuntimeCreate(event, NULL);
    RTWorldIndex index = RTRuntimeCreateWorld(runtime);
    RTWorldRef world = &runtime->Worlds[index];
    world->Tiles = calloc(RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    struct _RTMobData data = { 0 };
    struct _RTMob mob = { 0 };
    mob.Data = &data;
    mob.ID.Serial = 9;
    RTMovementInitialize(runtime, &mob.Movement, 50, 50, 100, RUNTIME_WORLD_TILE_WALL);

    struct _RTCharacterSkillData shock = { 0 };
    shock.SkillID = 68; shock.BfxForceID = 62; shock.BfxPower[0] = 10; shock.BfxPower[1] = 650; shock.BfxDuration[1] = 2000;
    assert(RTSkillBfxChance(&shock, 20) == 85 && RTSkillBfxChance(&shock, 100) == 100);

    /* 1. Atordoar: sorteio abaixo da chance trava o mob 2 s (tipo 4 no 174) */
    struct _RTBfxResult result;
    assert(!RTMobApplySkillBfx(runtime, world, &mob, &shock, 20, 48, 50, 85, 1000, &result)); /* 85 >= 85%: falhou */
    assert(!RTMobIsControlled(&mob, 1000));
    assert(RTMobApplySkillBfx(runtime, world, &mob, &shock, 20, 48, 50, 84, 1000, &result));
    assert(result.Type == RUNTIME_BFX_TYPE_STUN && result.Duration == 2000);
    assert(RTMobIsControlled(&mob, 2999) && !RTMobIsControlled(&mob, 3000) && mob.NextTimestamp >= 3000);

    /* 2. Derrubar (sem duracao nos dados): tipo 2, trava o tempo padrao */
    struct _RTCharacterSkillData lethal = { 0 };
    lethal.SkillID = 402; lethal.BfxForceID = 64; lethal.BfxPower[1] = 950;
    assert(RTMobApplySkillBfx(runtime, world, &mob, &lethal, 1, 48, 50, 10, 5000, &result));
    assert(result.Type == RUNTIME_BFX_TYPE_DOWN && result.Duration == RUNTIME_BFX_DOWN_DURATION_MS);

    /* 3. Empurrar: o mob sai 2 quadrados para longe do atacante e a nova posicao vai no registro (tipo 3) */
    struct _RTCharacterSkillData push = { 0 };
    push.SkillID = 7; push.BfxForceID = 65; push.BfxPower[1] = 1000;
    assert(RTMobApplySkillBfx(runtime, world, &mob, &push, 1, 48, 50, 0, 9000, &result));
    assert(result.Type == RUNTIME_BFX_TYPE_KNOCK_BACK && result.PositionX == 52 && result.PositionY == 50);
    assert(mob.Movement.PositionCurrent.X == 52 && mob.Movement.PositionCurrent.Y == 50 && !mob.Movement.IsMoving);

    /* 4. Imobilizar (Carga, 86): trava no servidor, sem tipo no pacote */
    struct _RTCharacterSkillData charge = { 0 };
    charge.SkillID = 30; charge.BfxForceID = 86; charge.BfxPower[1] = 300; charge.BfxDuration[1] = 2000;
    assert(RTMobApplySkillBfx(runtime, world, &mob, &charge, 20, 48, 50, 29, 20000, &result));
    assert(result.Type == RUNTIME_BFX_TYPE_NONE && RTMobIsControlled(&mob, 21999));

    /* 4b. Varios efeitos ao mesmo tempo (pedido do usuario): cada um com a propria duracao; um mais curto nao encurta o outro e o
       mob fica travado ate o ultimo acabar */
    struct _RTMob both = { 0 };
    both.Data = &data; both.ID.Serial = 10;
    RTMovementInitialize(runtime, &both.Movement, 60, 60, 100, RUNTIME_WORLD_TILE_WALL);
    assert(RTMobApplySkillBfx(runtime, world, &both, &shock, 20, 58, 60, 0, 1000, &result));   /* atordoado ate 3000 */
    assert(RTMobApplySkillBfx(runtime, world, &both, &lethal, 1, 58, 60, 0, 1200, &result));   /* derrubado ate 2700 */
    assert(RTMobHasControl(&both, RUNTIME_BFX_TYPE_STUN, 2000) && RTMobHasControl(&both, RUNTIME_BFX_TYPE_DOWN, 2000));
    assert(!RTMobHasControl(&both, RUNTIME_BFX_TYPE_DOWN, 2700) && RTMobHasControl(&both, RUNTIME_BFX_TYPE_STUN, 2700));
    assert(RTMobIsControlled(&both, 2999) && !RTMobIsControlled(&both, 3000) && both.NextTimestamp >= 3000);
    assert(RTMobApplySkillBfx(runtime, world, &both, &charge, 1, 58, 60, 0, 2500, &result));   /* imobilizado ate 4500 */
    assert(RTMobHasControl(&both, RUNTIME_BFX_TYPE_STUN, 2600) && RTMobIsControlled(&both, 4499));

    /* 5. Boss e skill sem efeito: nada */
    data.Boss = 1;
    assert(!RTMobApplySkillBfx(runtime, world, &mob, &shock, 20, 48, 50, 0, 30000, &result) && !RTMobIsControlled(&mob, 30001));
    data.Boss = 0;
    struct _RTCharacterSkillData plain = { 0 };
    assert(!RTMobApplySkillBfx(runtime, world, &mob, &plain, 20, 48, 50, 0, 30000, &result));

    free(world->Tiles); world->Tiles = NULL;
    RTRuntimeDestroy(runtime);
    printf("PASS mob bfx\n");
    return 0;
}
