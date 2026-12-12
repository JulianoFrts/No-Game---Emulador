#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Efeitos de BM/Aura/Sinergia que o servidor ignorava (tooltips do Guerreiro Rank 20):
 * 37 Recuperar HP (por 2 s), 101..103 Resistencia a Queda/Investida/Atordoamento, 155 PVE Defesa (O Ceifador Nv.15: 265),
 * 191 PVE Evasao (660), 156 PVE Reducao de Danos (Machado da Devastacao Nv.7: 53). Fatais do BM3 nao erram nem sao
 * bloqueados (blog TDR Nevareth, "BM3 e Sinergias"). */
int main(void) {
    Int32 v[RUNTIME_ATTRIBUTE_COUNT] = { 0 };
    RTApplyForceEffect(v, 37, 48);
    RTApplyForceEffect(v, 101, 11); RTApplyForceEffect(v, 102, 12); RTApplyForceEffect(v, 103, 13);
    RTApplyForceEffect(v, 155, 265); RTApplyForceEffect(v, 191, 660); RTApplyForceEffect(v, 156, 53);
    assert(v[RUNTIME_ATTRIBUTE_AUTO_HEAL_HP] == 48);
    assert(v[RUNTIME_ATTRIBUTE_RESIST_DOWN] == 11 && v[RUNTIME_ATTRIBUTE_RESIST_KNOCK_BACK] == 12 && v[RUNTIME_ATTRIBUTE_RESIST_STUN] == 13);
    assert(v[RUNTIME_ATTRIBUTE_PVE_DEFENSE] == 265 && v[RUNTIME_ATTRIBUTE_PVE_EVASION] == 660);
    assert(v[RUNTIME_ATTRIBUTE_PVE_DAMAGE_REDUCTION] == 53);

    /* PVE: so contra monstros, somado a Defesa, Evasao (taxa de defesa) e Reducao de Danos do personagem */
    struct _RTBattleAttributes character = { 0 };
    character.Values[RUNTIME_ATTRIBUTE_DEFENSE] = 1000; character.Values[RUNTIME_ATTRIBUTE_DEFENSE_RATE] = 2000;
    character.Values[RUNTIME_ATTRIBUTE_DAMAGE_REDUCTION] = 10;
    character.Values[RUNTIME_ATTRIBUTE_PVE_DEFENSE] = 265; character.Values[RUNTIME_ATTRIBUTE_PVE_EVASION] = 660;
    character.Values[RUNTIME_ATTRIBUTE_PVE_DAMAGE_REDUCTION] = 53;
    struct _RTBattleAttributes pve = RTBattlePveDefender(&character);
    assert(pve.Values[RUNTIME_ATTRIBUTE_DEFENSE] == 1265 && pve.Values[RUNTIME_ATTRIBUTE_DEFENSE_RATE] == 2660);
    assert(pve.Values[RUNTIME_ATTRIBUTE_DAMAGE_REDUCTION] == 63 && character.Values[RUNTIME_ATTRIBUTE_DEFENSE] == 1000);

    /* Recuperar HP: somado a regeneracao de cada 2 s */
    struct _RTCharacter* c = calloc(1, sizeof(*c));
    c->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 10000;
    Int32 base = RTCharacterRegenerationHP(c);
    c->Attributes.Values[RUNTIME_ATTRIBUTE_AUTO_HEAL_HP] = 48;
    assert(RTCharacterRegenerationHP(c) == base + 48);

    /* Fatal: sem Miss nem Block, mesmo com o defensor esquivando quase sempre */
    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    struct _RTBattleAttributes attacker = { 0 }, defender = { 0 };
    attacker.Values[RUNTIME_ATTRIBUTE_ATTACK] = 1000; attacker.Seed = 12345;
    defender.Values[RUNTIME_ATTRIBUTE_DEFENSE_RATE] = 1000000; defender.Values[RUNTIME_ATTRIBUTE_EVASION] = 1000000;
    defender.Values[RUNTIME_ATTRIBUTE_HP_MAX] = defender.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 100000000;
    Int32 missed = 0, fatalMissed = 0;
    for (Int32 i = 0; i < 300; i++) {
        struct _RTBattleResult normal = { 0 };
        RTCalculateNormalAttackResult(runtime, RUNTIME_BATTLE_SKILL_TYPE_SWORD, 100, &attacker, 100, &defender, &normal);
        if (normal.AttackType == RUNTIME_ATTACK_TYPE_MISS || normal.AttackType == RUNTIME_ATTACK_TYPE_BLOCK) missed++;
        struct _RTBattleResult fatal = { 0 };
        fatal.CannotMiss = true;
        RTCalculateNormalAttackResult(runtime, RUNTIME_BATTLE_SKILL_TYPE_SWORD, 100, &attacker, 100, &defender, &fatal);
        if (fatal.AttackType == RUNTIME_ATTACK_TYPE_MISS || fatal.AttackType == RUNTIME_ATTACK_TYPE_BLOCK) fatalMissed++;
        else assert(fatal.TotalDamage > 0);
    }
    assert(missed > 0 && fatalMissed == 0);

    /* Keep the configured damage when a percentage product exceeds 32 bits. */
    memset(&attacker, 0, sizeof(attacker));
    memset(&defender, 0, sizeof(defender));
    attacker.Seed = 12345;
    attacker.Values[RUNTIME_ATTRIBUTE_MAGIC_ATTACK] = 20000000;
    attacker.Values[RUNTIME_ATTRIBUTE_FINAL_DAMAGE_INCREASED] = 25;
    defender.Values[RUNTIME_ATTRIBUTE_HP_MAX] = defender.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 60000000;
    struct _RTBattleResult highDamage = { 0 };
    RTCalculateNormalAttackResult(runtime, RUNTIME_BATTLE_SKILL_TYPE_MAGIC, 100, &attacker, 100, &defender, &highDamage);
    assert(highDamage.TotalDamage == 50000000 && highDamage.AppliedDamage == 50000000 && !highDamage.IsDead);

    printf("PASS mode effects\n");
    return 0;
}
