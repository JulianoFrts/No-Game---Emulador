#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "GuildTreasureBP.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include <RuntimeLib/ForceCoreOption.h>
#include <RuntimeLib/Inventory.h>

#define UPGRADE_HANDLER_MAX_SAFEGUARD_SLOTS 32

static Bool UpgradeHasSurvivingEarlierCoreSlot(
    RTRuntimeRef Runtime,
    RTCharacterInventoryInfoRef Inventory,
    const UInt16* CoreSlotIndices,
    Int32 CoreSlotCount
) {
    if (!Runtime || !Inventory || !CoreSlotIndices || CoreSlotCount <= 1) return false;
    for (Int32 Index = 0; Index < CoreSlotCount - 1; Index++) {
        if (RTInventoryGetSlot(Runtime, Inventory, CoreSlotIndices[Index]) != NULL) {
            return true;
        }
    }
    return false;
}

static Void UpgradeSendRemainingMaterials(
    RTRuntimeRef Runtime,
    SocketRef Socket,
    SocketConnectionRef Connection,
    RTCharacterInventoryInfoRef Inventory,
    Int32 CoreSlotCount,
    const UInt16* CoreSlotIndices,
    Int32 SafeguardSlotCount,
    const UInt16* SafeguardSlotIndices
) {
    S2C_DATA_NFY_CREATE_ITEM* Notification = PacketInit(S2C_DATA_NFY_CREATE_ITEM);
    Notification->Command = S2C_NFY_CREATE_ITEM;

    Int32 CoreCount = CoreSlotIndices && CoreSlotCount > 0 ? CoreSlotCount : 0;
    Int32 SafeCount = SafeguardSlotIndices && SafeguardSlotCount > 0 ? SafeguardSlotCount : 0;
    Int32 Count = CoreCount + SafeCount;
    for (Int32 Index = 0; Index < Count; Index++) {
        UInt16 SlotIndex = Index < CoreCount
            ? CoreSlotIndices[Index]
            : SafeguardSlotIndices[Index - CoreCount];
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, Inventory, SlotIndex);
        if (!Slot) continue;

        S2C_NFY_CREATE_ITEM_SLOT* Entry = PacketAppendStruct(S2C_NFY_CREATE_ITEM_SLOT);
        Entry->ItemID = Slot->Item.Serial;
        Entry->ItemOptions = Slot->ItemOptions;
        Entry->InventorySlotIndex = Slot->SlotIndex;
        Entry->ItemDuration = Slot->ItemDuration.Serial;
        Notification->ItemCount++;
    }

    if (Notification->ItemCount > 0) SocketSend(Socket, Connection, Notification);
}

static Void UpgradeRefreshExpiration(ClientContextRef Client) {
    if (!Client) return;
    if (Client->UpgradePoint > 0 && Client->UpgradePointExpiresAt > 0 &&
        GetTimestamp() >= Client->UpgradePointExpiresAt) {
        Client->UpgradePoint = 0;
        Client->UpgradePointExpiresAt = 0;
        UpgradePointsSaveCharacter(Client);
    }
}

static Void UpgradeSendPointsUpdate(
    SocketRef Socket,
    SocketConnectionRef Connection,
    ClientContextRef Client
) {
    if (!Socket || !Connection || !Client) return;
    S2C_DATA_UPDATE_UPGRAGE_POINTS* Notification = PacketInit(S2C_DATA_UPDATE_UPGRAGE_POINTS);
    Notification->Command = S2C_UPDATE_UPGRAGE_POINTS;
    Notification->UpgradePoint = MAX(0, Client->UpgradePoint);
    Notification->Timestamp = (Client->UpgradePoint > 0 && Client->UpgradePointExpiresAt > 0)
        ? (UInt64)Client->UpgradePointExpiresAt
        : 0ULL;
    SocketSend(Socket, Connection, Notification);
}

static Void UpgradeCheckFailPointTreasure(
    SocketRef Socket,
    SocketConnectionRef Connection,
    ClientContextRef Client,
    RTCharacterRef Character,
    Int32 PrevPoints,
    Int32 NewPoints
) {
    static const Int32 kMilestones[] = {
        1500, 2000, 2500, 3000, 3500, 4500, 5500, 6500, 8000, 9500, 11500, 13500, 15500
    };
    for (Int32 Index = 0; Index < (Int32)(sizeof(kMilestones) / sizeof(kMilestones[0])); Index++) {
        Int32 Milestone = kMilestones[Index];
        if (PrevPoints < Milestone && NewPoints >= Milestone) {
            GuildTreasureBPOnUpgradeEvent(
                Socket, Connection, Client, Character,
                GUILD_TREASURE_UPGRADE_TYPE_FAIL_POINT, Milestone
            );
        }
    }
}

static Void UpgradeCommitPointChanges(
    SocketRef Socket,
    SocketConnectionRef Connection,
    ClientContextRef Client,
    RTCharacterRef Character,
    Int32 PrevPoints,
    Int32 FailPointsAdded
) {
    if (!Client) return;
    if (FailPointsAdded > 0) {
        Client->UpgradePointExpiresAt = GetTimestamp() + 86400ULL;
        Client->UpgradeCumulativeFailPoints += FailPointsAdded;
    } else if (Client->UpgradePoint <= 0) {
        Client->UpgradePoint = 0;
        Client->UpgradePointExpiresAt = 0;
    }

    if (Client->UpgradePoint != PrevPoints || FailPointsAdded > 0) {
        UpgradePointsSaveCharacter(Client);
        UpgradeSendPointsUpdate(Socket, Connection, Client);
    }

    if (FailPointsAdded > 0) {
        UpgradeCheckFailPointTreasure(Socket, Connection, Client, Character, PrevPoints, Client->UpgradePoint);
    }
}

CLIENT_PROCEDURE_BINDING(ADD_FORCE_SLOT_OPTION) {
    if (!Character) goto error;

    S2C_DATA_ADD_FORCE_SLOT_OPTION* Response = PacketInit(S2C_DATA_ADD_FORCE_SLOT_OPTION);
    Response->Command = S2C_ADD_FORCE_SLOT_OPTION;
    Response->Result = 0;
    Response->ItemOptions = 0;
    Response->OptionScrollProtected = 0;

    Int32 Seed = (Int32)(GetMonotonicMilliseconds() ^ (UInt64)(UInt32)Character->CharacterIndex ^ (UInt64)(UInt32)Packet->ItemSlotIndex);
    UInt64 NewItemOptions = 0;
    UInt8 ScrollProtected = 0;
    if (RTForceCoreAddSlotOption(
        Runtime,
        Character,
        Packet->ItemSlotIndex,
        Packet->CatalystSlotIndex,
        Packet->OptionScrollSlotIndex,
        Packet->ProtecterSlotIndex,
        Packet->ForceCoreCount,
        Packet->ForceCoreSlotIndices,
        &Seed,
        &NewItemOptions,
        &ScrollProtected
    )) {
        Response->Result = 1;
        Response->ItemOptions = NewItemOptions;
        Response->OptionScrollProtected = ScrollProtected;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    }

    SocketSend(Socket, Connection, Response);
    return;

error:
    SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(UPGRADE_ITEM_LEVEL) {
    UInt8 Result = RUNTIME_UPGRADE_RESULT_ERROR;
    UInt8 ConsumedSafeguardCount = 0;
    Bool RefreshMaterials = false;
    struct _RTItemSlot Item = { 0 };
    UInt32 RemainingLastCoreSlotCount = 0;
    UInt64 RemainingAlz = Character ? Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] : 0;

    if (Character && Client && Packet &&
        Packet->Signature.Length >= sizeof(*Packet) &&
        Packet->CoreSlotCount > 0 &&
        Packet->CoreSlotCount <= 120 &&
        Packet->SafeguardSlotCount <= UPGRADE_HANDLER_MAX_SAFEGUARD_SLOTS) {
        size_t ExpectedBytes = sizeof(*Packet) + (size_t)Packet->SafeguardSlotCount * sizeof(UInt16);
        if (Packet->Signature.Length >= ExpectedBytes) {
            UpgradeRefreshExpiration(Client);
            Int32 PrevPoints = Client->UpgradePoint;
            Int32 FailPointsAdded = 0;
            Int32 Seed = GetMonotonicMilliseconds();
            const UInt16* Safeguards = Packet->SafeguardSlotCount > 0 ? Packet->SafeguardSlotIndices : NULL;

            Result = RTUpgradeInventoryItemLevelEP42(
                Runtime,
                &Character->InventoryInfo,
                Packet->InventorySlotIndex,
                Packet->CoreSlotCount,
                Packet->CoreSlotIndices,
                Packet->SafeguardSlotCount,
                Safeguards,
                &Client->UpgradePoint,
                &FailPointsAdded,
                &Seed,
                &Item,
                &RemainingLastCoreSlotCount,
                &ConsumedSafeguardCount
            );

            if (Result != RUNTIME_UPGRADE_RESULT_ERROR && Result != RUNTIME_UPGRADE_RESULT_CANNOT) {
                RefreshMaterials = Client->ClientVersion == 681 &&
                    (Result == RUNTIME_UPGRADE_RESULT_DESTROYED ||
                     (ConsumedSafeguardCount > 0 && Packet->SafeguardSlotCount > 1) ||
                     UpgradeHasSurvivingEarlierCoreSlot(
                         Runtime,
                         &Character->InventoryInfo,
                         Packet->CoreSlotIndices,
                         Packet->CoreSlotCount
                     ));
                Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
                Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

                UpgradeCommitPointChanges(Socket, Connection, Client, Character, PrevPoints, FailPointsAdded);
                if ((Result == RUNTIME_UPGRADE_RESULT_UPGRADE_1 || Result == RUNTIME_UPGRADE_RESULT_UPGRADE_2) &&
                    Item.Item.UpgradeLevel >= 15) {
                    GuildTreasureBPOnUpgradeEvent(
                        Socket, Connection, Client, Character,
                        GUILD_TREASURE_UPGRADE_TYPE_NORMAL, (Int32)Item.Item.UpgradeLevel
                    );
                }
            }
        }
    }

    S2C_DATA_UPGRADE_ITEM_LEVEL* Response = PacketInit(S2C_DATA_UPGRADE_ITEM_LEVEL);
    Response->Command = S2C_UPGRADE_ITEM_LEVEL;
    Response->Result = Result;
    Response->ItemID = Item.Item.Serial;
    Response->ItemOption = Item.ItemOptions;
    Response->ItemDuration = Item.ItemDuration.Serial;
    Response->ConsumedSafeguardCount = Client && Client->ClientVersion == 681 ? ConsumedSafeguardCount : 0;
    Response->RemainingAlz = RemainingAlz;
    Response->RemainingLastCoreSlotCount = RemainingLastCoreSlotCount;
    SocketSend(Socket, Connection, Response);

    // Client deletes all earlier core slots and shares one safeguard count in 951; re-create surviving slots.
    if (RefreshMaterials) {
        UpgradeSendRemainingMaterials(
            Runtime,
            Socket,
            Connection,
            &Character->InventoryInfo,
            Packet->CoreSlotCount,
            Packet->CoreSlotIndices,
            Packet->SafeguardSlotCount,
            Packet->SafeguardSlotIndices
        );
    }
}

static Void HandleChaosUpgrade(
    RTRuntimeRef Runtime,
    SocketRef Socket,
    SocketConnectionRef Connection,
    ClientContextRef Client,
    RTCharacterRef Character,
    UInt16 PacketLength,
    size_t HeaderSize,
    UInt16 InventorySlotIndex,
    UInt16 CoreSlotCount,
    UInt16 SafeguardSlotCount,
    const UInt16* SlotIndices
) {
    UInt8 Result = RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;
    UInt32 RemainingLastCoreSlotCount = 0;
    UInt8 ConsumedSafeguardCount = 0;
    Bool RefreshMaterials = false;
    const UInt16* Cores = NULL;
    const UInt16* Safeguards = NULL;

    if (Character && Client &&
        PacketLength >= HeaderSize &&
        CoreSlotCount > 0 &&
        CoreSlotCount <= 120 &&
        SafeguardSlotCount <= UPGRADE_HANDLER_MAX_SAFEGUARD_SLOTS) {
        size_t ExpectedBytes = HeaderSize + (size_t)(CoreSlotCount + SafeguardSlotCount) * sizeof(UInt16);
        if (PacketLength >= ExpectedBytes) {
            UpgradeRefreshExpiration(Client);
            Int32 PrevPoints = Client->UpgradePoint;
            Int32 FailPointsAdded = 0;
            Int32 Seed = GetMonotonicMilliseconds();
            struct _RTItemSlot Item = { 0 };
            Cores = SlotIndices;
            Safeguards = SafeguardSlotCount > 0 ? &SlotIndices[CoreSlotCount] : NULL;

            Result = RTUpgradeInventoryChaosLevelEP42(
                Runtime,
                &Character->InventoryInfo,
                InventorySlotIndex,
                CoreSlotCount,
                Cores,
                SafeguardSlotCount,
                Safeguards,
                &Client->UpgradePoint,
                &FailPointsAdded,
                &Seed,
                &Item,
                &RemainingLastCoreSlotCount,
                &ConsumedSafeguardCount
            );

            if (Result != RUNTIME_CHAOS_UPGRADE_RESULT_ERROR) {
                RefreshMaterials = Client->ClientVersion == 681 &&
                    (Result == RUNTIME_CHAOS_UPGRADE_RESULT_DESTROYED ||
                     (ConsumedSafeguardCount > 0 && SafeguardSlotCount > 1) ||
                     UpgradeHasSurvivingEarlierCoreSlot(
                         Runtime,
                         &Character->InventoryInfo,
                         Cores,
                         CoreSlotCount
                     ));
                Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
                Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

                UpgradeCommitPointChanges(Socket, Connection, Client, Character, PrevPoints, FailPointsAdded);
                if ((Result == RUNTIME_CHAOS_UPGRADE_RESULT_UPGRADE_1 ||
                     Result == RUNTIME_CHAOS_UPGRADE_RESULT_UPGRADE_2) &&
                    Item.Item.UpgradeLevel >= 10) {
                    GuildTreasureBPOnUpgradeEvent(
                        Socket, Connection, Client, Character,
                        GUILD_TREASURE_UPGRADE_TYPE_CHAOS, (Int32)Item.Item.UpgradeLevel
                    );
                }
            }
        }
    }

    S2C_DATA_CHAOS_UPGRADE* Response = PacketInit(S2C_DATA_CHAOS_UPGRADE);
    Response->Command = S2C_CHAOS_UPGRADE;
    Response->Result = Result;
    Response->ConsumedSafeguardCount = Client && Client->ClientVersion == 681 ? ConsumedSafeguardCount : 0;
    Response->RemainingLastCoreSlotCount = RemainingLastCoreSlotCount;
    SocketSend(Socket, Connection, Response);

    if (RefreshMaterials) {
        UpgradeSendRemainingMaterials(
            Runtime,
            Socket,
            Connection,
            &Character->InventoryInfo,
            CoreSlotCount,
            Cores,
            SafeguardSlotCount,
            Safeguards
        );
    }
}

CLIENT_PROCEDURE_BINDING(CHAOS_UPGRADE) {
    if (!Packet) return;
    HandleChaosUpgrade(
        Runtime, Socket, Connection, Client, Character,
        Packet->Signature.Length, sizeof(*Packet),
        Packet->InventorySlotIndex, Packet->CoreSlotCount, Packet->SafeguardSlotCount, Packet->SlotIndices
    );
}

CLIENT_PROCEDURE_BINDING(CHAOS_SEAL_UPGRADE) {
    if (!Packet) return;
    HandleChaosUpgrade(
        Runtime, Socket, Connection, Client, Character,
        Packet->Signature.Length, sizeof(*Packet),
        Packet->InventorySlotIndex, Packet->CoreSlotCount, Packet->SafeguardSlotCount, Packet->SlotIndices
    );
}

CLIENT_PROCEDURE_BINDING(DIVINE_UPGRADE) {
    UInt8 Result = RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;
    UInt8 Delta = 0;
    UInt32 RemainingLastCoreSlotCount = 0;
    UInt8 ConsumedSafeguardCount = 0;
    Bool RefreshMaterials = false;
    const UInt16* Cores = NULL;
    const UInt16* Safeguards = NULL;

    if (Character && Client && Packet &&
        Packet->Signature.Length >= sizeof(*Packet) &&
        Packet->CoreSlotCount <= 120 &&
        Packet->SafeguardSlotCount <= UPGRADE_HANDLER_MAX_SAFEGUARD_SLOTS) {
        size_t ExpectedBytes = sizeof(*Packet) +
            (size_t)(Packet->CoreSlotCount + Packet->SafeguardSlotCount) * sizeof(UInt16);
        if (Packet->Signature.Length >= ExpectedBytes) {
            Int32 Seed = GetMonotonicMilliseconds();
            struct _RTItemSlot Item = { 0 };
            Cores = Packet->CoreSlotCount > 0 ? Packet->SlotIndices : NULL;
            Safeguards = Packet->SafeguardSlotCount > 0 ? &Packet->SlotIndices[Packet->CoreSlotCount] : NULL;

            Result = RTUpgradeInventoryDivineLevelEP42(
                Runtime,
                &Character->InventoryInfo,
                Packet->InventorySlotIndex,
                Packet->CoreSlotCount,
                Cores,
                Packet->SafeguardSlotCount,
                Safeguards,
                &Seed,
                &Item,
                &Delta,
                &RemainingLastCoreSlotCount,
                &ConsumedSafeguardCount
            );

            if (Result != RUNTIME_DIVINE_UPGRADE_RESULT_ERROR) {
                RefreshMaterials = Client->ClientVersion == 681 &&
                    ((ConsumedSafeguardCount > 0 && Packet->SafeguardSlotCount > 1) ||
                     UpgradeHasSurvivingEarlierCoreSlot(
                         Runtime,
                         &Character->InventoryInfo,
                         Cores,
                         Packet->CoreSlotCount
                     ));
                Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
                Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

                if (Result == RUNTIME_DIVINE_UPGRADE_RESULT_UPGRADE && Item.Item.DivineLevel >= 7) {
                    GuildTreasureBPOnUpgradeEvent(
                        Socket, Connection, Client, Character,
                        GUILD_TREASURE_UPGRADE_TYPE_DIVINE, (Int32)Item.Item.DivineLevel
                    );
                }
            }
        }
    }

    S2C_DATA_DIVINE_UPGRADE* Response = PacketInit(S2C_DATA_DIVINE_UPGRADE);
    Response->Command = S2C_DIVINE_UPGRADE;
    Response->Result = Result;
    Response->Delta = Delta;
    Response->ConsumedSafeguardCount = Client && Client->ClientVersion == 681 ? ConsumedSafeguardCount : 0;
    Response->RemainingLastCoreSlotCount = RemainingLastCoreSlotCount;
    SocketSend(Socket, Connection, Response);

    if (RefreshMaterials) {
        UpgradeSendRemainingMaterials(
            Runtime,
            Socket,
            Connection,
            &Character->InventoryInfo,
            Packet->CoreSlotCount,
            Cores,
            Packet->SafeguardSlotCount,
            Safeguards
        );
    }
}
