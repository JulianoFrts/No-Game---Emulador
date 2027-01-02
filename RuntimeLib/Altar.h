#pragma once
#include "Base.h"
#include "Constants.h"
#include "Item.h"

EXTERN_C_BEGIN

/* Altar Interior (EP42). Regras do Altar.xml do cliente; a analise esta em docs/altar/README.md. */
#define RUNTIME_ALTAR_QUEST_ID 3666
#define RUNTIME_ALTAR_OBJECT_COUNT 5
#define RUNTIME_ALTAR_MATERIAL_COUNT 5
#define RUNTIME_ALTAR_ORB_COUNT 4
#define RUNTIME_ALTAR_MAX_OBJECT_LEVEL 3
#define RUNTIME_ALTAR_CONDITION_STEPS 5
#define RUNTIME_ALTAR_ORB_LIMIT 17280            /* Max_insert: a partir daqui a orbe entra em sobrecarga */
#define RUNTIME_ALTAR_ORB_DECAY_POINTS 100       /* Recovery_insert */
#define RUNTIME_ALTAR_ORB_DECAY_SECONDS 600      /* Per_Minute 10 */
#define RUNTIME_ALTAR_CONDITION_DECAY_POINTS 6   /* TotalTime Decrease_Point */
#define RUNTIME_ALTAR_CONDITION_DECAY_SECONDS 60 /* TotalTime Per_Minute 1 */
#define RUNTIME_ALTAR_MAX_CONDITION_POINTS 1000000000 /* so protege o Int32; o Altar.xml nao tem limite */

#define RUNTIME_ALTAR_PILGRIM_COUNT 10
#define RUNTIME_ALTAR_MAX_RANK 10
#define RUNTIME_ALTAR_MAX_SUMMON 10
#define RUNTIME_ALTAR_MAX_TALKS 65535            /* u16 no registro do peregrino */
#define RUNTIME_ALTAR_FORCE_DROP_RATE 49

/* Resultado (i32 +6 dos S2C 3090 a 3097); o cliente mostra a mensagem em 0x14004A0C0 */
enum {
    RUNTIME_ALTAR_SUCCESS = 1,
    RUNTIME_ALTAR_FAILED = 2,
    RUNTIME_ALTAR_INVALID_DATA = 3,
    RUNTIME_ALTAR_QUEST_REQUIRED = 5,
    RUNTIME_ALTAR_WRONG_ITEM_SLOT = 6,
    RUNTIME_ALTAR_INVALID_SLOT = 7,
    RUNTIME_ALTAR_WRONG_ITEM = 8,
    RUNTIME_ALTAR_NOT_ENOUGH_ITEMS = 9,
    RUNTIME_ALTAR_WRONG_OBJECT = 10,
    RUNTIME_ALTAR_WRONG_ITEM_COUNT = 11,
    RUNTIME_ALTAR_MAX_LEVEL = 12,
    RUNTIME_ALTAR_OVERLOAD = 13,
    RUNTIME_ALTAR_INVALID_MATERIAL = 14,
    RUNTIME_ALTAR_MATERIAL_FULL = 16,
    RUNTIME_ALTAR_WRONG_MATERIAL_AMOUNT = 17,
    RUNTIME_ALTAR_WRONG_PILGRIM = 18,
    RUNTIME_ALTAR_WRONG_PRIZE_SLOTS = 20,
    RUNTIME_ALTAR_OBJECT_LEVELS_TOO_LOW = 21,
    RUNTIME_ALTAR_PILGRIM_NOT_OWNED = 22,
    RUNTIME_ALTAR_NOT_A_GIFT = 26,
    RUNTIME_ALTAR_MAX_RANK_REACHED = 28,
};

struct _RTAltarInfo {
    Bool Loaded;
    UInt64 Revision;
    Int32 ConditionPoints;
    Int64 ConditionTime; /* epoch (s) do ultimo desconto aplicado; 0 = sem pontos */
    Int32 ObjectLevels[RUNTIME_ALTAR_OBJECT_COUNT];
    Int32 Materials[RUNTIME_ALTAR_OBJECT_COUNT][RUNTIME_ALTAR_MATERIAL_COUNT];
    Int32 OrbPoints[RUNTIME_ALTAR_ORB_COUNT];
    Int64 OrbTimes[RUNTIME_ALTAR_ORB_COUNT];
    Int32 MainPilgrim; /* 0 = nenhum escolhido */
    Int32 PilgrimRanks[RUNTIME_ALTAR_PILGRIM_COUNT]; /* 0 = nao tem */
    Int32 PilgrimExp[RUNTIME_ALTAR_PILGRIM_COUNT];   /* dentro do rank atual */
    Int32 PilgrimTalks[RUNTIME_ALTAR_PILGRIM_COUNT]; /* consultas guardadas pelas invocacoes repetidas */
};

/* Devolve um bilhete em [0, Bound); o WorldSvr usa RAND_bytes */
typedef Bool (*RTAltarDraw)(Void* Context, UInt32 Bound, UInt32* Ticket);

Void RTAltarReset(struct _RTAltarInfo* Info);
Bool RTAltarValidate(const struct _RTAltarInfo* Info);
/* Desconta o tempo passado (tambem fora do jogo), com a mesma conta do cliente (0x14003C9C4 / 0x14003CA70) */
Void RTAltarDecay(struct _RTAltarInfo* Info, Int64 NowSeconds);
/* Etapa da condicao, de 1 a 5, pelo nivel do objeto 5 */
Int32 RTAltarCondition(const struct _RTAltarInfo* Info);
/* Quantidade pedida do material no nivel atual do objeto; 0 = nao existe */
Int32 RTAltarMaterialRequired(Int32 Object, Int32 Level, Int32 Material);

/* As acoes mudam Info e Inventory (copias de quem chama) so quando devolvem RUNTIME_ALTAR_SUCCESS */
UInt32 RTAltarRegisterMaterial(RTRuntimeRef Runtime, struct _RTAltarInfo* Info, RTCharacterInventoryInfoRef Inventory,
    Int32 Object, Int32 Material, UInt32 SlotCount, const UInt16* Slots, Int64 NowSeconds);
UInt32 RTAltarLevelUpObject(struct _RTAltarInfo* Info, Int32 Object);
UInt32 RTAltarInsertOrb(RTRuntimeRef Runtime, struct _RTAltarInfo* Info, RTCharacterInventoryInfoRef Inventory,
    Int32 Object, Int32 Count, UInt32 SlotCount, const UInt16* Slots, Int64 NowSeconds);
/* Invoca Count vezes (1 ou 10); Summoned recebe os peregrinos sorteados e zeros no resto */
UInt32 RTAltarSummon(RTRuntimeRef Runtime, struct _RTAltarInfo* Info, RTCharacterInventoryInfoRef Inventory,
    Int32 Count, UInt32 SealSlotCount, const UInt16* SealSlots, UInt32 GemSlotCount, const UInt16* GemSlots,
    Int64 NowSeconds, RTAltarDraw Draw, Void* Context, Int32 Summoned[RUNTIME_ALTAR_MAX_SUMMON]);
UInt32 RTAltarSetMainPilgrim(struct _RTAltarInfo* Info, Int32 Pilgrim);
/* Presente (Energia da Alma). ExpGained = EXP ganha. Ao chegar no rank 10, o premio vai para PrizeSlots[0] e Prize recebe uma copia;
 * sem premio, Prize fica zerado. */
UInt32 RTAltarGiveGift(RTRuntimeRef Runtime, struct _RTAltarInfo* Info, RTCharacterInventoryInfoRef Inventory,
    Int32 Pilgrim, UInt16 GiftSlot, Int32 Count, UInt32 PrizeSlotCount, const UInt16* PrizeSlots,
    Int64 NowSeconds, Int32* ExpGained, struct _RTItemSlot* Prize);

/* Bonus dos peregrinos, com a conta do cliente (0x14003C214), pelos pontos de condicao que estao em Info.
 * Soma em AttributeValues tudo que e atributo; as taxas de drop (43, 49 e 110) saem por RTAltarBonusForce. */
Void RTAltarBonusApply(const struct _RTAltarInfo* Info, Int32* AttributeValues);
/* Soma de um codigo de forca nos bonus ativos (1 = HP) */
Int32 RTAltarBonusForce(const struct _RTAltarInfo* Info, Int32 ForceCode);

EXTERN_C_END
