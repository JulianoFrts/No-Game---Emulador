#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "RuntimeLib/RuntimeLib.h"
#include "RuntimeLib/Myth.h"

/* Elixir de recompensa (tipo 175, ex.: Elixir da Alianca Suplementar MXP): o dialogo "Usar Item" do cliente pede varias unidades de
   uma vez (Quantidade 36/36). O servidor gastava so uma unidade por pedido e o Mitico subia muito menos do que a previa do cliente. */
static RTItemSlotRef AddElixir(RTCharacterRef Character, UInt16 Slot, UInt64 Amount, UInt64 Count) {
    RTItemSlotRef Item = &Character->InventoryInfo.Slots[Character->InventoryInfo.Count++];
    memset(Item, 0, sizeof(*Item));
    Item->Item.Serial = RUNTIME_ITEM_ID_ALLIANCE_MYTH_ELIXIR;
    Item->SlotIndex = Slot;
    Item->ItemOptions = (Amount << 16) | Count;
    return Item;
}

int main(void) {
    RTRuntimeRef Runtime = calloc(1, sizeof(struct _RTRuntime));
    RTRuntimeDataContextRef Context = calloc(1, sizeof(struct _RTRuntimeDataContext));
    assert(Runtime && Context);
    Runtime->Context = Context;
    Context->MythExpCount = 10;
    for (Int32 i = 0; i < 10; i++) {
        Context->MythExpList[i].Level = i + 1;
        Context->MythExpList[i].RequiredExp = 1000 * (i + 1);
        Context->MythExpList[i].Points = 3;
    }
    for (Int32 i = 0; i < RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX + 1; i++) {
        Runtime->BattleStyleLevelFormulaData[i].BaseHP = 100;
        Runtime->BattleStyleLevelFormulaData[i].BaseMP = 50;
    }

    RTCharacterRef Character = calloc(1, sizeof(struct _RTCharacter));
    assert(Character);
    Character->Info.Style.BattleStyle = 1;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 200;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level = 100;
    RTCharacterQuestFlagSet(Character, RUNTIME_CHARACTER_MYTH_QUEST_INDEX);
    assert(RTCharacterMythActivate(Runtime, Character, false));

    /* Pedido do cliente: a quantidade vem como u32 logo depois do slot; so vale entre 1 e a pilha */
    UInt32 Three = 3, Six = 6, Zero = 0;
    assert(RTItemStackableRewardRequestQuantity(NULL, 0, (500ULL << 16) | 5) == 1);
    assert(RTItemStackableRewardRequestQuantity((const UInt8*)&Three, 2, (500ULL << 16) | 5) == 1);
    assert(RTItemStackableRewardRequestQuantity((const UInt8*)&Three, 4, (500ULL << 16) | 5) == 3);
    assert(RTItemStackableRewardRequestQuantity((const UInt8*)&Six, 4, (500ULL << 16) | 5) == 1);
    assert(RTItemStackableRewardRequestQuantity((const UInt8*)&Zero, 4, (500ULL << 16) | 5) == 1);
    assert(RTItemStackableRewardRequestQuantity((const UInt8*)&Three, 4, 500ULL << 16) == 1);

    struct _RTItemData ItemData = {
        .ItemID = RUNTIME_ITEM_ID_ALLIANCE_MYTH_ELIXIR,
        .ItemType = RUNTIME_ITEM_TYPE_POTION_STACKABLE,
    };

    /* Pilha de 5 com 500 de MXP cada: a primeira unidade sai pelo uso normal e as outras pelo repeat */
    RTItemSlotRef Stack = AddElixir(Character, 136, 500, 5);
    UInt32 ItemIndex = (UInt32)Stack->Item.ID;
    assert(RTItemPotion(Runtime, Character, Stack, &ItemData, NULL));
    assert(Character->MythInfo.Exp == 500);
    assert((Stack->ItemOptions & 0xFFFF) == 4);

    assert(RTItemStackableRewardRepeat(Runtime, Character, 136, &ItemData, ItemIndex, 2) == 2);
    assert(Character->MythInfo.Exp == 1500);
    Stack = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 136);
    assert(Stack && (Stack->ItemOptions & 0xFFFF) == 2 && (Stack->ItemOptions >> 16) == 500);

    /* Pediu mais do que resta: usa o que ha, esvazia o slot e para */
    assert(RTItemStackableRewardRepeat(Runtime, Character, 136, &ItemData, ItemIndex, 10) == 2);
    assert(Character->MythInfo.Exp == 2500);
    assert(Character->MythInfo.Level == 2);
    assert(!RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 136));

    /* Slot vazio ou de outro item: nao faz nada */
    assert(RTItemStackableRewardRepeat(Runtime, Character, 136, &ItemData, ItemIndex, 3) == 0);
    assert(Character->MythInfo.Exp == 2500);

    printf("PASS stackable reward quantity\n");
    return 0;
}
