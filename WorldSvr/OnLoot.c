#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "IPCCommands.h"
#include "IPCProtocol.h"
#include "ItemExtraction.h"
#include "EventPass.h"
#include "NationWar.h"
#include <stddef.h>

/* EventPass "Pegar Item": conta as unidades coletadas agora (nao a pilha ja somada) */
static Void CountLootedItem(ServerContextRef Server, ClientContextRef Client, RTRuntimeRef Runtime, RTItem Item, UInt64 Options) {
    RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Item.ID);
    UInt64 Count = Data && Data->MaxStackSize > 1 ? Options & RTItemStackCountMask(Data->ItemType) : 1;
    EventPassCount(Server, Client, EVENT_PASS_MISSION_LOOT_ITEM, (UInt32)(Item.ID & RUNTIME_ITEM_MASK_INDEX), MAX(1, Count));
}

#define PARTY_LOOT_PENDING_MAX ((Int32)(sizeof(((ClientContextRef)0)->PartyLootPending) / sizeof(((ClientContextRef)0)->PartyLootPending[0])))

static Void PartyLootPendingRemove(ClientContextRef Client, Int32 Index) {
    Client->PartyLootPendingCount -= 1;
    memmove(&Client->PartyLootPending[Index], &Client->PartyLootPending[Index + 1],
        sizeof(Client->PartyLootPending[0]) * (Client->PartyLootPendingCount - Index));
}

/* Anota o item que o servidor mandou para este jogador; com a lista cheia sai o mais antigo */
static Void PartyLootPendingAdd(ClientContextRef Client, UInt64 ItemID, UInt64 Options, UInt32 Duration) {
    if (Client->PartyLootPendingCount >= PARTY_LOOT_PENDING_MAX) PartyLootPendingRemove(Client, 0);
    Int32 Index = Client->PartyLootPendingCount++;
    Client->PartyLootPending[Index].ItemID = ItemID;
    Client->PartyLootPending[Index].ItemOptions = Options;
    Client->PartyLootPending[Index].Duration = Duration;
}

/* Item anotado que corresponde ao pedido: o igual ou, na falta, o primeiro do mesmo tipo. -1 = o servidor nao mandou esse item */
static Int32 PartyLootPendingFind(ClientContextRef Client, UInt64 ItemID, UInt64 Options) {
    Int32 SameItem = -1;
    for (Int32 Index = 0; Index < Client->PartyLootPendingCount; Index++) {
        if (Client->PartyLootPending[Index].ItemID == ItemID && Client->PartyLootPending[Index].ItemOptions == Options) return Index;
        if (SameItem < 0 && ((UInt32)Client->PartyLootPending[Index].ItemID & RUNTIME_ITEM_MASK_INDEX) ==
            ((UInt32)ItemID & RUNTIME_ITEM_MASK_INDEX)) SameItem = Index;
    }
    return SameItem;
}

static Void PartyNotifyLoot(ServerContextRef Server, ClientContextRef Collector, UInt32 TargetIndex,
    UInt64 ItemID, UInt64 Options, UInt32 Duration, Bool InstallAtTarget) {
    if (!Collector->PartyID) return;
    S2C_DATA_PARTY_LOOT_ITEM_NOTIFY* Notice = PacketInit(S2C_DATA_PARTY_LOOT_ITEM_NOTIFY);
    Notice->Command = S2C_PARTY_LOOT_ITEM_NOTIFY; Notice->TargetCharacterIndex = TargetIndex;
    Notice->ItemID = ItemID; Notice->ItemOptions = Options; Notice->Duration = Duration;
    for (Int32 I = 0; I < Server->ClientSocket->Connections.Count; I++) {
        SocketConnectionRef Conn = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, I);
        ClientContextRef Member = Conn ? Conn->Userdata : NULL;
        /* Direct pickups already announce locally through C2S 197. Their 2036
           notice is only relayed to other Worlds to avoid duplicate chat. */
        if (!InstallAtTarget || !Member || (Conn->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) || !Member->CharacterEntity.Serial ||
            Member->PartyID != Collector->PartyID) continue;
        if (Member->CharacterIndex == TargetIndex) PartyLootPendingAdd(Member, ItemID, Options, Duration);
        SocketSend(Server->ClientSocket, Conn, Notice);
    }
    if (!Server->MasterSocket || !(Server->Flags & SERVER_FLAGS_MASTER_CONNECTED) || !Collector->PartySession) return;
    IPC_DATA_WORLD_PARTY_LOOT_NOTICE* Request = PacketInit(IPC_DATA_WORLD_PARTY_LOOT_NOTICE);
    Request->Command = IPC_WORLD_PARTY_LOOT_NOTICE; Request->CharacterIndex = Collector->CharacterIndex;
    Request->Session = Collector->PartySession; Request->PacketLength = sizeof(*Notice);
    memcpy(Request->Data, Notice, sizeof(*Notice));
    SocketSendAll(Server->MasterSocket, Request);
}

static Bool CharacterInventoryIsFull(RTRuntimeRef Runtime, RTCharacterRef Character) {
    if (!Character) return true;
    if (Character->InventoryInfo.Count >= RUNTIME_INVENTORY_PAGE_SIZE * RUNTIME_INVENTORY_PAGE_COUNT) return true;
    Int32 NextSlot = RTInventoryGetNextFreeSlotIndex(Runtime, &Character->InventoryInfo);
    return (NextSlot < 0 || NextSlot >= RUNTIME_INVENTORY_TOTAL_SIZE);
}

CLIENT_PROCEDURE_BINDING(LOOT_INVENTORY_ITEM) {
    S2C_DATA_LOOT_INVENTORY_ITEM* Response = PacketInit(S2C_DATA_LOOT_INVENTORY_ITEM);
    Response->Command = S2C_LOOT_INVENTORY_ITEM;
    Response->Result = S2C_DATA_LOOT_RESULT_UNKNOWN1;
    if (!Client || !Character || Packet->Signature.Length != sizeof(*Packet)) {
        return SocketSend(Socket, Connection, Response);
    }

    Response->InventorySlotIndex = Packet->InventorySlotIndex;
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!World) return SocketSend(Socket, Connection, Response);

    RTWorldItemRef Item = RTWorldGetItem(Runtime, World, Packet->Entity, Packet->UniqueKey);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Pickup item: character=%d map=%d entity=%u key=%u slot=%u found=%d",
        Character->CharacterIndex, World->WorldIndex, (UInt32)Packet->Entity.Serial,
        (UInt32)Packet->UniqueKey, (UInt32)Packet->InventorySlotIndex, Item != NULL);
    if (!Item || Item->Item.ID == RUNTIME_ITEM_ID_CURRENCY) return SocketSend(Socket, Connection, Response); // Alz: C2S LOOT_CURRENCY_ITEM
    // TODO: Check character distance to item (S2C_DATA_LOOT_RESULT_OUTOFRANGE_ERROR)
    Timestamp Now = GetMonotonicMilliseconds();
    if (!RTWorldItemCanBeLootedBy(Item, Character, Now)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "LOOT item refused: reserved item=%u owner=%u collector=%u",
            (UInt32)Item->Item.ID, Item->CharacterIndex, Character->CharacterIndex);
        Response->Result = S2C_DATA_LOOT_RESULT_OWNERSHIP_ERROR;
        return SocketSend(Socket, Connection, Response);
    }

    // Use the table that spawned the drop. Normal loot can reuse the same ID as a quest item.
    Bool IsQuestItem = Item->IsQuestDrop;
    Bool OwnershipExpired = (Item->OwnershipExpiration != 0 && Now >= Item->OwnershipExpiration);

    /* Arma do Legado: uma por jogador, e fica com quem pegou (fora do rodizio do grupo) */
    if (RTItemIsLegacyWeapon(Item->Item)) {
        if (!NationWarLegacyHolds(Character)) goto install_in_collector_inventory;
        Response->Result = S2C_DATA_LOOT_RESULT_OWNERSHIP_ERROR;
        return SocketSend(Socket, Connection, Response);
    }

    // If cooldown has expired (1 minute), the drop becomes free for any member of the group
    if (!IsQuestItem && Client->PartyID != 0 && OwnershipExpired) {
        goto install_in_collector_inventory;
    }

    if (IsQuestItem) {
        Int32 Held = 0, Goal = 0;
        if (RTWorldPartyQuestItemProgress(Runtime, World, Item->Item, Item->ItemOptions, NULL, &Held, &Goal) && Held < Goal) {
            goto install_in_collector_inventory;
        }
        if (Client->PartyID != 0) {
            ClientContextRef QuestMembers[64];
            Int32 QuestMemberCount = 0;

            for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
                SocketConnectionRef Conn = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
                ClientContextRef TargetClient = Conn ? (ClientContextRef)Conn->Userdata : NULL;
                if (!TargetClient || (Conn->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) || !TargetClient->CharacterEntity.Serial) continue;
                if (TargetClient->PartyID == Client->PartyID) {
                    RTCharacterRef TargetChar = RTRuntimeGetCharacter(Runtime, TargetClient->CharacterEntity);
                    if (TargetChar && TargetChar->Info.Position.WorldID == Character->Info.Position.WorldID) {
                        if (RTCharacterHasQuestItemCounter(Runtime, TargetChar, Item->Item, Item->ItemOptions)) {
                            QuestMembers[QuestMemberCount++] = TargetClient;
                            if (QuestMemberCount >= 64) break;
                        }
                    }
                }
            }

            if (QuestMemberCount == 0) {
                LogMessageFormat(LOG_LEVEL_ERROR, "LOOT quest item refused: no party member needs item=%u", (UInt32)Item->Item.ID);
                Response->Result = S2C_DATA_LOOT_RESULT_OWNERSHIP_ERROR;
                return SocketSend(Socket, Connection, Response);
            }

            if (QuestMemberCount == 1) {
                ClientContextRef SoleRecipient = QuestMembers[0];
                RTCharacterRef SoleChar = RTRuntimeGetCharacter(Runtime, SoleRecipient->CharacterEntity);
                if (CharacterInventoryIsFull(Runtime, SoleChar)) {
                    LogMessageFormat(LOG_LEVEL_INFO, "LOOT quest item refused: recipient inventory full item=%u", (UInt32)Item->Item.ID);
                    Response->Result = S2C_DATA_LOOT_RESULT_SLOTINUSE_ERROR;
                    return SocketSend(Socket, Connection, Response);
                }

                if (Client == SoleRecipient) {
                    goto install_in_collector_inventory;
                } else {
                    RTItem LootedItem = Item->Item;
                    UInt64 LootedItemOptions = Item->ItemOptions;
                    UInt32 Duration = RTItemDurationWord(Item->DurationIndex, 0);

                    Response->Result = 0x68;
                    SocketSend(Socket, Connection, Response);
                    RTWorldDespawnLootedItem(Runtime, World, Item, Character->ID);

                    PartyNotifyLoot(Server, Client, SoleRecipient->CharacterIndex, LootedItem.Serial, LootedItemOptions, Duration, true);
                    return;
                }
            } else {
                Bool CollectorHasQuest = false;
                for (Int32 i = 0; i < QuestMemberCount; i++) {
                    if (QuestMembers[i] == Client) {
                        CollectorHasQuest = true;
                        break;
                    }
                }

                if (!CollectorHasQuest) {
                    LogMessageFormat(LOG_LEVEL_ERROR, "LOOT quest item refused: collector has no active quest for item=%u", (UInt32)Item->Item.ID);
                    Response->Result = S2C_DATA_LOOT_RESULT_OWNERSHIP_ERROR;
                    return SocketSend(Socket, Connection, Response);
                }

                goto install_in_collector_inventory;
            }
        } else {
            /* Sozinho tambem so pega enquanto a quest pede (15/11: com 20/20 ainda pegava o item que estava no chao) */
            if (!RTCharacterHasQuestItemCounter(Runtime, Character, Item->Item, Item->ItemOptions)) {
                LogMessageFormat(LOG_LEVEL_CONNECTION, "LOOT quest item refused: quest already has the items item=%u", (UInt32)Item->Item.ID);
                Response->Result = S2C_DATA_LOOT_RESULT_OWNERSHIP_ERROR;
                return SocketSend(Socket, Connection, Response);
            }
            goto install_in_collector_inventory;
        }
    }

    if (Client->PartyID != 0 && (Client->PartyItemRule == 2 || Client->PartyItemRule == 3)) {
        ClientContextRef Members[64];
        Int32 MemberCount = 0;
        for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
            SocketConnectionRef Conn = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
            ClientContextRef TargetClient = Conn ? (ClientContextRef)Conn->Userdata : NULL;
            if (!TargetClient || (Conn->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) || !TargetClient->CharacterEntity.Serial) continue;
            if (TargetClient->PartyID == Client->PartyID) {
                RTCharacterRef TargetChar = RTRuntimeGetCharacter(Runtime, TargetClient->CharacterEntity);
                if (TargetChar && TargetChar->Info.Position.WorldID == Character->Info.Position.WorldID) {
                    Members[MemberCount++] = TargetClient;
                    if (MemberCount >= 64) break;
                }
            }
        }

        if (MemberCount > 0) {
            ClientContextRef Recipient = NULL;
            UInt32 SlotIndex = Client->PartyID % 64;
            UInt32 Turn = 0;
            if (Client->PartyItemRule == 3) {
                for (Int32 i = 0; i < MemberCount; i++) {
                    if (Members[i]->CharacterIndex == Client->PartyLeaderIndex) {
                        Recipient = Members[i];
                        break;
                    }
                }
                if (!Recipient) Recipient = Client;
            } else {
                Turn = Server->PartyLootTurn[SlotIndex] % MemberCount;
                Recipient = Members[Turn];
            }

            RTCharacterRef RecipientChar = RTRuntimeGetCharacter(Runtime, Recipient->CharacterEntity);
            if (CharacterInventoryIsFull(Runtime, RecipientChar)) {
                LogMessageFormat(LOG_LEVEL_INFO, "LOOT item refused: recipient inventory full item=%u", (UInt32)Item->Item.ID);
                Response->Result = S2C_DATA_LOOT_RESULT_SLOTINUSE_ERROR;
                return SocketSend(Socket, Connection, Response);
            }

            if (Client->PartyItemRule == 2) {
                Server->PartyLootTurn[SlotIndex] = (Turn + 1) % MemberCount;
            }

            RTItem LootedItem = Item->Item;
            UInt64 LootedItemOptions = Item->ItemOptions;
            UInt32 Duration = RTItemDurationWord(Item->DurationIndex, 0);

            Response->Result = 0x68;
            SocketSend(Socket, Connection, Response);
            RTWorldDespawnLootedItem(Runtime, World, Item, Character->ID);

            PartyNotifyLoot(Server, Client, Recipient->CharacterIndex, LootedItem.Serial, LootedItemOptions, Duration, true);
            return;
        }
    }

install_in_collector_inventory: ;
    /* The client picks the slot (quest items go to the quest item area, 384+): a free requested slot is enough even
       when the regular pages are full. */
    Bool RequestedSlotFree = Packet->InventorySlotIndex < RUNTIME_INVENTORY_TOTAL_SIZE &&
        !RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Packet->InventorySlotIndex);
    if (!RequestedSlotFree && CharacterInventoryIsFull(Runtime, Character)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "LOOT item refused: collector inventory full item=%u slot=%u",
            (UInt32)Item->Item.ID, (UInt32)Packet->InventorySlotIndex);
        Response->Result = S2C_DATA_LOOT_RESULT_SLOTINUSE_ERROR;
        return SocketSend(Socket, Connection, Response);
    }
    struct _RTItemSlot Slot = { 0 };
    Slot.Item = Item->Item;
    Slot.ItemOptions = Item->ItemOptions;
    Slot.ItemDuration.Serial = RTItemDurationWord(Item->DurationIndex, 0);
    Slot.SlotIndex = Packet->InventorySlotIndex;

    Bool Installed = false;
    UInt64 LootedOptions = Slot.ItemOptions; // contador da quest anda so com o item coletado, nao com a pilha somada
    /* O cliente manda um slot livre mesmo quando ja existe uma pilha do item: soma na pilha igual (mesmo item, vinculo e duracao)
       que ainda tem espaco (15/11: "ao coletar itens iguais nao empilha"). Itens de quest ficam de fora (contagem codificada nas opcoes). */
    RTItemDataRef LootData = RTRuntimeGetItemDataByIndex(Runtime, Slot.Item.ID);
    Bool UsesQuestOptions = IsQuestItem || (LootData &&
        (LootData->ItemType == RUNTIME_ITEM_TYPE_QUEST_S || LootData->ItemType == RUNTIME_ITEM_TYPE_QUEST_N));
    if (UsesQuestOptions) Slot.ItemOptions = RTItemNormalizeOptions(LootData, Slot.ItemOptions);
    if (!UsesQuestOptions && LootData && LootData->MaxStackSize > 1) {
        UInt64 Mask = RTItemStackCountMask(LootData->ItemType);
        UInt64 Limit = MIN((UInt64)LootData->MaxStackSize, Mask);
        UInt64 AddCount = MAX(1, Slot.ItemOptions & Mask);
        for (Int32 Index = 0; Index < Character->InventoryInfo.Count; Index++) {
            RTItemSlotRef Stack = &Character->InventoryInfo.Slots[Index];
            if (Stack->Item.Serial != Slot.Item.Serial || Stack->ItemDuration.Serial != Slot.ItemDuration.Serial ||
                (Stack->ItemOptions & ~Mask) != (Slot.ItemOptions & ~Mask)) continue;
            UInt64 CurrentCount = MAX(1, Stack->ItemOptions & Mask);
            if (CurrentCount >= Limit || AddCount > Limit - CurrentCount) continue;
            Stack->ItemOptions = (Slot.ItemOptions & ~Mask) | (CurrentCount + AddCount);
            Slot = *Stack;
            Installed = true;
            break;
        }
    }
    /* Item de quest: a contagem fica nos 7 bits baixos das opcoes e a quest nos bits 7..19 (RTQuestItemOptions). Soma na pilha da
       mesma quest; cada um num slot com contagem 1 fazia o cliente mostrar "Coletar ... 1/20" a cada item (15/11). */
    if (!Installed && UsesQuestOptions && !(LootData && LootData->ItemID == RUNTIME_ITEM_DRAGON_ORB_ID)) {
        UInt64 AddCount = MAX(1, RTQuestItemGetCount(Slot.ItemOptions));
        UInt64 QuestOption = RTQuestItemGetOptions(Slot.ItemOptions);
        for (Int32 Index = 0; Index < Character->InventoryInfo.Count; Index++) {
            RTItemSlotRef Stack = &Character->InventoryInfo.Slots[Index];
            if (Stack->Item.Serial != Slot.Item.Serial || RTQuestItemGetOptions(Stack->ItemOptions) != QuestOption) continue;
            UInt64 CurrentCount = MAX(1, RTQuestItemGetCount(Stack->ItemOptions));
            if (CurrentCount + AddCount > RUNTIME_QUEST_ITEM_COUNT_MASK) continue;
            Stack->ItemOptions = RTQuestItemOptions(QuestOption, CurrentCount + AddCount);
            Slot = *Stack;
            Installed = true;
            break;
        }
    }
    RTItemSlotRef ExistingSlot = Installed ? NULL : RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Slot.SlotIndex);
    if (Installed) {
        // ja somado numa pilha existente
    } else if (ExistingSlot) {
        RTItemDataRef SlotData = RTRuntimeGetItemDataByIndex(Runtime, ExistingSlot->Item.ID);
        if (SlotData && SlotData->MaxStackSize > 1 &&
            (ExistingSlot->Item.ID & RUNTIME_ITEM_MASK_INDEX) == (Slot.Item.ID & RUNTIME_ITEM_MASK_INDEX)) {
            UInt64 Mask = RTItemStackCountMask(SlotData->ItemType);
            UInt64 Limit = MIN((UInt64)SlotData->MaxStackSize, Mask);
            UInt64 CurrentCount = MAX(1, ExistingSlot->ItemOptions & Mask);
            UInt64 AddCount = MAX(1, Slot.ItemOptions & Mask);
            Bool OptionsMatch = (ExistingSlot->ItemOptions & ~Mask) == (Slot.ItemOptions & ~Mask);
            Bool SlotMatches = Mask == UINT64_MAX || (ExistingSlot->Item.Serial == Slot.Item.Serial &&
                ExistingSlot->ItemDuration.Serial == Slot.ItemDuration.Serial);
            if (OptionsMatch && SlotMatches && CurrentCount < Limit && AddCount <= Limit - CurrentCount) {
                ExistingSlot->ItemOptions = (Slot.ItemOptions & ~Mask) | (CurrentCount + AddCount);
                Slot = *ExistingSlot;
                Installed = true;
            }
        }

        if (!Installed) {
            Int32 FreeSlot = RTInventoryGetNextFreeSlotIndex(Runtime, &Character->InventoryInfo);
            if (FreeSlot >= 0) {
                Slot.SlotIndex = (UInt16)FreeSlot;
                Installed = RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Slot);
            }
        }
    } else {
        Installed = RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Slot);
    }

    if (Installed) {
        Response->Result = S2C_DATA_LOOT_RESULT_SUCCESS;
        Response->ItemID = Slot.Item.Serial;
        Response->ItemOptions = Slot.ItemOptions;
        Response->InventorySlotIndex = Slot.SlotIndex;
        CountLootedItem(Server, Client, Runtime, Slot.Item, LootedOptions);

        UInt16 QuestIndex = 0;
        UInt8 CurrentCount = 0;
        UInt8 GoalCount = 0;
        Int32 PartyHeld = 0, PartyGoal = 0;
        Bool PartyQuestItem = false;
        if (!RTCharacterIncrementQuestItemCounterEx(Runtime, Character, Slot.Item, LootedOptions, &QuestIndex, &CurrentCount, &GoalCount) &&
            RTWorldPartyQuestItemProgress(Runtime, RTRuntimeGetWorldByCharacter(Runtime, Character), Slot.Item, LootedOptions,
                &QuestIndex, &PartyHeld, &PartyGoal)) {
            /* Dungeon party quest (e.g. 4096 quest 1129): progress = units the instance holds, so the client counter moves. */
            CurrentCount = (UInt8)MIN(PartyHeld, PartyGoal);
            GoalCount = (UInt8)PartyGoal;
            PartyQuestItem = true;
        }
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "LOOT ok: item=%u options=%llu slot=%u quest=%u count=%u goal=%u party_quest=%d",
            (UInt32)Slot.Item.ID, (unsigned long long)Slot.ItemOptions, (UInt32)Slot.SlotIndex,
            (UInt32)QuestIndex, (UInt32)CurrentCount, (UInt32)GoalCount, PartyQuestItem);
        if (PartyQuestItem || GoalCount > 0) {
            S2C_DATA_NFY_LOOTING_QUEST_ITEM* Notification = PacketInit(S2C_DATA_NFY_LOOTING_QUEST_ITEM);
            Notification->Command = S2C_NFY_LOOTING_QUEST_ITEM;
            Notification->Count = 1;
            Notification->ItemKindIndex = (UInt32)Slot.Item.ID;
            Notification->Info[0].QuestIndex = QuestIndex;
            Notification->Info[0].CurrentCount = CurrentCount;
            Notification->Info[0].GoalCount = GoalCount;
            SocketSend(Socket, Connection, Notification);
            RTDungeonEmitEvent(Runtime, RTRuntimeGetWorldByCharacter(Runtime, Character), "quest_item_loot",
                "\"item\":%u,\"quest\":%u,\"count\":%u,\"goal\":%u",
                (UInt32)Slot.Item.ID, (UInt32)QuestIndex, (UInt32)CurrentCount, (UInt32)GoalCount);
        }
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

        /* Envia antes do despawn e do aviso ao grupo: os dois montam pacotes no mesmo buffer global e corrompiam esta resposta. */
        SocketSend(Socket, Connection, Response);
        RTWorldDespawnLootedItem(Runtime, World, Item, Character->ID);
        PartyNotifyLoot(Server, Client, Client->CharacterIndex, Slot.Item.Serial, Slot.ItemOptions, Slot.ItemDuration.Serial, false);
        return;
    } else {
        LogMessageFormat(LOG_LEVEL_ERROR, "LOOT item refused: slot rejected item=%u slot=%d inventory_count=%u",
            (UInt32)Slot.Item.ID, (Int32)Slot.SlotIndex, Character->InventoryInfo.Count);
        Response->Result = S2C_DATA_LOOT_RESULT_SLOTINUSE_ERROR;
        return SocketSend(Socket, Connection, Response);
    }

    return SocketSend(Socket, Connection, Response);

}

CLIENT_PROCEDURE_BINDING(PARTY_LOOT_ITEM_CONFIRM) {
    if (!Client || !Character || Packet->Signature.Length < sizeof(*Packet)) goto error;

    S2C_DATA_PARTY_LOOT_ITEM_CONFIRM* Response = PacketInit(S2C_DATA_PARTY_LOOT_ITEM_CONFIRM);
    Response->Command = S2C_PARTY_LOOT_ITEM_CONFIRM;
    Response->Area = Packet->Area;

    /* Do pacote vale so o slot. Item, opcoes e validade sao os que o servidor anotou ao mandar o S2C 2036: antes este pedido criava
       qualquer item que o cliente escrevesse nele. */
    Int32 Pending = PartyLootPendingFind(Client, Packet->ItemID, Packet->ItemOptions);
    if (Pending < 0) {
        LogMessageFormat(LOG_LEVEL_ERROR, "PARTY LOOT refused: character=%d item=%llu options=%llu was not sent by the server",
            Client->CharacterDatabaseID, (unsigned long long)Packet->ItemID, (unsigned long long)Packet->ItemOptions);
        Response->Result = 5;
        return SocketSend(Socket, Connection, Response);
    }

    struct _RTItemSlot Slot = { 0 };
    Slot.Item.Serial = Client->PartyLootPending[Pending].ItemID;
    Slot.ItemOptions = Client->PartyLootPending[Pending].ItemOptions;
    Slot.ItemDuration.Serial = Client->PartyLootPending[Pending].Duration;
    Slot.SlotIndex = Packet->InventorySlotIndex;

    if (RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Slot)) {
        PartyLootPendingRemove(Client, Pending);
        Response->Result = 0;
        CountLootedItem(Server, Client, Runtime, Slot.Item, Slot.ItemOptions);

        UInt16 QuestIndex = 0;
        UInt8 CurrentCount = 0;
        UInt8 GoalCount = 0;
        Int32 PartyHeld = 0, PartyGoal = 0;
        Bool PartyQuestItem = false;
        if (!RTCharacterIncrementQuestItemCounterEx(Runtime, Character, Slot.Item, Slot.ItemOptions, &QuestIndex, &CurrentCount, &GoalCount) &&
            RTWorldPartyQuestItemProgress(Runtime, RTRuntimeGetWorldByCharacter(Runtime, Character), Slot.Item, Slot.ItemOptions,
                &QuestIndex, &PartyHeld, &PartyGoal)) {
            /* Dungeon party quest (e.g. 4096 quest 1129): progress = units the instance holds, so the client counter moves. */
            CurrentCount = (UInt8)MIN(PartyHeld, PartyGoal);
            GoalCount = (UInt8)PartyGoal;
            PartyQuestItem = true;
        }
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "LOOT ok: item=%u options=%llu slot=%u quest=%u count=%u goal=%u party_quest=%d",
            (UInt32)Slot.Item.ID, (unsigned long long)Slot.ItemOptions, (UInt32)Slot.SlotIndex,
            (UInt32)QuestIndex, (UInt32)CurrentCount, (UInt32)GoalCount, PartyQuestItem);
        if (PartyQuestItem || GoalCount > 0) {
            S2C_DATA_NFY_LOOTING_QUEST_ITEM* Notification = PacketInit(S2C_DATA_NFY_LOOTING_QUEST_ITEM);
            Notification->Command = S2C_NFY_LOOTING_QUEST_ITEM;
            Notification->Count = 1;
            Notification->ItemKindIndex = (UInt32)Slot.Item.ID;
            Notification->Info[0].QuestIndex = QuestIndex;
            Notification->Info[0].CurrentCount = CurrentCount;
            Notification->Info[0].GoalCount = GoalCount;
            SocketSend(Socket, Connection, Notification);
            RTDungeonEmitEvent(Runtime, RTRuntimeGetWorldByCharacter(Runtime, Character), "quest_item_loot",
                "\"item\":%u,\"quest\":%u,\"count\":%u,\"goal\":%u",
                (UInt32)Slot.Item.ID, (UInt32)QuestIndex, (UInt32)CurrentCount, (UInt32)GoalCount);
        }

        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    } else {
        Response->Result = 5;
    }

    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}

/* Coleta em lote (C2S 2753): cada item vai para a pilha igual que tiver espaco ou para o primeiro slot livre. Para no primeiro que
   falhar, porque o cliente casa a resposta i com o pedido i. Item no chao some pelo RTWorldDespawnLootedItem (conta no painel). */
_Static_assert(sizeof(C2S_DATA_LOOT_ITEM_LIST_INDEX) == 8, "C2S 2753 entrada de 8 bytes");
_Static_assert(sizeof(S2C_DATA_LOOT_ITEM_LIST_SLOT) == 22, "S2C 2753 registro de 22 bytes");

CLIENT_PROCEDURE_BINDING(LOOT_ITEM_LIST) {
    if (!Character || Packet->Signature.Length < sizeof(*Packet) ||
        Packet->Signature.Length != sizeof(*Packet) + sizeof(C2S_DATA_LOOT_ITEM_LIST_INDEX) * Packet->Count) goto error;

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    S2C_DATA_LOOT_ITEM_LIST* Response = PacketInit(S2C_DATA_LOOT_ITEM_LIST);
    Response->Command = S2C_LOOT_ITEM_LIST;
    Response->Result = S2C_DATA_LOOT_RESULT_SUCCESS;
    UInt8 Done = 0;
    struct { RTEntity Entity; UInt16 UniqueKey; } Looted[256];
    for (Int32 Index = 0; World && Index < Packet->Count; Index++) {
        C2S_DATA_LOOT_ITEM_LIST_INDEX* Entry = &Packet->Data[Index];
        RTWorldItemRef Item = RTWorldGetItem(Runtime, World, Entry->Entity, Entry->UniqueKey);
        if (!Item || Item->Item.ID == RUNTIME_ITEM_ID_CURRENCY) { Response->Result = S2C_DATA_LOOT_RESULT_UNKNOWN1; break; }
        Bool Repeated = false;
        for (Int32 Seen = 0; Seen < Done; Seen++) {
            Repeated |= Looted[Seen].Entity.Serial == Entry->Entity.Serial && Looted[Seen].UniqueKey == Entry->UniqueKey;
        }
        if (Repeated) { Response->Result = S2C_DATA_LOOT_RESULT_UNKNOWN1; break; }
        Bool Expired = Item->OwnershipExpiration && GetMonotonicMilliseconds() >= Item->OwnershipExpiration;
        Bool OwnedByOther = Item->PartyID ? (Item->PartyID != Client->PartyID) :
            (Item->CharacterIndex && Item->CharacterIndex != Character->CharacterIndex && !Expired);
        OwnedByOther |= (Item->ReservedNation && Item->ReservedNation != Character->Nation) ||
            (RTItemIsLegacyWeapon(Item->Item) && NationWarLegacyHolds(Character));
        if (OwnedByOther) { Response->Result = S2C_DATA_LOOT_RESULT_OWNERSHIP_ERROR; break; }

        struct _RTItemSlot Slot = { 0 };
        Slot.Item = Item->Item;
        Slot.ItemOptions = Item->ItemOptions;
        Slot.ItemDuration.Serial = RTItemDurationWord(Item->DurationIndex, 0);
        Bool Installed = false;
        RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Slot.Item.ID);
        if (ItemData && ItemData->MaxStackSize > 1 &&
            ItemData->ItemType != RUNTIME_ITEM_TYPE_QUEST_S && ItemData->ItemType != RUNTIME_ITEM_TYPE_QUEST_N) {
            UInt64 Mask = RTItemStackCountMask(ItemData->ItemType);
            UInt64 Limit = MIN((UInt64)ItemData->MaxStackSize, Mask);
            UInt64 AddCount = MAX(1, Slot.ItemOptions & Mask);
            for (Int32 StackIndex = 0; StackIndex < Character->InventoryInfo.Count; StackIndex++) {
                RTItemSlotRef Stack = &Character->InventoryInfo.Slots[StackIndex];
                if (Stack->Item.Serial != Slot.Item.Serial || Stack->ItemDuration.Serial != Slot.ItemDuration.Serial ||
                    (Stack->ItemOptions & ~Mask) != (Slot.ItemOptions & ~Mask)) continue;
                UInt64 CurrentCount = MAX(1, Stack->ItemOptions & Mask);
                if (CurrentCount >= Limit || AddCount > Limit - CurrentCount) continue;
                Stack->ItemOptions = (Slot.ItemOptions & ~Mask) | (CurrentCount + AddCount);
                Slot = *Stack;
                Installed = true;
                break;
            }
        }
        if (!Installed) {
            Int32 FreeSlot = RTInventoryGetNextFreeSlotIndex(Runtime, &Character->InventoryInfo);
            if (FreeSlot >= 0 && FreeSlot < RUNTIME_INVENTORY_TOTAL_SIZE) {
                Slot.SlotIndex = (UInt16)FreeSlot;
                Installed = RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Slot);
            }
        }
        if (!Installed) { Response->Result = S2C_DATA_LOOT_RESULT_SLOTINUSE_ERROR; break; }

        LogMessageFormat(LOG_LEVEL_CONNECTION, "LOOT list item: character=%d map=%d item=%llu options=%llu slot=%u",
            Character->CharacterIndex, World->WorldIndex, (unsigned long long)Slot.Item.Serial, (unsigned long long)Slot.ItemOptions,
            (UInt32)Slot.SlotIndex);
        S2C_DATA_LOOT_ITEM_LIST_SLOT* Result = PacketAppendStruct(S2C_DATA_LOOT_ITEM_LIST_SLOT);
        Result->ItemID = Slot.Item.Serial;
        Result->ItemOptions = Slot.ItemOptions;
        Result->InventorySlotIndex = Slot.SlotIndex;
        Result->Duration = Slot.ItemDuration.Serial;
        CountLootedItem(Server, Client, Runtime, Item->Item, Item->ItemOptions);
        Looted[Done].Entity = Entry->Entity;
        Looted[Done].UniqueKey = Entry->UniqueKey;
        Done += 1;
    }
    Response->Count = Done;
    if (Done) {
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    }
    LogMessageFormat(Done ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR, "LOOT list: character=%d map=%d requested=%u looted=%u result=0x%X",
        Character->CharacterIndex, World ? World->WorldIndex : -1, (UInt32)Packet->Count, (UInt32)Done, Response->Result);
    SocketSend(Socket, Connection, Response);
    /* So depois do envio: o despawn (e o contador da Arena) montam pacotes no mesmo buffer global e corrompiam esta resposta
       (coleta em lote falhando e item fantasma no chat, 16/11). */
    for (Int32 Index = 0; World && Index < Done; Index++) {
        RTWorldItemRef Item = RTWorldGetItem(Runtime, World, Looted[Index].Entity, Looted[Index].UniqueKey);
        if (Item) RTWorldDespawnLootedItem(Runtime, World, Item, Character->ID);
    }
    return;

error:
    return SocketDisconnect(Socket, Connection);
}

#pragma pack(push, 1)
struct _LootCurrencyResult {
    UInt8 Result;
    UInt64 Currency;
};
#pragma pack(pop)

static Void LootSoloCurrency(SocketRef Socket, SocketConnectionRef Connection, RTRuntimeRef Runtime,
    RTWorldRef World, RTCharacterRef Character, C2S_DATA_LOOT_CURRENCY_ITEM* Packet) {
    struct _LootCurrencyResult Results[(UINT16_MAX - offsetof(S2C_DATA_LOOT_CURRENCY_ITEM, Result)) / sizeof(struct _LootCurrencyResult)];
    UInt64 Currency = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    Int32 Count = Packet->Count;
    Bool Collected[RUNTIME_MEMORY_MAX_ITEM_COUNT] = {0};
    for (Int32 Index = 0; Index < Count; Index++) {
        C2S_DATA_LOOT_CURRENCY_ITEM_INDEX* Entry = &Packet->Data[Index];
        RTWorldItemRef Item = RTWorldGetItem(Runtime, World, Entry->Entity, Entry->UniqueKey);
        UInt8 Result = S2C_DATA_LOOT_RESULT_UNKNOWN1;
        if (Item && Item->Item.ID == RUNTIME_ITEM_ID_CURRENCY && !Collected[Item - World->Items]) {
            Bool OwnedByOther = Item->PartyID || (Item->CharacterIndex && Item->CharacterIndex != Character->CharacterIndex &&
                (!Item->OwnershipExpiration || GetMonotonicMilliseconds() < Item->OwnershipExpiration));
            if (OwnedByOther) {
                Result = S2C_DATA_LOOT_RESULT_OWNERSHIP_ERROR;
            } else if (Currency >= RUNTIME_CHARACTER_MAX_ALZ) {
                Result = S2C_DATA_LOOT_RESULT_SLOTINUSE_ERROR;
            } else {
                Currency += MIN(Item->ItemOptions, RUNTIME_CHARACTER_MAX_ALZ - Currency);
                Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = Currency;
                Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
                Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
                Collected[Item - World->Items] = true;
                Result = S2C_DATA_LOOT_RESULT_SUCCESS;
            }
        }
        Results[Index].Result = Result;
        Results[Index].Currency = Currency;
    }
    // EP42 confirms each balance before notifying that the corresponding piles disappeared.
    S2C_DATA_LOOT_CURRENCY_ITEM* Response = PacketInit(S2C_DATA_LOOT_CURRENCY_ITEM);
    Response->Command = S2C_LOOT_CURRENCY_ITEM;
    Response->Count = Count;
    Response->Signature.Length = offsetof(S2C_DATA_LOOT_CURRENCY_ITEM, Result);
    if (Count) PacketAppendMemoryCopy(Results, Count * sizeof(Results[0]));
    SocketSend(Socket, Connection, Response);
    for (Int32 Index = 0; Index < Count; Index++) {
        if (Results[Index].Result != S2C_DATA_LOOT_RESULT_SUCCESS) continue;
        C2S_DATA_LOOT_CURRENCY_ITEM_INDEX* Entry = &Packet->Data[Index];
        RTWorldItemRef Item = RTWorldGetItem(Runtime, World, Entry->Entity, Entry->UniqueKey);
        if (Item) RTWorldDespawnLootedItem(Runtime, World, Item, Character->ID);
    }
}

CLIENT_PROCEDURE_BINDING(LOOT_CURRENCY_ITEM) {
    if (!Character || Packet->Signature.Length < sizeof(*Packet) ||
        Packet->Count > (UINT16_MAX - offsetof(S2C_DATA_LOOT_CURRENCY_ITEM, Result)) / sizeof(struct _LootCurrencyResult)) goto error;

    Int32 PacketLength = sizeof(C2S_DATA_LOOT_CURRENCY_ITEM) + sizeof(C2S_DATA_LOOT_CURRENCY_ITEM_INDEX) * Packet->Count;
    if (Packet->Signature.Length != PacketLength) goto error;

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!World) goto error;

    LogMessageFormat(LOG_LEVEL_CONNECTION, "Pickup Alz: character=%d map=%d count=%u party=%d",
        Character->CharacterIndex, World->WorldIndex, (UInt32)Packet->Count, Client->PartyID);

    if (Client->ClientVersion == 681 && !Client->PartyID) {
        UInt64 CurrencyBefore = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
        LootSoloCurrency(Socket, Connection, Runtime, World, Character, Packet);
        EventPassCount(Server, Client, EVENT_PASS_MISSION_LOOT_ALZ, 0,
            Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] - CurrencyBefore);
        return;
    }

    S2C_DATA_LOOT_CURRENCY_ITEM* Response = PacketInit(S2C_DATA_LOOT_CURRENCY_ITEM);
    Response->Command = S2C_LOOT_CURRENCY_ITEM;

    UInt64 TotalCurrencyLooted = 0;
    Int32 LootedCount = 0;

    for (Int32 Index = 0; Index < Packet->Count; Index++) {
        C2S_DATA_LOOT_CURRENCY_ITEM_INDEX* ItemIndex = &Packet->Data[Index];
        RTWorldItemRef Item = RTWorldGetItem(Runtime, World, ItemIndex->Entity, ItemIndex->UniqueKey);
        if (!Item) continue;

        // TODO: Check character distance to item?
        
        if (Item->Item.ID != RUNTIME_ITEM_ID_CURRENCY) continue;

        Timestamp Now = GetMonotonicMilliseconds();
        Bool OwnershipExpired = (Item->OwnershipExpiration != 0 && Now >= Item->OwnershipExpiration);

        if (!OwnershipExpired) {
            if (Item->PartyID != 0 && Client->PartyID != Item->PartyID) continue;
            if (Item->PartyID == 0 && Item->CharacterIndex != 0 && Item->CharacterIndex != Character->CharacterIndex) continue;
        } else {
            if (Item->PartyID != 0 && Client->PartyID != Item->PartyID) continue;
        }

        if (Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] >= RUNTIME_CHARACTER_MAX_ALZ) {
            continue;
        }

        TotalCurrencyLooted += Item->ItemOptions;
        LootedCount++;
        RTWorldDespawnLootedItem(Runtime, World, Item, Character->ID);
    }

    if (LootedCount == 0) {
        if (Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] >= RUNTIME_CHARACTER_MAX_ALZ) {
            Response->Result = S2C_DATA_LOOT_RESULT_SLOTINUSE_ERROR;
        } else {
            Response->Result = S2C_DATA_LOOT_RESULT_SUCCESS;
        }
        Response->Currency = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
        return SocketSend(Socket, Connection, Response);
    }

    Response->Count = LootedCount;

    ClientContextRef Members[64];
    Int32 MemberCount = 0;
    if (Client->PartyID != 0) {
        for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
            SocketConnectionRef Conn = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
            ClientContextRef TargetClient = Conn ? (ClientContextRef)Conn->Userdata : NULL;
            if (!TargetClient || (Conn->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) || !TargetClient->CharacterEntity.Serial) continue;
            if (TargetClient->PartyID == Client->PartyID) {
                RTCharacterRef TargetChar = RTRuntimeGetCharacter(Runtime, TargetClient->CharacterEntity);
                if (TargetChar && TargetChar->Info.Position.WorldID == Character->Info.Position.WorldID) {
                    Members[MemberCount++] = TargetClient;
                    if (MemberCount >= 64) break;
                }
            }
        }
    }

    if (MemberCount > 1) {
        UInt64 Share = TotalCurrencyLooted / MemberCount;
        UInt64 Remainder = TotalCurrencyLooted % MemberCount;

        for (Int32 i = 0; i < MemberCount; i++) {
            ClientContextRef Member = Members[i];
            UInt64 Amount = Share + (Member == Client ? Remainder : 0);
            RTCharacterRef MemberChar = RTRuntimeGetCharacter(Runtime, Member->CharacterEntity);
            if (!MemberChar) continue;
            EventPassCount(Server, Member, EVENT_PASS_MISSION_LOOT_ALZ, 0, Amount);

            /* Quem ja passou do limite nao recebe, mas tambem nao perde o que tem */
            UInt64 Balance = MemberChar->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
            if (Balance < RUNTIME_CHARACTER_MAX_ALZ) {
                MemberChar->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = Balance + MIN(Amount, RUNTIME_CHARACTER_MAX_ALZ - Balance);
            }
            MemberChar->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
            MemberChar->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

            S2C_DATA_PARTY_ALZ_NOTIFY* AlzNotify = PacketInit(S2C_DATA_PARTY_ALZ_NOTIFY);
            AlzNotify->Command = S2C_PARTY_ALZ_NOTIFY;
            AlzNotify->Amount = Amount;
            AlzNotify->TotalCurrency = MemberChar->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
            AlzNotify->Unknown1 = 1;
            SocketSend(Server->ClientSocket, Member->Connection, AlzNotify);
        }

        Response->Result = 0x62;
        Response->Currency = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    } else {
        UInt64 PreviousCurrency = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = MIN(
            RUNTIME_CHARACTER_MAX_ALZ,
            Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] + TotalCurrencyLooted
        );
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
        EventPassCount(Server, Client, EVENT_PASS_MISSION_LOOT_ALZ, 0,
            Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] - PreviousCurrency);

        S2C_DATA_PARTY_ALZ_NOTIFY* AlzNotify = PacketInit(S2C_DATA_PARTY_ALZ_NOTIFY);
        AlzNotify->Command = S2C_PARTY_ALZ_NOTIFY;
        AlzNotify->Amount = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] - PreviousCurrency;
        AlzNotify->TotalCurrency = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
        AlzNotify->Unknown1 = 1;
        SocketSend(Socket, Connection, AlzNotify);
        Response->Result = 0x62;
        Response->Currency = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    }

    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}
