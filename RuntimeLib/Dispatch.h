#pragma once
#include "Base.h"
#include "Constants.h"
#include "Item.h"

EXTERN_C_BEGIN

/* Despacho de pets (EP42). Regras do Dispatch.xml do cliente; a analise esta em docs/despacho/README.md. */
#define RUNTIME_DISPATCH_MAP_COUNT 13
#define RUNTIME_DISPATCH_MAX_GRADE 20
#define RUNTIME_DISPATCH_CRYSTAL_COUNT 6
#define RUNTIME_DISPATCH_CONDITION_COUNT 5
#define RUNTIME_DISPATCH_MAX_PETS 5
#define RUNTIME_DISPATCH_MAX_MISSIONS 70      /* soma de MissionCount dos 13 mapas */
#define RUNTIME_DISPATCH_MAX_RESTS 160        /* o cliente tem 129 pets */
#define RUNTIME_DISPATCH_BASE_RUNNING 2       /* a pesquisa 0.3 do laboratorio soma ate 5 */
#define RUNTIME_DISPATCH_LAB_CATEGORY_COUNT 3
#define RUNTIME_DISPATCH_LAB_SLOT_COUNT 39    /* maior categoria */
#define RUNTIME_DISPATCH_MAX_RESEARCHES 4
#define RUNTIME_DISPATCH_SUPPORT_PETS_PER_CATEGORY 6
#define RUNTIME_DISPATCH_MAX_SUPPORT_PETS (RUNTIME_DISPATCH_LAB_CATEGORY_COUNT * RUNTIME_DISPATCH_SUPPORT_PETS_PER_CATEGORY)
#define RUNTIME_DISPATCH_RESEARCH_SCALE 60    /* o progresso e guardado em pontos x 60: a taxa e por minuto e o tempo em segundos */
#define RUNTIME_DISPATCH_MAX_CATALOG 512
#define RUNTIME_DISPATCH_BUFF_EASE 0          /* conveniencia: o efeito e todo do cliente */
#define RUNTIME_DISPATCH_BUFF_STAT 1          /* atributos */
#define RUNTIME_DISPATCH_BUFF_COUNT 2
#define RUNTIME_DISPATCH_POTION_SLOT_COUNT 4
#define RUNTIME_DISPATCH_DAY_OFFSET 10800     /* o dia vira a meia-noite de Sao Paulo (UTC-3) */
#define RUNTIME_DISPATCH_SHOP_TAB_COUNT 6
#define RUNTIME_DISPATCH_SHOP_COST_COUNT 2
#define RUNTIME_DISPATCH_SHOP_MAX_OFFERS 128
#define RUNTIME_DISPATCH_SHOP_MAX_QUANTITY 50 /* por compra; limite do pacote 3099 */
#define RUNTIME_DISPATCH_SHOP_LAB_CATEGORY 2  /* categoria do laboratorio que libera as ofertas */

/* Resultado (i32 +6 dos S2C 3070 a 3073); o cliente mostra a mensagem em 0x14011F6F4 */
enum {
    RUNTIME_DISPATCH_SUCCESS = 0,
    RUNTIME_DISPATCH_NOT_ENOUGH_ALZ = 2,
    RUNTIME_DISPATCH_NOT_ENOUGH_CRYSTALS = 3, /* so no 3083 */
    RUNTIME_DISPATCH_FAILED = 4,         /* "Nao e possivel despachar." */
    RUNTIME_DISPATCH_PET_NOT_OWNED = 6,
    RUNTIME_DISPATCH_NO_MISSION = 7,
    RUNTIME_DISPATCH_MAP_LOCKED = 9,
    RUNTIME_DISPATCH_INVALID = 10,
    RUNTIME_DISPATCH_CONDITIONS = 11,
    RUNTIME_DISPATCH_PET_UNAVAILABLE = 12,
    RUNTIME_DISPATCH_NOT_FINISHED = 18,
};

struct _RTDispatchCondition {
    Int32 Value1;
    Int32 Value2;
};

struct _RTDispatchMission {
    UInt8 Map;
    UInt8 Slot;
    UInt8 Grade;
    UInt8 Type;
    UInt8 TimeIndex;
    UInt8 ConditionMask; /* bit i = a missao tem a condicao i; a 0 e a obrigatoria */
    struct _RTDispatchCondition Conditions[RUNTIME_DISPATCH_CONDITION_COUNT];
    UInt32 Pets[RUNTIME_DISPATCH_MAX_PETS];
    Int64 EndTime;     /* epoch (s); 0 = nao enviada */
    Int64 RestEndTime;
};

struct _RTDispatchRest {
    UInt32 Pet;
    Int64 EndTime;
};

struct _RTDispatchResearch {
    UInt8 Category;
    UInt8 Slot;
    Bool ReadyNotified; /* nao vai para o banco: o cliente ja sabe que terminou */
    Int64 Progress;     /* pontos x RUNTIME_DISPATCH_RESEARCH_SCALE, contados ate UpdateTime */
    Int64 UpdateTime;
};

struct _RTDispatchSupportPet {
    UInt8 Category;
    UInt32 Pet;
};

/* Item da loja de troca. Uma unidade comprada = um slot com Item e Options */
struct _RTDispatchOffer {
    Int32 ID;    /* identifica a compra no banco; nao muda quando a lista e reordenada */
    UInt8 Tab;
    UInt16 Slot; /* posicao na aba */
    UInt64 Item;
    UInt64 Options;
    Int32 CostTypes[RUNTIME_DISPATCH_SHOP_COST_COUNT]; /* 0 = sem segunda moeda */
    Int64 Prices[RUNTIME_DISPATCH_SHOP_COST_COUNT];
    Int32 Limit; /* 0 = sem limite */
    Int32 LabSlot;
    Int32 LabLevel;
    Int32 Grade;
};

/* So as ofertas com limite */
struct _RTDispatchPurchase {
    Int32 OfferID;
    Int32 Bought;
    Int64 ResetTime; /* epoch (s) em que a contagem zera; 0 = nunca */
};

struct _RTDispatchInfo {
    Bool Loaded;
    UInt64 Revision;
    Int32 Grade;
    Int64 Exp; /* dentro do grau atual */
    Int32 Crystals[RUNTIME_DISPATCH_CRYSTAL_COUNT];
    Int32 RefreshCount;
    Int64 RefreshDay;
    Int32 MissionCount;
    struct _RTDispatchMission Missions[RUNTIME_DISPATCH_MAX_MISSIONS];
    Int32 RestCount;
    struct _RTDispatchRest Rests[RUNTIME_DISPATCH_MAX_RESTS];
    UInt8 LabLevels[RUNTIME_DISPATCH_LAB_CATEGORY_COUNT][RUNTIME_DISPATCH_LAB_SLOT_COUNT];
    Int32 ResearchCount; /* em andamento e prontas ainda nao concluidas */
    struct _RTDispatchResearch Researches[RUNTIME_DISPATCH_MAX_RESEARCHES];
    Int32 SupportPetCount;
    struct _RTDispatchSupportPet SupportPets[RUNTIME_DISPATCH_MAX_SUPPORT_PETS];
    Int64 ResearchCheckTime;  /* avisos de progresso ao cliente; nao vao para o banco */
    Int64 ResearchNotifyTime;
    Int64 BuffEndTimes[RUNTIME_DISPATCH_BUFF_COUNT]; /* epoch (s); 0 = nunca comprado */
    Bool BuffAutoRenew[RUNTIME_DISPATCH_BUFF_COUNT]; /* so guardado: quem renova e o cliente, com outro 3083 */
    Int32 PotionItems[RUNTIME_DISPATCH_POTION_SLOT_COUNT];
    Bool StatBuffActive; /* nao vai para o banco: o buff de atributos entra na conta dos atributos */
    Int32 ShopPurchaseCount;
    struct _RTDispatchPurchase ShopPurchases[RUNTIME_DISPATCH_SHOP_MAX_OFFERS];
    Int64 ShopResetNotices[RUNTIME_DISPATCH_SHOP_TAB_COUNT]; /* nao vai para o banco: hora do proximo aviso 3100; 0 = nao avisar */
};

struct _RTDispatchReward {
    Int64 Exp;
    Int32 Crystals[RUNTIME_DISPATCH_CRYSTAL_COUNT];
    struct _RTItemSlot Item; /* conteudo final do slot; zerado = sem item */
    struct _RTDispatchMission NewMission;
};

/* Devolve um bilhete em [0, Bound); o WorldSvr usa RAND_bytes */
typedef Bool (*RTDispatchDraw)(Void* Context, UInt32 Bound, UInt32* Ticket);

/* O que o sorteio das missoes precisa: os pets que existem (condicao 2) e a fonte de bilhetes */
struct _RTDispatchSource {
    const UInt32* Pets;
    Int32 PetCount;
    RTDispatchDraw Draw;
    Void* Context;
};

Void RTDispatchReset(struct _RTDispatchInfo* Info);
Bool RTDispatchValidate(const struct _RTDispatchInfo* Info);
/* Zera o contador de renovacoes na virada do dia e tira os descansos vencidos */
Void RTDispatchUpdateTime(struct _RTDispatchInfo* Info, Int64 NowSeconds);
/* Completa as missoes dos mapas abertos. false = o sorteio falhou */
Bool RTDispatchFill(struct _RTDispatchInfo* Info, const struct _RTDispatchSource* Source);
UInt64 RTDispatchRefreshCost(const struct _RTDispatchInfo* Info);

/* As acoes mudam Info e Inventory so em copias de quem chama: com resultado diferente de 0, descarte as copias */
UInt32 RTDispatchRefresh(struct _RTDispatchInfo* Info, Int32 Map, const struct _RTDispatchSource* Source);
UInt32 RTDispatchSend(RTRuntimeRef Runtime, struct _RTDispatchInfo* Info, Int32 Map, Int32 Slot,
    const UInt32 Pets[RUNTIME_DISPATCH_MAX_PETS], Int64 NowSeconds);
UInt32 RTDispatchCancel(struct _RTDispatchInfo* Info, Int32 Map, Int32 Slot, Int64 NowSeconds);
UInt32 RTDispatchCollect(RTRuntimeRef Runtime, struct _RTDispatchInfo* Info, RTCharacterInventoryInfoRef Inventory,
    Int32 Map, Int32 Slot, UInt16 InventorySlot, Int64 NowSeconds, const struct _RTDispatchSource* Source,
    struct _RTDispatchReward* Reward);
/* false = em despacho, descansando ou no apoio do laboratorio */
Bool RTDispatchPetIsFree(const struct _RTDispatchInfo* Info, UInt32 Pet, Int64 NowSeconds);

/* Laboratorio (DispatchLab.c). Valem as mesmas regras de copia das acoes acima. */
Int32 RTDispatchLabForceCode(const struct _RTDispatchInfo* Info, Int32 ForceCode);
Int32 RTDispatchLabService(const struct _RTDispatchInfo* Info, Int32 Service);
Bool RTDispatchLabValidate(const struct _RTDispatchInfo* Info);
Void RTDispatchLabUpdateTime(struct _RTDispatchInfo* Info, Int64 NowSeconds);
Int64 RTDispatchResearchCost(const struct _RTDispatchInfo* Info, Int32 Index);
Int64 RTDispatchResearchPoints(const struct _RTDispatchInfo* Info, Int32 Index, Int64 NowSeconds);
UInt32 RTDispatchResearchStart(RTRuntimeRef Runtime, struct _RTDispatchInfo* Info, RTCharacterInventoryInfoRef Inventory,
    Int32 Category, Int32 Slot, const UInt16* InventorySlots, Int32 InventorySlotCount, Int64 NowSeconds, Bool* UsedItems);
UInt32 RTDispatchResearchCancel(struct _RTDispatchInfo* Info, Int32 Category, Int32 Slot);
/* As missoes de um mapa que abriu entram no fim de Info->Missions */
UInt32 RTDispatchResearchComplete(struct _RTDispatchInfo* Info, Int32 Category, Int32 Slot, Int64 NowSeconds,
    const struct _RTDispatchSource* Source);
/* Pontos por unidade da Areia de Pontos; 0 = outro item */
Int32 RTDispatchTimeItemPoints(UInt32 ItemID);
UInt32 RTDispatchResearchAddItems(RTRuntimeRef Runtime, struct _RTDispatchInfo* Info, RTCharacterInventoryInfoRef Inventory,
    Int32 Category, Int32 Slot, UInt32 ItemID, Int32 Quantity, const UInt16* InventorySlots, Int32 InventorySlotCount, Int64 NowSeconds);
Bool RTDispatchIsSupportPet(const struct _RTDispatchInfo* Info, UInt32 Pet);
UInt32 RTDispatchSupportPetAdd(struct _RTDispatchInfo* Info, Int32 Category, UInt32 Pet, Int64 NowSeconds);
UInt32 RTDispatchSupportPetRemove(struct _RTDispatchInfo* Info, Int32 Category, UInt32 Pet, Int64 NowSeconds);

/* Buffs (DispatchBuff.c). Valem as mesmas regras de copia das acoes acima. */
Bool RTDispatchBuffValidate(const struct _RTDispatchInfo* Info);
/* Atualiza StatBuffActive; quem chama recalcula os atributos se ele mudou */
Void RTDispatchBuffUpdateTime(struct _RTDispatchInfo* Info, Int64 NowSeconds);
UInt32 RTDispatchBuffBuy(struct _RTDispatchInfo* Info, Int32 Kind, Int64 NowSeconds);
UInt32 RTDispatchBuffSetAutoRenew(struct _RTDispatchInfo* Info, Int32 Kind, Bool Enabled);
/* ItemID 0 = esvaziar o slot */
UInt32 RTDispatchBuffSetPotion(RTRuntimeRef Runtime, struct _RTDispatchInfo* Info, Int32 Slot, Int32 ItemID);
Void RTDispatchStatBuffApply(const struct _RTDispatchInfo* Info, Int32* AttributeValues);

/* Gasta Count unidades do item nos slots pedidos (DispatchLab.c). false = faltou; Inventory pode ter mudado */
Bool RTDispatchTakeItems(RTRuntimeRef Runtime, RTCharacterInventoryInfoRef Inventory, UInt32 ItemID, Int64 Count,
    const UInt16* InventorySlots, Int32 InventorySlotCount);

/* Loja de troca (DispatchShop.c). Valem as mesmas regras de copia das acoes acima. */
Bool RTDispatchShopOfferIsValid(const struct _RTDispatchOffer* Offer);
Bool RTDispatchShopValidate(const struct _RTDispatchInfo* Info);
/* Tira as contagens que ja zeraram */
Void RTDispatchShopUpdateTime(struct _RTDispatchInfo* Info, Int64 NowSeconds);
/* Epoch (s) em que os limites da aba zeram; 0 = nunca */
Int64 RTDispatchShopNextReset(Int32 Tab, Int64 NowSeconds);
Int32 RTDispatchShopBought(const struct _RTDispatchInfo* Info, Int32 OfferID, Int64 NowSeconds);
/* Destinations tem Quantity slots. AlzCost sai com o Alz que quem chama desconta depois de gravar */
UInt32 RTDispatchShopBuy(RTRuntimeRef Runtime, struct _RTDispatchInfo* Info, RTCharacterInventoryInfoRef Inventory,
    const struct _RTDispatchOffer* Offer, Int32 Quantity, const UInt16* CostSlots, Int32 CostSlotCount, const UInt16* Destinations,
    UInt64 Alz, Int64 NowSeconds, UInt64* AlzCost);

EXTERN_C_END
