#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "ItemExtraction.h"
#include "Notification.h"
#include "Server.h"
#include "EventPass.h"

/* Extracao iniciada pelo cliente (C2S 411). O receptor do EP42 (sub_140ABD8EC) coloca cada item da
 * resposta no inventario real (slot + 51) pelo ID do tipo e depois remove o item que o proprio cliente
 * selecionou; por isso a resposta so vale para este pedido e falha = Result 0 sem mudar nada. */
CLIENT_PROCEDURE_BINDING(EXTRACT_ITEM) {
	if (!Character) {
		return SocketDisconnect(Socket, Connection);
	}

	/* Diagnostico (ERROR: os canais escondem INFO/WARNING): pedido cru e item de origem. */
	{
		UInt32 Length = Packet->Signature.Length;
		Char Hex[64 * 3 + 1] = { 0 };
		for (UInt32 Index = 0; Index < Length && Index < 64; Index += 1) {
			snprintf(Hex + Index * 3, 4, "%02x ", ((UInt8*)Packet)[Index]);
		}
		LogMessageFormat(LOG_LEVEL_ERROR, "EXTRACT_ITEM request length=%u bytes: %s", Length, Hex);
		RTItemSlotRef Source = (Packet->InventorySlotIndex < RUNTIME_INVENTORY_TOTAL_SIZE)
			? RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)Packet->InventorySlotIndex) : NULL;
		if (Source) {
			LogMessageFormat(LOG_LEVEL_ERROR, "EXTRACT_ITEM source slot=%u id=%u options=%llu upgrade=%u bindA=%u bindC=%u extractable=%d",
				(UInt32)Packet->InventorySlotIndex, (UInt32)Source->Item.ID, (unsigned long long)Source->ItemOptions,
				(UInt32)Source->Item.UpgradeLevel, (UInt32)Source->Item.IsAccountBinding, (UInt32)Source->Item.IsCharacterBinding,
				ItemExtractionIsExtractable(Runtime, Source) ? 1 : 0);
		} else {
			LogMessageFormat(LOG_LEVEL_ERROR, "EXTRACT_ITEM source slot=%u vazio ou fora do inventario", (UInt32)Packet->InventorySlotIndex);
		}
	}

	struct _RTItemSlot Placed[ITEM_EXTRACTION_MAX_SLOTS];
	Int32 Seed = (Int32)GetMonotonicMilliseconds();
	Int32 PlacedCount = -1;
	if (Packet->InventorySlotIndex < RUNTIME_INVENTORY_TOTAL_SIZE) {
		PlacedCount = ItemExtractionApply(
			Runtime,
			Character,
			(Int32)Packet->InventorySlotIndex,
			&Seed,
			Placed,
			ITEM_EXTRACTION_MAX_SLOTS
		);
	}

	S2C_DATA_EXTRACT_ITEM* Response = PacketInit(S2C_DATA_EXTRACT_ITEM);
	Response->Command = S2C_EXTRACT_ITEM;
	Response->Result = PlacedCount >= 0 ? 1 : 0;
	Response->ItemCount = 0;

	for (Int32 Index = 0; Index < PlacedCount && Index < UINT8_MAX; Index += 1) {
		S2C_EXTRACT_ITEM_SLOT_INDEX* ResponseItemSlot = PacketAppendStruct(S2C_EXTRACT_ITEM_SLOT_INDEX);
		ResponseItemSlot->ItemID = Placed[Index].Item.Serial;
		ResponseItemSlot->Unknown1 = 0;
		ResponseItemSlot->ItemOption = Placed[Index].ItemOptions;
		ResponseItemSlot->InventorySlotIndex = Placed[Index].SlotIndex;
		ResponseItemSlot->Unnown3 = Placed[Index].ItemDuration.Serial;
		Response->ItemCount += 1;
	}
	/* EventPass "De extracao": unidades obtidas (cada Placed e uma pilha nova, a quantidade fica nas opcoes) */
	for (Int32 Index = 0; Index < PlacedCount; Index += 1) {
		RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Placed[Index].Item.ID);
		UInt64 Count = Data && Data->MaxStackSize > 1 ? Placed[Index].ItemOptions & RTItemStackCountMask(Data->ItemType) : 1;
		EventPassCount(Server, Client, EVENT_PASS_MISSION_EXTRACT_ITEM,
			(UInt32)(Placed[Index].Item.ID & RUNTIME_ITEM_MASK_INDEX), MAX(1, Count));
	}

	if (PlacedCount < 0) {
		LogMessageFormat(LOG_LEVEL_ERROR, "EXTRACT_ITEM refused: slot %u not extractable or no space",
			(UInt32)Packet->InventorySlotIndex);
	}
	{
		UInt32 Length = ((PacketRef)Response)->Length;
		Char Hex[128 * 3 + 1] = { 0 };
		for (UInt32 Index = 0; Index < Length && Index < 128; Index += 1) {
			snprintf(Hex + Index * 3, 4, "%02x ", ((UInt8*)Response)[Index]);
		}
		LogMessageFormat(LOG_LEVEL_ERROR, "EXTRACT_ITEM response length=%u bytes: %s", Length, Hex);
	}
	return SocketSend(Socket, Connection, Response);
}
