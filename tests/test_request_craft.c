#include "WorldSvr/RequestCraft.h"
#include "WorldSvr/ClientProtocol.h"
#include "RuntimeLib/Runtime.h"

static struct _RTItemData Materials[] = {
    {.ItemID = 618, .ItemType = RUNTIME_ITEM_TYPE_QUEST_S, .MaxStackSize = 127},
    {.ItemID = 607, .ItemType = RUNTIME_ITEM_TYPE_QUEST_S, .MaxStackSize = 127},
    {.ItemID = 3132, .ItemType = RUNTIME_ITEM_TYPE_QUEST_S, .MaxStackSize = 127},
    {.ItemID = 478, .ItemType = RUNTIME_ITEM_TYPE_QUEST_S, .MaxStackSize = 127},
    {.ItemID = 513, .ItemType = RUNTIME_ITEM_TYPE_QUEST_S, .MaxStackSize = 127},
    {.ItemID = 33554644, .ItemType = RUNTIME_ITEM_TYPE_QUEST_S, .MaxStackSize = 127}
};

Void SocketSend(SocketRef Socket, SocketConnectionRef Connection, Void *Packet) {
    (void)Socket;
    (void)Connection;
    (void)Packet;
    assert(false);
}

RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef Runtime, Int32 ItemID) {
    (void)Runtime;
    for (size_t Index = 0; Index < sizeof(Materials) / sizeof(Materials[0]); Index++) {
        if (Materials[Index].ItemID == ItemID) return &Materials[Index];
    }
    return NULL;
}

int main(int argc, char **argv) {
    assert(argc == 2 && RequestCraftLoadData(argv[1]));
    assert(RTItemNormalizeOptions(&Materials[0], 127) == 255);
    assert(RTItemNormalizeOptions(&Materials[0], 255) == 255);
    assert(RTItemNormalizeOptions(&Materials[1], 52) == 180);
    assert(RTItemNormalizeOptions(&Materials[2], 103) == 103);

    RTRuntimeRef Runtime = calloc(1, sizeof(*Runtime));
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    ClientContextRef Client = calloc(1, sizeof(*Client));
    assert(Runtime && Character && Client);
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 2000000;
    for (UInt32 Index = 0; Index < 3; Index++) {
        struct _RTItemSlot Slot = {.Item.ID = Materials[Index].ItemID, .SlotIndex = 267 + Index, .ItemOptions = 103};
        assert(RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Slot));
    }
    const char *Reason = NULL;
    assert(RequestCraftRegister(Runtime, Client, Character, 103, 0, NULL, &Reason));
    assert(RequestCraftRegister(Runtime, Client, Character, 104, 0, NULL, &Reason));

    C2S_DATA_REQUEST_CRAFT_MATERIAL Lines[] = {{267, 20}, {269, 10}};
    RTItemSlotRef Titanium = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 267);
    Titanium->ItemOptions = 103 | (2 << 7);
    assert(!RequestCraftStart(Runtime, Client, Character, 103, 0, 2, Lines, &Reason));
    assert(Titanium->ItemOptions == (103 | (2 << 7)));
    Titanium->ItemOptions = 103 | (1 << 7);
    Lines[0].Count = 20;
    C2S_DATA_REQUEST_CRAFT_MATERIAL Duplicate[] = {{267, 10}, {267, 10}, {269, 10}};
    assert(!RequestCraftStart(Runtime, Client, Character, 103, 0, 3, Duplicate, &Reason));
    Titanium->ItemOptions = 19 | (1 << 7);
    assert(!RequestCraftStart(Runtime, Client, Character, 103, 0, 2, Lines, &Reason));
    Titanium->ItemOptions = 103 | (1 << 7);
    assert(RequestCraftStart(Runtime, Client, Character, 103, 0, 2, Lines, &Reason));
    assert(Titanium->ItemOptions == (83 | (1 << 7)));

    // Materials with ItemOption == 0 are also accepted when Wanted->ItemOption == 1
    Client->RequestCraft.Slots[0].Status = REQUEST_CRAFT_STATUS_FREE;
    Titanium->ItemOptions = 83;
    assert(RequestCraftStart(Runtime, Client, Character, 103, 0, 2, Lines, &Reason));
    assert(Titanium->ItemOptions == 63);
    RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 269)->ItemOptions = 93;

    Lines[0].InventorySlotIndex = 268;
    assert(RequestCraftStart(Runtime, Client, Character, 104, 1, 2, Lines, &Reason));
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 268)->ItemOptions == (83 | (1 << 7)));
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 269)->ItemOptions == 83);

    Client->RequestCraft.Slots[0].Status = REQUEST_CRAFT_STATUS_FREE;
    Client->RequestCraft.Exp = 1800;
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 10000000;
    assert(RequestCraftRegister(Runtime, Client, Character, 212, 0, NULL, &Reason));
    struct _RTItemSlot Variants[] = {
        {.Item.ID = 478, .SlotIndex = 270, .ItemOptions = RTQuestItemOptions(1, 3)},
        {.Item.ID = 478, .SlotIndex = 271, .ItemOptions = RTQuestItemOptions(2, 5)},
        {.Item.ID = 513, .SlotIndex = 272, .ItemOptions = RTQuestItemOptions(1, 5)}
    };
    for (UInt32 Index = 0; Index < 3; Index++) {
        assert(RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Variants[Index]));
    }
    C2S_DATA_REQUEST_CRAFT_MATERIAL CorrectVariants[] = {{270, 1}, {271, 3}, {272, 5}};
    assert(RequestCraftStart(Runtime, Client, Character, 212, 0, 3, CorrectVariants, &Reason));
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 270)->ItemOptions == RTQuestItemOptions(1, 2));
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 271)->ItemOptions == RTQuestItemOptions(2, 2));
    assert(!RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 272));

    const struct _RequestCraftRecipe* R103 = RequestCraftFindRecipe(103);
    const struct _RequestCraftRecipe* R212 = RequestCraftFindRecipe(212);
    assert(R103 && R103->MaxExp == 1000);
    assert(R212 && R212->MaxExp == 2000);

    // Amity cap tests
    Client->RequestCraft.Slots[0].Code = 103;
    Client->RequestCraft.Exp = 995;
    RequestCraftFinish(Client, 0);
    if (Client->RequestCraft.Slots[0].Status == REQUEST_CRAFT_STATUS_SUCCESS) {
        assert(Client->RequestCraft.Exp == 1005);
    }

    Client->RequestCraft.Exp = 1005;
    RequestCraftFinish(Client, 0);
    assert(Client->RequestCraft.Exp == 1005);

    Client->RequestCraft.Exp = 1820;
    RequestCraftFinish(Client, 0);
    assert(Client->RequestCraft.Exp == 1820);

    Client->RequestCraft.Slots[0].Code = 212;
    RequestCraftFinish(Client, 0);
    if (Client->RequestCraft.Slots[0].Status == REQUEST_CRAFT_STATUS_SUCCESS) {
        assert(Client->RequestCraft.Exp == 1820 + R212->ResultExp);
    }

    // Recipe 33 (Bolsa de Núcleos Extremos Normal I): Level 0 / Exp 0 is auto-registered
    Client->RequestCraft.Slots[0].Status = REQUEST_CRAFT_STATUS_FREE;
    struct _RTItemSlot ExtremeSlot = {.Item.ID = 33554644, .SlotIndex = 280, .ItemOptions = 127 | (1 << 7)};
    assert(RTInventorySetSlot(Runtime, &Character->InventoryInfo, &ExtremeSlot));
    C2S_DATA_REQUEST_CRAFT_MATERIAL ExtremeLines[] = {{280, 20}};
    assert(RequestCraftStart(Runtime, Client, Character, 33, 0, 1, ExtremeLines, &Reason));
    assert(Client->RequestCraft.Slots[0].Status == REQUEST_CRAFT_STATUS_IN_PROGRESS);
    assert(Client->RequestCraft.Slots[0].Code == 33);
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 280)->ItemOptions == (107 | (1 << 7)));

    free(Client);
    free(Character);
    free(Runtime);
    return 0;
}
