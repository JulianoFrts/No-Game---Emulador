#pragma once
#include "StellarProtocol.h"
#include "RuntimeLib/Dispatch.h"

/* Pacotes do Despacho de pets (EP42); layouts em docs/despacho/README.md. */
#define DISPATCH_OPCODE_REFRESH 3070
#define DISPATCH_OPCODE_SEND 3071
#define DISPATCH_OPCODE_CANCEL 3072
#define DISPATCH_OPCODE_COLLECT 3073
#define DISPATCH_OPCODE_RESEARCH_START 3075
#define DISPATCH_OPCODE_RESEARCH_CANCEL 3076
#define DISPATCH_OPCODE_RESEARCH_READY 3077    /* so S2C */
#define DISPATCH_OPCODE_RESEARCH_COMPLETE 3078
#define DISPATCH_OPCODE_RESEARCH_PROGRESS 3079 /* so S2C */
#define DISPATCH_OPCODE_SUPPORT_ADD 3080
#define DISPATCH_OPCODE_SUPPORT_REMOVE 3081
#define DISPATCH_OPCODE_BUFF_BUY 3083
#define DISPATCH_OPCODE_BUFF_AUTO_RENEW 3085
#define DISPATCH_OPCODE_BUFF_POTION 3086
#define DISPATCH_OPCODE_NEW_MISSIONS 3087      /* so S2C */
#define DISPATCH_OPCODE_USE_ITEM 285

#define DISPATCH_MISSION_RECORD_SIZE 50
#define DISPATCH_RUNNING_RECORD_SIZE 38
#define DISPATCH_REST_RECORD_SIZE 12
#define DISPATCH_REFRESH_RESPONSE_HEADER 15
#define DISPATCH_COLLECT_RESPONSE_SIZE 122
#define DISPATCH_RESULT_RESPONSE_SIZE 10 /* 3071, 3072, laboratorio e buffs */
#define DISPATCH_NEW_MISSIONS_HEADER 10
#define DISPATCH_RESEARCH_READY_SIZE 11
#define DISPATCH_RESEARCH_PROGRESS_SIZE 19
#define DISPATCH_SUPPORT_RECORD_SIZE 5
#define DISPATCH_LAB_LEVEL_RECORD_SIZE 6
#define DISPATCH_RESEARCH_RECORD_SIZE 9
#define DISPATCH_MAX_RESPONSE_SIZE (DISPATCH_REFRESH_RESPONSE_HEADER + RUNTIME_DISPATCH_MAX_MISSIONS * DISPATCH_MISSION_RECORD_SIZE)

#define DISPATCH_OPCODE_SHOP_LIST 3098
#define DISPATCH_SHOP_TAB_SIZE 6
#define DISPATCH_SHOP_ITEM_SIZE 62
#define DISPATCH_SHOP_LIST_SIZE (10 + DISPATCH_SHOP_TAB_SIZE + DISPATCH_SHOP_ITEM_SIZE)
#define DISPATCH_SHOP_PLACEHOLDER_ITEM 33558499 /* Areia de Pontos (1.000p) */
#define DISPATCH_OPCODE_SHOP_BUY 3099
#define DISPATCH_OPCODE_SHOP_RESET 3100         /* so S2C */
#define DISPATCH_OPCODE_SHOP_STATUS 3101        /* so S2C */
#define DISPATCH_SHOP_BUY_SIZE 5444
#define DISPATCH_SHOP_BUY_MAX_COST_SLOTS 650
#define DISPATCH_SHOP_RESET_SIZE 16

/* Login (S2C 142): offsets lidos em 0x14011AC6C */
#define DISPATCH_INITIALIZE_GRADE 12592
#define DISPATCH_INITIALIZE_EXP 12596
#define DISPATCH_INITIALIZE_CRYSTALS 12604
#define DISPATCH_INITIALIZE_REFRESH_COUNT 12628
#define DISPATCH_INITIALIZE_MISSION_COUNT 12629
#define DISPATCH_INITIALIZE_RUNNING_COUNT 12633
#define DISPATCH_INITIALIZE_REST_COUNT 12637
#define DISPATCH_INITIALIZE_SUPPORT_COUNT 12641
#define DISPATCH_INITIALIZE_RESEARCH_COUNT 12645
#define DISPATCH_INITIALIZE_LAB_LEVEL_COUNT 12649
#define DISPATCH_INITIALIZE_STAT_BUFF 12653 /* i64 fim, u8 renovacao automatica */
#define DISPATCH_INITIALIZE_EASE_BUFF 12662
#define DISPATCH_INITIALIZE_POTIONS 12671   /* i32[4] itens */

/* u8 mapa, u8 slot, u8 grau, u8 tipo, u8 tempo e 5 x (u8 tipo da condicao, i32, i32). A condicao i so vale com o tipo i; 0xFF = nao ha. */
static inline void DispatchWriteMissionRecord(uint8_t* p, const struct _RTDispatchMission* mission) {
    memset(p, 0, DISPATCH_MISSION_RECORD_SIZE);
    p[0] = mission->Map;
    p[1] = mission->Slot;
    p[2] = mission->Grade;
    p[3] = mission->Type;
    p[4] = mission->TimeIndex;
    for (uint32_t i = 0; i < RUNTIME_DISPATCH_CONDITION_COUNT; i++) {
        uint8_t* c = p + 5 + 9 * i;
        c[0] = 0xFF;
        if (!(mission->ConditionMask & (1u << i))) continue;
        c[0] = (uint8_t)i;
        StellarWrite32(c + 1, (uint32_t)mission->Conditions[i].Value1);
        StellarWrite32(c + 5, (uint32_t)mission->Conditions[i].Value2);
    }
}

/* Campos fixos e registros do login: missoes, despachos em andamento, pets descansando, pets de apoio, niveis do laboratorio e pesquisas
 * em andamento, nessa ordem. Devolve o novo tamanho. */
static inline uint32_t DispatchWriteInitialize(uint8_t* frame, uint32_t length, uint32_t capacity, const struct _RTDispatchInfo* info) {
    uint32_t running = 0, levels = 0;
    for (int32_t i = 0; i < info->MissionCount; i++) if (info->Missions[i].EndTime) running++;
    for (uint32_t c = 0; c < RUNTIME_DISPATCH_LAB_CATEGORY_COUNT; c++) {
        for (uint32_t s = 0; s < RUNTIME_DISPATCH_LAB_SLOT_COUNT; s++) if (info->LabLevels[c][s]) levels++;
    }
    uint32_t bytes = DISPATCH_MISSION_RECORD_SIZE * (uint32_t)info->MissionCount + DISPATCH_RUNNING_RECORD_SIZE * running +
        DISPATCH_REST_RECORD_SIZE * (uint32_t)info->RestCount + DISPATCH_SUPPORT_RECORD_SIZE * (uint32_t)info->SupportPetCount +
        DISPATCH_LAB_LEVEL_RECORD_SIZE * levels + DISPATCH_RESEARCH_RECORD_SIZE * (uint32_t)info->ResearchCount;
    if (length > capacity || capacity - length < bytes) return length;

    StellarWrite32(frame + DISPATCH_INITIALIZE_GRADE, (uint32_t)info->Grade);
    StellarWrite64(frame + DISPATCH_INITIALIZE_EXP, (uint64_t)info->Exp);
    for (uint32_t i = 0; i < RUNTIME_DISPATCH_CRYSTAL_COUNT; i++) {
        StellarWrite32(frame + DISPATCH_INITIALIZE_CRYSTALS + 4 * i, (uint32_t)info->Crystals[i]);
    }
    frame[DISPATCH_INITIALIZE_REFRESH_COUNT] = (uint8_t)info->RefreshCount;
    StellarWrite32(frame + DISPATCH_INITIALIZE_MISSION_COUNT, (uint32_t)info->MissionCount);
    StellarWrite32(frame + DISPATCH_INITIALIZE_RUNNING_COUNT, running);
    StellarWrite32(frame + DISPATCH_INITIALIZE_REST_COUNT, (uint32_t)info->RestCount);
    StellarWrite32(frame + DISPATCH_INITIALIZE_SUPPORT_COUNT, (uint32_t)info->SupportPetCount);
    StellarWrite32(frame + DISPATCH_INITIALIZE_RESEARCH_COUNT, (uint32_t)info->ResearchCount);
    StellarWrite32(frame + DISPATCH_INITIALIZE_LAB_LEVEL_COUNT, levels);
    StellarWrite64(frame + DISPATCH_INITIALIZE_STAT_BUFF, (uint64_t)info->BuffEndTimes[RUNTIME_DISPATCH_BUFF_STAT]);
    frame[DISPATCH_INITIALIZE_STAT_BUFF + 8] = info->BuffAutoRenew[RUNTIME_DISPATCH_BUFF_STAT] ? 1 : 0;
    StellarWrite64(frame + DISPATCH_INITIALIZE_EASE_BUFF, (uint64_t)info->BuffEndTimes[RUNTIME_DISPATCH_BUFF_EASE]);
    frame[DISPATCH_INITIALIZE_EASE_BUFF + 8] = info->BuffAutoRenew[RUNTIME_DISPATCH_BUFF_EASE] ? 1 : 0;
    for (uint32_t i = 0; i < RUNTIME_DISPATCH_POTION_SLOT_COUNT; i++) {
        StellarWrite32(frame + DISPATCH_INITIALIZE_POTIONS + 4 * i, (uint32_t)info->PotionItems[i]);
    }

    uint8_t* p = frame + length;
    for (int32_t i = 0; i < info->MissionCount; i++, p += DISPATCH_MISSION_RECORD_SIZE) DispatchWriteMissionRecord(p, &info->Missions[i]);
    for (int32_t i = 0; i < info->MissionCount; i++) {
        const struct _RTDispatchMission* mission = &info->Missions[i];
        if (!mission->EndTime) continue;
        p[0] = mission->Map;
        p[1] = mission->Slot;
        for (uint32_t pet = 0; pet < RUNTIME_DISPATCH_MAX_PETS; pet++) StellarWrite32(p + 2 + 4 * pet, mission->Pets[pet]);
        StellarWrite64(p + 22, (uint64_t)mission->EndTime);
        StellarWrite64(p + 30, (uint64_t)mission->RestEndTime);
        p += DISPATCH_RUNNING_RECORD_SIZE;
    }
    for (int32_t i = 0; i < info->RestCount; i++, p += DISPATCH_REST_RECORD_SIZE) {
        StellarWrite32(p, info->Rests[i].Pet);
        StellarWrite64(p + 4, (uint64_t)info->Rests[i].EndTime);
    }
    for (int32_t i = 0; i < info->SupportPetCount; i++, p += DISPATCH_SUPPORT_RECORD_SIZE) {
        p[0] = info->SupportPets[i].Category;
        StellarWrite32(p + 1, info->SupportPets[i].Pet);
    }
    for (uint32_t c = 0; c < RUNTIME_DISPATCH_LAB_CATEGORY_COUNT; c++) {
        for (uint32_t s = 0; s < RUNTIME_DISPATCH_LAB_SLOT_COUNT; s++) {
            if (!info->LabLevels[c][s]) continue;
            p[0] = (uint8_t)c;
            StellarWrite32(p + 1, s);
            p[5] = info->LabLevels[c][s];
            p += DISPATCH_LAB_LEVEL_RECORD_SIZE;
        }
    }
    for (int32_t i = 0; i < info->ResearchCount; i++, p += DISPATCH_RESEARCH_RECORD_SIZE) {
        p[0] = info->Researches[i].Category;
        StellarWrite32(p + 1, info->Researches[i].Slot);
        StellarWrite32(p + 5, (uint32_t)(info->Researches[i].Progress / RUNTIME_DISPATCH_RESEARCH_SCALE));
    }
    length += bytes;
    StellarWrite16(frame + 2, (uint16_t)length);
    return length;
}

/* Loja de troca (S2C 3098, 0x14032DF3C): u16 abas (6), u16 itens (8), abas de 6 bytes {u16 id, u32} e itens de 62 bytes {u16 aba, u16 slot,
 * u64 item, u64 opcoes, u32 duracao, 2 x (i32 moeda, i64 preco), i32 limite, u8 e i32 pesquisa, u8 nivel dela, i32 grau}.
 * O cliente fecha ao abrir a loja sem nenhum item na aba 0 (0x140327A44). Sem ofertas carregadas, vai so a aba 0 com um item que exige um
 * grau acima do maximo: aparece bloqueado e nao pode ser comprado. */
static inline void DispatchBuildShopList(uint8_t data[DISPATCH_SHOP_LIST_SIZE]) {
    uint8_t* item = data + 10 + DISPATCH_SHOP_TAB_SIZE;
    memset(data, 0, DISPATCH_SHOP_LIST_SIZE);
    StellarWrite16(data, 0xb7e2);
    StellarWrite16(data + 2, DISPATCH_SHOP_LIST_SIZE);
    StellarWrite16(data + 4, DISPATCH_OPCODE_SHOP_LIST);
    StellarWrite16(data + 6, 1);
    StellarWrite16(data + 8, 1);
    StellarWrite64(item + 4, DISPATCH_SHOP_PLACEHOLDER_ITEM);
    StellarWrite32(item + 24, 3); /* primeira moeda da aba 0 no Dispatch.xml */
    StellarWrite64(item + 28, 1);
    StellarWrite32(item + 58, RUNTIME_DISPATCH_MAX_GRADE + 1);
}

/* Ofertas da aba */
static inline uint32_t DispatchCountShopTab(const struct _RTDispatchOffer* offers, int32_t count, uint32_t tab) {
    uint32_t found = 0;
    for (int32_t i = 0; i < count; i++) if (offers[i].Tab == tab) found++;
    return found;
}

static inline uint32_t DispatchShopOffersSize(const struct _RTDispatchOffer* offers, int32_t count) {
    uint32_t tabs = 0;
    for (uint32_t t = 0; t < RUNTIME_DISPATCH_SHOP_TAB_COUNT; t++) if (DispatchCountShopTab(offers, count, t)) tabs++;
    return 10 + DISPATCH_SHOP_TAB_SIZE * tabs + DISPATCH_SHOP_ITEM_SIZE * (uint32_t)count;
}

/* O mesmo 3098 com as ofertas. Aba sem oferta nao vai: o cliente le o primeiro item de toda aba recebida. O u32 da aba fica 0, porque o
 * cliente so o guarda. */
static inline void DispatchBuildShopOffers(uint8_t* data, const struct _RTDispatchOffer* offers, int32_t count) {
    const uint32_t size = DispatchShopOffersSize(offers, count);
    const uint32_t tabs = (size - 10 - DISPATCH_SHOP_ITEM_SIZE * (uint32_t)count) / DISPATCH_SHOP_TAB_SIZE;
    uint8_t* tab = data + 10;
    uint8_t* item = tab + DISPATCH_SHOP_TAB_SIZE * tabs;
    memset(data, 0, size);
    StellarWrite16(data, 0xb7e2);
    StellarWrite16(data + 2, (uint16_t)size);
    StellarWrite16(data + 4, DISPATCH_OPCODE_SHOP_LIST);
    StellarWrite16(data + 6, (uint16_t)tabs);
    StellarWrite16(data + 8, (uint16_t)count);
    for (uint32_t t = 0; t < RUNTIME_DISPATCH_SHOP_TAB_COUNT; t++) {
        if (!DispatchCountShopTab(offers, count, t)) continue;
        StellarWrite16(tab, (uint16_t)t);
        tab += DISPATCH_SHOP_TAB_SIZE;
        for (int32_t i = 0; i < count; i++) {
            const struct _RTDispatchOffer* offer = &offers[i];
            if (offer->Tab != t) continue;
            StellarWrite16(item, offer->Tab);
            StellarWrite16(item + 2, offer->Slot);
            StellarWrite64(item + 4, offer->Item);
            StellarWrite64(item + 12, offer->Options);
            for (uint32_t c = 0; c < RUNTIME_DISPATCH_SHOP_COST_COUNT; c++) {
                StellarWrite32(item + 24 + 12 * c, (uint32_t)offer->CostTypes[c]);
                StellarWrite64(item + 28 + 12 * c, (uint64_t)offer->Prices[c]);
            }
            StellarWrite32(item + 48, (uint32_t)offer->Limit);
            item[52] = offer->LabLevel ? RUNTIME_DISPATCH_SHOP_LAB_CATEGORY : 0;
            StellarWrite32(item + 53, offer->LabLevel ? (uint32_t)offer->LabSlot : 0);
            item[57] = (uint8_t)offer->LabLevel;
            StellarWrite32(item + 58, (uint32_t)offer->Grade);
            item += DISPATCH_SHOP_ITEM_SIZE;
        }
    }
}

/* 3101 (0x14032E200), depois do 3098: i32 abas que zeram (6), i32 ofertas ja compradas (10), {u16 aba, u64 hora} e {u16 aba, u16 slot,
 * u32 compradas}. Devolve o tamanho; com data = NULL, so calcula. */
static inline uint32_t DispatchBuildShopStatus(uint8_t* data, const struct _RTDispatchOffer* offers, int32_t count,
    const struct _RTDispatchInfo* info, int64_t now) {
    uint32_t resets = 0, purchases = 0, size = 14;
    for (uint32_t t = 0; t < RUNTIME_DISPATCH_SHOP_TAB_COUNT; t++) {
        const int64_t reset = RTDispatchShopNextReset((int32_t)t, now);
        if (!reset || !DispatchCountShopTab(offers, count, t)) continue;
        if (data) {
            StellarWrite16(data + size, (uint16_t)t);
            StellarWrite64(data + size + 2, (uint64_t)reset);
        }
        size += 10;
        resets++;
    }
    for (int32_t i = 0; i < count; i++) {
        const int32_t bought = offers[i].Limit ? RTDispatchShopBought(info, offers[i].ID, now) : 0;
        if (!bought) continue;
        if (data) {
            StellarWrite16(data + size, offers[i].Tab);
            StellarWrite16(data + size + 2, offers[i].Slot);
            StellarWrite32(data + size + 4, (uint32_t)bought);
        }
        size += 8;
        purchases++;
    }
    if (data) {
        StellarWrite16(data, 0xb7e2);
        StellarWrite16(data + 2, (uint16_t)size);
        StellarWrite16(data + 4, DISPATCH_OPCODE_SHOP_STATUS);
        StellarWrite32(data + 6, resets);
        StellarWrite32(data + 10, purchases);
    }
    return size;
}

/* 3100 (0x140329E80): u16 aba (6), u64 proxima hora (8); o cliente zera as compras da aba */
static inline void DispatchBuildShopReset(uint8_t data[DISPATCH_SHOP_RESET_SIZE], uint16_t tab, int64_t next) {
    StellarWrite16(data, 0xb7e2);
    StellarWrite16(data + 2, DISPATCH_SHOP_RESET_SIZE);
    StellarWrite16(data + 4, DISPATCH_OPCODE_SHOP_RESET);
    StellarWrite16(data + 6, tab);
    StellarWrite64(data + 8, (uint64_t)next);
}

struct _DispatchShopRequest {
    uint16_t Tab;
    uint16_t Slot;
    uint64_t Item;
    uint64_t Options;
    uint32_t Duration;
    int32_t Quantity;
    int32_t CostSlotCount;
    uint16_t CostSlots[DISPATCH_SHOP_BUY_MAX_COST_SLOTS]; /* os da primeira moeda e depois os da segunda */
    uint16_t Destinations[RUNTIME_DISPATCH_SHOP_MAX_QUANTITY];
};

/* 3099, sempre 5444 bytes: u16 aba (10), u16 slot (12), u64 item (14), u64 opcoes (22), u32 duracao (32), i32 quantidade (36), i32 slots de
 * custo (40), 650 x {i32 slot, i32 quantidade} (44) e 50 x i32 slot de destino (5244). Fora das contagens ha lixo de memoria. */
static inline int DispatchParseShopRequest(const void* data, size_t length, struct _DispatchShopRequest* request) {
    const uint8_t* b = data;
    memset(request, 0, sizeof(*request));
    if (!b || length != DISPATCH_SHOP_BUY_SIZE || StellarRead16(b + 2) != length || StellarRead16(b + 8) != DISPATCH_OPCODE_SHOP_BUY) return 0;
    const uint32_t quantity = StellarRead32(b + 36), count = StellarRead32(b + 40);
    if (quantity < 1 || quantity > RUNTIME_DISPATCH_SHOP_MAX_QUANTITY || count > DISPATCH_SHOP_BUY_MAX_COST_SLOTS) return 0;
    request->Tab = StellarRead16(b + 10);
    request->Slot = StellarRead16(b + 12);
    request->Item = StellarRead64(b + 14);
    request->Options = StellarRead64(b + 22);
    request->Duration = StellarRead32(b + 32);
    request->Quantity = (int32_t)quantity;
    request->CostSlotCount = (int32_t)count;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t slot = StellarRead32(b + 44 + 8 * i);
        if (slot >= RUNTIME_INVENTORY_TOTAL_SIZE) return 0;
        request->CostSlots[i] = (uint16_t)slot;
    }
    for (uint32_t i = 0; i < quantity; i++) {
        const uint32_t slot = StellarRead32(b + 5244 + 4 * i);
        if (slot >= RUNTIME_INVENTORY_TOTAL_SIZE) return 0;
        request->Destinations[i] = (uint16_t)slot;
    }
    return 1;
}

struct _DispatchRequest {
    uint8_t Map;                              /* no laboratorio, a categoria; em 3083 e 3085, o buff */
    uint8_t Slot;
    uint32_t Pets[RUNTIME_DISPATCH_MAX_PETS]; /* 3071; em 3080 e 3081, so o primeiro */
    uint16_t InventorySlot;                   /* 3073 */
    int32_t Quantity;                         /* 285 */
    uint8_t AutoRenew;                        /* 3085 */
    int32_t PotionItem;                       /* 3086 */
    int32_t InventorySlotCount;               /* 3075 e 285 */
    uint16_t InventorySlots[RUNTIME_INVENTORY_TOTAL_SIZE];
};

/* i32 quantidade de slots e os u16 deles, ate o fim do pacote */
static inline int DispatchParseInventorySlots(const uint8_t* b, size_t length, size_t offset, struct _DispatchRequest* request) {
    if (length < offset + 4) return 0;
    uint32_t count = StellarRead32(b + offset);
    if (count > RUNTIME_INVENTORY_TOTAL_SIZE || length != offset + 4 + 2 * (size_t)count) return 0;
    for (uint32_t i = 0; i < count; i++) request->InventorySlots[i] = StellarRead16(b + offset + 4 + 2 * i);
    request->InventorySlotCount = (int32_t)count;
    return 1;
}

/* Laboratorio: u8 categoria (10) e i32 slot (11) ou, em 3080 e 3081, i32 pet (11). 3075 tem ainda os slots dos itens do custo (15).
 * Areia de Pontos (285): u16 slot (10), u8 categoria (12), i32 slot (13), i32 quantidade (17) e os slots dos itens (21). */
static inline int DispatchParseLabRequest(const void* data, size_t length, uint16_t command, struct _DispatchRequest* request) {
    const uint8_t* b = data;
    const size_t start = command == DISPATCH_OPCODE_USE_ITEM ? 12 : 10;
    memset(request, 0, sizeof(*request));
    if (!b || length < start + 5 || StellarRead16(b + 2) != length || StellarRead16(b + 8) != command) return 0;
    const uint32_t value = StellarRead32(b + start + 1);
    request->Map = b[start];
    if (command == DISPATCH_OPCODE_SUPPORT_ADD || command == DISPATCH_OPCODE_SUPPORT_REMOVE) {
        request->Pets[0] = value;
        return length == 15;
    }
    if (value >= RUNTIME_DISPATCH_LAB_SLOT_COUNT) return 0;
    request->Slot = (uint8_t)value;
    if (command == DISPATCH_OPCODE_RESEARCH_START) return DispatchParseInventorySlots(b, length, 15, request);
    if (command == DISPATCH_OPCODE_USE_ITEM) {
        if (length < 21) return 0;
        request->Quantity = (int32_t)StellarRead32(b + 17);
        return DispatchParseInventorySlots(b, length, 21, request);
    }
    return length == 15;
}

/* 3077 (0x140312614): u8 categoria (6), i32 slot (7). 3079 (0x14031276C): os mesmos e i64 pontos (11). */
static inline uint32_t DispatchBuildResearchNotice(uint8_t data[DISPATCH_RESEARCH_PROGRESS_SIZE], uint16_t command,
    const struct _RTDispatchResearch* research, int64_t points) {
    const uint32_t size = command == DISPATCH_OPCODE_RESEARCH_READY ? DISPATCH_RESEARCH_READY_SIZE : DISPATCH_RESEARCH_PROGRESS_SIZE;
    memset(data, 0, size);
    StellarWrite16(data, 0xb7e2);
    StellarWrite16(data + 2, (uint16_t)size);
    StellarWrite16(data + 4, command);
    data[6] = research->Category;
    StellarWrite32(data + 7, research->Slot);
    if (command == DISPATCH_OPCODE_RESEARCH_PROGRESS) StellarWrite64(data + 11, (uint64_t)points);
    return size;
}

/* 3087: i32 quantidade (6) e missoes (10); mostra "Nova area de Despacho desbloqueada" */
static inline uint32_t DispatchNewMissionsSize(const struct _RTDispatchInfo* info, int32_t first) {
    return DISPATCH_NEW_MISSIONS_HEADER + DISPATCH_MISSION_RECORD_SIZE * (uint32_t)(info->MissionCount - first);
}

static inline void DispatchBuildNewMissions(uint8_t* data, const struct _RTDispatchInfo* info, int32_t first) {
    StellarWrite16(data, 0xb7e2);
    StellarWrite16(data + 2, (uint16_t)DispatchNewMissionsSize(info, first));
    StellarWrite16(data + 4, DISPATCH_OPCODE_NEW_MISSIONS);
    StellarWrite32(data + 6, (uint32_t)(info->MissionCount - first));
    for (int32_t i = first; i < info->MissionCount; i++) {
        DispatchWriteMissionRecord(data + DISPATCH_NEW_MISSIONS_HEADER + DISPATCH_MISSION_RECORD_SIZE * (i - first), &info->Missions[i]);
    }
}

/* 3083 (0x1403073B8): i32 buff (10). 3085 (0x140307644): i32 buff (10), u8 ligado (14). 3086 (0x140307550): u8 slot (10), i32 item (11). */
static inline int DispatchParseBuffRequest(const void* data, size_t length, uint16_t command, struct _DispatchRequest* request) {
    const uint8_t* b = data;
    memset(request, 0, sizeof(*request));
    if (!b || length != (command == DISPATCH_OPCODE_BUFF_BUY ? 14 : 15) || StellarRead16(b + 2) != length ||
        StellarRead16(b + 8) != command) return 0;
    if (command == DISPATCH_OPCODE_BUFF_POTION) {
        request->Slot = b[10];
        request->PotionItem = (int32_t)StellarRead32(b + 11);
        return 1;
    }
    if (StellarRead32(b + 10) >= RUNTIME_DISPATCH_BUFF_COUNT) return 0;
    request->Map = b[10];
    if (command == DISPATCH_OPCODE_BUFF_AUTO_RENEW) request->AutoRenew = b[14];
    return 1;
}

/* 3070 (0x1402FB43C): u8 mapa. 3071 (0x1402FC518): u8 mapa, u8 slot, u32[5] pets.
 * 3072 (0x1402FA930): u8 mapa, u8 slot. 3073 (0x1402FC418): u8 mapa, u8 slot, u16 slot do inventario. */
static inline int DispatchParseRequest(const void* data, size_t length, uint16_t command, struct _DispatchRequest* request) {
    const uint8_t* b = data;
    if (command >= DISPATCH_OPCODE_BUFF_BUY) return DispatchParseBuffRequest(data, length, command, request);
    if (command >= DISPATCH_OPCODE_RESEARCH_START) return DispatchParseLabRequest(data, length, command, request);
    size_t expected = command == DISPATCH_OPCODE_REFRESH ? 11 : command == DISPATCH_OPCODE_SEND ? 32 :
        command == DISPATCH_OPCODE_CANCEL ? 12 : command == DISPATCH_OPCODE_COLLECT ? 14 : 0;
    memset(request, 0, sizeof(*request));
    if (!b || !expected || length != expected || StellarRead16(b + 2) != length || StellarRead16(b + 8) != command) return 0;
    request->Map = b[10];
    if (command != DISPATCH_OPCODE_REFRESH) request->Slot = b[11];
    if (command == DISPATCH_OPCODE_SEND) {
        for (uint32_t i = 0; i < RUNTIME_DISPATCH_MAX_PETS; i++) request->Pets[i] = StellarRead32(b + 12 + 4 * i);
    }
    if (command == DISPATCH_OPCODE_COLLECT) request->InventorySlot = StellarRead16(b + 12);
    return 1;
}

static inline uint32_t DispatchCountMapMissions(const struct _RTDispatchInfo* info, uint8_t map) {
    uint32_t count = 0;
    for (int32_t i = 0; i < info->MissionCount; i++) if (info->Missions[i].Map == map) count++;
    return count;
}

static inline uint32_t DispatchResponseSize(uint16_t command, uint32_t result, const struct _DispatchRequest* request,
    const struct _RTDispatchInfo* info) {
    if (command == DISPATCH_OPCODE_COLLECT) return DISPATCH_COLLECT_RESPONSE_SIZE;
    if (command != DISPATCH_OPCODE_REFRESH) return DISPATCH_RESULT_RESPONSE_SIZE;
    return DISPATCH_REFRESH_RESPONSE_HEADER +
        (result == RUNTIME_DISPATCH_SUCCESS ? DISPATCH_MISSION_RECORD_SIZE * DispatchCountMapMissions(info, request->Map) : 0);
}

/* i32 resultado (6) e, no sucesso:
 * 3070 (0x1402FB9CC): u8 mapa (10), i32 quantidade (11), missoes (15). Vao todas as do mapa, tambem as em andamento, porque o cliente
 *      apaga as que tinha.
 * 3073 (0x1402F9A0C): u64 EXP (10), i32[6] cristais (18), slot do item (42), missao nova (72). */
static inline void DispatchBuildResponse(uint8_t* data, uint16_t command, uint32_t result, const struct _DispatchRequest* request,
    const struct _RTDispatchInfo* info, const struct _RTDispatchReward* reward) {
    uint32_t size = DispatchResponseSize(command, result, request, info);
    memset(data, 0, size);
    StellarWrite16(data, 0xb7e2);
    StellarWrite16(data + 2, (uint16_t)size);
    StellarWrite16(data + 4, command);
    StellarWrite32(data + 6, result);
    if (command == DISPATCH_OPCODE_REFRESH) data[10] = request->Map;
    if (result != RUNTIME_DISPATCH_SUCCESS) return;
    if (command == DISPATCH_OPCODE_REFRESH) {
        uint8_t* p = data + DISPATCH_REFRESH_RESPONSE_HEADER;
        StellarWrite32(data + 11, DispatchCountMapMissions(info, request->Map));
        for (int32_t i = 0; i < info->MissionCount; i++) {
            if (info->Missions[i].Map != request->Map) continue;
            DispatchWriteMissionRecord(p, &info->Missions[i]);
            p += DISPATCH_MISSION_RECORD_SIZE;
        }
    } else if (command == DISPATCH_OPCODE_COLLECT) {
        StellarWrite64(data + 10, (uint64_t)reward->Exp);
        for (uint32_t i = 0; i < RUNTIME_DISPATCH_CRYSTAL_COUNT; i++) StellarWrite32(data + 18 + 4 * i, (uint32_t)reward->Crystals[i]);
        StellarWrite64(data + 42, reward->Item.Item.Serial);
        StellarWrite64(data + 58, reward->Item.ItemOptions);
        StellarWrite16(data + 66, reward->Item.SlotIndex);
        StellarWrite32(data + 68, reward->Item.ItemDuration.Serial);
        DispatchWriteMissionRecord(data + 72, &reward->NewMission);
    }
}
