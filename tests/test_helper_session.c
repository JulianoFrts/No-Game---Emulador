#include "../WorldSvr/HelperSession.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Mundo falso: "Juliano" online com 2 skills; "Outro" online sem skills. */
static int onlineCount = 2;

static int FakeFind(void* ctx, const char* name, int nameLen, char* resolved, int* resolvedLen) {
    (void)ctx;
    if (nameLen == 0) {
        if (onlineCount != 1) return 0;
        strcpy(resolved, "Juliano"); *resolvedLen = 7; return 1;
    }
    if ((nameLen == 7 && memcmp(name, "Juliano", 7) == 0) || (nameLen == 5 && memcmp(name, "Outro", 5) == 0)) {
        memcpy(resolved, name, (size_t)nameLen); resolved[nameLen] = 0; *resolvedLen = nameLen; return 1;
    }
    return 0;
}

static int FakeSkills(void* ctx, const char* name, HelperSkill* out, int cap) {
    (void)ctx;
    if (strcmp(name, "Juliano") == 0) {
        if (cap < 2) return -1;
        out[0].id = 5; out[0].level = 10; out[0].slot = 0;
        out[1].id = 40; out[1].level = 1; out[1].slot = 12;
        return 2;
    }
    if (strcmp(name, "Outro") == 0) return 0;
    return -1; /* saiu do mundo */
}

static char rotatedName[HELPER_MAX_NAME + 1];
static int rotatedAttacks = -1, rotatedBuffs = -1;

static int FakeSetRotation(void* ctx, const char* name, const HelperRotationItem* attacks, int attackCount,
                           const HelperRotationItem* buffs, int buffCount) {
    (void)ctx; (void)attacks; (void)buffs;
    strcpy(rotatedName, name);
    rotatedAttacks = attackCount;
    rotatedBuffs = buffCount;
    return 1;
}

static int enabledFeature = -1, enabledValue = -1;

static int FakeSetEnabled(void* ctx, const char* name, int feature, int enabled) {
    (void)ctx;
    if (strcmp(name, "Juliano") != 0) return HELPER_RESULT_NOT_FOUND;
    enabledFeature = feature;
    enabledValue = enabled;
    return feature == HELPER_FEATURE_ATTACK ? HELPER_RESULT_OK : HELPER_RESULT_NOT_IMPLEMENTED;
}

static int FakeQuickslots(void* ctx, const char* name, HelperQuickslot* out, int cap) {
    (void)ctx;
    if (strcmp(name, "Juliano") != 0) return -1;
    if (cap < 2) return -1;
    out[0].position = 0; out[0].skillSlot = 10;
    out[1].position = 54; out[1].skillSlot = 72;
    return 2;
}

static const HelperSessionCallbacks callbacks = {
    FakeFind, FakeSkills, FakeSetRotation, FakeSetEnabled, FakeQuickslots
};

#define CHECK(x) do { ++checks; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return EXIT_FAILURE; } } while (0)

int main(void) {
    int checks = 0, closeIt = 0, n = 0, len = 0;
    uint8_t secret[HELPER_SECRET_SIZE], wrong[HELPER_SECRET_SIZE];
    uint8_t in[HELPER_MAX_PACKET], out[HELPER_MAX_PACKET];
    for (int i = 0; i < HELPER_SECRET_SIZE; ++i) { secret[i] = (uint8_t)(i + 3); wrong[i] = secret[i]; }
    wrong[0] ^= 0xFF;
    uint8_t result = 0; char name[HELPER_MAX_NAME + 1]; int nameLen = 0;
    HelperSkill skills[8]; int count = 0;

    /* 1. GET_SKILLS antes do HELLO => fecha, nada enviado */
    HelperSessionState s; HelperSessionInit(&s);
    len = HelperEncodeGetSkills(in, sizeof(in));
    n = HelperSessionHandle(&s, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(n == 0 && closeIt == 1);

    /* 2. Segredo errado => ACK BAD_SECRET e fecha */
    HelperSessionInit(&s);
    len = HelperEncodeHello(in, sizeof(in), wrong, "Juliano", 7);
    n = HelperSessionHandle(&s, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(n > 0 && closeIt == 1);
    CHECK(HelperDecodeHelloAck(out, n, &result, name, &nameLen) && result == HELPER_RESULT_BAD_SECRET);
    CHECK(!s.authenticated);

    /* 3. Personagem inexistente => ACK NOT_FOUND e fecha */
    HelperSessionInit(&s);
    len = HelperEncodeHello(in, sizeof(in), secret, "Ninguem", 7);
    n = HelperSessionHandle(&s, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(n > 0 && closeIt == 1);
    CHECK(HelperDecodeHelloAck(out, n, &result, name, &nameLen) && result == HELPER_RESULT_NOT_FOUND);

    /* 4. Nome vazio com 2 online => NOT_FOUND; com 1 online => resolve */
    HelperSessionInit(&s);
    len = HelperEncodeHello(in, sizeof(in), secret, "", 0);
    n = HelperSessionHandle(&s, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(HelperDecodeHelloAck(out, n, &result, name, &nameLen) && result == HELPER_RESULT_NOT_FOUND);
    onlineCount = 1;
    HelperSessionInit(&s);
    n = HelperSessionHandle(&s, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(n > 0 && closeIt == 0);
    CHECK(HelperDecodeHelloAck(out, n, &result, name, &nameLen) && result == HELPER_RESULT_OK && strcmp(name, "Juliano") == 0);
    CHECK(s.authenticated && strcmp(s.name, "Juliano") == 0);

    /* 5. GET_SKILLS autenticado => lista do personagem */
    len = HelperEncodeGetSkills(in, sizeof(in));
    n = HelperSessionHandle(&s, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(n > 0 && closeIt == 0);
    CHECK(HelperDecodeSkills(out, n, skills, 8, &count) && count == 2 && skills[1].id == 40 && skills[1].slot == 12);

    /* 6. Personagem online sem skills => lista vazia, conexao segue */
    HelperSessionInit(&s);
    len = HelperEncodeHello(in, sizeof(in), secret, "Outro", 5);
    HelperSessionHandle(&s, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    len = HelperEncodeGetSkills(in, sizeof(in));
    n = HelperSessionHandle(&s, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(HelperDecodeSkills(out, n, skills, 8, &count) && count == 0 && closeIt == 0);

    /* 7. Personagem saiu do mundo entre HELLO e GET_SKILLS => NOT_FOUND e fecha */
    strcpy(s.name, "Sumiu");
    n = HelperSessionHandle(&s, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(closeIt == 1 && HelperDecodeHelloAck(out, n, &result, name, &nameLen) && result == HELPER_RESULT_NOT_FOUND);

    /* 8. SET_ROTATION: antes do HELLO fecha; depois grava para o personagem autenticado */
    HelperRotationItem atk[2] = {{51, 0}, {7, 3}};
    HelperRotationItem bfs[1] = {{40, 30}};
    HelperSessionInit(&s);
    len = HelperEncodeSetRotation(in, sizeof(in), atk, 2, bfs, 1);
    n = HelperSessionHandle(&s, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(n == 0 && closeIt == 1 && rotatedAttacks == -1);
    HelperSessionInit(&s);
    len = HelperEncodeHello(in, sizeof(in), secret, "Juliano", 7);
    HelperSessionHandle(&s, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    len = HelperEncodeSetRotation(in, sizeof(in), atk, 2, bfs, 1);
    n = HelperSessionHandle(&s, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(n > 0 && closeIt == 0 && HelperDecodeRotationAck(out, n, &result) && result == HELPER_RESULT_OK);
    CHECK(strcmp(rotatedName, "Juliano") == 0 && rotatedAttacks == 2 && rotatedBuffs == 1);

    /* 9. SET_ENABLED: so autenticado; ataque OK, pick nao implementado */
    uint8_t feature = 0;
    len = HelperEncodeSetEnabled(in, sizeof(in), HELPER_FEATURE_ATTACK, 1);
    n = HelperSessionHandle(&s, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(n > 0 && closeIt == 0 && HelperDecodeEnabledAck(out, n, &feature, &result));
    CHECK(feature == HELPER_FEATURE_ATTACK && result == HELPER_RESULT_OK && enabledValue == 1);
    len = HelperEncodeSetEnabled(in, sizeof(in), HELPER_FEATURE_PICK, 1);
    n = HelperSessionHandle(&s, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(HelperDecodeEnabledAck(out, n, &feature, &result) && result == HELPER_RESULT_NOT_IMPLEMENTED);
    HelperSessionState fresh; HelperSessionInit(&fresh);
    len = HelperEncodeSetEnabled(in, sizeof(in), HELPER_FEATURE_ATTACK, 1);
    n = HelperSessionHandle(&fresh, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(n == 0 && closeIt == 1);

    /* 10. GET_QUICKSLOTS: so autenticado; devolve a barra do personagem */
    HelperQuickslot qs[8]; int qn = 0;
    len = HelperEncodeGetQuickslots(in, sizeof(in));
    n = HelperSessionHandle(&s, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(n > 0 && closeIt == 0 && HelperDecodeQuickslots(out, n, qs, 8, &qn) && qn == 2 && qs[1].position == 54);
    n = HelperSessionHandle(&fresh, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(n == 0 && closeIt == 1);

    /* 11. Pacote malformado / comando desconhecido => fecha */
    HelperSessionInit(&s);
    len = HelperEncodeHello(in, sizeof(in), secret, "Juliano", 7);
    n = HelperSessionHandle(&s, secret, in, len - 1, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(n == 0 && closeIt == 1);
    len = HelperBegin(in, sizeof(in), 0x7777, 0);
    n = HelperSessionHandle(&s, secret, in, len, &callbacks, NULL, out, sizeof(out), &closeIt);
    CHECK(n == 0 && closeIt == 1);

    printf("PASS %d helper session checks\n", checks);
    return EXIT_SUCCESS;
}
