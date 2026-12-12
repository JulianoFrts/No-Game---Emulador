#pragma once

#include "Base.h"

EXTERN_C_BEGIN

#pragma pack(push, 1)

/* Medalha de Honra EP42. Registro igual ao leitor do INITIALIZE (0x14088ff55..0x14088ffeb, 15 bytes): categoria, grupo (1..9),
   slot, forca sorteada, estado (0 ignorado, 1 aberto) e um u32 extra (0). */
struct _RTHonorMedalSlot {
    UInt8 Category;
    UInt8 Group;
    UInt32 SlotIndex;
    UInt32 ForceID;
    UInt8 State;
    UInt32 Extra;
};

#define RUNTIME_HONOR_MEDAL_MAX_SLOTS 96
#define RUNTIME_HONOR_MEDAL_MAX_MATERIALS 256
#define RUNTIME_HONOR_MEDAL_SEAL_SLOTS 10

/* Payload gravado em character_honor_medal (WorldSvr/HonorMedalState.c) */
struct _RTCharacterHonorMedalInfo {
    Int32 Grade;
    Int32 Score;
    UInt8 SlotCount;
    UInt8 Reserved[3];
    struct _RTHonorMedalSlot Slots[RUNTIME_HONOR_MEDAL_MAX_SLOTS];
};

#pragma pack(pop)

typedef struct _RTHonorMedalSlot* RTHonorMedalSlotRef;

/* Grau pelo score acumulado (honor_medal_score: o maior grau cujo Areqscore anterior ja foi atingido; score 0 = grau 1) */
Int32 RTHonorMedalGradeFromScore(RTRuntimeRef Runtime, Int32 Score);

/* Soma pontuacao (limite = Areqscore do ultimo grau); false quando ja esta no maximo */
Bool RTCharacterHonorMedalAddScore(RTRuntimeRef Runtime, RTCharacterRef Character, Int64 Score);

RTHonorMedalSlotRef RTCharacterHonorMedalFindSlot(RTCharacterRef Character, Int32 Category, Int32 Group, Int32 SlotIndex);

/* Abre um slot com os materiais de honor_medal_slot_open (um slot de inventario por unidade: Count1 do 1o material, Count2 do 2o) */
Bool RTCharacterHonorMedalOpenSlot(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Category, Int32 Group, Int32 SlotIndex,
    Int32 Count1, Int32 Count2, UInt16* MaterialSlots, const char** OutReason);

/* Sorteia a forca do slot aberto (custo honor_medal_slot_price: WEXP e AP) */
Bool RTCharacterHonorMedalRollSlot(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Category, Int32 Group, Int32 SlotIndex,
    UInt32* OutForceID, const char** OutReason);

/* Pedra de Selo (tipo 161): Group > 0 sela as forcas do grupo na pedra (6 bits por slot + grupo nos bits 60..63); Group 0 devolve.
   OutResult: 1 selou, 2 devolveu. */
Bool RTCharacterHonorMedalSeal(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Group, Int32 InventorySlotIndex,
    Int32* OutResult, UInt64* OutOptions, const char** OutReason);

/* Reset com Gems (servico 2569 tipo 17): apaga as forcas sorteadas do grupo e mantem os slots abertos, como o cliente faz no sucesso
   (0x1402bb0b8 zera o campo da forca de cada slot do grupo). Devolve quantas forcas apagou. */
Int32 RTCharacterHonorMedalResetGroup(RTCharacterRef Character, Int32 Category, Int32 Group);

Void RTCharacterApplyHonorMedalAttributes(RTRuntimeRef Runtime, RTCharacterRef Character);

EXTERN_C_END
