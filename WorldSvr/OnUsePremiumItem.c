#include "ClientProcedures.h"
#include "PremiumService.h"

CLIENT_PROCEDURE_BINDING(USE_PREMIUM_ITEM) {
    if (!Client || !Character || !Packet || Client->ClientVersion!=681 ||
        !(Client->Flags&CLIENT_FLAGS_VERIFIED) || Client->Account.AccountID<=0 ||
        Client->CharacterDatabaseID<=0 || Packet->Signature.Length!=sizeof(*Packet)) return;

    // Validate before narrowing: a malicious u32 must not alias a real u16 slot.
    if (Packet->InventorySlotIndex<RUNTIME_INVENTORY_TOTAL_SIZE) {
        RTItemSlotRef Slot=RTInventoryGetSlot(Runtime,&Character->InventoryInfo,(UInt16)Packet->InventorySlotIndex);
        RTItemDataRef Data=Slot?RTRuntimeGetItemDataByIndex(Runtime,Slot->Item.ID):NULL;
        if (Data && Data->ItemType==RUNTIME_ITEM_TYPE_PREMIUM_ITEM &&
            PremiumServiceQueue(Client,Character,(UInt16)Packet->InventorySlotIndex)) {
            Client->PremiumUseCommand=C2S_USE_PREMIUM_ITEM;
            PremiumServiceProcess(Server,Client,Character);
            return;
        }
    }
    S2C_DATA_USE_PREMIUM_ITEM *Response=PacketInit(S2C_DATA_USE_PREMIUM_ITEM);
    Response->Command=S2C_USE_PREMIUM_ITEM;Response->Result=20;
    SocketSend(Socket,Connection,Response);
}
