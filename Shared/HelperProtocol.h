#pragma once

/*
 * Canal proprio Helper <-> WorldSvr (porta plana local, separada do socket do jogo).
 * Spec: docs/superpowers/specs/2026-11-06-helper-server-channel-design.md
 *
 * Pacote: UInt16 Magic, UInt16 Length (tamanho total), UInt16 Command, corpo.
 * Little-endian, sem alinhamento. Header-only e sem dependencias: compilado em C pelo
 * WorldSvr e em C++ pela DLL do cliente.
 */

#include <stdint.h>
#include <string.h>

#define HELPER_MAGIC 0xB7E2
#define HELPER_HEADER_SIZE 6
#define HELPER_SECRET_SIZE 32
#define HELPER_MAX_NAME 32
#define HELPER_MAX_SKILLS 628
#define HELPER_SKILL_WIRE_SIZE 5
#define HELPER_MAX_PACKET (HELPER_HEADER_SIZE + 2 + HELPER_MAX_SKILLS * HELPER_SKILL_WIRE_SIZE)

enum {
    HELPER_CMD_HELLO = 0x0001,
    HELPER_CMD_HELLO_ACK = 0x0002,
    HELPER_CMD_GET_SKILLS = 0x0003,
    HELPER_CMD_SKILLS = 0x0004,
    HELPER_CMD_SET_ROTATION = 0x0005,
    HELPER_CMD_ROTATION_ACK = 0x0006,
    HELPER_CMD_SET_ENABLED = 0x0007,
    HELPER_CMD_ENABLED_ACK = 0x0008,
    HELPER_CMD_GET_QUICKSLOTS = 0x0009,
    HELPER_CMD_QUICKSLOTS = 0x000A,
};

enum {
    HELPER_FEATURE_ATTACK = 1,
    HELPER_FEATURE_PICK = 2,
    HELPER_FEATURE_EXTRACT = 3,
};

/* Resultados adicionais do SET_ENABLED */
enum {
    HELPER_RESULT_DISABLED = 3,        /* opcao do servidor desligada (Helper.AutoAttack=0) */
    HELPER_RESULT_NOT_IMPLEMENTED = 4, /* funcao ainda nao existe no servidor */
    HELPER_RESULT_NO_ROTATION = 5,     /* sem skills na rotacao */
};

#define HELPER_ROTATION_MAX_ATTACKS 6
#define HELPER_ROTATION_MAX_BUFFS 10
#define HELPER_ROTATION_ITEM_WIRE_SIZE 4

/* Slot da rotacao: id 0 = vazio. */
typedef struct {
    uint16_t id;
    uint16_t intervalSec;
} HelperRotationItem;

enum {
    HELPER_RESULT_OK = 0,
    HELPER_RESULT_BAD_SECRET = 1,
    HELPER_RESULT_NOT_FOUND = 2,
};

typedef struct {
    uint16_t id;
    uint8_t level;
    uint16_t slot;
} HelperSkill;

static inline void HelperPut16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline uint16_t HelperGet16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

/* Escreve o cabecalho; retorna o tamanho total ou 0 se nao couber. */
static inline int HelperBegin(uint8_t* buf, int cap, uint16_t command, int bodySize) {
    const int total = HELPER_HEADER_SIZE + bodySize;
    if (!buf || bodySize < 0 || total > cap || total > 0xFFFF) return 0;
    HelperPut16(buf, HELPER_MAGIC);
    HelperPut16(buf + 2, (uint16_t)total);
    HelperPut16(buf + 4, command);
    return total;
}

/* Comando de um pacote completo e coerente (Length == len), ou 0. */
static inline uint16_t HelperPacketCommand(const uint8_t* buf, int len) {
    if (!buf || len < HELPER_HEADER_SIZE) return 0;
    if (HelperGet16(buf + 2) != (uint16_t)len) return 0;
    return HelperGet16(buf + 4);
}

/* Comparacao em tempo constante do segredo. */
static inline int HelperSecretEqual(const uint8_t* a, const uint8_t* b) {
    uint8_t diff = 0;
    for (int i = 0; i < HELPER_SECRET_SIZE; ++i) diff |= (uint8_t)(a[i] ^ b[i]);
    return diff == 0;
}

static inline int HelperEncodeHello(uint8_t* buf, int cap, const uint8_t* secret, const char* name, int nameLen) {
    if (nameLen < 0 || nameLen > HELPER_MAX_NAME) return 0;
    const int n = HelperBegin(buf, cap, HELPER_CMD_HELLO, HELPER_SECRET_SIZE + 1 + nameLen);
    if (!n) return 0;
    memcpy(buf + HELPER_HEADER_SIZE, secret, HELPER_SECRET_SIZE);
    buf[HELPER_HEADER_SIZE + HELPER_SECRET_SIZE] = (uint8_t)nameLen;
    if (nameLen) memcpy(buf + HELPER_HEADER_SIZE + HELPER_SECRET_SIZE + 1, name, (size_t)nameLen);
    return n;
}

/* name recebe ate HELPER_MAX_NAME bytes + NUL. */
static inline int HelperDecodeHello(const uint8_t* buf, int len, uint8_t* secret, char* name, int* nameLen) {
    if (HelperPacketCommand(buf, len) != HELPER_CMD_HELLO) return 0;
    if (len < HELPER_HEADER_SIZE + HELPER_SECRET_SIZE + 1) return 0;
    const int nl = buf[HELPER_HEADER_SIZE + HELPER_SECRET_SIZE];
    if (nl > HELPER_MAX_NAME || len != HELPER_HEADER_SIZE + HELPER_SECRET_SIZE + 1 + nl) return 0;
    memcpy(secret, buf + HELPER_HEADER_SIZE, HELPER_SECRET_SIZE);
    memcpy(name, buf + HELPER_HEADER_SIZE + HELPER_SECRET_SIZE + 1, (size_t)nl);
    name[nl] = 0;
    *nameLen = nl;
    return 1;
}

static inline int HelperEncodeHelloAck(uint8_t* buf, int cap, uint8_t result, const char* name, int nameLen) {
    if (nameLen < 0 || nameLen > HELPER_MAX_NAME) return 0;
    const int n = HelperBegin(buf, cap, HELPER_CMD_HELLO_ACK, 2 + nameLen);
    if (!n) return 0;
    buf[HELPER_HEADER_SIZE] = result;
    buf[HELPER_HEADER_SIZE + 1] = (uint8_t)nameLen;
    if (nameLen) memcpy(buf + HELPER_HEADER_SIZE + 2, name, (size_t)nameLen);
    return n;
}

static inline int HelperDecodeHelloAck(const uint8_t* buf, int len, uint8_t* result, char* name, int* nameLen) {
    if (HelperPacketCommand(buf, len) != HELPER_CMD_HELLO_ACK || len < HELPER_HEADER_SIZE + 2) return 0;
    const int nl = buf[HELPER_HEADER_SIZE + 1];
    if (nl > HELPER_MAX_NAME || len != HELPER_HEADER_SIZE + 2 + nl) return 0;
    *result = buf[HELPER_HEADER_SIZE];
    memcpy(name, buf + HELPER_HEADER_SIZE + 2, (size_t)nl);
    name[nl] = 0;
    *nameLen = nl;
    return 1;
}

static inline int HelperEncodeGetSkills(uint8_t* buf, int cap) {
    return HelperBegin(buf, cap, HELPER_CMD_GET_SKILLS, 0);
}

static inline int HelperEncodeSkills(uint8_t* buf, int cap, const HelperSkill* skills, int count) {
    if (count < 0 || count > HELPER_MAX_SKILLS) return 0;
    const int n = HelperBegin(buf, cap, HELPER_CMD_SKILLS, 2 + count * HELPER_SKILL_WIRE_SIZE);
    if (!n) return 0;
    HelperPut16(buf + HELPER_HEADER_SIZE, (uint16_t)count);
    uint8_t* p = buf + HELPER_HEADER_SIZE + 2;
    for (int i = 0; i < count; ++i, p += HELPER_SKILL_WIRE_SIZE) {
        HelperPut16(p, skills[i].id);
        p[2] = skills[i].level;
        HelperPut16(p + 3, skills[i].slot);
    }
    return n;
}

static inline int HelperDecodeSkills(const uint8_t* buf, int len, HelperSkill* out, int cap, int* count) {
    if (HelperPacketCommand(buf, len) != HELPER_CMD_SKILLS || len < HELPER_HEADER_SIZE + 2) return 0;
    const int c = HelperGet16(buf + HELPER_HEADER_SIZE);
    if (c > HELPER_MAX_SKILLS || len != HELPER_HEADER_SIZE + 2 + c * HELPER_SKILL_WIRE_SIZE || c > cap) return 0;
    const uint8_t* p = buf + HELPER_HEADER_SIZE + 2;
    for (int i = 0; i < c; ++i, p += HELPER_SKILL_WIRE_SIZE) {
        out[i].id = HelperGet16(p);
        out[i].level = p[2];
        out[i].slot = HelperGet16(p + 3);
    }
    *count = c;
    return 1;
}

/* SET_ROTATION: UInt8 attackCount, attackCount x {UInt16 id, UInt16 intervalSec},
                 UInt8 buffCount,   buffCount   x {UInt16 id, UInt16 intervalSec}. */
static inline int HelperEncodeSetRotation(uint8_t* buf, int cap, const HelperRotationItem* attacks, int attackCount,
                                          const HelperRotationItem* buffs, int buffCount) {
    if (attackCount < 0 || attackCount > HELPER_ROTATION_MAX_ATTACKS) return 0;
    if (buffCount < 0 || buffCount > HELPER_ROTATION_MAX_BUFFS) return 0;
    const int n = HelperBegin(buf, cap, HELPER_CMD_SET_ROTATION,
                              2 + (attackCount + buffCount) * HELPER_ROTATION_ITEM_WIRE_SIZE);
    if (!n) return 0;
    uint8_t* p = buf + HELPER_HEADER_SIZE;
    *p++ = (uint8_t)attackCount;
    for (int i = 0; i < attackCount; ++i, p += 4) { HelperPut16(p, attacks[i].id); HelperPut16(p + 2, attacks[i].intervalSec); }
    *p++ = (uint8_t)buffCount;
    for (int i = 0; i < buffCount; ++i, p += 4) { HelperPut16(p, buffs[i].id); HelperPut16(p + 2, buffs[i].intervalSec); }
    return n;
}

static inline int HelperDecodeSetRotation(const uint8_t* buf, int len, HelperRotationItem* attacks, int* attackCount,
                                          HelperRotationItem* buffs, int* buffCount) {
    if (HelperPacketCommand(buf, len) != HELPER_CMD_SET_ROTATION || len < HELPER_HEADER_SIZE + 2) return 0;
    const uint8_t* p = buf + HELPER_HEADER_SIZE;
    const uint8_t* end = buf + len;
    const int na = *p++;
    if (na > HELPER_ROTATION_MAX_ATTACKS || p + na * 4 + 1 > end) return 0;
    for (int i = 0; i < na; ++i, p += 4) { attacks[i].id = HelperGet16(p); attacks[i].intervalSec = HelperGet16(p + 2); }
    const int nb = *p++;
    if (nb > HELPER_ROTATION_MAX_BUFFS || p + nb * 4 != end) return 0;
    for (int i = 0; i < nb; ++i, p += 4) { buffs[i].id = HelperGet16(p); buffs[i].intervalSec = HelperGet16(p + 2); }
    *attackCount = na;
    *buffCount = nb;
    return 1;
}

static inline int HelperEncodeRotationAck(uint8_t* buf, int cap, uint8_t result) {
    const int n = HelperBegin(buf, cap, HELPER_CMD_ROTATION_ACK, 1);
    if (n) buf[HELPER_HEADER_SIZE] = result;
    return n;
}

static inline int HelperDecodeRotationAck(const uint8_t* buf, int len, uint8_t* result) {
    if (HelperPacketCommand(buf, len) != HELPER_CMD_ROTATION_ACK || len != HELPER_HEADER_SIZE + 1) return 0;
    *result = buf[HELPER_HEADER_SIZE];
    return 1;
}

/* SET_ENABLED: UInt8 feature, UInt8 enabled.  ENABLED_ACK: UInt8 feature, UInt8 result. */
static inline int HelperEncodeSetEnabled(uint8_t* buf, int cap, uint8_t feature, uint8_t enabled) {
    const int n = HelperBegin(buf, cap, HELPER_CMD_SET_ENABLED, 2);
    if (n) { buf[HELPER_HEADER_SIZE] = feature; buf[HELPER_HEADER_SIZE + 1] = enabled ? 1 : 0; }
    return n;
}

static inline int HelperDecodeSetEnabled(const uint8_t* buf, int len, uint8_t* feature, uint8_t* enabled) {
    if (HelperPacketCommand(buf, len) != HELPER_CMD_SET_ENABLED || len != HELPER_HEADER_SIZE + 2) return 0;
    *feature = buf[HELPER_HEADER_SIZE];
    *enabled = buf[HELPER_HEADER_SIZE + 1];
    return 1;
}

static inline int HelperEncodeEnabledAck(uint8_t* buf, int cap, uint8_t feature, uint8_t result) {
    const int n = HelperBegin(buf, cap, HELPER_CMD_ENABLED_ACK, 2);
    if (n) { buf[HELPER_HEADER_SIZE] = feature; buf[HELPER_HEADER_SIZE + 1] = result; }
    return n;
}

static inline int HelperDecodeEnabledAck(const uint8_t* buf, int len, uint8_t* feature, uint8_t* result) {
    if (HelperPacketCommand(buf, len) != HELPER_CMD_ENABLED_ACK || len != HELPER_HEADER_SIZE + 2) return 0;
    *feature = buf[HELPER_HEADER_SIZE];
    *result = buf[HELPER_HEADER_SIZE + 1];
    return 1;
}

/* Barra de atalhos do personagem (posicao -> indice da skill na lista de skills). */
#define HELPER_MAX_QUICKSLOTS 296
#define HELPER_QUICKSLOT_WIRE_SIZE 4

typedef struct {
    uint16_t position;   /* posicao na barra (fileira inferior 0..11, Ctrl 48..59, Alt 288..299) */
    uint16_t skillSlot;  /* indice da skill na lista do personagem (HelperSkill.slot) */
} HelperQuickslot;

static inline int HelperEncodeGetQuickslots(uint8_t* buf, int cap) {
    return HelperBegin(buf, cap, HELPER_CMD_GET_QUICKSLOTS, 0);
}

static inline int HelperEncodeQuickslots(uint8_t* buf, int cap, const HelperQuickslot* slots, int count) {
    if (count < 0 || count > HELPER_MAX_QUICKSLOTS) return 0;
    const int n = HelperBegin(buf, cap, HELPER_CMD_QUICKSLOTS, 2 + count * HELPER_QUICKSLOT_WIRE_SIZE);
    if (!n) return 0;
    HelperPut16(buf + HELPER_HEADER_SIZE, (uint16_t)count);
    uint8_t* p = buf + HELPER_HEADER_SIZE + 2;
    for (int i = 0; i < count; ++i, p += 4) { HelperPut16(p, slots[i].position); HelperPut16(p + 2, slots[i].skillSlot); }
    return n;
}

static inline int HelperDecodeQuickslots(const uint8_t* buf, int len, HelperQuickslot* out, int cap, int* count) {
    if (HelperPacketCommand(buf, len) != HELPER_CMD_QUICKSLOTS || len < HELPER_HEADER_SIZE + 2) return 0;
    const int c = HelperGet16(buf + HELPER_HEADER_SIZE);
    if (c > HELPER_MAX_QUICKSLOTS || c > cap || len != HELPER_HEADER_SIZE + 2 + c * HELPER_QUICKSLOT_WIRE_SIZE) return 0;
    const uint8_t* p = buf + HELPER_HEADER_SIZE + 2;
    for (int i = 0; i < c; ++i, p += 4) { out[i].position = HelperGet16(p); out[i].skillSlot = HelperGet16(p + 2); }
    *count = c;
    return 1;
}
