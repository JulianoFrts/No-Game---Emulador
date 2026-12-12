#include "WorldSvr/ClientProcedures.h"
#include "RuntimeLib/Runtime.h"
#include "WorldSvr/ItemExtraction.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* S2C 411 conforme o receptor do cliente EP42 (sub_140ABD8EC): Result (+6), ItemCount (+7) e itens de
 * 30 bytes a partir de +8: ID do TIPO do item (u64), Unknown1 (u64), ItemOption (u64), slot real do
 * inventario (u16) e u32. O cliente remove sozinho o item que ele selecionou. */
static struct _RTItemData equipment, material;
static UInt8 reply[512];
static unsigned sends;
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef runtime, Int32 id) {
    (void)runtime;
    switch (id & RUNTIME_ITEM_MASK_INDEX) {
    case 123: return &equipment;
    case 2702: return &material;
    default: return NULL;
    }
}
Void SocketSend(SocketRef socket, SocketConnectionRef connection, Void *packet) {
    (void)socket; (void)connection;
    assert(((PacketRef)packet)->Length <= sizeof(reply));
    memcpy(reply, packet, ((PacketRef)packet)->Length);
    sends++;
}
Void SocketDisconnect(SocketRef socket, SocketConnectionRef connection) {
    (void)socket; (void)connection;
    assert(!"unexpected disconnect");
}

int main(void) {
    material.MaxStackSize = 99;
    equipment.MaxStackSize = 1;
    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    RTCharacterRef character = calloc(1, sizeof(*character));
    assert(runtime && character);
    runtime->Context = calloc(1, sizeof(*runtime->Context));
    assert(runtime->Context);
    character->InventoryInfo.Count = 1;
    character->InventoryInfo.Slots[0].Item.ID = 123;
    character->InventoryInfo.Slots[0].SlotIndex = 3;
    character->TemporaryInventoryInfo.Count = 1;
    character->TemporaryInventoryInfo.Slots[0].Item.ID = 456;
    character->TemporaryInventoryInfo.Slots[0].SlotIndex = 2;
    struct _RTCharacterInventoryInfo inventory = character->InventoryInfo;
    struct _RTCharacterInventoryInfo temporary = character->TemporaryInventoryInfo;
    C2S_DATA_EXTRACT_ITEM packet = {0};
    packet.Signature.Length = sizeof(packet);
    packet.InventorySlotIndex = 3;

    /* 1. Sem regra de extracao: nunca reportar extraido nem mudar inventario/persistencia. */
    PROC_EXTRACT_ITEM(NULL, NULL, NULL, NULL, runtime, character, &packet);
    S2C_DATA_EXTRACT_ITEM* response = (S2C_DATA_EXTRACT_ITEM*)reply;
    assert(sends == 1);
    assert(response->Result == 0 && response->ItemCount == 0);
    assert(memcmp(&inventory, &character->InventoryInfo, sizeof(inventory)) == 0);
    assert(memcmp(&temporary, &character->TemporaryInventoryInfo, sizeof(temporary)) == 0);
    assert(!(character->SyncMask & RUNTIME_CHARACTER_SYNC_INVENTORY));

    /* 2. Com regra: remove a origem e entrega o material na AREA DE RESULTADO (slots 640..649 do protocolo,
          UI 691..700 do cliente), guardada no inventario temporario; o cliente depois move para o inventario
          (MOVE_INVENTORY_ITEM_LIST). Formato confirmado na captura oficial 20261106-211213. */
    RTDataDestroyItemRef rule = &runtime->Context->DestroyItemList[runtime->Context->DestroyItemCount++];
    memset(rule, 0, sizeof(*rule));
    rule->ItemIndex = 123; rule->MinEnchantLevel = 0; rule->MaxEnchantLevel = 20; rule->Slot = -1; rule->Epic = -1;
    rule->EpicLevel[0] = -1; rule->EpicOption[0] = -1; rule->AccountBind = -1; rule->CharacterBind = -1; rule->PoolID = 7;
    RTDataDestroyItemPoolRef pool = &runtime->Context->DestroyItemPoolList[runtime->Context->DestroyItemPoolCount++];
    memset(pool, 0, sizeof(*pool));
    pool->PoolID = 7;
    pool->DestroyItemPoolResultCount = 1;
    pool->DestroyItemPoolResultList[0].ItemKind = 2702;
    pool->DestroyItemPoolResultList[0].MinCount = 4;
    pool->DestroyItemPoolResultList[0].MaxCount = 4;

    PROC_EXTRACT_ITEM(NULL, NULL, NULL, NULL, runtime, character, &packet);
    assert(sends == 2);
    assert(response->Command == S2C_EXTRACT_ITEM && response->Result == 1 && response->ItemCount == 1);
    assert(response->Signature.Length == sizeof(S2C_DATA_EXTRACT_ITEM) + sizeof(S2C_EXTRACT_ITEM_SLOT_INDEX));
    S2C_EXTRACT_ITEM_SLOT_INDEX* item = &response->Items[0];
    assert((item->ItemID & RUNTIME_ITEM_MASK_INDEX) == 2702);
    assert(item->ItemOption == 4);
    assert(item->InventorySlotIndex == ITEM_EXTRACTION_RESULT_SLOT_FIRST);   /* 640, como no oficial */
    assert(character->InventoryInfo.Count == 0);                                 /* origem removida */
    assert(character->TemporaryInventoryInfo.Count == 2);                         /* item antigo (slot 2) intacto */
    /* Mesmo mapeamento do MOVE_INVENTORY_ITEM_LIST: slot do protocolo - RUNTIME_INVENTORY_TOTAL_SIZE. */
    RTItemSlotRef result = RTInventoryGetSlot(runtime, &character->TemporaryInventoryInfo,
        ITEM_EXTRACTION_RESULT_SLOT_FIRST - RUNTIME_INVENTORY_TOTAL_SIZE);
    assert(result && result->Item.ID == 2702 && result->ItemOptions == 4);
    assert(RTInventoryGetSlot(runtime, &character->TemporaryInventoryInfo, 2) != NULL);
    assert(character->SyncMask & RUNTIME_CHARACTER_SYNC_INVENTORY);

    /* 3. Slot vazio: falha sem mudar nada. */
    struct _RTCharacterInventoryInfo after = character->InventoryInfo;
    packet.InventorySlotIndex = 3;
    PROC_EXTRACT_ITEM(NULL, NULL, NULL, NULL, runtime, character, &packet);
    assert(response->Result == 0 && response->ItemCount == 0);
    assert(memcmp(&after, &character->InventoryInfo, sizeof(after)) == 0);

    /* 4. Slot fora da faixa: falha sem mudar nada. */
    packet.InventorySlotIndex = 100000;
    PROC_EXTRACT_ITEM(NULL, NULL, NULL, NULL, runtime, character, &packet);
    assert(response->Result == 0);

    printf("PASS extract item (no rule, success, empty slot, out of range)\n");
    free(runtime->Context); free(character); free(runtime);
    return 0;
}
