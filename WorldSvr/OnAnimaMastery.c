#include "AnimaMasteryState.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "DatabaseConnection.h"
#include "ForceGemPrices.h"
#include "Notification.h"
#include "Server.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern Bool WalletSpendGems(Int32 AccountID, UInt64 Amount, UInt64* OutBalance);
extern Bool WalletAddGems(Int32 AccountID, UInt64 Amount, UInt64* OutBalance);

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* AnimaMasteryConnection;

static Bool AnimaMasteryConnectionReady(Void) {
    if (AnimaMasteryConnection && PQstatus(AnimaMasteryConnection) == CONNECTION_OK) return true;
    if (AnimaMasteryConnection) {
        PQfinish(AnimaMasteryConnection);
        AnimaMasteryConnection = NULL;
    }
    AnimaMasteryConnection = ServerOptionsConnectDatabase("cabal-anima-mastery");
    return AnimaMasteryConnection && PQstatus(AnimaMasteryConnection) == CONNECTION_OK;
}
#endif

static Int32 FindForceGemPrice(Int32 Pool, Int32 Index) {
    Int32 Count = (Int32)(sizeof(kForceGemPrices) / sizeof(kForceGemPrices[0]));
    for (Int32 i = 0; i < Count; i++) {
        if (kForceGemPrices[i].Pool == Pool && kForceGemPrices[i].Index == Index) {
            return kForceGemPrices[i].Price;
        }
    }
    return -1;
}

static Bool ParseSignedText(PGresult* Result, Int32 Row, Int32 Col, long long* Out) {
    if (!Result || PQgetisnull(Result, Row, Col)) return false;
    Int32 Len = PQgetlength(Result, Row, Col);
    if (Len <= 0 || Len >= 32) return false;
    Char Buf[32];
    memcpy(Buf, PQgetvalue(Result, Row, Col), (size_t)Len);
    Buf[Len] = '\0';
    errno = 0;
    Char* End = NULL;
    long long Val = strtoll(Buf, &End, 10);
    if (errno != 0 || !End || *End != '\0') return false;
    *Out = Val;
    return true;
}

Bool AnimaMasteryStateLoad(Int32 AccountID, struct _RTCharacterAnimaMasteryInfo* Info) {
    if (!Info) return false;
    RTAnimaMasteryInitDefault(Info);
    if (AccountID <= 0) return false;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!AnimaMasteryConnectionReady()) return false;
    Char AccountText[16];
    snprintf(AccountText, sizeof(AccountText), "%d", AccountID);
    const Char* Params[1] = { AccountText };
    PGresult* Result = PQexecParams(
        AnimaMasteryConnection,
        "SELECT preset_count::text, storage_count::text, unlocked_category_flags::text, active_preset_index::text, preset_data, storage_data "
        "FROM account_anima_mastery WHERE account_id = $1::int",
        1,
        NULL,
        Params,
        NULL,
        NULL,
        1
    );
    if (!Result || PQresultStatus(Result) != PGRES_TUPLES_OK) {
        if (Result) PQclear(Result);
        return false;
    }

    Info->Loaded = true;
    if (PQntuples(Result) == 1) {
        long long PresetCount = 3, StorageCount = 0, Flags = 7, ActivePreset = 0;
        Bool Parsed = ParseSignedText(Result, 0, 0, &PresetCount) &&
                      ParseSignedText(Result, 0, 1, &StorageCount) &&
                      ParseSignedText(Result, 0, 2, &Flags) &&
                      ParseSignedText(Result, 0, 3, &ActivePreset);
        if (Parsed) {
            if (PresetCount < RUNTIME_ANIMA_MASTERY_DEFAULT_PRESETS) PresetCount = RUNTIME_ANIMA_MASTERY_DEFAULT_PRESETS;
            if (PresetCount > RUNTIME_ANIMA_MASTERY_MAX_PRESETS) PresetCount = RUNTIME_ANIMA_MASTERY_MAX_PRESETS;
            if (StorageCount < 0) StorageCount = 0;
            if (StorageCount > RUNTIME_ANIMA_MASTERY_MAX_STORAGES) StorageCount = RUNTIME_ANIMA_MASTERY_MAX_STORAGES;

            Int32 PresetBytes = PQgetlength(Result, 0, 4);
            Int32 ExpectedPresetBytes = (Int32)PresetCount * (Int32)sizeof(struct _RTAnimaMasteryPresetEntry);
            if (PresetBytes == ExpectedPresetBytes && ExpectedPresetBytes > 0) {
                memcpy(Info->Presets, PQgetvalue(Result, 0, 4), (size_t)ExpectedPresetBytes);
            }
            Info->PresetCount = (UInt8)PresetCount;

            Int32 StorageBytes = PQgetlength(Result, 0, 5);
            Int32 ExpectedStorageBytes = (Int32)StorageCount * (Int32)sizeof(struct _RTAnimaMasteryStorageEntry);
            if (StorageBytes == ExpectedStorageBytes && ExpectedStorageBytes > 0) {
                memcpy(Info->Storages, PQgetvalue(Result, 0, 5), (size_t)ExpectedStorageBytes);
                Info->StorageCount = (UInt8)StorageCount;
            } else {
                Info->StorageCount = 0;
            }
            Info->UnlockedCategoryFlags = (UInt32)Flags;
            Info->ActivePresetIndex = ActivePreset >= 0 && ActivePreset < PresetCount ? (UInt8)ActivePreset : 0;
            RTAnimaMasteryNormalize(Info);
        }
    }
    PQclear(Result);
    return true;
#else
    Info->Loaded = true;
    return false;
#endif
}

Bool AnimaMasteryStateSave(Int32 AccountID, const struct _RTCharacterAnimaMasteryInfo* Info) {
    if (!Info || AccountID <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!AnimaMasteryConnectionReady()) return false;

    struct _RTCharacterAnimaMasteryInfo Clean = *Info;
    RTAnimaMasteryNormalize(&Clean);

    Char AccountText[16], PresetText[16], StorageText[16], FlagsText[16], ActiveText[16];
    snprintf(AccountText, sizeof(AccountText), "%d", AccountID);
    snprintf(PresetText, sizeof(PresetText), "%u", (UInt32)Clean.PresetCount);
    snprintf(StorageText, sizeof(StorageText), "%u", (UInt32)Clean.StorageCount);
    snprintf(FlagsText, sizeof(FlagsText), "%u", (UInt32)Clean.UnlockedCategoryFlags);
    snprintf(ActiveText, sizeof(ActiveText), "%u", (UInt32)Clean.ActivePresetIndex);

    Int32 PresetBytes = (Int32)Clean.PresetCount * (Int32)sizeof(struct _RTAnimaMasteryPresetEntry);
    Int32 StorageBytes = (Int32)Clean.StorageCount * (Int32)sizeof(struct _RTAnimaMasteryStorageEntry);
    static const UInt8 EmptyByte = 0;

    const Char* Params[7] = {
        AccountText,
        PresetText,
        StorageText,
        FlagsText,
        ActiveText,
        (const Char*)Clean.Presets,
        StorageBytes > 0 ? (const Char*)Clean.Storages : (const Char*)&EmptyByte
    };
    Int32 Lengths[7] = { 0, 0, 0, 0, 0, PresetBytes, StorageBytes };
    Int32 Formats[7] = { 0, 0, 0, 0, 0, 1, 1 };

    PGresult* Result = PQexecParams(
        AnimaMasteryConnection,
        "INSERT INTO account_anima_mastery (account_id, preset_count, storage_count, unlocked_category_flags, active_preset_index, preset_data, storage_data) "
        "VALUES ($1::int, $2::smallint, $3::smallint, $4::int, $5::smallint, $6::bytea, $7::bytea) "
        "ON CONFLICT (account_id) DO UPDATE SET "
        "preset_count = EXCLUDED.preset_count, storage_count = EXCLUDED.storage_count, "
        "unlocked_category_flags = EXCLUDED.unlocked_category_flags, active_preset_index = EXCLUDED.active_preset_index, "
        "preset_data = EXCLUDED.preset_data, storage_data = EXCLUDED.storage_data, updated_at = CURRENT_TIMESTAMP",
        7,
        NULL,
        Params,
        Lengths,
        Formats,
        0
    );
    Bool Ok = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    if (!Ok) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Anima Mastery save failed: account=%d %s",
            AccountID, Result ? PQresultErrorMessage(Result) : "");
    }
    if (Result) PQclear(Result);
    return Ok;
#else
    return false;
#endif
}

UInt32 AnimaMasteryWriteInitialize(
    const struct _RTCharacterAnimaMasteryInfo* Info,
    UInt8* Frame,
    UInt32 Length,
    UInt32 Capacity
) {
    if (!Info || !Frame || Length < 0x34c3U || Length > Capacity || Length > 65535U) return Length;

    struct _RTCharacterAnimaMasteryInfo Clean = *Info;
    RTAnimaMasteryNormalize(&Clean);

    Int32 PresetCount = (Int32)Clean.PresetCount;
    Int32 StorageCount = (Int32)Clean.StorageCount;
    UInt64 Flags = (UInt64)(Clean.UnlockedCategoryFlags & 0x3FFU);
    Int32 ActivePreset = (Int32)Clean.ActivePresetIndex;

    UInt32 PresetBytes = (UInt32)PresetCount * (UInt32)sizeof(struct _RTAnimaMasteryPresetEntry);
    UInt32 StorageBytes = (UInt32)StorageCount * (UInt32)sizeof(struct _RTAnimaMasteryStorageEntry);
    UInt32 Bytes = PresetBytes + StorageBytes;

    if (Bytes > Capacity - Length || Bytes > 65535U - Length) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Anima Mastery omitted from initialize: len=%u need=%u", Length, Bytes);
        return Length;
    }

    memcpy(Frame + 0x304a, &PresetCount, sizeof(Int32));
    memcpy(Frame + 0x304e, &StorageCount, sizeof(Int32));
    memcpy(Frame + 0x3052, &Flags, sizeof(UInt64));
    memcpy(Frame + 0x312c, &ActivePreset, sizeof(Int32));

    UInt8* Cursor = Frame + Length;
    if (PresetBytes > 0) {
        memcpy(Cursor, Clean.Presets, PresetBytes);
        Cursor += PresetBytes;
    }
    if (StorageBytes > 0) {
        memcpy(Cursor, Clean.Storages, StorageBytes);
    }

    UInt16 NewLength = (UInt16)(Length + Bytes);
    memcpy(Frame + 2, &NewLength, sizeof(NewLength));
    return (UInt32)NewLength;
}

static Bool AnimaPersistAndRefresh(
    RTRuntimeRef Runtime,
    ClientContextRef Client,
    RTCharacterRef Character,
    const struct _RTCharacterAnimaMasteryInfo* Backup,
    UInt64 OldAlz,
    struct _RTCharacterInventoryInfo* OldInv
) {
    if (!AnimaMasteryStateSave(Client->Account.AccountID, &Character->AnimaMasteryInfo)) {
        if (Backup) Character->AnimaMasteryInfo = *Backup;
        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = OldAlz;
        if (OldInv) memcpy(&Character->InventoryInfo, OldInv, sizeof(*OldInv));
        RTCharacterInitializeAttributes(Runtime, Character);
        return false;
    }
    RTCharacterInitializeAttributes(Runtime, Character);
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    return true;
}

CLIENT_PROCEDURE_BINDING(ANIMA_MASTERY_UNSEALING) {
    S2C_DATA_ANIMA_MASTERY_UNSEALING* Response = PacketInit(S2C_DATA_ANIMA_MASTERY_UNSEALING);
    Response->Command = S2C_ANIMA_MASTERY_UNSEALING;
    Response->Result = RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;

    if (!Client || !Character || Packet->Signature.Length < sizeof(*Packet)) {
        SocketSend(Socket, Connection, Response);
        return;
    }

    struct _RTCharacterAnimaMasteryInfo Backup = Character->AnimaMasteryInfo;
    UInt64 OldAlz = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    struct _RTCharacterInventoryInfo BackupInv = Character->InventoryInfo;

    Int32 Res = RTAnimaMasteryUnseal(Runtime, Character, Packet->StorageIndex, Packet->InventorySlotIndex);
    if (Res == RUNTIME_ANIMA_MASTERY_RESULT_OK &&
        !AnimaPersistAndRefresh(Runtime, Client, Character, &Backup, OldAlz, &BackupInv)) {
        Res = RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }

    Response->Result = Res;
    SocketSend(Socket, Connection, Response);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "ANIMA unseal: account=%d char=%d storage=%u inv=%d res=%d",
        Client->Account.AccountID, Client->CharacterDatabaseID, (UInt32)Packet->StorageIndex, Packet->InventorySlotIndex, Res);
}

CLIENT_PROCEDURE_BINDING(ANIMA_MASTERY_SEALING) {
    S2C_DATA_ANIMA_MASTERY_SEALING* Response = PacketInit(S2C_DATA_ANIMA_MASTERY_SEALING);
    Response->Command = S2C_ANIMA_MASTERY_SEALING;
    Response->Result = RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;

    if (!Client || !Character || Packet->Signature.Length < sizeof(*Packet)) {
        SocketSend(Socket, Connection, Response);
        return;
    }

    struct _RTCharacterAnimaMasteryInfo Backup = Character->AnimaMasteryInfo;
    UInt64 OldAlz = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    struct _RTCharacterInventoryInfo BackupInv = Character->InventoryInfo;

    Int32 Res = RTAnimaMasterySeal(
        Runtime,
        Character,
        Packet->CategoryIndex,
        Packet->StorageIndex,
        Packet->TargetInventorySlotIndex,
        Packet->SourceInventorySlotIndex
    );
    if (Res == RUNTIME_ANIMA_MASTERY_RESULT_OK &&
        !AnimaPersistAndRefresh(Runtime, Client, Character, &Backup, OldAlz, &BackupInv)) {
        Res = RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }

    Response->Result = Res;
    SocketSend(Socket, Connection, Response);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "ANIMA seal: account=%d char=%d cat=%u storage=%u dst=%d src=%d res=%d",
        Client->Account.AccountID, Client->CharacterDatabaseID, (UInt32)Packet->CategoryIndex,
        (UInt32)Packet->StorageIndex, Packet->TargetInventorySlotIndex, Packet->SourceInventorySlotIndex, Res);
}

CLIENT_PROCEDURE_BINDING(ANIMA_MASTERY_TRAIN_SLOT) {
    S2C_DATA_ANIMA_MASTERY_TRAIN_SLOT* Response = PacketInit(S2C_DATA_ANIMA_MASTERY_TRAIN_SLOT);
    Response->Command = S2C_ANIMA_MASTERY_TRAIN_SLOT;
    Response->Result = RUNTIME_ANIMA_MASTERY_RESULT_INVALID_DATA;
    Response->Order = 0;

    if (!Client || !Character || Packet->Signature.Length < sizeof(*Packet)) {
        SocketSend(Socket, Connection, Response);
        return;
    }
    UInt32 ExpectedLen = (UInt32)sizeof(*Packet) + (UInt32)Packet->MaterialSlotCount * (UInt32)sizeof(UInt16);
    if (Packet->Signature.Length != ExpectedLen) {
        SocketSend(Socket, Connection, Response);
        return;
    }

    struct _RTCharacterAnimaMasteryInfo Backup = Character->AnimaMasteryInfo;
    UInt64 OldAlz = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    struct _RTCharacterInventoryInfo BackupInv = Character->InventoryInfo;
    UInt8 Order = 0;

    Int32 Res = RTAnimaMasteryTrainSlot(
        Runtime,
        Character,
        Packet->CategoryIndex,
        Packet->SlotIndex,
        Packet->ConversionKitSlotIndex,
        Packet->MaterialSlotCount,
        Packet->MaterialSlotIndex,
        &Order
    );
    if (Res == RUNTIME_ANIMA_MASTERY_RESULT_OK &&
        !AnimaPersistAndRefresh(Runtime, Client, Character, &Backup, OldAlz, &BackupInv)) {
        Res = RUNTIME_ANIMA_MASTERY_RESULT_INVALID_DATA;
        Order = 0;
    }

    Response->Result = Res;
    Response->Order = Order;
    SocketSend(Socket, Connection, Response);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "ANIMA train: account=%d char=%d cat=%u slot=%u kit=%d mats=%u res=%d order=%u",
        Client->Account.AccountID, Client->CharacterDatabaseID, (UInt32)Packet->CategoryIndex,
        (UInt32)Packet->SlotIndex, Packet->ConversionKitSlotIndex, (UInt32)Packet->MaterialSlotCount, Res, (UInt32)Order);
}

CLIENT_PROCEDURE_BINDING(ANIMA_MASTERY_RESET_SLOT) {
    S2C_DATA_ANIMA_MASTERY_RESET_SLOT* Response = PacketInit(S2C_DATA_ANIMA_MASTERY_RESET_SLOT);
    Response->Command = S2C_ANIMA_MASTERY_RESET_SLOT;
    Response->Result = RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;

    if (!Client || !Character || Packet->Signature.Length < sizeof(*Packet)) {
        SocketSend(Socket, Connection, Response);
        return;
    }

    struct _RTCharacterAnimaMasteryInfo Backup = Character->AnimaMasteryInfo;
    UInt64 OldAlz = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    struct _RTCharacterInventoryInfo BackupInv = Character->InventoryInfo;

    Int32 Res = RTAnimaMasteryResetSlot(
        Runtime,
        Character,
        Packet->CategoryIndex,
        Packet->StorageIndex,
        Packet->InventorySlotIndex
    );
    if (Res == RUNTIME_ANIMA_MASTERY_RESULT_OK &&
        !AnimaPersistAndRefresh(Runtime, Client, Character, &Backup, OldAlz, &BackupInv)) {
        Res = RUNTIME_ANIMA_MASTERY_RESULT_ITEM_ERROR;
    }

    Response->Result = Res;
    SocketSend(Socket, Connection, Response);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "ANIMA reset: account=%d char=%d cat=%u storage=%u kit=%d res=%d",
        Client->Account.AccountID, Client->CharacterDatabaseID, (UInt32)Packet->CategoryIndex,
        (UInt32)Packet->StorageIndex, Packet->InventorySlotIndex, Res);
}

CLIENT_PROCEDURE_BINDING(ANIMA_MASTERY_UNLOCK_CATEGORY) {
    S2C_DATA_ANIMA_MASTERY_UNLOCK_CATEGORY* Response = PacketInit(S2C_DATA_ANIMA_MASTERY_UNLOCK_CATEGORY);
    Response->Command = S2C_ANIMA_MASTERY_UNLOCK_CATEGORY;
    Response->Result = RUNTIME_ANIMA_MASTERY_RESULT_UNLOCK_FAILED;

    if (!Client || !Character || Packet->Signature.Length < sizeof(*Packet)) {
        SocketSend(Socket, Connection, Response);
        return;
    }

    struct _RTCharacterAnimaMasteryInfo Backup = Character->AnimaMasteryInfo;
    UInt64 OldAlz = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];

    Int32 Res = RTAnimaMasteryUnlockCategory(Runtime, Character, Packet->CategoryIndex);
    if (Res == RUNTIME_ANIMA_MASTERY_RESULT_OK &&
        !AnimaPersistAndRefresh(Runtime, Client, Character, &Backup, OldAlz, NULL)) {
        Res = RUNTIME_ANIMA_MASTERY_RESULT_UNLOCK_FAILED;
    }

    Response->Result = Res;
    SocketSend(Socket, Connection, Response);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "ANIMA unlock: account=%d char=%d cat=%u res=%d flags=%u",
        Client->Account.AccountID, Client->CharacterDatabaseID, (UInt32)Packet->CategoryIndex,
        Res, (UInt32)Character->AnimaMasteryInfo.UnlockedCategoryFlags);
}

CLIENT_PROCEDURE_BINDING(ANIMA_MASTERY_SET_ACTIVE_STORAGE_INDEX) {
    S2C_DATA_ANIMA_MASTERY_SET_ACTIVE_STORAGE_INDEX* Response = PacketInit(S2C_DATA_ANIMA_MASTERY_SET_ACTIVE_STORAGE_INDEX);
    Response->Command = S2C_ANIMA_MASTERY_SET_ACTIVE_STORAGE_INDEX;
    Response->Result = RUNTIME_ANIMA_MASTERY_RESULT_NOT_UNLOCKED;

    if (!Client || !Character || Packet->Signature.Length < sizeof(*Packet)) {
        SocketSend(Socket, Connection, Response);
        return;
    }

    struct _RTCharacterAnimaMasteryInfo Backup = Character->AnimaMasteryInfo;
    Int32 Res = RTAnimaMasterySetActiveStorage(Runtime, Character, Packet->CategoryIndex, Packet->StorageIndex);
    if (Res == RUNTIME_ANIMA_MASTERY_RESULT_OK &&
        !AnimaPersistAndRefresh(Runtime, Client, Character, &Backup, Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ], NULL)) {
        Res = RUNTIME_ANIMA_MASTERY_RESULT_NOT_UNLOCKED;
    }

    Response->Result = Res;
    SocketSend(Socket, Connection, Response);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "ANIMA set storage: account=%d char=%d cat=%u storage=%u res=%d",
        Client->Account.AccountID, Client->CharacterDatabaseID, (UInt32)Packet->CategoryIndex,
        (UInt32)Packet->StorageIndex, Res);
}

CLIENT_PROCEDURE_BINDING(ANIMA_MASTERY_SET_ACTIVE_PRESET_INDEX) {
    S2C_DATA_ANIMA_MASTERY_SET_ACTIVE_PRESET_INDEX* Response = PacketInit(S2C_DATA_ANIMA_MASTERY_SET_ACTIVE_PRESET_INDEX);
    Response->Command = S2C_ANIMA_MASTERY_SET_ACTIVE_PRESET_INDEX;
    Response->Result = RUNTIME_ANIMA_MASTERY_RESULT_PRESET_LOCKED;

    if (!Client || !Character || Packet->Signature.Length < sizeof(*Packet)) {
        SocketSend(Socket, Connection, Response);
        return;
    }

    struct _RTCharacterAnimaMasteryInfo Backup = Character->AnimaMasteryInfo;
    Int32 Res = RTAnimaMasterySetActivePreset(Runtime, Character, Packet->PresetIndex);
    if (Res == RUNTIME_ANIMA_MASTERY_RESULT_OK &&
        !AnimaPersistAndRefresh(Runtime, Client, Character, &Backup, Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ], NULL)) {
        Res = RUNTIME_ANIMA_MASTERY_RESULT_PRESET_LOCKED;
    }

    Response->Result = Res;
    SocketSend(Socket, Connection, Response);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "ANIMA set preset: account=%d char=%d preset=%u res=%d",
        Client->Account.AccountID, Client->CharacterDatabaseID, (UInt32)Packet->PresetIndex, Res);
}

Void AnimaMasteryHandleForceGemService(
    ServerContextRef Server,
    SocketConnectionRef Connection,
    ClientContextRef Client,
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 Action,
    const UInt8* Data,
    UInt32 DataLength
) {
    if (!Server || !Connection || !Client || !Runtime || !Character) return;

    S2C_DATA_PURCHASE_PREMIUM_SERVICE* Response = PacketInit(S2C_DATA_PURCHASE_PREMIUM_SERVICE);
    Response->Command = S2C_OVERLORD_MASTERY_RESET;
    Response->Result = 1;
    Response->ServiceType = Action;
    Response->ForceGemCount = (Int32)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];

    struct _RTCharacterAnimaMasteryInfo Backup = Character->AnimaMasteryInfo;
    UInt64 Balance = 0;
    Int32 ChargedPrice = 0;

    if (Action == 42) {
        Int32 Price = FindForceGemPrice(42, 0);
        if (Price < 0 || !RTAnimaMasteryExpandPreset(&Character->AnimaMasteryInfo) ||
            !WalletSpendGems(Client->Account.AccountID, (UInt64)Price, &Balance)) {
            Character->AnimaMasteryInfo = Backup;
            SocketSend(Server->ClientSocket, Connection, Response);
            return;
        }
        ChargedPrice = Price;
    } else if (Action == 40) {
        UInt8 Category = DataLength >= 1 ? Data[0] : 0;
        UInt8 Storage = DataLength >= 2 ? Data[1] : RTAnimaMasteryPresetGetStorageIndex(
            &Character->AnimaMasteryInfo.Presets[Character->AnimaMasteryInfo.ActivePresetIndex], Category);
        Int32 Price = FindForceGemPrice(40, (Int32)Category);
        if (Price < 0 || RTAnimaMasteryResetStorageDirect(&Character->AnimaMasteryInfo, Category, Storage) <= 0 ||
            !WalletSpendGems(Client->Account.AccountID, (UInt64)Price, &Balance)) {
            Character->AnimaMasteryInfo = Backup;
            SocketSend(Server->ClientSocket, Connection, Response);
            return;
        }
        ChargedPrice = Price;
    } else {
        SocketSend(Server->ClientSocket, Connection, Response);
        return;
    }

    if (!AnimaMasteryStateSave(Client->Account.AccountID, &Character->AnimaMasteryInfo)) {
        if (ChargedPrice > 0) WalletAddGems(Client->Account.AccountID, (UInt64)ChargedPrice, &Balance);
        Character->AnimaMasteryInfo = Backup;
        Response->ForceGemCount = (Int32)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];
        SocketSend(Server->ClientSocket, Connection, Response);
        return;
    }

    RTCharacterInitializeAttributes(Runtime, Character);
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = Balance;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;

    Response->Result = 0;
    Response->ForceGemCount = Balance > 0x7fffffffULL ? 0x7fffffff : (Int32)Balance;
    SocketSend(Server->ClientSocket, Connection, Response);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "ANIMA gem service: account=%d char=%d action=%d presets=%u gems=%llu",
        Client->Account.AccountID, Client->CharacterDatabaseID, Action,
        (UInt32)Character->AnimaMasteryInfo.PresetCount, (unsigned long long)Balance);
}
