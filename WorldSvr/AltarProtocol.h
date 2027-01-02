#pragma once
#include "StellarProtocol.h"
#include "RuntimeLib/Altar.h"

/* Pacotes do Altar Interior (EP42); layouts em docs/altar/README.md. */
#define ALTAR_OPCODE_LEVEL_UP 3090
#define ALTAR_OPCODE_INSERT_ORB 3091
#define ALTAR_OPCODE_SUMMON 3092
#define ALTAR_OPCODE_SET_MAIN_PILGRIM 3093
#define ALTAR_OPCODE_GIVE_GIFT 3095
#define ALTAR_OPCODE_REGISTER_MATERIAL 3097

#define ALTAR_STATE_RESPONSE_SIZE 75   /* 3091 e 3093 */
#define ALTAR_OBJECT_RESPONSE_SIZE 97  /* 3090 e 3097 */
#define ALTAR_GIFT_RESPONSE_SIZE 120   /* 3095 */
#define ALTAR_SUMMON_RESPONSE_SIZE 315 /* 3092 */
#define ALTAR_PILGRIM_RECORD_SIZE 20

/* Login (S2C 142): offsets lidos em 0x14088D5A8 */
#define ALTAR_INITIALIZE_CONDITION 12687
#define ALTAR_INITIALIZE_OBJECTS 12700
#define ALTAR_INITIALIZE_ORBS 12810
#define ALTAR_INITIALIZE_MAIN_PILGRIM 12862
#define ALTAR_INITIALIZE_PILGRIM_COUNT 12866
/* Valor inicial do proprio cliente (0x140033344). Com 0 e a quest 3666 feita, o icone do HUD (0x14003D7C8) fica sem imagem. */
#define ALTAR_DEFAULT_MAIN_PILGRIM 1

/* u8 condicao, i32 pontos, u64 hora (13 bytes); leitor 0x140047178 */
static inline void AltarWriteCondition(uint8_t* p, const struct _RTAltarInfo* info) {
    p[0] = (uint8_t)RTAltarCondition(info);
    StellarWrite32(p + 1, (uint32_t)info->ConditionPoints);
    StellarWrite64(p + 5, (uint64_t)info->ConditionTime);
}

/* 4 x (u8 orbe, i32 pontos, u64 hora) */
static inline void AltarWriteOrbs(uint8_t* p, const struct _RTAltarInfo* info) {
    for (uint32_t i = 0; i < RUNTIME_ALTAR_ORB_COUNT; i++, p += 13) {
        p[0] = (uint8_t)(i + 1);
        StellarWrite32(p + 1, (uint32_t)info->OrbPoints[i]);
        StellarWrite64(p + 5, (uint64_t)info->OrbTimes[i]);
    }
}

/* 20 bytes (leitor 0x1400485D4): i32 id (0), u8 rank (4), i32 EXP (5), i32 pergunta do quiz (9), u16 consultas (13),
 * i32 pedido de presente (15), u8 presentes do dia (19). As consultas ficam em 0 enquanto o quiz (3094) nao existe no servidor:
 * com um valor maior, o cliente abriria o quiz sem pergunta. */
static inline void AltarWritePilgrim(uint8_t* p, const struct _RTAltarInfo* info, int32_t pilgrim) {
    memset(p, 0, ALTAR_PILGRIM_RECORD_SIZE);
    if (pilgrim < 1 || pilgrim > RUNTIME_ALTAR_PILGRIM_COUNT) return;
    StellarWrite32(p, (uint32_t)pilgrim);
    p[4] = (uint8_t)info->PilgrimRanks[pilgrim - 1];
    StellarWrite32(p + 5, (uint32_t)info->PilgrimExp[pilgrim - 1]);
}

static inline void AltarWriteInitialize(uint8_t* frame, const struct _RTAltarInfo* info) {
    AltarWriteCondition(frame + ALTAR_INITIALIZE_CONDITION, info);
    for (uint32_t i = 0; i < RUNTIME_ALTAR_OBJECT_COUNT; i++) {
        uint8_t* p = frame + ALTAR_INITIALIZE_OBJECTS + 22 * i;
        p[0] = (uint8_t)(i + 1);
        p[1] = (uint8_t)info->ObjectLevels[i];
        for (uint32_t m = 0; m < RUNTIME_ALTAR_MATERIAL_COUNT; m++) StellarWrite32(p + 2 + 4 * m, (uint32_t)info->Materials[i][m]);
    }
    AltarWriteOrbs(frame + ALTAR_INITIALIZE_ORBS, info);
    StellarWrite32(frame + ALTAR_INITIALIZE_MAIN_PILGRIM, info->MainPilgrim ? (uint32_t)info->MainPilgrim : ALTAR_DEFAULT_MAIN_PILGRIM);
}

/* Registros dos peregrinos que o personagem tem, no fim da area variavel do login. Devolve o novo tamanho. */
static inline uint32_t AltarWriteInitializePilgrims(uint8_t* frame, uint32_t length, uint32_t capacity, const struct _RTAltarInfo* info) {
    uint32_t count = 0;
    if (length > capacity || capacity - length < RUNTIME_ALTAR_PILGRIM_COUNT * ALTAR_PILGRIM_RECORD_SIZE) return length;
    for (int32_t pilgrim = 1; pilgrim <= RUNTIME_ALTAR_PILGRIM_COUNT; pilgrim++) {
        if (!info->PilgrimRanks[pilgrim - 1]) continue;
        AltarWritePilgrim(frame + length + ALTAR_PILGRIM_RECORD_SIZE * count, info, pilgrim);
        count++;
    }
    length += ALTAR_PILGRIM_RECORD_SIZE * count;
    StellarWrite32(frame + ALTAR_INITIALIZE_PILGRIM_COUNT, count);
    StellarWrite16(frame + 2, (uint16_t)length);
    return length;
}

/* O que cada acao devolve alem do estado do Altar */
struct _AltarOutcome {
    int32_t Summoned[RUNTIME_ALTAR_MAX_SUMMON];
    int32_t ExpGained;
    struct _RTItemSlot Prize;
};

struct _AltarRequest {
    uint32_t Object;  /* 3090, 3091 e 3097 */
    uint32_t Pilgrim; /* 3093 e 3095 */
    uint32_t Value;   /* 3091 e 3095: quantidade; 3092: invocacoes (1 ou 10); 3097: posicao do material (0 a 4) */
    uint16_t GiftSlot;
    uint32_t SlotCount; /* 3092: selos; 3095: slots livres para o premio */
    uint16_t Slots[RUNTIME_INVENTORY_TOTAL_SIZE];
    uint32_t GemSlotCount; /* 3092: item 3581 */
    uint16_t GemSlots[RUNTIME_INVENTORY_TOTAL_SIZE];
};

static inline uint32_t AltarResponseSize(uint16_t command) {
    switch (command) {
        case ALTAR_OPCODE_INSERT_ORB:
        case ALTAR_OPCODE_SET_MAIN_PILGRIM: return ALTAR_STATE_RESPONSE_SIZE;
        case ALTAR_OPCODE_SUMMON: return ALTAR_SUMMON_RESPONSE_SIZE;
        case ALTAR_OPCODE_GIVE_GIFT: return ALTAR_GIFT_RESPONSE_SIZE;
        default: return ALTAR_OBJECT_RESPONSE_SIZE;
    }
}

/* i32 resultado (6) e o estado (65 bytes), que o cliente aplica mesmo no erro, em:
 * 3090 e 3097: 32, depois de u8 objeto (10), u8 nivel (11), i32[5] materiais (12). 3091 e 3093: 10.
 * 3092: 10, seguido de i32[10] sorteados (75) e 10 registros de peregrino (115).
 * 3095: 55, depois de u8 reacao (10), i32 EXP ganha (11), registro (15), u64 premio (35), u64 opcoes (43).
 * data precisa de AltarResponseSize(command) bytes. */
static inline void AltarBuildResponse(uint8_t* data, uint16_t command, uint32_t result, const struct _AltarRequest* request,
    const struct _AltarOutcome* outcome, const struct _RTAltarInfo* info) {
    uint32_t size = AltarResponseSize(command), state = 10;
    memset(data, 0, size);
    StellarWrite16(data, 0xb7e2);
    StellarWrite16(data + 2, (uint16_t)size);
    StellarWrite16(data + 4, command);
    StellarWrite32(data + 6, result);
    if (command == ALTAR_OPCODE_LEVEL_UP || command == ALTAR_OPCODE_REGISTER_MATERIAL) {
        uint32_t object = request->Object;
        state = 32;
        if (object >= 1 && object <= RUNTIME_ALTAR_OBJECT_COUNT) {
            data[10] = (uint8_t)object;
            data[11] = (uint8_t)info->ObjectLevels[object - 1];
            for (uint32_t m = 0; m < RUNTIME_ALTAR_MATERIAL_COUNT; m++) StellarWrite32(data + 12 + 4 * m, (uint32_t)info->Materials[object - 1][m]);
        }
    } else if (command == ALTAR_OPCODE_SUMMON && result == RUNTIME_ALTAR_SUCCESS) {
        uint32_t records = 0, written = 0;
        for (uint32_t i = 0; i < RUNTIME_ALTAR_MAX_SUMMON; i++) {
            int32_t pilgrim = outcome->Summoned[i];
            StellarWrite32(data + 75 + 4 * i, (uint32_t)pilgrim);
            if (pilgrim < 1 || (written & (1u << pilgrim))) continue;
            written |= 1u << pilgrim;
            AltarWritePilgrim(data + 115 + ALTAR_PILGRIM_RECORD_SIZE * records++, info, pilgrim);
        }
    } else if (command == ALTAR_OPCODE_GIVE_GIFT) {
        state = 55;
        if (result == RUNTIME_ALTAR_SUCCESS) {
            data[10] = 1;
            StellarWrite32(data + 11, (uint32_t)outcome->ExpGained);
            AltarWritePilgrim(data + 15, info, (int32_t)request->Pilgrim);
            StellarWrite64(data + 35, outcome->Prize.Item.Serial);
            StellarWrite64(data + 43, outcome->Prize.ItemOptions);
        }
    }
    AltarWriteCondition(data + state, info);
    AltarWriteOrbs(data + state + 13, info);
}

static inline void AltarReadSlots(const uint8_t* p, uint32_t count, uint16_t* slots) {
    for (uint32_t i = 0; i < count; i++) slots[i] = StellarRead16(p + 2 * i);
}

/* 3090 (0x14003A900): u8 objeto.
 * 3091 (0x14003876C): u8 objeto, i32 quantidade, i32 n, u16[n] slots.
 * 3092 (0x140039744): u8 dez vezes, i32 n1, i32 n2, u16[n1] selos, u16[n2] item 3581.
 * 3093 (0x140054BB8): i32 peregrino.
 * 3095 (0x1400385E4): i32 peregrino, u16 slot do presente, i32 quantidade, i32 n, u16[n] slots livres para o premio.
 * 3097 (0x140038E64): u8 objeto, i32 material, i32 n, i32 n, u16[n] slots. */
static inline int AltarParseRequest(const void* data, size_t length, uint16_t command, struct _AltarRequest* request) {
    const uint8_t* b = data;
    size_t prefix;
    memset(request, 0, sizeof(*request));
    if (!b || length < 11 || StellarRead16(b + 2) != length || StellarRead16(b + 8) != command) return 0;
    switch (command) {
        case ALTAR_OPCODE_LEVEL_UP:
            request->Object = b[10];
            return length == 11;
        case ALTAR_OPCODE_SET_MAIN_PILGRIM:
            if (length != 14) return 0;
            request->Pilgrim = StellarRead32(b + 10);
            return 1;
        case ALTAR_OPCODE_SUMMON: {
            if (length < 19 || b[10] > 1) return 0;
            uint32_t seals = StellarRead32(b + 11), gems = StellarRead32(b + 15);
            if (seals > RUNTIME_INVENTORY_TOTAL_SIZE || gems > RUNTIME_INVENTORY_TOTAL_SIZE ||
                length != 19 + 2 * ((size_t)seals + gems)) return 0;
            request->Value = b[10] ? RUNTIME_ALTAR_MAX_SUMMON : 1;
            request->SlotCount = seals;
            request->GemSlotCount = gems;
            AltarReadSlots(b + 19, seals, request->Slots);
            AltarReadSlots(b + 19 + 2 * (size_t)seals, gems, request->GemSlots);
            return 1;
        }
        case ALTAR_OPCODE_GIVE_GIFT:
            prefix = 24;
            if (length < prefix) return 0;
            request->Pilgrim = StellarRead32(b + 10);
            request->GiftSlot = StellarRead16(b + 14);
            request->Value = StellarRead32(b + 16);
            break;
        case ALTAR_OPCODE_INSERT_ORB:
        case ALTAR_OPCODE_REGISTER_MATERIAL:
            prefix = command == ALTAR_OPCODE_REGISTER_MATERIAL ? 23 : 19;
            if (length < prefix) return 0;
            request->Object = b[10];
            request->Value = StellarRead32(b + 11);
            break;
        default:
            return 0;
    }
    uint32_t count = StellarRead32(b + prefix - 4);
    if (count > RUNTIME_INVENTORY_TOTAL_SIZE || length != prefix + 2 * (size_t)count) return 0;
    request->SlotCount = count;
    AltarReadSlots(b + prefix, count, request->Slots);
    return 1;
}
