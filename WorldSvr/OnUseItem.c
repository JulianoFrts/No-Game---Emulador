#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "WarehouseState.h"
#include "PremiumService.h"
#include "BlessingBeadService.h"
#include "ItemLotto.h"
#include "HonorMedalState.h"
#include "RemoteServices.h"
#include "AbilityState.h"
#include "GuildProgression.h"
#include "EventPass.h"
#include "DispatchState.h"
#include "MeritState.h"
#include <RuntimeLib/SlotEpicUpgrade.h>
#include <stddef.h>

/* Receptor EP42 do 414 (0x1408FAAC0): contador em +7, registros de 22 bytes a partir de +9 */
_Static_assert(sizeof(S2C_NFY_CREATE_ITEM_SLOT) == 22, "S2C 414 item record");
_Static_assert(offsetof(S2C_DATA_NFY_CREATE_ITEM, ItemCount) == 7, "S2C 414 count offset");
_Static_assert(sizeof(S2C_DATA_NFY_CREATE_ITEM) == 9, "S2C 414 header");
/* Bencao do GM, captura oficial 17/11: 703 = 38 + 25 + 34 = 97 B, 704 = 50 + 25 + 100 = 175 B */
_Static_assert(sizeof(S2C_DATA_SKILL_TO_TARGET_BUFF) == 38, "S2C 703 header");
_Static_assert(sizeof(S2C_DATA_NFY_SKILL_TO_TARGET_BUFF) == 50, "S2C 704 header");
_Static_assert(sizeof(S2C_DATA_SKILL_TO_TARGET_BUFF_TARGET) == 25, "S2C 703/704 target");

static Void FormatThousandsWithComma(UInt64 Value, Char* Out, size_t OutSize) {
	Char Temp[64];
	snprintf(Temp, sizeof(Temp), "%llu", (unsigned long long)Value);
	int Len = (int)strlen(Temp);
	int OutIdx = 0;
	for (int i = 0; i < Len; i++) {
		if (i > 0 && (Len - i) % 3 == 0) {
			if (OutIdx + 1 < (int)OutSize) Out[OutIdx++] = ',';
		}
		if (OutIdx + 1 < (int)OutSize) Out[OutIdx++] = Temp[i];
	}
	Out[OutIdx] = '\0';
}

static Void SendItemUseChatNotice(ServerContextRef Server, ClientContextRef Client, const Char* Text) {
	if (!Server || !Server->ClientSocket || !Client || !Client->Connection ||
		(Client->Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) || !Text) return;

	size_t TextLen = strnlen(Text, 240);
	if (TextLen == 0) return;

	UInt16 SenderLength = 0;
	UInt16 MessageLength = (UInt16)TextLen;
	S2C_DATA_NFY_SYSTEM_CHAT* Chat = PacketInit(S2C_DATA_NFY_SYSTEM_CHAT);
	Chat->Command = S2C_NFY_SYSTEM_CHAT;
	Chat->Type = 0;
	Chat->CharacterIndex = 0;
	Chat->Nation = 0;
	Chat->PayloadLength = (UInt16)(sizeof(UInt16) + sizeof(UInt16) + MessageLength);
	PacketAppendMemoryCopy(&SenderLength, sizeof(SenderLength));
	PacketAppendMemoryCopy(&MessageLength, sizeof(MessageLength));
	PacketAppendMemoryCopy(Text, (size_t)MessageLength);
	SocketSend(Server->ClientSocket, Client->Connection, Chat);
}

CLIENT_PROCEDURE_BINDING(USE_ITEM) {
	if (!Character) goto error;

	S2C_DATA_USE_ITEM* Response = PacketInit(S2C_DATA_USE_ITEM);
	Response->Command = S2C_USE_ITEM;
	Response->Result = 1;
	if (Packet->Signature.Length < offsetof(C2S_DATA_USE_ITEM, Data)) return SocketSend(Socket, Connection, Response);
	
	Bool Success = false;

	RTItemSlotRef ItemSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Packet->InventorySlotIndex);
	if (!ItemSlot) {
		LogMessageFormat(
			LOG_LEVEL_ERROR,
			"USE_ITEM failed (slot empty): character=%d slot=%d len=%u",
			Client ? Client->CharacterDatabaseID : 0,
			(Int32)Packet->InventorySlotIndex,
			(UInt32)Packet->Signature.Length
		);
	}
	if (ItemSlot) {
		RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, ItemSlot->Item.ID);
		if (!ItemData) goto error;

		if (Client && GuildIsProgressionItem(ItemData)) {
			GuildProgressionResult Result = GuildUseProgressionItem(Runtime, Character,
				Client->Account.AccountID, Client->CharacterDatabaseID, ItemSlot, ItemData);
			if (Result == GUILD_PROGRESSION_RELOAD) {
				LogMessageFormat(LOG_LEVEL_ERROR, "Guild progression inventory conflict or uncertain result: character=%d",
					Client->CharacterDatabaseID);
				return SocketDisconnect(Socket, Connection);
			}
			Response->Result = Result == GUILD_PROGRESSION_APPLIED ? 0 : 1;
			return SocketSend(Socket, Connection, Response);
		}

		/* Areia de Pontos (laboratorio do Despacho): o cliente gasta os itens sozinho com Result 0 */
		if (Client && RTDispatchTimeItemPoints(ItemSlot->Item.ID)) {
			Int32 Used = DispatchUseTimeItem(Socket, Client, Connection, Runtime, Character, ItemSlot->Item.ID, Packet, Packet->Signature.Length);
			if (Used < 0) return;
			Response->Result = Used ? 0 : 1;
			return SocketSend(Socket, Connection, Response);
		}

		RTRemoteService Remote = RTItemRemoteService(ItemData);
		if (Remote != RT_REMOTE_SERVICE_NONE) {
			if (Client && RTCharacterIsAlive(Runtime, Character) &&
				(Remote != RT_REMOTE_SERVICE_SHOP || RTRuntimeGetShopByWorldNpcID(Runtime, 0, REMOTE_SHOP_NPC_ID)) &&
				(Remote != RT_REMOTE_SERVICE_AGENT_SHOP || ServerOptionsGet()->AuctionPort > 0)) {
				if (RTItemNormalizeRemoteCardDuration(ItemData, ItemSlot)) {
					Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
					Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
				}
				if (Remote == RT_REMOTE_SERVICE_AGENT_SHOP) Client->RemoteAgentShopOpen = true;
				// S2C 285 lets the native item handler open the service and request its data.
				Response->Result = 0;
			}
			return SocketSend(Socket, Connection, Response);
		}

		/* Extensor de Slot de Runa (tipo 148; opcao 0: 1 Essencia 33555354, 2 Suprema 33555648, 3 Karma 33557988). O cliente
		   (0x140896EC0) soma o slot e apaga o item com Result 0; 58 = "Slots ... nao podem ser mais extendidos". Grava antes de gastar. */
		if (ItemData->ItemType == RUNTIME_ITEM_TYPE_RUNE_SLOT_EXTENDER && Client) {
			struct _RTCharacterSoulAbilityInfo Next = Character->SoulAbilityInfo;
			UInt8 Extended = AbilityExtendSlots(&Next, ItemData->Options[0]);
			if (!Extended && AbilityStateSave(Client->CharacterDatabaseID, &Next)) {
				Character->SoulAbilityInfo = Next;
				if (ItemSlot->ItemOptions > 1) ItemSlot->ItemOptions -= 1;
				else RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Packet->InventorySlotIndex);
				Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
				Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
				Response->Result = 0;
			} else if (Extended) {
				Response->Result = Extended;
			}
			LogMessageFormat(LOG_LEVEL_CONNECTION, "RUNE SLOT extend: character=%d tab=%d result=%u essence=+%u blended=+%u karma=+%u",
				Client->CharacterDatabaseID, ItemData->Options[0], (UInt32)Response->Result, (UInt32)Character->SoulAbilityInfo.EssenceExtraSlots,
				(UInt32)Character->SoulAbilityInfo.BlendedExtraSlots, (UInt32)Character->SoulAbilityInfo.KarmaExtraSlots);
			return SocketSend(Socket, Connection, Response);
		}

		/* Espaco de personagem (tipo 130): 33554824 abre o 7o, 33555939 o 8o e 33557253 o proximo trancado. Com Result 0 o cliente
		   (0x140893894) abre sempre o primeiro trancado a partir do 7o e apaga o item; 55 = "slot de personagem ja aberto". */
		if (ItemData->ItemType == RUNTIME_ITEM_TYPE_CHARACTER_OPEN && Client) {
			if (Client->Account.AccountID < 1) return SocketSend(Socket, Connection, Response);
			Int32 NextSlot = 6;
			while (NextSlot < MAX_CHARACTER_COUNT && (Client->Account.CharacterSlotFlags & (1U << NextSlot))) NextSlot += 1;
			Int32 WantedSlot = ItemData->ItemID == 33554824 ? 6 : ItemData->ItemID == 33555939 ? 7 : NextSlot;
			if (NextSlot >= MAX_CHARACTER_COUNT || WantedSlot < NextSlot) {
				Response->Result = 55;
			} else if (WantedSlot > NextSlot) {
				SendItemUseChatNotice(Server, Client, "Abra primeiro o 7o espaco de personagem");
			} else {
				Client->Account.CharacterSlotFlags |= 1U << NextSlot;
				IPC_DATA_WORLD_UPDATE_ACCOUNT_CHARACTER_DATA* Request = PacketInit(IPC_DATA_WORLD_UPDATE_ACCOUNT_CHARACTER_DATA);
				Request->Command = IPC_WORLD_UPDATE_ACCOUNT_CHARACTER_DATA;
				Request->ConnectionID = Connection->ID;
				Request->AccountID = Client->Account.AccountID;
				Request->CharacterSlotID = Client->Account.CharacterSlotID;
				Request->CharacterSlotOrder = Client->Account.CharacterSlotOrder;
				Request->CharacterSlotFlags = Client->Account.CharacterSlotFlags;
				SocketSendAll(Server->MasterSocket, Request);

				if (ItemSlot->ItemOptions > 1) ItemSlot->ItemOptions -= 1;
				else RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Packet->InventorySlotIndex);
				Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
				Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
				Response->Result = 0;
			}
			LogMessageFormat(LOG_LEVEL_CONNECTION, "CHARACTER SLOT open: character=%d item=%d slot=%d result=%u flags=0x%x",
				Client->CharacterDatabaseID, ItemData->ItemID, WantedSlot + 1, (UInt32)Response->Result, Client->Account.CharacterSlotFlags);
			return SocketSend(Socket, Connection, Response);
		}

		/* Extensor de Memoria (tipo 181): 33556876 Platina, 33558303 Diamante. O cliente (0x140896898) soma a pagina e apaga o item com
		   Result 0; 68 = "ja estendido ao maximo". Grava antes de gastar. */
		if (ItemData->ItemType == RUNTIME_ITEM_TYPE_MEMORIZE_EXTENDER && Client) {
			Int32 Grade = ItemData->ItemID == 33556876 ? RUNTIME_MERIT_GRADE_PLATINUM :
				ItemData->ItemID == 33558303 ? RUNTIME_MERIT_GRADE_DIAMOND : 0;
			RTMeritExtendedInfoRef Merit = RTCharacterMeritExtended(Character, Grade);
			const char* Reason = NULL;
			if (RTCharacterMeritExtendPage(Character, Grade, &Reason)) {
				if (MeritSave(Client->CharacterDatabaseID, &Character->MeritInfo)) {
					if (ItemSlot->ItemOptions > 1) ItemSlot->ItemOptions -= 1;
					else RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Packet->InventorySlotIndex);
					Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
					Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
					Response->Result = 0;
				} else {
					Merit->MemorizeCount -= 1;
					Merit->ExtendedMemorizeCount -= 1;
					Reason = "save_failed";
				}
			} else if (Merit && Merit->IsEnabled && Merit->MemorizeCount >= RUNTIME_MERIT_MAX_MEMORIZE_COUNT) {
				Response->Result = 68;
			} else if (Merit && !Merit->IsEnabled) {
				SendItemUseChatNotice(Server, Client, Grade == RUNTIME_MERIT_GRADE_DIAMOND ?
					"Libere primeiro a Insignia de Diamante" : "Libere primeiro a Insignia de Platina");
			}
			LogMessageFormat(LOG_LEVEL_CONNECTION, "MERIT page extend: character=%d grade=%d pages=%d result=%u reason=%s",
				Client->CharacterDatabaseID, Grade, Merit ? Merit->MemorizeCount : 0, (UInt32)Response->Result, Reason ? Reason : "ok");
			return SocketSend(Socket, Connection, Response);
		}

        if (ItemData->ItemType==RUNTIME_ITEM_TYPE_PREMIUM_ITEM) {
            if (PremiumServiceQueue(Client,Character,Packet->InventorySlotIndex)) {
                PremiumServiceProcess(Server,Client,Character);
                return;
            }
            return SocketSend(Socket,Connection,Response);
        }

        if (ItemData->ItemType==RUNTIME_ITEM_TYPE_BLESSING_BEAD) {
            if (BlessingBeadServiceQueue(Client,Character,Packet->InventorySlotIndex)) {
                BlessingBeadServiceProcess(Server,Client,Character);
                return;
            }
            return SocketSend(Socket,Connection,Response);
        }

		/* Medalha de Merito, aba Pedido (emissor EP42 0x1408d6b08, 16 bytes): slot do Pedido/Cancelar de avaliacao e u32 slot da medalha
		   alvo (ja sem o 0x33). A medalha trocada vai no 414 no mesmo slot. */
		if (RTMeritMedalIsTransformItem((UInt32)ItemSlot->Item.ID)) {
			const char *Reason = NULL;
			UInt32 TargetSlot = 0;
			if (Packet->Signature.Length >= 16) memcpy(&TargetSlot, Packet->Data, 4);
			if (Packet->Signature.Length < 16 || !RTCharacterMeritMedalTransform(Runtime, Character, Packet->InventorySlotIndex, (Int32)TargetSlot, &Reason)) {
				LogMessageFormat(LOG_LEVEL_ERROR, "MERIT medal transform refused: character=%d use=%d target=%u length=%u reason=%s", Client->CharacterDatabaseID,
					(Int32)Packet->InventorySlotIndex, TargetSlot, (UInt32)Packet->Signature.Length, Reason ? Reason : "packet_length");
				return SocketSend(Socket, Connection, Response);
			}
			RTItemSlotRef Target = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)TargetSlot);
			LogMessageFormat(LOG_LEVEL_CONNECTION, "MERIT medal transform: character=%d target=%u item=%llu", Client->CharacterDatabaseID, TargetSlot,
				(unsigned long long)(Target ? Target->Item.Serial : 0));
			Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
			Response->Result = 0;
			SocketSend(Socket, Connection, Response);
			if (Target) {
				S2C_DATA_NFY_CREATE_ITEM* Notification = PacketInit(S2C_DATA_NFY_CREATE_ITEM);
				Notification->Command = S2C_NFY_CREATE_ITEM;
				Notification->ItemType = 0;
				Notification->ItemCount = 1;
				S2C_NFY_CREATE_ITEM_SLOT* Item = PacketAppendStruct(S2C_NFY_CREATE_ITEM_SLOT);
				Item->ItemID = Target->Item.Serial;
				Item->ItemOptions = Target->ItemOptions;
				Item->InventorySlotIndex = Target->SlotIndex;
				Item->ItemDuration = Target->ItemDuration.Serial;
				SocketSend(Socket, Connection, Notification);
			}
			return;
		}

		if (ItemData->ItemType == RUNTIME_ITEM_TYPE_SLOT_EXTENDER ||
			ItemData->ItemType == RUNTIME_ITEM_TYPE_BIKE_SLOT_EXTENDER ||
			ItemData->ItemType == RUNTIME_ITEM_TYPE_SLOT_CONVERTER ||
			ItemData->ItemType == RUNTIME_ITEM_TYPE_EPIC_CONVERTER) {
			if (Packet->Signature.Length < sizeof(C2S_DATA_USE_ITEM) + sizeof(UInt32)) {
				Response->Result = 1;
				SocketSend(Socket, Connection, Response);
				return;
			}
			UInt32 TargetSlot = 0;
			memcpy(&TargetSlot, Packet->Data, sizeof(TargetSlot));
			Int32 Seed = (Int32)(GetMonotonicMilliseconds() ^ (UInt64)(UInt32)Character->CharacterIndex ^ ((UInt64)TargetSlot << 8));
			Bool Consumed = false;
			Bool Applied = (ItemData->ItemType == RUNTIME_ITEM_TYPE_EPIC_CONVERTER)
				? RTEpicConverterApply(Runtime, Character, Packet->InventorySlotIndex, (UInt16)TargetSlot, &Seed, &Consumed)
				: RTSlotExtendApply(Runtime, Character, Packet->InventorySlotIndex, (UInt16)TargetSlot, &Seed, &Consumed);
			if (!Consumed) {
				Response->Result = 1;
				SocketSend(Socket, Connection, Response);
				return;
			}
			RTItemSlotRef Target = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)TargetSlot);
			LogMessageFormat(LOG_LEVEL_CONNECTION,
				"SLOT/EPIC converter: character=%d use_slot=%u target=%u type=%d applied=%d new_options=%llu",
				Client->CharacterDatabaseID, (UInt32)Packet->InventorySlotIndex, TargetSlot, ItemData->ItemType,
				Applied ? 1 : 0, (unsigned long long)(Target ? Target->ItemOptions : 0));
			Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
			Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
			Response->Result = 0;
			SocketSend(Socket, Connection, Response);
			if (Target) {
				S2C_DATA_NFY_CREATE_ITEM* Notification = PacketInit(S2C_DATA_NFY_CREATE_ITEM);
				Notification->Command = S2C_NFY_CREATE_ITEM;
				Notification->ItemType = 0;
				Notification->ItemCount = 1;
				S2C_NFY_CREATE_ITEM_SLOT* Item = PacketAppendStruct(S2C_NFY_CREATE_ITEM_SLOT);
				Item->ItemID = Target->Item.Serial;
				Item->ItemOptions = Target->ItemOptions;
				Item->InventorySlotIndex = Target->SlotIndex;
				Item->ItemDuration = Target->ItemDuration.Serial;
				SocketSend(Socket, Connection, Notification);
			}
			return;
		}

		LogMessageFormat(LOG_LEVEL_INFO, "USE_ITEM slot=%d item=%d type=%d options=%llu data=%d,%d,%d,%d,%d",
			(Int32)Packet->InventorySlotIndex, ItemData->ItemID, ItemData->ItemType, (unsigned long long)ItemSlot->ItemOptions,
			ItemData->Options[0], ItemData->Options[1], ItemData->Options[2], ItemData->Options[3], ItemData->Options[4]);

		// Gem packages (item type 139, e.g. "Pacote Gema Arcana", bought in the Item Shop): opening one adds the gems it carries (ItemOptions,
		// 100 when the slot has none) to the character's Arcane Gems and uses the item up. The official reply to the use is not captured yet.
		if (ItemData->ItemType == RUNTIME_ITEM_TYPE_FORCE_GEM_PACKAGE) {
			UInt64 Gems = ItemSlot->ItemOptions ? ItemSlot->ItemOptions : 100;
			UInt64 AccountGems = 0;
			// The gems are stored on the account right away; the character copy follows the account balance
			if (Client && WalletAddGems(Client->Account.AccountID, Gems, &AccountGems) &&
				RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Packet->InventorySlotIndex)) {
				Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = AccountGems;
				Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
				Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
				Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
				LogMessageFormat(LOG_LEVEL_INFO, "USE_ITEM gem pack: +%llu gems, total %llu", (unsigned long long)Gems, (unsigned long long)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM]);
				Response->Result = 0;
			}
			return SocketSend(Socket, Connection, Response);
		}

		// Gift cards (item type 89, "Cartão de Presente"): the eCoins they recharge are in ItemOptions (1000 for the gold card). The card is
		// used up and the new balance is sent to the client.
		if (ItemData->ItemType == RUNTIME_ITEM_TYPE_GIFT_VOUCHER && ItemSlot->ItemOptions > 0 && Client) {
			UInt32 Balance = 0;
			if (WalletAddECoin(Client->Account.AccountID, ItemSlot->ItemOptions, &Balance) &&
				RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Packet->InventorySlotIndex)) {
				Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
				Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
				LogMessageFormat(LOG_LEVEL_INFO, "USE_ITEM gift card: +%llu eCoins, balance %u", (unsigned long long)ItemSlot->ItemOptions, Balance);
				Response->Result = 0;
				SocketSend(Socket, Connection, Response);

				S2C_DATA_GET_CASH_BALANCE* BalanceResponse = PacketInit(S2C_DATA_GET_CASH_BALANCE);
				BalanceResponse->Command = S2C_GET_CASH_BALANCE;
				BalanceResponse->Amount = Balance;
				return SocketSend(Socket, Connection, BalanceResponse);
			}
			return SocketSend(Socket, Connection, Response);
		}

		// Cubos e caixas (tipo 34/122, WorldSvr/ItemLotto.h): sorteia das tabelas, troca o cubo pelos itens e avisa com o S2C 414
		// (receptor EP42 0x1408FAAC0) antes do 285. Pedido cru no log (ERROR: os canais escondem INFO): o cliente pode mandar o
		// formato longo (sender 0x1401E6B5C: u32, u32 quantidade?, u32 n, n x u16 slots de material).
		if (ItemData->ItemType == RUNTIME_ITEM_TYPE_LOTTO || ItemData->ItemType == RUNTIME_ITEM_TYPE_LOTTO_S ||
			ItemData->ItemType == RUNTIME_ITEM_TYPE_EVENT_LOTTERY) {
			UInt32 Length = Packet->Signature.Length;
			Char Hex[64 * 3 + 1] = { 0 };
			for (UInt32 Index = 0; Index < Length && Index < 64; Index += 1) {
				snprintf(Hex + Index * 3, 4, "%02x ", ((UInt8*)Packet)[Index]);
			}
			LogMessageFormat(LOG_LEVEL_ERROR, "USE_ITEM lotto request item=%d slot=%d length=%u bytes: %s",
				ItemData->ItemID, (Int32)Packet->InventorySlotIndex, Length, Hex);

			struct _RTItemSlot Placed[ITEM_LOTTO_MAX_DRAWS];
			Int32 Seed = (Int32)GetMonotonicMilliseconds() ^ (Int32)(Character->CharacterIndex * 2654435761u);
			Int32 PlacedCount = ItemLottoOpen(Runtime, Character, Packet->InventorySlotIndex, &Seed, Placed, ITEM_LOTTO_MAX_DRAWS);
			if (PlacedCount <= 0) {
				LogMessageFormat(LOG_LEVEL_ERROR, "USE_ITEM lotto refused: item=%d slot=%d error=%d pools=%d,%d,%d,%d,%d",
					ItemData->ItemID, (Int32)Packet->InventorySlotIndex, PlacedCount,
					ItemData->Options[0], ItemData->Options[4], ItemData->Options[6], ItemData->Options[8], ItemData->Options[10]);
				return SocketSend(Socket, Connection, Response);
			}

			S2C_DATA_NFY_CREATE_ITEM* Notification = PacketInit(S2C_DATA_NFY_CREATE_ITEM);
			Notification->Command = S2C_NFY_CREATE_ITEM;
			Notification->ItemType = 0;
			Notification->ItemCount = 0;
			for (Int32 Index = 0; Index < PlacedCount; Index += 1) {
				S2C_NFY_CREATE_ITEM_SLOT* Item = PacketAppendStruct(S2C_NFY_CREATE_ITEM_SLOT);
				Item->ItemID = Placed[Index].Item.Serial;
				Item->ItemOptions = Placed[Index].ItemOptions;
				Item->InventorySlotIndex = Placed[Index].SlotIndex;
				Item->ItemDuration = Placed[Index].ItemDuration.Serial;
				Notification->ItemCount += 1;
				LogMessageFormat(LOG_LEVEL_ERROR, "USE_ITEM lotto result %d/%d: item=%llu options=%llu slot=%d duration=0x%08x",
					Index + 1, PlacedCount, (unsigned long long)Placed[Index].Item.Serial, (unsigned long long)Placed[Index].ItemOptions,
					(Int32)Placed[Index].SlotIndex, Placed[Index].ItemDuration.Serial);
			}
			SocketSend(Socket, Connection, Notification);

			S2C_DATA_USE_ITEM* LottoResponse = PacketInit(S2C_DATA_USE_ITEM);
			LottoResponse->Command = S2C_USE_ITEM;
			LottoResponse->Result = 0;
			return SocketSend(Socket, Connection, LottoResponse);
		}

		// Protetor de PC/PA/WEXP (tipo 110) caso o cliente chame USE_ITEM (285)
		if (ItemData->ItemType == RUNTIME_ITEM_TYPE_POINT_SAVE) {
			Int32 ItemAmount = (Int32)((ItemSlot->ItemOptions >> 16) & 0xFFFF);
			Int32 ItemLimit = (Int32)(ItemSlot->ItemOptions & 0xFFFF);
			Int32 ItemSubtype = ItemData->Options[0];
			if (ItemAmount > 0) {
				if (ItemSubtype == RUNTIME_ITEM_SUBTYPE_SAVER_DP) {
					Character->Info.Resource.DP += ItemAmount;
				} else if (ItemSubtype == RUNTIME_ITEM_SUBTYPE_SAVER_AP) {
					Character->Info.Ability.Point += (UInt16)ItemAmount;
				} else if (ItemSubtype == RUNTIME_ITEM_SUBTYPE_SAVER_WEXP) {
					Character->Info.Honor.Exp += (UInt64)ItemAmount;
				} else {
					return SocketSend(Socket, Connection, Response);
				}
				RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Packet->InventorySlotIndex);
				Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_INVENTORY;
				Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
				Response->Result = 0;
				return SocketSend(Socket, Connection, Response);
			} else if (ItemLimit > 0) {
				if (ItemSubtype == RUNTIME_ITEM_SUBTYPE_SAVER_DP) {
					if (Character->Info.Resource.DP < ItemLimit) return SocketSend(Socket, Connection, Response);
					Character->Info.Resource.DP -= ItemLimit;
				} else if (ItemSubtype == RUNTIME_ITEM_SUBTYPE_SAVER_AP) {
					if (Character->Info.Ability.Point < ItemLimit) return SocketSend(Socket, Connection, Response);
					Character->Info.Ability.Point -= (UInt16)ItemLimit;
				} else if (ItemSubtype == RUNTIME_ITEM_SUBTYPE_SAVER_WEXP) {
					if (Character->Info.Honor.Exp < (UInt64)ItemLimit) return SocketSend(Socket, Connection, Response);
					Character->Info.Honor.Exp -= (UInt64)ItemLimit;
				} else {
					return SocketSend(Socket, Connection, Response);
				}
				ItemSlot->ItemOptions |= (UInt64)(UInt16)ItemLimit << 16;
				Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_INVENTORY;
				Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
				Response->Result = 0;
				return SocketSend(Socket, Connection, Response);
			}
			return SocketSend(Socket, Connection, Response);
		}

		#define RUNTIME_ITEM_PROCEDURE(__NAME__, __TYPE__)		\
		if (ItemData->ItemType == __TYPE__) {					\
			Success = __NAME__(									\
				Runtime,										\
				Character,										\
				ItemSlot,										\
				ItemData,										\
				Packet->Data									\
			);													\
		}
		/* Elixir de recompensa (tipo 175): o dialogo "Usar Item" pede varias unidades no mesmo 285 (u32 logo depois do slot). Pedido cru no
		   log (ERROR: os canais escondem INFO) para conferir o formato; so vale de 1 ate a pilha, o resto conta uma unidade. */
		UInt32 StackableQuantity = 1;
		UInt32 StackableIndex = (UInt32)ItemSlot->Item.ID;
		if (ItemData->ItemType == RUNTIME_ITEM_TYPE_POTION_STACKABLE) {
			UInt32 Length = Packet->Signature.Length;
			UInt32 DataLength = Length > offsetof(C2S_DATA_USE_ITEM, Data) ? Length - (UInt32)offsetof(C2S_DATA_USE_ITEM, Data) : 0;
			StackableQuantity = RTItemStackableRewardRequestQuantity(Packet->Data, DataLength, ItemSlot->ItemOptions);
			Char Hex[48 * 3 + 1] = { 0 };
			for (UInt32 Index = 0; Index < Length && Index < 48; Index += 1) {
				snprintf(Hex + Index * 3, 4, "%02x ", ((UInt8*)Packet)[Index]);
			}
			LogMessageFormat(LOG_LEVEL_ERROR, "USE_ITEM stackable reward request: item=%d slot=%d options=%llu length=%u quantity=%u bytes: %s",
				ItemData->ItemID, (Int32)Packet->InventorySlotIndex, (unsigned long long)ItemSlot->ItemOptions, Length, StackableQuantity, Hex);
		}
		Int32 ItemTypeUsed = ItemData->ItemType, ItemIDUsed = ItemData->ItemID;
		UInt32 ItemSerialUsed = (UInt32)ItemSlot->Item.Serial;
		Int32 BuffSkillUsed = (ItemData->ItemType == RUNTIME_ITEM_TYPE_POTION_BUFF_SKILL) ? ItemData->Options[0] : 0;
		Bool BuffSkillWasActive = BuffSkillUsed > 0 && RTBuffListHas(&Character->BuffList, BuffSkillUsed);
		UInt16 PointBefore = Character->Info.Ability.Point;
		UInt32 AxpBefore = Character->Info.Ability.Exp;
		Int32 MedalScoreBefore = Character->HonorMedalInfo.Score;
		Int64 HonorBefore = Character->Info.Honor.Point;
		Int32 WingExpBefore = Character->ForceWingInfo.Info.Exp;
		Int32 BPBefore = (Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT];
		#include <RuntimeLib/ItemProcDefinition.h>
		/* EventPass "Usar Item": as missoes oficiais pedem Aguas Sagradas (3098 e 33555418), que passam por aqui */
		if (Success) EventPassCount(Server, Client, EVENT_PASS_MISSION_USE_ITEM, StackableIndex & (UInt32)RUNTIME_ITEM_MASK_INDEX, 1);
		if (Success && StackableQuantity > 1) {
			UInt32 Extra = RTItemStackableRewardRepeat(Runtime, Character, Packet->InventorySlotIndex, ItemData, StackableIndex, StackableQuantity - 1);
			LogMessageFormat(LOG_LEVEL_ERROR, "USE_ITEM stackable reward: item=%d requested=%u used=%u", ItemIDUsed, StackableQuantity, 1 + Extra);
		}
		/* Pontuacao da Medalha de Honra (recompensa imediata subtipo 12) vive em character_honor_medal */
		if (Success && Character->HonorMedalInfo.Score != MedalScoreBefore) {
			HonorMedalStateSave(Client->CharacterDatabaseID, &Character->HonorMedalInfo);
			RTCharacterInitializeAttributes(Runtime, Character);
			LogMessageFormat(LOG_LEVEL_CONNECTION, "HONOR MEDAL score: character=%d %d -> %d", Client->CharacterDatabaseID,
				MedalScoreBefore, Character->HonorMedalInfo.Score);
		}
		if (Success && (Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT] != BPBefore) {
			extern Bool GuildTreasureBPSaveCharacter(ClientContextRef Client, RTCharacterRef Character);
			GuildTreasureBPSaveCharacter(Client, Character);
		}
		/* Diagnostico (ERROR: os canais escondem INFO). AP da Pocao da Alma sumia ao relogar (08/11). */
		LogMessageFormat(LOG_LEVEL_ERROR, "USE_ITEM done: item=%d type=%d success=%d AP %u->%u AXP %u->%u sync=0x%x",
			ItemIDUsed, ItemTypeUsed, Success ? 1 : 0, (UInt32)PointBefore, (UInt32)Character->Info.Ability.Point,
			AxpBefore, Character->Info.Ability.Exp, Character->SyncMask);

		/* Agua Sagrada: 2789 mostra a Asa Arcana e os pontos de treino para o dono (0x14023F5CC); 2788 mostra a asa para quem esta perto */
		if (ItemTypeUsed == RUNTIME_ITEM_TYPE_HOLY_WATER) {
			const struct _RTForceWingInfo* Wing = &Character->ForceWingInfo.Info;
			if (Success) {
				S2C_DATA_NFY_FORCE_WING_UPDATE* Update = PacketInit(S2C_DATA_NFY_FORCE_WING_UPDATE);
				Update->Command = S2C_NFY_FORCE_WING_UPDATE;
				Update->Status = 1;
				Update->ForceWingGrade = Wing->Grade;
				Update->ForceWingLevel = Wing->Level;
				Update->ForceWingExp = Wing->Exp;
				Update->TrainingPointCount = (UInt32)Wing->PresetTrainingPointCount[0];
				SocketSend(Socket, Connection, Update);

				RTWorldRef WingWorld = RTRuntimeGetWorldByCharacter(Runtime, Character);
				if (WingWorld) {
					S2C_DATA_NFY_FORCE_WING_GRADE* Notify = PacketInit(S2C_DATA_NFY_FORCE_WING_GRADE);
					Notify->Command = S2C_NFY_FORCE_WING_GRADE;
					Notify->CharacterIndex = (UInt32)Character->CharacterIndex;
					Notify->ForceWingGrade = Wing->Grade;
					BroadcastToWorld(Server, WingWorld, kEntityNull, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Notify);
				}
			} else {
				SendItemUseChatNotice(Server, Client, Wing->Grade > 0 ? "Este personagem ja tem a Asa Arcana" :
					"A Asa Arcana so pode ser liberada a partir do nivel 130");
				/* O aviso passa pelo mesmo anel de pacotes do Response */
				S2C_DATA_USE_ITEM* Refused = PacketInit(S2C_DATA_USE_ITEM);
				Refused->Command = S2C_USE_ITEM;
				Refused->Result = 1;
				SocketSend(Socket, Connection, Refused);
				return;
			}
		}

		if (Success) {
			/* 16/11: o 285 de pocao so dispara a recarga no cliente EP42; quem acerta a pilha na tela e o S2C 287.
			   Nao usar o S2C 414 para atualizar a pilha: o receptor 0x1408faac0 abre o inventario temporario (msg 1401). */

			/* Bencao do GM (tipo 152, captura oficial 17/11, item 2959 -> skill 693): antes do 287 tipo 12 vem o 703 (97 B) para quem
			   usou e o 704 (175 B) para a area, nivel 1, BuffType 3, 1 alvo (o proprio personagem, tipo 1, resultado 1, duracao 0) e
			   o ItemID com o serial do item usado. */
			if (BuffSkillUsed > 0) {
				RTWorldRef BuffWorld = RTRuntimeGetWorldByCharacter(Runtime, Character);
				struct _RTBuff* ItemBuff = RTBuffListFind(&Character->BuffList, BuffSkillUsed);
				if (ItemBuff) ItemBuff->BuffType = 3; /* lista de itens (tipo 3) no S2C 2110 do proximo login */
				/* O cliente cria um icone a cada 704: num buff ja ativo o anterior sai antes (igual ao OnSkillToTarget) */
				if (BuffSkillWasActive && BuffWorld) {
					S2C_DATA_REMOVE_BUFF* Removed = PacketInit(S2C_DATA_REMOVE_BUFF);
					Removed->Command = S2C_REMOVE_BUFF;
					Removed->Result = 1;
					Removed->CharacterIndex = (UInt32)Character->CharacterIndex;
					Removed->SkillIndex = (UInt32)BuffSkillUsed;
					BroadcastToWorld(Server, BuffWorld, kEntityNull, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Removed);
				}

				S2C_DATA_SKILL_TO_TARGET_BUFF* BuffResponse = PacketInit(S2C_DATA_SKILL_TO_TARGET_BUFF);
				BuffResponse->Command = S2C_SKILL_TO_TARGET_BUFF;
				BuffResponse->SkillIndex = BuffSkillUsed;
				BuffResponse->SkillLevel = 1;
				BuffResponse->BuffType = 3;
				BuffResponse->TargetCount = 1;
				BuffResponse->ItemID = ItemSerialUsed;
				BuffResponse->CurrentHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
				BuffResponse->CurrentMP = (Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
				BuffResponse->CurrentSP = (Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT];
				S2C_DATA_SKILL_TO_TARGET_BUFF_TARGET* Target = PacketAppendStruct(S2C_DATA_SKILL_TO_TARGET_BUFF_TARGET);
				Target->TargetIndex = (UInt32)Character->CharacterIndex;
				Target->TargetType = 1;
				Target->Result = 1;
				PacketAppendMemory(34);
				SocketSend(Socket, Connection, BuffResponse);

				if (BuffWorld) {
					S2C_DATA_NFY_SKILL_TO_TARGET_BUFF* BuffNotify = PacketInit(S2C_DATA_NFY_SKILL_TO_TARGET_BUFF);
					BuffNotify->Command = S2C_NFY_SKILL_TO_TARGET_BUFF;
					BuffNotify->CharacterIndex = (UInt32)Character->CharacterIndex;
					BuffNotify->SkillIndex = BuffSkillUsed;
					BuffNotify->SkillLevel = 1;
					BuffNotify->BuffType = 3;
					BuffNotify->TargetCount = 1;
					BuffNotify->ItemID = ItemSerialUsed;
					S2C_DATA_SKILL_TO_TARGET_BUFF_TARGET* NotifyTarget = PacketAppendStruct(S2C_DATA_SKILL_TO_TARGET_BUFF_TARGET);
					NotifyTarget->TargetIndex = (UInt32)Character->CharacterIndex;
					NotifyTarget->TargetType = 1;
					NotifyTarget->Result = 1;
					PacketAppendMemory(100);
					BroadcastToWorld(Server, BuffWorld, kEntityNull, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, BuffNotify);
				}
			}

			/* Pocao de buff / elixir: S2C 287 tipo 12 (BUFF_POTION) com 5 (BUFF_SUCCESS) em +41. Captura oficial 17/11: sai ANTES do 285,
			   igual ao 287 tipo 1/2/5 das pocoes de HP/MP/Furia. */
			if (ItemTypeUsed == RUNTIME_ITEM_TYPE_POTION_SPECIAL || ItemTypeUsed == RUNTIME_ITEM_TYPE_MULTIBUFF_POTION ||
				ItemTypeUsed == RUNTIME_ITEM_TYPE_MULTIBUFF_POTION_N || ItemTypeUsed == RUNTIME_ITEM_TYPE_POTION_OF_WAR ||
				ItemTypeUsed == RUNTIME_ITEM_TYPE_POTION_BUFF_SKILL ||
				ItemTypeUsed == RUNTIME_ITEM_TYPE_POTION_STACKABLE || ItemTypeUsed == RUNTIME_ITEM_TYPE_IMMEDIATE_REWARD) {
				S2C_DATA_NFY_CHARACTER_DATA* BuffNotification = PacketInit(S2C_DATA_NFY_CHARACTER_DATA);
				BuffNotification->Command = S2C_NFY_CHARACTER_DATA;
				BuffNotification->Type = S2C_DATA_CHARACTER_UPDATE_TYPE_BUFF_POTION;
				BuffNotification->MP = 5;
				/* Cliente (0x140611813): com o 5 ele mesmo cria o icone do buff e desconta 1 da pilha (0x1409D8714); nao le o +16.
				   A pocao automatica da Mao Amiga so e pedida ate 5 s depois de uma acao de combate (0x14050AD6C). */
				SocketSend(Socket, Connection, BuffNotification);
			}

			/* Notificacoes de chat e sincronizacao de status em tempo real */
			Char FormattedAmt[64] = { 0 };
			Char NoticeMsg[260] = { 0 };

			if (Character->Info.Honor.Point > HonorBefore) {
				Int64 Delta = Character->Info.Honor.Point - HonorBefore;
				FormatThousandsWithComma((UInt64)Delta, FormattedAmt, sizeof(FormattedAmt));
				snprintf(NoticeMsg, sizeof(NoticeMsg), "Obtidos %s Pontos de Honra", FormattedAmt);
				SendItemUseChatNotice(Server, Client, NoticeMsg);

				S2C_DATA_NFY_CHARACTER_DATA* RepData = PacketInit(S2C_DATA_NFY_CHARACTER_DATA);
				RepData->Command = S2C_NFY_CHARACTER_DATA;
				RepData->Type = S2C_DATA_CHARACTER_UPDATE_TYPE_REPUTATION;
				RepData->Exp = (UInt64)Character->Info.Honor.Point;
				SocketSend(Socket, Connection, RepData);
			} else if (Character->ForceWingInfo.Info.Exp > WingExpBefore) {
				S2C_DATA_NFY_FORCE_WING_EXP* WingSync = PacketInit(S2C_DATA_NFY_FORCE_WING_EXP);
				WingSync->Command = S2C_NFY_FORCE_WING_EXP;
				WingSync->ForceWingExp = (UInt64)Character->ForceWingInfo.Info.Exp;
				SocketSend(Socket, Connection, WingSync);
			} else if (Character->HonorMedalInfo.Score > MedalScoreBefore) {
				Int32 Delta = Character->HonorMedalInfo.Score - MedalScoreBefore;
				FormatThousandsWithComma((UInt64)Delta, FormattedAmt, sizeof(FormattedAmt));
				snprintf(NoticeMsg, sizeof(NoticeMsg), "Obtidos %s Pontos de Medalha de Honra", FormattedAmt);
				SendItemUseChatNotice(Server, Client, NoticeMsg);
			}

			/* Pacote novo: o buffer do Response pode ter sido reaproveitado (anel de 8) pelos avisos acima */
			S2C_DATA_USE_ITEM* SuccessResponse = PacketInit(S2C_DATA_USE_ITEM);
			SuccessResponse->Command = S2C_USE_ITEM;
			SuccessResponse->Result = 0;
			SocketSend(Socket, Connection, SuccessResponse);
			return;
		}
	}

	if (Success) {
		Response->Result = 0;
	}

	return SocketSend(Socket, Connection, Response);

error:
	return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(USE_ITEM_SAVER) {
	S2C_DATA_USE_ITEM* Response = PacketInit(S2C_DATA_USE_ITEM);
	Response->Command = S2C_USE_ITEM;
	Response->Result = 1;

	if (!Character) goto error;
	if (Packet->InventorySlotCount < 1) goto error;

	UInt32 ExpectedLength = (UInt32)sizeof(C2S_DATA_USE_ITEM_SAVER) +
		(UInt32)Packet->InventorySlotCount * (UInt32)sizeof(C2S_DATA_USE_ITEM_SAVER_INVENTORY_SLOT);
	if (Packet->Signature.Length < ExpectedLength) goto error;

	RTItemSlotRef FirstItemSlot = RTInventoryGetSlot(
		Runtime,
		&Character->InventoryInfo,
		Packet->InventorySlots[0].InventorySlotIndex
	);
	if (!FirstItemSlot) goto error;

	RTItemDataRef FirstItemData = RTRuntimeGetItemDataByIndex(Runtime, FirstItemSlot->Item.ID);
	if (!FirstItemData || FirstItemData->ItemType != RUNTIME_ITEM_TYPE_POINT_SAVE) goto error;

	Int32 FirstItemAmount = (Int32)((FirstItemSlot->ItemOptions >> 16) & 0xFFFF);
	Int32 FirstItemSubtype = FirstItemData->Options[0];
	Bool FirstIsSaving = (FirstItemAmount == 0);
	Int32 TotalAmount = 0;

	if (Packet->InventorySlotCount > RUNTIME_INVENTORY_TOTAL_SIZE) goto error;
	for (Int32 Index = 0; Index < Packet->InventorySlotCount; Index += 1) {
		/* O mesmo protetor repetido no pacote devolvia os pontos uma vez por repeticao */
		for (Int32 Previous = 0; Previous < Index; Previous += 1) {
			if (Packet->InventorySlots[Previous].InventorySlotIndex == Packet->InventorySlots[Index].InventorySlotIndex) goto error;
		}
		RTItemSlotRef ItemSlot = RTInventoryGetSlot(
			Runtime,
			&Character->InventoryInfo,
			Packet->InventorySlots[Index].InventorySlotIndex
		);
		if (!ItemSlot) goto error;

		RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, ItemSlot->Item.ID);
		if (!ItemData || ItemData->ItemType != RUNTIME_ITEM_TYPE_POINT_SAVE) goto error;

		Int32 ItemAmount = (Int32)((ItemSlot->ItemOptions >> 16) & 0xFFFF);
		Int32 ItemLimit = (Int32)(ItemSlot->ItemOptions & 0xFFFF);
		Int32 ItemSubtype = ItemData->Options[0];
		Bool IsSaving = (ItemAmount == 0);

		if (FirstIsSaving != IsSaving) goto error;
		if (FirstItemSubtype != ItemSubtype) goto error;

		Int32 SlotAmount = IsSaving ? ItemLimit : ItemAmount;
		if (SlotAmount <= 0) SlotAmount = (Int32)Packet->InventorySlots[Index].Amount;
		if (SlotAmount <= 0) goto error;

		TotalAmount += SlotAmount;
	}

	if (FirstIsSaving) {
		switch (FirstItemSubtype) {
		case RUNTIME_ITEM_SUBTYPE_SAVER_DP:
			if (Character->Info.Resource.DP < TotalAmount) goto error;
			Character->Info.Resource.DP -= TotalAmount;
			break;

		case RUNTIME_ITEM_SUBTYPE_SAVER_AP:
			if (Character->Info.Ability.Point < TotalAmount) goto error;
			Character->Info.Ability.Point -= (UInt16)TotalAmount;
			break;

		case RUNTIME_ITEM_SUBTYPE_SAVER_WEXP:
			if (Character->Info.Honor.Exp < (UInt64)TotalAmount) goto error;
			Character->Info.Honor.Exp -= (UInt64)TotalAmount;
			break;

		default:
			goto error;
		}

		for (Int32 Index = 0; Index < Packet->InventorySlotCount; Index += 1) {
			RTItemSlotRef ItemSlot = RTInventoryGetSlot(
				Runtime,
				&Character->InventoryInfo,
				Packet->InventorySlots[Index].InventorySlotIndex
			);
			assert(ItemSlot);
			Int32 ItemLimit = (Int32)(ItemSlot->ItemOptions & 0xFFFF);
			if (ItemLimit <= 0) ItemLimit = (Int32)Packet->InventorySlots[Index].Amount;
			ItemSlot->ItemOptions = ((UInt64)(UInt16)ItemLimit << 16) | (UInt64)(UInt16)ItemLimit;
		}
	} else {
		switch (FirstItemSubtype) {
		case RUNTIME_ITEM_SUBTYPE_SAVER_DP:
			Character->Info.Resource.DP += TotalAmount;
			break;

		case RUNTIME_ITEM_SUBTYPE_SAVER_AP:
			Character->Info.Ability.Point += (UInt16)TotalAmount;
			break;

		case RUNTIME_ITEM_SUBTYPE_SAVER_WEXP:
			Character->Info.Honor.Exp += (UInt64)TotalAmount;
			break;

		default:
			goto error;
		}

		for (Int32 Index = 0; Index < Packet->InventorySlotCount; Index += 1) {
			RTInventoryClearSlot(
				Runtime,
				&Character->InventoryInfo,
				Packet->InventorySlots[Index].InventorySlotIndex
			);
		}
	}

	Response->Result = 0;
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_INVENTORY;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;

	if (FirstItemSubtype == RUNTIME_ITEM_SUBTYPE_SAVER_DP) {
		S2C_DATA_NFY_CHANGE_DP* Notification = PacketInit(S2C_DATA_NFY_CHANGE_DP);
		Notification->Command = S2C_NFY_CHANGE_DP;
		Notification->DP = Character->Info.Resource.DP;
		Notification->DPDuration = (Character->Info.Resource.DP > 0) ? ((UInt64)GetTimestamp() + 86400ULL) : 0ULL;
		SocketSend(Socket, Connection, Notification);
	}

	LogMessageFormat(
		LOG_LEVEL_ERROR,
		"USE_ITEM_SAVER ok: subtype=%d saving=%d count=%u total=%d DP=%d AP=%u",
		FirstItemSubtype,
		FirstIsSaving ? 1 : 0,
		(UInt32)Packet->InventorySlotCount,
		TotalAmount,
		Character->Info.Resource.DP,
		(UInt32)Character->Info.Ability.Point
	);

	return SocketSend(Socket, Connection, Response);

error:
	return SocketSend(Socket, Connection, Response);
}
