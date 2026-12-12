#include "../WorldSvr/HelperRotation.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { ++checks; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return EXIT_FAILURE; } } while (0)

int main(void) {
    int checks = 0;
    HelperRotation r;
    HelperRotationClear(&r);

    /* Ataques: slots 0 e 2 preenchidos (1 vazio), intervalos 0 s e 3 s; buff: 1 com intervalo 0 (=> padrao) */
    HelperRotationEntry attacks[3] = {{51, 0}, {0, 0}, {7, 3}};
    HelperRotationEntry buffs[1] = {{40, 0}};
    HelperRotationSet(&r, attacks, 3, buffs, 1);
    CHECK(r.attackCount == 3 && r.buffCount == 1);

    /* Primeira escolha: slot 0; vazio e pulado; ciclo respeita intervalo minimo de 1 s */
    uint64_t now = 10000;
    int a = HelperRotationNextAttack(&r, now);
    CHECK(a == 0 && r.attacks[a].skillId == 51);
    HelperRotationMarkAttack(&r, a, now);
    a = HelperRotationNextAttack(&r, now);
    CHECK(a == 2);                                  /* cursor avanca e pula o vazio */
    HelperRotationMarkAttack(&r, a, now);
    CHECK(HelperRotationNextAttack(&r, now) == -1); /* nada pronto no mesmo instante */
    CHECK(HelperRotationNextAttack(&r, now + HELPER_ROTATION_MIN_ATTACK_MS) == 0); /* 51: intervalo 0 => minimo 1 s */
    HelperRotationMarkAttack(&r, 0, now + HELPER_ROTATION_MIN_ATTACK_MS);
    CHECK(HelperRotationNextAttack(&r, now + 2000) == 0 || HelperRotationNextAttack(&r, now + 2000) == -1);
    CHECK(HelperRotationNextAttack(&r, now + 2999) != 2);  /* 7: intervalo 3 s ainda nao venceu */
    CHECK(r.attacks[2].nextReadyMs == now + 3000);

    /* Buff: pronto de cara; depois do uso espera o intervalo padrao */
    int b = HelperRotationNextBuff(&r, now);
    CHECK(b == 0);
    HelperRotationMarkBuff(&r, b, now);
    CHECK(HelperRotationNextBuff(&r, now + 1000) == -1);
    CHECK(HelperRotationNextBuff(&r, now + HELPER_ROTATION_DEFAULT_BUFF_MS) == 0);

    /* Rotacao vazia: nada a fazer */
    HelperRotationClear(&r);
    CHECK(HelperRotationNextAttack(&r, now) == -1 && HelperRotationNextBuff(&r, now) == -1);

    /* Limites: mais que 6 ataques / 10 buffs sao cortados */
    HelperRotationEntry many[20];
    for (int i = 0; i < 20; ++i) { many[i].skillId = (uint16_t)(i + 1); many[i].intervalSec = 0; }
    HelperRotationSet(&r, many, 20, many, 20);
    CHECK(r.attackCount == HELPER_ROTATION_ATTACKS && r.buffCount == HELPER_ROTATION_BUFFS);

    /* Tabela por personagem */
    HelperRotationTable t;
    HelperRotationTableInit(&t);
    HelperRotation* j = HelperRotationTableGet(&t, "Juliano", 1);
    CHECK(j != NULL);
    HelperRotationSet(j, attacks, 3, buffs, 1);
    CHECK(HelperRotationTableGet(&t, "Juliano", 0) == j);
    CHECK(HelperRotationTableGet(&t, "Outro", 0) == NULL);
    CHECK(HelperRotationTableGet(&t, "", 1) == NULL);

    printf("PASS %d helper rotation checks\n", checks);
    return EXIT_SUCCESS;
}
