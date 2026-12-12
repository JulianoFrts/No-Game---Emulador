#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <CoreLib/Archive.h>
#include <CoreLib/FileIO.h>
#include <RuntimeLib/RuntimeLib.h>
#include <RuntimeLib/Upgrade.h>
#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/ClientProtocol.h"
#include "WorldSvr/GuildTreasureBP.h"
#include "WorldSvr/UpgradeLoader.h"

_Static_assert(sizeof(C2S_DATA_UPGRADE_ITEM_LEVEL) == 259, "C2S 951 fixed size must be 259");
_Static_assert(offsetof(C2S_DATA_UPGRADE_ITEM_LEVEL, CoreSlotCount) == 16, "C2S 951 CoreSlotCount offset must be 16");
_Static_assert(offsetof(C2S_DATA_UPGRADE_ITEM_LEVEL, SafeguardSlotCount) == 17, "C2S 951 SafeguardSlotCount offset must be 17");
_Static_assert(offsetof(C2S_DATA_UPGRADE_ITEM_LEVEL, SafeguardSlotIndices) == 259, "C2S 951 SafeguardSlotIndices offset must be 259");

_Static_assert(sizeof(S2C_DATA_UPGRADE_ITEM_LEVEL) == 40, "S2C 951 size must be 40");
_Static_assert(offsetof(S2C_DATA_UPGRADE_ITEM_LEVEL, ConsumedSafeguardCount) == 27, "S2C 951 safeguard count offset must be 27");
_Static_assert(offsetof(S2C_DATA_UPGRADE_ITEM_LEVEL, RemainingAlz) == 28, "S2C 951 RemainingAlz offset must be 28");
_Static_assert(offsetof(S2C_DATA_UPGRADE_ITEM_LEVEL, RemainingLastCoreSlotCount) == 36, "S2C 951 RemainingLastCoreSlotCount offset must be 36");

_Static_assert(sizeof(S2C_DATA_UPDATE_UPGRAGE_POINTS) == 18, "S2C 2506 size must be 18");
_Static_assert(offsetof(S2C_DATA_UPDATE_UPGRAGE_POINTS, Timestamp) == 10, "S2C 2506 Timestamp offset must be 10");

_Static_assert(sizeof(C2S_DATA_CHAOS_UPGRADE) == 20, "C2S 2534 size must be 20");
_Static_assert(sizeof(C2S_DATA_CHAOS_SEAL_UPGRADE) == 20, "C2S 2945 size must be 20");
_Static_assert(sizeof(S2C_DATA_CHAOS_UPGRADE) == 12, "S2C 2534 size must be 12");
_Static_assert(offsetof(S2C_DATA_CHAOS_UPGRADE, ConsumedSafeguardCount) == 7, "S2C 2534 ConsumedSafeguardCount offset must be 7");
_Static_assert(offsetof(S2C_DATA_CHAOS_UPGRADE, RemainingLastCoreSlotCount) == 8, "S2C 2534 RemainingLastCoreSlotCount offset must be 8");

_Static_assert(sizeof(C2S_DATA_DIVINE_UPGRADE) == 16, "C2S 2765 size must be 16");
_Static_assert(sizeof(S2C_DATA_DIVINE_UPGRADE) == 13, "S2C 2765 size must be 13");
_Static_assert(offsetof(S2C_DATA_DIVINE_UPGRADE, ConsumedSafeguardCount) == 8, "S2C 2765 ConsumedSafeguardCount offset must be 8");
_Static_assert(offsetof(S2C_DATA_DIVINE_UPGRADE, RemainingLastCoreSlotCount) == 9, "S2C 2765 RemainingLastCoreSlotCount offset must be 9");

_Static_assert(sizeof(C2S_DATA_NOTICE_SYSTEM_UPDATE) == 19, "C2S 3153 size must be 19");

static Int32 UpgradeSeed;
static UInt16 UpgradeCommands[3];
static size_t UpgradeCommandCount;
static S2C_DATA_UPGRADE_ITEM_LEVEL UpgradeResult;
static S2C_DATA_CHAOS_UPGRADE ChaosUpgradeResult;
static S2C_DATA_UPDATE_UPGRAGE_POINTS UpgradePoints;
static UInt16 MaterialCount;
static S2C_NFY_CREATE_ITEM_SLOT Materials[4];
static Int32 PointSaveCount;

Timestamp __wrap_GetMonotonicMilliseconds(void) { return UpgradeSeed; }

Bool __wrap_UpgradePointsSaveCharacter(ClientContextRef Client) {
    PointSaveCount++;
    return true;
}

Void __wrap_GuildTreasureBPOnUpgradeEvent(
    SocketRef Socket, SocketConnectionRef Connection, ClientContextRef Client,
    RTCharacterRef Character, Int32 UpgradeType, Int32 Value
) {
    assert(false);
}

Void SocketSend(SocketRef Socket, SocketConnectionRef Connection, Void* Packet) {
    const S2C_DATA_UPGRADE_ITEM_LEVEL* Header = Packet;
    assert(UpgradeCommandCount < sizeof(UpgradeCommands) / sizeof(*UpgradeCommands));
    UpgradeCommands[UpgradeCommandCount++] = Header->Command;
    switch (Header->Command) {
    case S2C_UPGRADE_ITEM_LEVEL:
        UpgradeResult = *Header;
        break;
    case S2C_CHAOS_UPGRADE:
        ChaosUpgradeResult = *(S2C_DATA_CHAOS_UPGRADE*)Packet;
        break;
    case S2C_UPDATE_UPGRAGE_POINTS:
        UpgradePoints = *(S2C_DATA_UPDATE_UPGRAGE_POINTS*)Packet;
        break;
    case S2C_NFY_CREATE_ITEM: {
        const S2C_DATA_NFY_CREATE_ITEM* Items = Packet;
        MaterialCount = Items->ItemCount;
        assert(MaterialCount <= sizeof(Materials) / sizeof(*Materials));
        assert(Items->Signature.Length == sizeof(*Items) + MaterialCount * sizeof(*Materials));
        memcpy(Materials, Items->Items, MaterialCount * sizeof(*Materials));
        break;
    }
    default:
        assert(false);
    }
}

static void SetupItemData(
    RTRuntimeRef Runtime,
    Int32 ItemID,
    Int32 ItemType,
    Int32 Grade,
    UInt8 EnchantCodeLink,
    Int32 MaxStack,
    Int32 Opt0
) {
    assert(Runtime->ItemDataCount < RUNTIME_MEMORY_MAX_ITEM_DATA_COUNT);
    RTItemDataRef Data = &Runtime->ItemData[Runtime->ItemDataCount++];
    memset(Data, 0, sizeof(*Data));
    Data->ItemID = ItemID;
    Data->ItemType = ItemType;
    Data->Grade = Grade;
    Data->EnchantCodeLink = EnchantCodeLink;
    Data->MaxStackSize = MaxStack;
    Data->ClientMaxStackSize = MaxStack;
    Data->Width = 1;
    Data->Height = 1;
    Data->Options[0] = Opt0;
}

static void SetInventorySlot(
    RTCharacterInventoryInfoRef Inventory,
    UInt16 SlotIndex,
    UInt32 ItemID,
    UInt64 ItemOptions,
    UInt8 UpgradeLevel,
    UInt8 DivineLevel
) {
    for (Int32 i = 0; i < Inventory->Count; i++) {
        if (Inventory->Slots[i].SlotIndex == SlotIndex) {
            Inventory->Slots[i].Item.ID = ItemID;
            Inventory->Slots[i].Item.UpgradeLevel = UpgradeLevel;
            Inventory->Slots[i].Item.DivineLevel = DivineLevel;
            Inventory->Slots[i].ItemOptions = ItemOptions;
            return;
        }
    }
    RTItemSlotRef Slot = &Inventory->Slots[Inventory->Count++];
    memset(Slot, 0, sizeof(*Slot));
    Slot->SlotIndex = SlotIndex;
    Slot->Item.ID = ItemID;
    Slot->Item.UpgradeLevel = UpgradeLevel;
    Slot->Item.DivineLevel = DivineLevel;
    Slot->ItemOptions = ItemOptions;
}

static void TestUpgradePointFormulas(void) {
    assert(RTUpgradePointGetBonusPerMille(RUNTIME_UPGRADE_CORE_KIND_NORMAL, 0) == 0);
    assert(RTUpgradePointGetBonusPerMille(RUNTIME_UPGRADE_CORE_KIND_NORMAL, 3000) == 150);
    assert(RTUpgradePointGetBonusPerMille(RUNTIME_UPGRADE_CORE_KIND_NORMAL, 6000) == 200);

    assert(RTUpgradePointGetBonusPerMille(RUNTIME_UPGRADE_CORE_KIND_ENHANCED, 0) == 0);
    assert(RTUpgradePointGetBonusPerMille(RUNTIME_UPGRADE_CORE_KIND_ENHANCED, 3000) == 50);

    assert(RTUpgradePointGetBonusPerMille(RUNTIME_UPGRADE_CORE_KIND_SUPERIOR, 0) == 0);
    assert(RTUpgradePointGetBonusPerMille(RUNTIME_UPGRADE_CORE_KIND_SUPERIOR, 2000) == 100);

    assert(RTUpgradePointGetBonusPerMille(RUNTIME_UPGRADE_CORE_KIND_PERFECT, 5000) == 0);
}

static void LoadTestRuntime(RTRuntimeRef Runtime, const char* DataDir) {
    memset(Runtime, 0, sizeof(*Runtime));

    Char EncPath[MAX_PATH] = { 0 };
    PathCombine((CString)DataDir, "Enchant.enc", EncPath);
    Archive EnchantArch = { 0 };
    assert(ArchiveLoadFromFileEncrypted(&EnchantArch, EncPath, true));
    assert(UpgradeLoadEnchantArchive(&EnchantArch, &Runtime->UpgradeEnchantTable));
    ArchiveUnload(&EnchantArch);
    assert(Runtime->UpgradeEnchantTable.Loaded);
    assert(Runtime->UpgradeEnchantTable.LimitLevelByGrade[9] == 20);
    assert(Runtime->UpgradeEnchantTable.Levels[0].Valid);
    assert(Runtime->UpgradeEnchantTable.Levels[14].Valid);
    assert(!Runtime->UpgradeEnchantTable.Levels[14].TokenValid || Runtime->UpgradeEnchantTable.Levels[17].TokenValid);

    PathCombine((CString)DataDir, "chaos_upgrade.enc", EncPath);
    Archive ChaosArch = { 0 };
    assert(ArchiveLoadFromFileEncrypted(&ChaosArch, EncPath, true));
    assert(UpgradeLoadChaosArchive(&ChaosArch, &Runtime->UpgradeChaosTable));
    ArchiveUnload(&ChaosArch);
    assert(Runtime->UpgradeChaosTable.Loaded);
    assert(Runtime->UpgradeChaosTable.ItemCount > 0);
    assert(Runtime->UpgradeChaosTable.GroupCount > 0);

    PathCombine((CString)DataDir, "divineupgrade.enc", EncPath);
    Archive DivineArch = { 0 };
    assert(ArchiveLoadFromFileEncrypted(&DivineArch, EncPath, true));
    assert(UpgradeLoadDivineArchive(&DivineArch, &Runtime->UpgradeDivineTable));
    ArchiveUnload(&DivineArch);
    assert(Runtime->UpgradeDivineTable.Loaded);
    assert(Runtime->UpgradeDivineTable.MapCount > 0);
    assert(Runtime->UpgradeDivineTable.GroupCount > 0);

    /* Normal gear: Grade 9 1H Sword (ID 100), UpgradeToken (101) */
    SetupItemData(Runtime, 100, RUNTIME_ITEM_TYPE_WEAPON_ONE_HAND, 9, 0, 1, 0);
    SetupItemData(Runtime, 101, RUNTIME_ITEM_TYPE_UPGRADE_TOKEN, 9, 0, 1, 0);
    /* Normal Core Highest [7..15] (200), Wrong Grade Low Core [1..3] (201) */
    SetupItemData(Runtime, 200, RUNTIME_ITEM_TYPE_UPGRADE_CORE, 7, 15, 999, 0);
    SetupItemData(Runtime, 201, RUNTIME_ITEM_TYPE_UPGRADE_CORE, 1, 3, 999, 0);
    /* Enhanced Core [7..15] (202), Superior Core [7..15] (203), Perfect Core [7..15] (204) */
    SetupItemData(Runtime, 202, RUNTIME_ITEM_TYPE_CORE_ENHANCER, 7, 15, 999, 1);
    SetupItemData(Runtime, 203, RUNTIME_ITEM_TYPE_CORE_ENHANCER, 7, 15, 999, 2);
    SetupItemData(Runtime, 204, RUNTIME_ITEM_TYPE_UPGRADE_CORE, 7, 15, 999, 1);
    /* Safeguard Highest [7..15] (205) */
    SetupItemData(Runtime, 205, RUNTIME_ITEM_TYPE_SAFEGUARD, 7, 15, 999, 0);

    /* Chaos Target from real table (first chaos item) + Chaos Core/Safeguard */
    Int32 ChaosTargetID = Runtime->UpgradeChaosTable.Items[0].ItemID;
    SetupItemData(Runtime, ChaosTargetID, RUNTIME_ITEM_TYPE_BRACELET, 9, 0, 1, 0);
    SetupItemData(Runtime, 300, RUNTIME_ITEM_TYPE_CHAOS_CORE, 0, 0, 1, 0);
    SetupItemData(Runtime, 301, RUNTIME_ITEM_TYPE_CHAOS_CORE_SET, 0, 0, 999, 0);
    if (Runtime->UpgradeChaosTable.BufferItemCount > 0) {
        SetupItemData(Runtime, Runtime->UpgradeChaosTable.BufferItems[0].ItemID,
            RUNTIME_ITEM_TYPE_CHAOS_SAFEGUARD, 0, 0, 999, 0);
    }

    /* Divine Target (Grade matching first map or Grade 9 1H) + Divine Core Set + Divine Safeguard + Divine Token */
    Int32 DivineTokenGrade = 0;
    for (Int32 i = 0; i < Runtime->UpgradeDivineTable.MapCount; i++) {
        if (Runtime->UpgradeDivineTable.Maps[i].ItemType == RUNTIME_ITEM_TYPE_DIVINE_UPGRADE_TOKEN) {
            DivineTokenGrade = Runtime->UpgradeDivineTable.Maps[i].Grade;
            break;
        }
    }
    SetupItemData(Runtime, 400, RUNTIME_ITEM_TYPE_DIVINE_CORE_SET, 0, 0, 999, 0);
    SetupItemData(Runtime, 401, RUNTIME_ITEM_TYPE_DIVINE_SAFE_GUARD, 0, 0, 999, 0);
    SetupItemData(Runtime, 402, RUNTIME_ITEM_TYPE_DIVINE_UPGRADE_TOKEN, DivineTokenGrade, 0, 1, 0);
    SetupItemData(Runtime, 403, RUNTIME_ITEM_TYPE_HELMED2, 9, 0, 1, 0);
}

static void TestNormalUpgradeEP42(RTRuntimeRef Runtime) {
    struct _RTCharacterInventoryInfo Inv = { 0 };
    SetInventorySlot(&Inv, 0, 100, 0, 0, 0);
    SetInventorySlot(&Inv, 1, 201, 50, 0, 0); /* Wrong grade core */
    SetInventorySlot(&Inv, 2, 202, 50, 0, 0); /* Enhanced core */

    Int32 UpgradePoint = 0, FailPoints = 0, Seed = 12345;
    struct _RTItemSlot OutItem = { 0 };
    UInt32 RemLastCore = 0;
    UInt8 ConsumedSafe = 0xFF;

    UInt16 WrongCore[] = { 1 };
    assert(RTUpgradeInventoryItemLevelEP42(Runtime, &Inv, 0, 1, WrongCore, 0, NULL,
        &UpgradePoint, &FailPoints, &Seed, &OutItem, &RemLastCore, &ConsumedSafe) == RUNTIME_UPGRADE_RESULT_ERROR);
    assert(ConsumedSafe == 0);

    /* Lv 0 Enhanced Core in Enchant.enc has 1000/1000 chance for +2 */
    UInt16 EnhCore[] = { 2 };
    UInt8 Res = RTUpgradeInventoryItemLevelEP42(Runtime, &Inv, 0, 1, EnhCore, 0, NULL,
        &UpgradePoint, &FailPoints, &Seed, &OutItem, &RemLastCore, &ConsumedSafe);
    assert(Res == RUNTIME_UPGRADE_RESULT_UPGRADE_2);
    assert(OutItem.Item.UpgradeLevel == 2);
    assert(FailPoints == 0);
    assert(ConsumedSafe == 0);
    assert(RemLastCore == (UInt32)(50 - Runtime->UpgradeEnchantTable.Levels[0].EnhancedCoreNeed));
    assert(RTInventoryGetSlot(Runtime, &Inv, 2)->ItemOptions == RemLastCore);

    /* Force deterministic failure at +14 WITH Safeguard protection */
    memset(&Inv, 0, sizeof(Inv));
    SetInventorySlot(&Inv, 0, 100, 0, 14, 0);
    SetInventorySlot(&Inv, 1, 200, 200, 0, 0); /* Normal core */
    SetInventorySlot(&Inv, 2, 205, 80, 0, 0);  /* Safeguard stack=80 */

    Runtime->UpgradeEnchantTable.Levels[14].Level1UpRate = 0;
    Runtime->UpgradeEnchantTable.Levels[14].Level2UpRate = 0;
    Int32 BufNeed = Runtime->UpgradeEnchantTable.Levels[14].UpgradeBufferNeed;
    assert(BufNeed > 0);
    UInt16 NormCore[] = { 1 };
    UInt16 SafeSlots[] = { 2 };
    UpgradePoint = 100;
    Res = RTUpgradeInventoryItemLevelEP42(Runtime, &Inv, 0, 1, NormCore, 1, SafeSlots,
        &UpgradePoint, &FailPoints, &Seed, &OutItem, &RemLastCore, &ConsumedSafe);
    assert(Res == RUNTIME_UPGRADE_RESULT_DOWNGRADE_0);
    assert(OutItem.Item.UpgradeLevel == 14);
    assert(FailPoints == Runtime->UpgradeEnchantTable.Levels[14].EnchantPoint);
    assert(UpgradePoint == 100 + Runtime->UpgradeEnchantTable.Levels[14].EnchantPoint);
    assert(ConsumedSafe == (UInt8)BufNeed);
    assert(RTInventoryGetSlot(Runtime, &Inv, 2)->ItemOptions == (UInt64)(80 - BufNeed));
    assert(RemLastCore == (UInt32)(200 - Runtime->UpgradeEnchantTable.Levels[14].UpgradeCoreNeed));

    /* Perfect Core guarantees +1 and does NOT wipe UpgradePoint or consume Safeguards */
    SetInventorySlot(&Inv, 3, 204, 10, 0, 0);
    UInt16 PerfCore[] = { 3 };
    Int32 ExpectedPt = UpgradePoint;
    Res = RTUpgradeInventoryItemLevelEP42(Runtime, &Inv, 0, 1, PerfCore, 1, SafeSlots,
        &UpgradePoint, &FailPoints, &Seed, &OutItem, &RemLastCore, &ConsumedSafe);
    assert(Res == RUNTIME_UPGRADE_RESULT_UPGRADE_1);
    assert(OutItem.Item.UpgradeLevel == 15);
    assert(UpgradePoint == ExpectedPt);
    assert(ConsumedSafe == 0);
    assert(RTInventoryGetSlot(Runtime, &Inv, 2)->ItemOptions == (UInt64)(80 - BufNeed));
    assert(RemLastCore == 9);

    /* +7 consuming 4 from single 59-stack leaves 55; consuming 4 across [2, 59] deletes slot 1 and leaves 57 in slot 2 */
    memset(&Inv, 0, sizeof(Inv));
    SetInventorySlot(&Inv, 0, 100, 0, 7, 0);
    SetInventorySlot(&Inv, 1, 200, 59, 0, 0);
    Res = RTUpgradeInventoryItemLevelEP42(Runtime, &Inv, 0, 1, NormCore, 0, NULL,
        &UpgradePoint, &FailPoints, &Seed, &OutItem, &RemLastCore, &ConsumedSafe);
    assert(Res == RUNTIME_UPGRADE_RESULT_UPGRADE_1 || Res == RUNTIME_UPGRADE_RESULT_UPGRADE_2 ||
           Res == RUNTIME_UPGRADE_RESULT_DOWNGRADE_0);
    assert(ConsumedSafe == 0);
    assert(RemLastCore == 55);
    assert(RTInventoryGetSlot(Runtime, &Inv, 1)->ItemOptions == 55);

    SetInventorySlot(&Inv, 0, 100, 0, 7, 0);
    SetInventorySlot(&Inv, 1, 200, 2, 0, 0);
    SetInventorySlot(&Inv, 2, 200, 59, 0, 0);
    UInt16 TwoCores[] = { 1, 2 };
    Res = RTUpgradeInventoryItemLevelEP42(Runtime, &Inv, 0, 2, TwoCores, 0, NULL,
        &UpgradePoint, &FailPoints, &Seed, &OutItem, &RemLastCore, &ConsumedSafe);
    assert(Res == RUNTIME_UPGRADE_RESULT_UPGRADE_1 || Res == RUNTIME_UPGRADE_RESULT_UPGRADE_2 ||
           Res == RUNTIME_UPGRADE_RESULT_DOWNGRADE_0);
    assert(RTInventoryGetSlot(Runtime, &Inv, 1) == NULL);
    assert(RemLastCore == 57);
    assert(RTInventoryGetSlot(Runtime, &Inv, 2)->ItemOptions == 57);

    /* Upgrade Token (145) works with Enhanced Core at +0, blocked with Perfect Core */
    memset(&Inv, 0, sizeof(Inv));
    SetInventorySlot(&Inv, 0, 101, 0, 0, 0);
    SetInventorySlot(&Inv, 3, 204, 10, 0, 0);
    assert(RTUpgradeInventoryItemLevelEP42(Runtime, &Inv, 0, 1, PerfCore, 0, NULL,
        &UpgradePoint, &FailPoints, &Seed, &OutItem, &RemLastCore, &ConsumedSafe) == RUNTIME_UPGRADE_RESULT_CANNOT);
    SetInventorySlot(&Inv, 2, 202, 20, 0, 0);
    Res = RTUpgradeInventoryItemLevelEP42(Runtime, &Inv, 0, 1, EnhCore, 0, NULL,
        &UpgradePoint, &FailPoints, &Seed, &OutItem, &RemLastCore, &ConsumedSafe);
    assert(Res == RUNTIME_UPGRADE_RESULT_UPGRADE_1 || Res == RUNTIME_UPGRADE_RESULT_UPGRADE_2 ||
           Res == RUNTIME_UPGRADE_RESULT_DOWNGRADE_0);
}

static void TestNormalUpgradeResponse(RTRuntimeRef Runtime) {
    static const struct {
        UInt8 Level;
        Int32 Roll;
        Int32 InitialPoints;
        Int32 FinalPoints;
        UInt64 FirstStack;
        UInt64 SecondStack;
        UInt8 Cost;
        Bool Success;
    } Cases[] = {
        { 3, 799,   0,   0, 999, 999, 2, true  },
        { 3, 800,   0, 210, 999, 999, 2, false },
        { 3, 818, 210,   0, 999, 999, 2, true  },
        { 3, 819, 210, 420, 999, 999, 2, false },
        { 4, 699,   0,   0, 999, 999, 3, true  },
        { 4, 700,   0, 280,   1, 999, 3, false },
        { 4, 724, 280,   0, 999, 999, 3, true  },
        { 4, 725, 280, 560, 999, 999, 3, false },
        { 7, 441, 490,   0,  59, 999, 4, true  },
        { 7, 442, 490, 980,  59, 999, 4, false },
    };
    struct _RTCharacter* Character = calloc(1, sizeof(*Character));
    assert(Character);
    for (size_t Index = 0; Index < sizeof(Cases) / sizeof(*Cases); Index++) {
        Int32 Roll = -1;
        for (UpgradeSeed = 0; Roll != Cases[Index].Roll; UpgradeSeed++) {
            Int32 Seed = UpgradeSeed;
            Roll = RandomRange(&Seed, 0, 999);
        }
        UpgradeSeed--;

        struct _ClientContext Client = { 0 };
        Client.ClientVersion = 681;
        Client.UpgradePoint = Cases[Index].InitialPoints;
        if (Client.UpgradePoint > 0) Client.UpgradePointExpiresAt = GetTimestamp() + 60;
        memset(&Character->InventoryInfo, 0, sizeof(Character->InventoryInfo));
        SetInventorySlot(&Character->InventoryInfo, 0, 100, 0, Cases[Index].Level, 0);
        SetInventorySlot(&Character->InventoryInfo, 1, 200, Cases[Index].FirstStack, 0, 0);
        SetInventorySlot(&Character->InventoryInfo, 2, 200, Cases[Index].SecondStack, 0, 0);

        C2S_DATA_UPGRADE_ITEM_LEVEL Request = { 0 };
        Request.Signature.Length = sizeof(Request);
        Request.CoreSlotCount = 2;
        Request.CoreSlotIndices[0] = 1;
        Request.CoreSlotIndices[1] = 2;
        UpgradeCommandCount = 0;
        PointSaveCount = 0;
        MaterialCount = 0;
        struct _Socket Socket = { 0 };
        struct _SocketConnection Connection = { 0 };
        PROC_UPGRADE_ITEM_LEVEL(NULL, &Socket, &Client, &Connection, Runtime, Character, &Request);

        assert(((const UInt8*)&UpgradeResult)[27] == 0);
        assert(UpgradeResult.ConsumedSafeguardCount == 0);
        Bool PointsChanged = Cases[Index].InitialPoints != Cases[Index].FinalPoints;
        UInt64 Cost = Cases[Index].Cost;
        UInt64 ConsumedFirst = MIN(Cost, Cases[Index].FirstStack);
        Bool FirstSurvives = Cases[Index].FirstStack > ConsumedFirst;
        assert(PointSaveCount == PointsChanged);
        assert(UpgradeCommandCount == (size_t)(1 + PointsChanged + FirstSurvives));
        assert(UpgradeCommands[PointsChanged] == S2C_UPGRADE_ITEM_LEVEL);
        if (PointsChanged) {
            assert(UpgradeCommands[0] == S2C_UPDATE_UPGRAGE_POINTS);
            assert(UpgradePoints.UpgradePoint == Cases[Index].FinalPoints);
            assert(UpgradePoints.Timestamp == Client.UpgradePointExpiresAt);
        }
        assert(Client.UpgradePoint == Cases[Index].FinalPoints);
        assert((UpgradeResult.Result == RUNTIME_UPGRADE_RESULT_UPGRADE_1) == Cases[Index].Success);
        assert((Client.UpgradePointExpiresAt > 0) == !Cases[Index].Success);
        if (!Cases[Index].Success) {
            assert(Client.UpgradePointExpiresAt >= GetTimestamp() + 86395);
        }

        if (FirstSurvives) {
            assert(UpgradeCommands[1 + PointsChanged] == S2C_NFY_CREATE_ITEM);
            assert(MaterialCount == 2);
            assert(Materials[0].InventorySlotIndex == 1);
            assert(Materials[0].ItemOptions == Cases[Index].FirstStack - ConsumedFirst);
            assert(Materials[1].InventorySlotIndex == 2);
            assert(Materials[1].ItemOptions == Cases[Index].SecondStack - (Cost - ConsumedFirst));
        } else {
            assert(MaterialCount == 0);
        }
        RTItemSlotRef First = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 1);
        assert((First != NULL) == FirstSurvives);
        if (FirstSurvives) {
            assert(First->ItemOptions == Cases[Index].FirstStack - ConsumedFirst);
        }
        RTItemSlotRef Second = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 2);
        UInt64 ExpectedSecond = Cases[Index].SecondStack - (Cost - ConsumedFirst);
        assert(Second->ItemOptions == ExpectedSecond);
        assert(UpgradeResult.RemainingLastCoreSlotCount == (UInt32)ExpectedSecond);
    }

    /* Single-slot 59 cores at +7 without Safeguards: S2C 951 +36 MUST report 55 remaining and +27 = 0 */
    {
        struct _ClientContext Client = { 0 };
        Client.ClientVersion = 681;
        memset(&Character->InventoryInfo, 0, sizeof(Character->InventoryInfo));
        SetInventorySlot(&Character->InventoryInfo, 0, 100, 0, 7, 0);
        SetInventorySlot(&Character->InventoryInfo, 1, 200, 59, 0, 0);

        C2S_DATA_UPGRADE_ITEM_LEVEL Request = { 0 };
        Request.Signature.Length = sizeof(Request);
        Request.CoreSlotCount = 1;
        Request.CoreSlotIndices[0] = 1;
        UpgradeCommandCount = 0;
        PointSaveCount = 0;
        MaterialCount = 0;
        UpgradeSeed = 100;
        struct _Socket Socket = { 0 };
        struct _SocketConnection Connection = { 0 };
        PROC_UPGRADE_ITEM_LEVEL(NULL, &Socket, &Client, &Connection, Runtime, Character, &Request);

        assert(UpgradeResult.ConsumedSafeguardCount == 0);
        assert(UpgradeResult.RemainingLastCoreSlotCount == 55);
        assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 1)->ItemOptions == 55);
    }

    /* Protected failure at +14 reports ConsumedSafeguardCount and RemainingLastCoreSlotCount */
    {
        struct _ClientContext Client = { 0 };
        Client.ClientVersion = 681;
        Runtime->UpgradeEnchantTable.Levels[14].Level1UpRate = 0;
        Runtime->UpgradeEnchantTable.Levels[14].Level2UpRate = 0;
        Int32 BufNeed = Runtime->UpgradeEnchantTable.Levels[14].UpgradeBufferNeed;
        Int32 CoreNeed = Runtime->UpgradeEnchantTable.Levels[14].UpgradeCoreNeed;

        memset(&Character->InventoryInfo, 0, sizeof(Character->InventoryInfo));
        SetInventorySlot(&Character->InventoryInfo, 0, 100, 0, 14, 0);
        SetInventorySlot(&Character->InventoryInfo, 1, 200, 200, 0, 0);
        SetInventorySlot(&Character->InventoryInfo, 2, 205, 80, 0, 0);

        size_t ReqLen = sizeof(C2S_DATA_UPGRADE_ITEM_LEVEL) + sizeof(UInt16);
        UInt8* ReqBuf = calloc(1, ReqLen);
        assert(ReqBuf != NULL);
        C2S_DATA_UPGRADE_ITEM_LEVEL* Request = (C2S_DATA_UPGRADE_ITEM_LEVEL*)ReqBuf;
        Request->Signature.Length = (UInt16)ReqLen;
        Request->CoreSlotCount = 1;
        Request->SafeguardSlotCount = 1;
        Request->CoreSlotIndices[0] = 1;
        Request->SafeguardSlotIndices[0] = 2;
        UpgradeCommandCount = 0;
        PointSaveCount = 0;
        MaterialCount = 0;
        UpgradeSeed = 100;
        struct _Socket Socket = { 0 };
        struct _SocketConnection Connection = { 0 };
        PROC_UPGRADE_ITEM_LEVEL(NULL, &Socket, &Client, &Connection, Runtime, Character, Request);
        free(ReqBuf);

        assert(UpgradeResult.Result == RUNTIME_UPGRADE_RESULT_DOWNGRADE_0);
        assert(UpgradeResult.ConsumedSafeguardCount == (UInt8)BufNeed);
        assert(UpgradeResult.RemainingLastCoreSlotCount == (UInt32)(200 - CoreNeed));
        assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 2)->ItemOptions == (UInt64)(80 - BufNeed));
    }
    free(Character);
}

static void TestChaosAndDivineEP42(RTRuntimeRef Runtime) {
    struct _RTCharacterInventoryInfo Inv = { 0 };
    Int32 ChaosTargetID = Runtime->UpgradeChaosTable.Items[0].ItemID;
    Int32 ChaosGroupID = Runtime->UpgradeChaosTable.Items[0].GroupID;
    struct _RTUpgradeChaosGroupEntry* CGroup = NULL;
    for (Int32 i = 0; i < Runtime->UpgradeChaosTable.GroupCount; i++) {
        if (Runtime->UpgradeChaosTable.Groups[i].GroupID == ChaosGroupID) {
            CGroup = &Runtime->UpgradeChaosTable.Groups[i];
            break;
        }
    }
    assert(CGroup != NULL);

    /* Chaos unguarded failure at +5 destroys item */
    SetInventorySlot(&Inv, 0, (UInt32)ChaosTargetID, 0, 5, 0);
    SetInventorySlot(&Inv, 1, 301, 100, 0, 0);
    Int32 SavedRate = CGroup->Levels[5].Rate;
    CGroup->Levels[5].Rate = 0;
    Int32 Pt = 0, FailPt = 0, Seed = 42;
    struct _RTItemSlot OutItem = { 0 };
    UInt32 RemLastCore = 0;
    UInt8 ConsumedSafe = 0xFF;
    UInt16 CCores[] = { 1 };
    UInt8 CRes = RTUpgradeInventoryChaosLevelEP42(Runtime, &Inv, 0, 1, CCores, 0, NULL,
        &Pt, &FailPt, &Seed, &OutItem, &RemLastCore, &ConsumedSafe);
    assert(CRes == RUNTIME_CHAOS_UPGRADE_RESULT_DESTROYED);
    assert(RTInventoryGetSlot(Runtime, &Inv, 0) == NULL);
    assert(FailPt == CGroup->Levels[5].EnchantPoint);
    assert(ConsumedSafe == 0);
    assert(RemLastCore == (UInt32)(100 - CGroup->Levels[5].NeedsCore));

    /* Chaos protected failure at +5 consumes Safeguard and keeps item */
    if (Runtime->UpgradeChaosTable.BufferItemCount > 0 && CGroup->Levels[5].NeedsBuffer > 0) {
        SetInventorySlot(&Inv, 0, (UInt32)ChaosTargetID, 0, 5, 0);
        SetInventorySlot(&Inv, 2, (UInt32)Runtime->UpgradeChaosTable.BufferItems[0].ItemID, 50, 0, 0);
        UInt16 CSafe[] = { 2 };
        UInt32 PrevCores = RemLastCore;
        CRes = RTUpgradeInventoryChaosLevelEP42(Runtime, &Inv, 0, 1, CCores, 1, CSafe,
            &Pt, &FailPt, &Seed, &OutItem, &RemLastCore, &ConsumedSafe);
        assert(CRes == RUNTIME_CHAOS_UPGRADE_RESULT_DOWNGRADE_0);
        assert(ConsumedSafe == (UInt8)CGroup->Levels[5].NeedsBuffer);
        assert(RemLastCore == (UInt32)(PrevCores - (UInt32)CGroup->Levels[5].NeedsCore));
    }
    /* Chaos protected failure with 2 core slots via PROC_CHAOS_UPGRADE re-syncs surviving first core slot */
    if (Runtime->UpgradeChaosTable.BufferItemCount > 0 && CGroup->Levels[5].NeedsBuffer > 0 && CGroup->Levels[5].NeedsCore < 50) {
        struct _RTCharacter* ChaosChar = calloc(1, sizeof(*ChaosChar));
        assert(ChaosChar != NULL);
        struct _ClientContext Client = { 0 };
        Client.ClientVersion = 681;
        SetInventorySlot(&ChaosChar->InventoryInfo, 0, (UInt32)ChaosTargetID, 0, 5, 0);
        SetInventorySlot(&ChaosChar->InventoryInfo, 1, 301, 50, 0, 0);
        SetInventorySlot(&ChaosChar->InventoryInfo, 2, 301, 50, 0, 0);
        SetInventorySlot(&ChaosChar->InventoryInfo, 3, (UInt32)Runtime->UpgradeChaosTable.BufferItems[0].ItemID, 50, 0, 0);

        size_t ReqLen = sizeof(C2S_DATA_CHAOS_UPGRADE) + 3 * sizeof(UInt16);
        UInt8* ReqBuf = calloc(1, ReqLen);
        assert(ReqBuf != NULL);
        C2S_DATA_CHAOS_UPGRADE* Request = (C2S_DATA_CHAOS_UPGRADE*)ReqBuf;
        Request->Signature.Length = (UInt16)ReqLen;
        Request->InventorySlotIndex = 0;
        Request->CoreSlotCount = 2;
        Request->SafeguardSlotCount = 1;
        Request->SlotIndices[0] = 1;
        Request->SlotIndices[1] = 2;
        Request->SlotIndices[2] = 3;

        UpgradeCommandCount = 0;
        PointSaveCount = 0;
        MaterialCount = 0;
        memset(&ChaosUpgradeResult, 0, sizeof(ChaosUpgradeResult));
        struct _Socket Socket = { 0 };
        struct _SocketConnection Connection = { 0 };
        PROC_CHAOS_UPGRADE(NULL, &Socket, &Client, &Connection, Runtime, ChaosChar, Request);
        free(ReqBuf);

        assert(ChaosUpgradeResult.Result == RUNTIME_CHAOS_UPGRADE_RESULT_DOWNGRADE_0);
        assert(ChaosUpgradeResult.ConsumedSafeguardCount == (UInt8)CGroup->Levels[5].NeedsBuffer);
        assert(ChaosUpgradeResult.RemainingLastCoreSlotCount == 50);
        assert(UpgradeCommandCount == 3);
        assert(UpgradeCommands[0] == S2C_UPDATE_UPGRAGE_POINTS);
        assert(UpgradeCommands[1] == S2C_CHAOS_UPGRADE);
        assert(UpgradeCommands[2] == S2C_NFY_CREATE_ITEM);
        assert(MaterialCount == 3);
        assert(Materials[0].InventorySlotIndex == 1 && Materials[0].ItemOptions == (UInt64)(50 - CGroup->Levels[5].NeedsCore));
        assert(Materials[1].InventorySlotIndex == 2 && Materials[1].ItemOptions == 50);
        assert(Materials[2].InventorySlotIndex == 3 && Materials[2].ItemOptions == (UInt64)(50 - CGroup->Levels[5].NeedsBuffer));
        free(ChaosChar);
    }
    CGroup->Levels[5].Rate = SavedRate;

    /* Divine rejects < +15 normal item, resets DivineLevel to 0 at +2 without destroying item */
    memset(&Inv, 0, sizeof(Inv));
    SetInventorySlot(&Inv, 0, 100, 0, 10, 0);
    SetInventorySlot(&Inv, 1, 400, 50, 0, 0);
    UInt8 Delta = 0;
    UInt16 DCores[] = { 1 };
    assert(RTUpgradeInventoryDivineLevelEP42(Runtime, &Inv, 0, 1, DCores, 0, NULL,
        &Seed, &OutItem, &Delta, &RemLastCore, &ConsumedSafe) == RUNTIME_DIVINE_UPGRADE_RESULT_ERROR);

    /* HELMED2 (+15, Divine +2) forced fail resets DivineLevel to 0 while item remains in slot 0 */
    SetInventorySlot(&Inv, 0, 403, 0, 15, 2);
    Int32 DGroupID = -1;
    for (Int32 i = 0; i < Runtime->UpgradeDivineTable.MapCount; i++) {
        if (Runtime->UpgradeDivineTable.Maps[i].Grade == 9 &&
            Runtime->UpgradeDivineTable.Maps[i].ItemType == RUNTIME_ITEM_TYPE_HELMED1) {
            DGroupID = Runtime->UpgradeDivineTable.Maps[i].GroupID;
            break;
        }
    }
    assert(DGroupID >= 0);
    struct _RTUpgradeDivineGroupEntry* DGroup = NULL;
    for (Int32 i = 0; i < Runtime->UpgradeDivineTable.GroupCount; i++) {
        if (Runtime->UpgradeDivineTable.Groups[i].GroupID == DGroupID) {
            DGroup = &Runtime->UpgradeDivineTable.Groups[i];
            break;
        }
    }
    assert(DGroup != NULL);
    Int32 SavedDRate = DGroup->Levels[2].Rate;
    DGroup->Levels[2].Rate = 0;
    UInt8 DRes = RTUpgradeInventoryDivineLevelEP42(Runtime, &Inv, 0, 1, DCores, 0, NULL,
        &Seed, &OutItem, &Delta, &RemLastCore, &ConsumedSafe);
    assert(DRes == RUNTIME_DIVINE_UPGRADE_RESULT_RESET_ZERO);
    assert(OutItem.Item.DivineLevel == 0);
    assert(ConsumedSafe == 0);
    assert(RTInventoryGetSlot(Runtime, &Inv, 0) != NULL);
    assert(RTInventoryGetSlot(Runtime, &Inv, 0)->Item.DivineLevel == 0);
    assert(RemLastCore == (UInt32)RTInventoryGetSlot(Runtime, &Inv, 1)->ItemOptions);
    DGroup->Levels[2].Rate = SavedDRate;

    /* Safeguard protection on Divine +7 */
    SetInventorySlot(&Inv, 0, 403, 0, 15, 7);
    SetInventorySlot(&Inv, 2, 401, 60, 0, 0);
    Int32 Buf7 = DGroup->Levels[7].NeedsBuffer;
    assert(Buf7 > 0);
    DGroup->Levels[7].Rate = 0;
    UInt16 DSafe[] = { 2 };
    DRes = RTUpgradeInventoryDivineLevelEP42(Runtime, &Inv, 0, 1, DCores, 1, DSafe,
        &Seed, &OutItem, &Delta, &RemLastCore, &ConsumedSafe);
    assert(DRes == RUNTIME_DIVINE_UPGRADE_RESULT_KEEP);
    assert(OutItem.Item.DivineLevel == 7);
    assert(ConsumedSafe == (UInt8)Buf7);
    assert(RTInventoryGetSlot(Runtime, &Inv, 2)->ItemOptions == (UInt64)(60 - Buf7));
    assert(RemLastCore == (UInt32)RTInventoryGetSlot(Runtime, &Inv, 1)->ItemOptions);

    /* Divine Token (189) allows upgrade from DivineLevel 0 with UpgradeLevel 0; Safeguards untouched on success */
    SetInventorySlot(&Inv, 0, 402, 0, 0, 0);
    SetInventorySlot(&Inv, 1, 400, 50, 0, 0);
    SetInventorySlot(&Inv, 2, 401, 40, 0, 0);
    DRes = RTUpgradeInventoryDivineLevelEP42(Runtime, &Inv, 0, 1, DCores, 1, DSafe,
        &Seed, &OutItem, &Delta, &RemLastCore, &ConsumedSafe);
    assert(DRes == RUNTIME_DIVINE_UPGRADE_RESULT_UPGRADE);
    assert(OutItem.Item.DivineLevel == 1);
    assert(Delta == 1);
    assert(ConsumedSafe == 0);
    assert(RTInventoryGetSlot(Runtime, &Inv, 2)->ItemOptions == 40);
    assert(RemLastCore == (UInt32)RTInventoryGetSlot(Runtime, &Inv, 1)->ItemOptions);
}

static void TestGuildTreasureCategory2(const char* ServerDataDir) {
    assert(GuildTreasureBPLoadData((CString)ServerDataDir));
    assert(GUILD_TREASURE_BOX_EXPIRE_SECONDS == 48ULL * 3600ULL);
    assert((10 + 16 * 3) == 58);
    const GuildTreasureUpgradeEntry* E2 = GuildTreasureBPLookupUpgrade(GUILD_TREASURE_UPGRADE_TYPE_NORMAL, 15);
    assert(E2 && E2->GoldBoxPoint == 1 && E2->BPUse == 2000);
    assert(GuildTreasureMakeUpgradeKey(GUILD_TREASURE_UPGRADE_TYPE_NORMAL, 15) == (0x02ULL | (2ULL << 8) | (15ULL << 16)));

    const GuildTreasureUpgradeEntry* E3 = GuildTreasureBPLookupUpgrade(GUILD_TREASURE_UPGRADE_TYPE_CHAOS, 12);
    assert(E3 && E3->BPUse > 0);

    const GuildTreasureUpgradeEntry* E4 = GuildTreasureBPLookupUpgrade(GUILD_TREASURE_UPGRADE_TYPE_DIVINE, 7);
    assert(E4 && E4->BPUse > 0);

    const GuildTreasureUpgradeEntry* E5 = GuildTreasureBPLookupUpgrade(GUILD_TREASURE_UPGRADE_TYPE_FAIL_POINT, 1500);
    assert(E5 && E5->BPUse > 0);
}

int main(int argc, char** argv) {
    const char* DataDir = argc > 1 ? argv[1] : "../client-homologacao/EP42-canal5/Data";
    const char* ServerDataDir = argc > 2 ? argv[2] : "../ServerData";

    TestUpgradePointFormulas();

    RTRuntimeRef Runtime = (RTRuntimeRef)calloc(1, sizeof(struct _RTRuntime));
    assert(Runtime != NULL);
    LoadTestRuntime(Runtime, DataDir);
    TestNormalUpgradeEP42(Runtime);
    TestNormalUpgradeResponse(Runtime);
    TestChaosAndDivineEP42(Runtime);
    free(Runtime);

    TestGuildTreasureCategory2(ServerDataDir);

    printf("ALL test_upgrade_ep42 assertions passed.\n");
    return 0;
}
