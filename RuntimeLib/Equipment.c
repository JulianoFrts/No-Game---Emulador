#include "Constants.h"
#include "Character.h"
#include "Equipment.h"
#include "Runtime.h"

Int32 RTEquipmentResourceBonus(RTRuntimeRef Runtime, RTCharacterRef Character, Bool IsHP) {
    if (Character->ClientVersion != 681) return 0;
    /* The client adds the HP/MP of every equipped item (item parameters, options, refine, extreme, divine, sets) on top of
     * the base values of INITIALIZE, so the server counts them with the same reading (ItemEffects.c). Native resource
     * getters add flat HP force codes 1/60 and MP code 2. */
    Int64 HP = 0, MP = 0;
    RTEquipmentResourceTotals(Runtime, Character, &HP, &MP);
    Int64 Total = IsHP ? HP : MP;
    return (Int32)MAX(INT32_MIN, MIN(INT32_MAX, Total));
}

RTItemSlotRef RTEquipmentGetSlot(
    RTRuntimeRef Runtime,
    RTCharacterEquipmentInfoRef Equipment,
    Int32 SlotIndex
) {
    if (SlotIndex < 0 || SlotIndex >= RUNTIME_CHARACTER_EQUIPMENT_SLOT_COUNT) return NULL;

    for (Int32 Index = 0; Index < Equipment->Count; Index++) {
        RTItemSlotRef Slot = &Equipment->Slots[Index];
        if (Slot->SlotIndex == SlotIndex) return Slot;
    }

    return NULL;
}

Bool RTEquipmentSetSlot(
    RTRuntimeRef Runtime,
    RTCharacterEquipmentInfoRef Equipment,
    RTItemSlotRef Slot
) {
    if (Slot->SlotIndex >= RUNTIME_CHARACTER_EQUIPMENT_SLOT_COUNT) return false;
    if (Equipment->Count >= RUNTIME_CHARACTER_MAX_EQUIPMENT_COUNT) return false;
    if (Slot->Item.IsDamaged) return false; /* falhou no Extremo: so volta a ser equipada depois do Kit de Reparos */

    RTItemSlotRef CurrentSlot = RTEquipmentGetSlot(Runtime, Equipment, Slot->SlotIndex);
    if (CurrentSlot) return false;

    CurrentSlot = &Equipment->Slots[Equipment->Count];
    memcpy(CurrentSlot, Slot, sizeof(struct _RTItemSlot));
    Equipment->Count += 1;
    return true;
}

Bool RTEquipmentClearSlot(
    RTRuntimeRef Runtime,
    RTCharacterEquipmentInfoRef Equipment,
    Int32 SlotIndex
) {
    if (SlotIndex < 0 || SlotIndex >= RUNTIME_CHARACTER_EQUIPMENT_SLOT_COUNT) return false;

    for (Int32 Index = 0; Index < Equipment->Count; Index++) {
        RTItemSlotRef Slot = &Equipment->Slots[Index];
        if (Slot->SlotIndex == SlotIndex) {
            Int32 TailLength = Equipment->Count - Index - 1;
            if (TailLength > 0) {
                memmove(
                    &Equipment->Slots[Index],
                    &Equipment->Slots[Index + 1],
                    sizeof(struct _RTItemSlot) * TailLength
                );
            }

            Equipment->Count -= 1;
            return true;
        }
    }

    return false;
}

/* O cliente EP42 move sozinho a arma que fica sem par, sem avisar (0x140A40D50 / 0x140A40DA8, chamadas apos mover ou trocar
 * equipamento): Orbe/Cristal (tipo 5) vai para a mao esquerda (slot 5); arma fisica de uma mao ou Chakram para a direita
 * (slot 4). Sem repetir aqui, o servidor desfazia o movimento seguinte (ITEM MOVE rolled back). */
Bool RTEquipmentNormalizeWeaponHands(
    RTRuntimeRef Runtime,
    RTCharacterEquipmentInfoRef Equipment
) {
    RTItemSlotRef Right = RTEquipmentGetSlot(Runtime, Equipment, RUNTIME_EQUIPMENT_SLOT_INDEX_WEAPON_RIGHT);
    RTItemSlotRef Left = RTEquipmentGetSlot(Runtime, Equipment, RUNTIME_EQUIPMENT_SLOT_INDEX_WEAPON_LEFT);
    if ((Right != NULL) == (Left != NULL)) return false;

    RTItemSlotRef Lone = Right ? Right : Left;
    RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Lone->Item.ID);
    if (!ItemData) return false;

    if (Right && ItemData->ItemType == RUNTIME_ITEM_TYPE_FORCE_CONTROLLER) {
        Lone->SlotIndex = RUNTIME_EQUIPMENT_SLOT_INDEX_WEAPON_LEFT;
        return true;
    }
    if (Left && (ItemData->ItemType == RUNTIME_ITEM_TYPE_WEAPON_ONE_HAND || ItemData->ItemType == RUNTIME_ITEM_TYPE_CHAKRAM)) {
        Lone->SlotIndex = RUNTIME_EQUIPMENT_SLOT_INDEX_WEAPON_RIGHT;
        return true;
    }
    return false;
}
