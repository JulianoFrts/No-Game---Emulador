#include "TemporaryInventory.h"

Int32 TemporaryInventoryRestore(
    RTRuntimeRef Runtime,
    RTCharacterInventoryInfoRef Inventory,
    RTCharacterInventoryInfoRef Temporary,
    Int32 SlotLimit
) {
    if (!Runtime || !Inventory || !Temporary) return 0;
    // Bloco salvo invalido (coluna de outra versao): descarta em vez de ler fora do vetor
    if (Temporary->Count > RUNTIME_INVENTORY_TOTAL_SIZE) {
        memset(Temporary, 0, sizeof(*Temporary));
        return 0;
    }
    if (SlotLimit > RUNTIME_INVENTORY_TOTAL_SIZE) SlotLimit = RUNTIME_INVENTORY_TOTAL_SIZE;

    Int32 Moved = 0;
    Int32 Target = 0;
    for (Int32 Index = 0; Index < (Int32)Temporary->Count;) {
        while (Target < SlotLimit && RTInventoryGetSlot(Runtime, Inventory, Target)) Target += 1;
        if (Target >= SlotLimit) break;

        // RTInventoryMoveSlot limpa a origem antes de gravar: item sem dados (fora do item.enc) perderia-se, entao fica salvo
        RTItemSlotRef Source = &Temporary->Slots[Index];
        if (!RTRuntimeGetItemDataByIndex(Runtime, Source->Item.ID)) {
            Index += 1;
            continue;
        }
        if (RTInventoryMoveSlot(Runtime, Temporary, Inventory, Source->SlotIndex, Target)) {
            Moved += 1; // o vetor do temporario encolheu: o proximo item esta no mesmo Index
        } else {
            Index += 1;
        }
    }
    return Moved;
}
