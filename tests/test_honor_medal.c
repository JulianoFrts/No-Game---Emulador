#include "RuntimeLib/Runtime.h"
#include "RuntimeLib/Character.h"
#include "RuntimeLib/Inventory.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Medalha de Honra: abrir slot com um material por slot, sortear (AP/WEXP), atributo pelo grau, selar e devolver */
static struct _RTItemData chaos, divine, stone;
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef runtime, Int32 id) {
    (void)runtime;
    id &= RUNTIME_ITEM_MASK_INDEX;
    return id == 33554733 ? &chaos : id == 33555961 ? &divine : id == 4000 ? &stone : NULL;
}

static struct _RTItemSlot Item(UInt32 id, UInt16 slot) {
    struct _RTItemSlot v = { 0 };
    v.Item.ID = id; v.SlotIndex = slot;
    return v;
}

int main(void) {
    _Static_assert(sizeof(struct _RTHonorMedalSlot) == 15, "registro EP42 de 15 bytes");
    chaos.ItemType = RUNTIME_ITEM_TYPE_CHAOS_CORE; divine.ItemType = RUNTIME_ITEM_TYPE_DIVINE_CORE;
    stone.ItemType = RUNTIME_ITEM_TYPE_MEDAL_SEAL_STONE;

    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    RTRuntimeDataContextRef ctx = calloc(1, sizeof(*ctx));
    RTCharacterRef character = calloc(1, sizeof(*character));
    assert(runtime && ctx && character);
    runtime->Context = ctx;

    ctx->HonorMedalBasicCategoryCount = 1;
    ctx->HonorMedalBasicCategoryList[0].HonorMedalBasicMedalCount = 2;
    ctx->HonorMedalBasicCategoryList[0].HonorMedalBasicMedalList[0] = (struct _RTDataHonorMedalBasicMedal){ .Group = 1, .MinGrade = 1, .MaxGrade = 10 };
    ctx->HonorMedalBasicCategoryList[0].HonorMedalBasicMedalList[1] = (struct _RTDataHonorMedalBasicMedal){ .Group = 2, .MinGrade = 11, .MaxGrade = 20 };
    ctx->HonorMedalScoreCategoryCount = 1;
    ctx->HonorMedalScoreCategoryList[0].HonorMedalScoreMedalCount = 3;
    ctx->HonorMedalScoreCategoryList[0].HonorMedalScoreMedalList[0] = (struct _RTDataHonorMedalScoreMedal){ .Group = 1, .Grade = 1, .AccumulatedRequiredScore = 800 };
    ctx->HonorMedalScoreCategoryList[0].HonorMedalScoreMedalList[1] = (struct _RTDataHonorMedalScoreMedal){ .Group = 1, .Grade = 2, .AccumulatedRequiredScore = 1700 };
    ctx->HonorMedalScoreCategoryList[0].HonorMedalScoreMedalList[2] = (struct _RTDataHonorMedalScoreMedal){ .Group = 1, .Grade = 3, .AccumulatedRequiredScore = 2700 };
    ctx->HonorMedalSlotCountCategoryCount = 1;
    ctx->HonorMedalSlotCountCategoryList[0].HonorMedalSlotCountMedalCount = 1;
    ctx->HonorMedalSlotCountCategoryList[0].HonorMedalSlotCountMedalList[0] = (struct _RTDataHonorMedalSlotCountMedal){ .Group = 1, .SlotCount = 4 };
    ctx->HonorMedalSlotOpenCategoryCount = 1;
    ctx->HonorMedalSlotOpenCategoryList[0].HonorMedalSlotOpenMedalCount = 2;
    ctx->HonorMedalSlotOpenCategoryList[0].HonorMedalSlotOpenMedalList[0] = (struct _RTDataHonorMedalSlotOpenMedal){ .Group = 1, .ItemID = 33554733, .ItemCount = 2 };
    ctx->HonorMedalSlotOpenCategoryList[0].HonorMedalSlotOpenMedalList[1] = (struct _RTDataHonorMedalSlotOpenMedal){ .Group = 1, .ItemID = 33555961, .ItemCount = 1 };
    ctx->HonorMedalSlotPriceCategoryCount = 1;
    ctx->HonorMedalSlotPriceCategoryList[0].HonorMedalSlotPriceMedalCount = 1;
    ctx->HonorMedalSlotPriceCategoryList[0].HonorMedalSlotPriceMedalList[0] = (struct _RTDataHonorMedalSlotPriceMedal){ .Group = 1, .WarExp = 50, .AP = 100 };
    ctx->HonorMedalValueCategoryCount = 1;
    ctx->HonorMedalValueCategoryList[0].HonorMedalValueMedalCount = 14;
    const Int32 forces[14] = { 1, 2, 6, 7, 37, 38, 45, 46, 47, 73, 74, 36, 79, 78 };
    for (Int32 i = 0; i < 14; i++) {
        ctx->HonorMedalValueCategoryList[0].HonorMedalValueMedalList[i] = (struct _RTDataHonorMedalValueMedal){ .Group = 1, .ForceID = forces[i],
            .Value1 = 6, .Value2 = 12, .Value3 = 18, .Value4 = 24, .Value5 = 30, .Value6 = 36, .Value7 = 42, .Value8 = 48, .Value9 = 54, .Value10 = 60 };
    }
    ctx->HonorMedalSealCount = 14;
    for (Int32 i = 0; i < 14; i++) ctx->HonorMedalSealList[i] = (struct _RTDataHonorMedalSeal){ .Option = i + 1, .ForceID = forces[i] };

    assert(RTHonorMedalGradeFromScore(runtime, 0) == 1);
    assert(RTHonorMedalGradeFromScore(runtime, 1700) == 3);

    struct _RTItemSlot s;
    s = Item(33554733, 0); assert(RTInventorySetSlot(runtime, &character->InventoryInfo, &s));
    s = Item(33554733, 1); assert(RTInventorySetSlot(runtime, &character->InventoryInfo, &s));
    s = Item(33555961, 2); assert(RTInventorySetSlot(runtime, &character->InventoryInfo, &s));
    const char* reason = NULL;

    /* Material errado na posicao do Divino, e contagem errada: recusa sem consumir */
    UInt16 wrong[3] = { 0, 2, 1 };
    assert(!RTCharacterHonorMedalOpenSlot(runtime, character, 0, 1, 0, 2, 1, wrong, &reason) && !strcmp(reason, "material"));
    UInt16 ok[3] = { 0, 1, 2 };
    assert(!RTCharacterHonorMedalOpenSlot(runtime, character, 0, 1, 0, 1, 1, ok, &reason) && !strcmp(reason, "count"));
    assert(!RTCharacterHonorMedalOpenSlot(runtime, character, 0, 1, 4, 2, 1, ok, &reason) && !strcmp(reason, "slot"));
    assert(character->InventoryInfo.Count == 3);

    /* Abre: consome os 3 materiais, slot aberto sem forca */
    assert(RTCharacterHonorMedalOpenSlot(runtime, character, 0, 1, 0, 2, 1, ok, &reason));
    assert(character->InventoryInfo.Count == 0 && character->HonorMedalInfo.SlotCount == 1);
    RTHonorMedalSlotRef slot = RTCharacterHonorMedalFindSlot(character, 0, 1, 0);
    assert(slot && slot->State == 1 && slot->ForceID == 0 && slot->Group == 1);
    assert(!RTCharacterHonorMedalOpenSlot(runtime, character, 0, 1, 0, 2, 1, ok, &reason) && !strcmp(reason, "open"));
    /* Grupo 2 exige grau 11 */
    assert(!RTCharacterHonorMedalOpenSlot(runtime, character, 0, 2, 0, 2, 1, ok, &reason));

    /* Sorteio: sem AP recusa; com AP/WEXP desconta e grava a forca */
    UInt32 force = 0;
    character->Info.Ability.Point = 99; character->Info.Honor.Exp = 500;
    assert(!RTCharacterHonorMedalRollSlot(runtime, character, 0, 1, 0, &force, &reason) && !strcmp(reason, "ap"));
    character->Info.Ability.Point = 250;
    assert(RTCharacterHonorMedalRollSlot(runtime, character, 0, 1, 0, &force, &reason));
    assert(force && slot->ForceID == force && character->Info.Ability.Point == 150 && character->Info.Honor.Exp == 450);
    assert(!RTCharacterHonorMedalRollSlot(runtime, character, 0, 1, 1, &force, &reason) && !strcmp(reason, "closed"));

    /* Atributo: grau 3 (score 1700) = value3 */
    slot->ForceID = 1; character->HonorMedalInfo.Score = 1700;
    memset(character->Attributes.Values, 0, sizeof(character->Attributes.Values));
    RTCharacterApplyHonorMedalAttributes(runtime, character);
    assert(character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] == 18);

    /* Selo: grava a forca na pedra (opcao 1 no slot 0, grupo 1 nos bits 60..63) e limpa o slot; devolver restaura e apaga a pedra */
    s = Item(4000, 10); assert(RTInventorySetSlot(runtime, &character->InventoryInfo, &s));
    Int32 result = 0; UInt64 options = 0;
    assert(RTCharacterHonorMedalSeal(runtime, character, 1, 10, &result, &options, &reason));
    assert(result == 1 && options == ((1ULL << 60) | 1ULL) && slot->ForceID == 0);
    assert(RTInventoryGetSlot(runtime, &character->InventoryInfo, 10)->ItemOptions == options);
    assert(RTCharacterHonorMedalSeal(runtime, character, 0, 10, &result, &options, &reason));
    assert(result == 2 && slot->ForceID == 1 && !RTInventoryGetSlot(runtime, &character->InventoryInfo, 10));

    /* Reset com Gems (tipo 17): apaga as forcas do grupo, slot continua aberto; sem forca nada a apagar */
    assert(RTCharacterHonorMedalResetGroup(character, 0, 1) == 1 && slot->ForceID == 0 && slot->State == 1);
    assert(RTCharacterHonorMedalResetGroup(character, 0, 1) == 0);

    /* Pontuacao: soma ate o maior Areqscore (2700 aqui) e recusa quando cheia */
    character->HonorMedalInfo.Score = 0;
    assert(RTCharacterHonorMedalAddScore(runtime, character, 1000) && character->HonorMedalInfo.Score == 1000);
    assert(RTCharacterHonorMedalAddScore(runtime, character, 5000) && character->HonorMedalInfo.Score == 2700);
    assert(!RTCharacterHonorMedalAddScore(runtime, character, 1));

    printf("PASS honor medal\n");
    return 0;
}
