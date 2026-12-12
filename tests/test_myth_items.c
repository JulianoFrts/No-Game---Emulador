#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "RuntimeLib/RuntimeLib.h"
#include "RuntimeLib/Myth.h"

/* Amplificador Mitico: limite de MNv pelo LimitMLv do item.enc (EP42 +464 = Item2.scp LimitMLv do CabalOVA) */
static RTRuntimeRef CreateRuntime(Void) {
    RTRuntimeRef Runtime = calloc(1, sizeof(struct _RTRuntime));
    assert(Runtime);
    Runtime->Context = RTRuntimeDataContextCreate();
    Runtime->Context->MythExpCount = 100;
    for (Int32 i = 0; i < 100; i++) {
        Runtime->Context->MythExpList[i].Level = i + 1;
        Runtime->Context->MythExpList[i].RequiredExp = 1000000ULL;
        Runtime->Context->MythExpList[i].Points = 3;
    }
    for (Int32 i = 0; i < RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX + 1; i++) {
        Runtime->BattleStyleLevelFormulaData[i].BaseHP = 100;
        Runtime->BattleStyleLevelFormulaData[i].BaseMP = 50;
    }
    return Runtime;
}

static Bool UseAmplifier(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 ItemID, Int32 LimitMythLevel, Int32 MythLevel) {
    struct _RTItemData Data = { .ItemID = ItemID, .ItemType = RUNTIME_ITEM_TYPE_IMMEDIATE_REWARD, .LimitMythLevel = LimitMythLevel };
    Data.Options[0] = 16;
    memset(&Character->InventoryInfo, 0, sizeof(Character->InventoryInfo));
    Character->InventoryInfo.Slots[0].Item.Serial = (UInt64)ItemID;
    Character->InventoryInfo.Slots[0].SlotIndex = 10;
    Character->InventoryInfo.Count = 1;
    Character->MythInfo.Level = (UInt8)MythLevel;
    Character->MythInfo.Exp = RTCharacterGetMythCumulativeBaseExp(Runtime->Context, MythLevel, 0);
    RTItemSlotRef Source = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 10);
    assert(Source);
    UInt64 Before = Character->MythInfo.Exp;
    Bool Used = RTItemImmediateReward(Runtime, Character, Source, &Data, NULL);
    assert(Used == (Character->MythInfo.Exp > Before));
    return Used;
}

int main(void) {
    RTRuntimeRef Runtime = CreateRuntime();
    RTCharacterRef Character = calloc(1, sizeof(struct _RTCharacter));
    assert(Character);
    Character->Info.Style.BattleStyle = 1;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 200;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level = 100;
    RTCharacterQuestFlagSet(Character, RUNTIME_CHARACTER_MYTH_QUEST_INDEX);

    assert(UseAmplifier(Runtime, Character, 33557367, 11, 10));    /* Abaixo de Nv 11 */
    assert(!UseAmplifier(Runtime, Character, 33557367, 11, 11));
    assert(UseAmplifier(Runtime, Character, 33557375, 91, 90));     /* Abaixo de Nv 91 */
    assert(!UseAmplifier(Runtime, Character, 33557375, 91, 91));
    assert(UseAmplifier(Runtime, Character, 33557376, -1, 99));     /* Abaixo de Nv 100: sem limite no item */
    assert(!UseAmplifier(Runtime, Character, 33557376, -1, 100));
    assert(UseAmplifier(Runtime, Character, 33557377, 91, 90));     /* Altissimo: LimitMLv 91 */
    assert(!UseAmplifier(Runtime, Character, 33557377, 91, 95));
    assert(!UseAmplifier(Runtime, Character, 33557377, 0, 95));     /* sem o campo: mesma regra (91) */

    /* Mitico nao liberado: recusa sem consumir */
    Character->MythInfo.Level = 0;
    struct _RTItemData Data = { .ItemID = 33557368, .ItemType = RUNTIME_ITEM_TYPE_IMMEDIATE_REWARD, .LimitMythLevel = 21 };
    Data.Options[0] = 16;
    Character->InventoryInfo.Count = 1;
    Character->InventoryInfo.Slots[0].Item.Serial = 33557368;
    Character->InventoryInfo.Slots[0].SlotIndex = 10;
    assert(!RTItemImmediateReward(Runtime, Character, RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 10), &Data, NULL));
    assert(Character->InventoryInfo.Count == 1);

    printf("[PASS] Myth amplifiers follow item.enc LimitMLv (11..91, -1 = none, Altissimo = 91)\n");
    return 0;
}
