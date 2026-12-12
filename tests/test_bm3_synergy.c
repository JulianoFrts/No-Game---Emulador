#include "WorldSvr/Bm3Synergy.h"
#include "WorldSvr/BattleMode.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Sinergias do BM3 (docs/BM3_SINERGIAS.md). Dados do skill.enc do Guerreiro (classe 1): A = 481, B = 482, Fatais 483..485;
 * AABA = sinergia 1 "Destruir Armadura" (HP -500 voce, Defesa -50 oponente, Perfuracao +20 voce, 13 s); ABAA = sinergia 2
 * "Explosao de Furia" (Defesa -100 voce, Danos Criticos +20% voce, 13 s). */
static unsigned refreshes;
Void __wrap_RTCharacterRefreshEquipmentAttributes(RTRuntimeRef r, RTCharacterRef c) { (void)r; (void)c; refreshes++; }
Void __wrap_RTCharacterNotifyData(RTRuntimeRef r, RTCharacterRef c, Int32 t) { (void)r; (void)c; (void)t; }

static struct _RTBuffEffect* Effect(RTCharacterRef c, Int32 synergy, Int32 code) {
    struct _RTBuff* buff = RTBuffListFind(&c->BuffList, BM3_SYNERGY_BUFF_BASE + synergy);
    if (!buff) return NULL;
    for (Int32 i = 0; i < buff->EffectCount; i++) if (buff->Effects[i].Code == code) return &buff->Effects[i];
    return NULL;
}

static Int32 Hit(RTRuntimeRef r, RTCharacterRef c, Int32 skill, Timestamp now, struct _Bm3Release* rel) {
    memset(rel, 0, sizeof(*rel));
    return Bm3SynergyOnSkill(r, c, skill, now, rel);
}

int main(void) {
    Int32 aaba[4] = { 481, 481, 482, 481 }, abaa[4] = { 481, 482, 481, 481 };
    Bm3SynergyReset();
    assert(Bm3SynergyAddSet(1, 1, 1, aaba) && Bm3SynergyAddSet(1, 2, 2, abaa) && Bm3SynergySetCount() == 2);
    assert(Bm3SynergyAddValue(1, (struct _Bm3SynergyValue){ 1, -500, 1, 13000, 1 }));
    assert(Bm3SynergyAddValue(1, (struct _Bm3SynergyValue){ 5, -50, 1, 13000, 2 }));
    assert(Bm3SynergyAddValue(1, (struct _Bm3SynergyValue){ 80, 20, 1, 13000, 1 }));
    assert(Bm3SynergyAddValue(2, (struct _Bm3SynergyValue){ 5, -100, 1, 13000, 1 }));
    assert(Bm3SynergyAddValue(2, (struct _Bm3SynergyValue){ 8, 20, 2, 13000, 1 }));

    /* 1. Papeis: A/B pelos combos, Fatais = os tres ids seguintes ao B */
    assert(Bm3SkillRole(481) == BM3_SKILL_COMBO && Bm3SkillRole(482) == BM3_SKILL_COMBO);
    assert(Bm3SkillRole(483) == BM3_SKILL_FATAL && Bm3SkillRole(485) == BM3_SKILL_FATAL);
    assert(Bm3SkillRole(486) == BM3_SKILL_NONE && Bm3SkillRole(1) == BM3_SKILL_NONE);

    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    RTCharacterRef c = calloc(1, sizeof(*c));
    struct _Bm3Release rel;

    /* 2. Fora do BM3 nada acontece */
    assert(Hit(runtime, c, 481, 1000, &rel) == BM3_SKILL_NONE);
    struct _RTCharacterSkillData bm3 = { 0 }; bm3.SkillID = 475; bm3.SkillGroup = 32;
    bm3.Values[0].ForceID = 3; bm3.Values[0].Value[1] = 10; bm3.Values[0].ValueType = 1; bm3.ValueCount = 1;
    assert(RTBuffListAdd(&c->BuffList, &bm3, 1, 0));
    RTBuffListFind(&c->BuffList, 475)->ExpireTimestamp = 10 * 60 * 1000;

    /* 3. AABA acumula a sinergia 1; o Fatal aplica (HP -500 e Perfuracao +20 em voce por 13 s) e devolve a de alvo */
    Timestamp t = 1000;
    for (Int32 i = 0; i < 4; i++) assert(Hit(runtime, c, aaba[i], t += 500, &rel) == BM3_SKILL_COMBO);
    assert(rel.Count == 0 && !RTBuffListFind(&c->BuffList, BM3_SYNERGY_BUFF_BASE + 1));
    assert(Hit(runtime, c, 483, t += 500, &rel) == BM3_SKILL_FATAL);
    assert(rel.Count == 1 && rel.SynergyID[0] == 1 && rel.Stacks[0] == 1);
    assert(Effect(c, 1, 1)->Value == -500 && Effect(c, 1, 80)->Value == 20 && !Effect(c, 1, 5));
    assert(RTBuffListFind(&c->BuffList, BM3_SYNERGY_BUFF_BASE + 1)->ExpireTimestamp == t + 13000 && refreshes == 1);

    /* 4. Debuff no monstro: Defesa -50 por 13 s, e o HP perdido nao volta quando o debuff acaba */
    struct _RTMob* mob = calloc(1, sizeof(*mob));
    mob->ID.Serial = 77;
    mob->Attributes.Values[RUNTIME_ATTRIBUTE_DEFENSE] = 300;
    mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 10000;
    mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 10000;
    Bm3SynergyApplyToMob(&rel, mob, t);
    assert(mob->Attributes.Values[RUNTIME_ATTRIBUTE_DEFENSE] == 250);
    mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 4000;
    RTMobDebuffUpdate(t + 13001);
    assert(mob->Attributes.Values[RUNTIME_ATTRIBUTE_DEFENSE] == 300 && mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 4000);

    /* 5. Ate 3 acumuladas; a mesma repetida vale 50% na 2a e 3a (3x Danos Criticos 20% = 40%) */
    for (Int32 n = 0; n < 4; n++) for (Int32 i = 0; i < 4; i++) Hit(runtime, c, abaa[i], t += 500, &rel);
    assert(Hit(runtime, c, 485, t += 500, &rel) == BM3_SKILL_FATAL && rel.Count == 1 && rel.Stacks[0] == 3);
    assert(Effect(c, 2, 8)->Value == 40 && Effect(c, 2, 5)->Value == -200);

    /* 6. Sem ataque em 4 s o combo e as acumuladas caem */
    for (Int32 i = 0; i < 4; i++) Hit(runtime, c, aaba[i], t += 500, &rel);
    Hit(runtime, c, 481, t += 4001, &rel);
    assert(Hit(runtime, c, 483, t += 100, &rel) == BM3_SKILL_FATAL && rel.Count == 0);

    /* 7. Padrao deslizante: AAABA fecha AABA nos 4 ultimos */
    Int32 seq[5] = { 481, 481, 481, 482, 481 };
    for (Int32 i = 0; i < 5; i++) Hit(runtime, c, seq[i], t += 300, &rel);
    assert(Hit(runtime, c, 484, t += 300, &rel) == BM3_SKILL_FATAL && rel.Count == 1 && rel.SynergyID[0] == 1);

    /* 8. Combo Extremo (Bm3Config / skills 724..732) so libera Fatal automatico em Dungeon e DX */
    c->ID.Serial = 1;
    c->Info.Position.WorldID = 1;
    c->Bm3Config.Loaded = true;
    c->Bm3Config.RowOn[0] = 1;
    c->Bm3Config.Rows[0][0] = 1;
    c->Bm3Config.Rows[0][1] = 1;
    c->Bm3Config.Rows[0][2] = 2;
    c->Bm3Config.Rows[0][3] = 1;
    assert(Bm3IsExtremeSkill(724, 47) && Bm3IsExtremeSkill(732, 47) && !Bm3IsExtremeSkill(483, 1));

    runtime->WorldCount = 1;
    runtime->Worlds[0].WorldIndex = 1;
    runtime->Worlds[0].Type = RUNTIME_WORLD_TYPE_GLOBAL;
    assert(!Bm3IsExtremeComboAllowed(&runtime->Worlds[0]));
    assert(Hit(runtime, c, 483, t += 300, &rel) == BM3_SKILL_FATAL && rel.Count == 0);

    runtime->Worlds[0].Type = RUNTIME_WORLD_TYPE_DUNGEON;
    assert(Bm3IsExtremeComboAllowed(&runtime->Worlds[0]));
    assert(Hit(runtime, c, 483, t += 300, &rel) == BM3_SKILL_FATAL && rel.Count == 1 && rel.SynergyID[0] == 1);

    runtime->WorldCount = 0;
    runtime->DungeonInstanceCount = 1;
    runtime->Dungeons[0].WorldIndex = 1;
    runtime->Dungeons[0].Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    runtime->Dungeons[0].CharacterCount = 1;
    runtime->Dungeons[0].Characters[0] = c->ID;
    assert(Bm3IsExtremeComboAllowed(&runtime->Dungeons[0]));
    assert(Hit(runtime, c, 483, t += 300, &rel) == BM3_SKILL_FATAL && rel.Count == 1 && rel.SynergyID[0] == 1);

    printf("PASS bm3 synergy\n");
    return 0;
}
