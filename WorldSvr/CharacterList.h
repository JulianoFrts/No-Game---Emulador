#pragma once
#include <stddef.h>
#include <NetLib/NetLib.h>
#include "GameProtocol.h"

/* Version 681 native S2C 133 consumer 0x1409040d4:
 * header 48, sixteen records of 0x878 bytes, equipment at +128 (51 * 30),
 * appearances at +1658 (51 * 10). These wire types never change persisted data.
 * Fields whose meanings are not proven remain unknown and zero initialized.
 */
#pragma pack(push, 1)
typedef struct {
    UInt32 ID;
    UInt64 CreationDate;
    UInt64 UnknownDate;
    UInt32 Style;
    Int32 Level;
    UInt16 OverlordLevel;
    UInt32 Unknown1[3];
    Int32 SkillRank;
    UInt8 NationMask;
    Char Name[MAX_CHARACTER_NAME_LENGTH + 1];
    UInt64 HonorPoint;
    UInt32 Unknown2;
    UInt32 FallbackItemIDs[7]; /* Slots read via native table at 0x140d822c8. */
    UInt64 UnknownDate2;
    UInt8 Unknown3;
    UInt64 Alz;
    UInt8 MapID;
    UInt16 PositionX;
    UInt16 PositionY;
    UInt8 EquipmentCount;
    UInt8 AppearanceCount;
    struct _RTItemSlot Equipment[51];
    struct _RTItemSlotAppearance EquipmentAppearance[51];
} EP42_CHARACTER_INDEX;

typedef struct {
    S2C_DATA_SIGNATURE;
    UInt32 IsSubpasswordSet;
    UInt8 Unknown1;
    UInt64 Unknown11;
    UInt8 Unknown2;
    UInt32 CharacterSlotID;
    UInt64 CharacterSlotOrder;
    UInt32 CharacterSlotFlags;
    UInt32 Unknown3[3];
    EP42_CHARACTER_INDEX Characters[MAX_CHARACTER_COUNT];
} EP42_DATA_GET_CHARACTERS;
#pragma pack(pop)

_Static_assert(sizeof(EP42_CHARACTER_INDEX) == 2168, "EP42 character stride");
_Static_assert(offsetof(EP42_CHARACTER_INDEX, Level) == 24, "EP42 level offset");
_Static_assert(offsetof(EP42_CHARACTER_INDEX, Equipment) == 128, "EP42 equipment offset");
_Static_assert(offsetof(EP42_CHARACTER_INDEX, EquipmentAppearance) == 1658, "EP42 appearance offset");
_Static_assert(offsetof(EP42_DATA_GET_CHARACTERS, Characters) == 48, "EP42 list header");
_Static_assert(offsetof(EP42_DATA_GET_CHARACTERS, IsSubpasswordSet) == 6, "EP42 subpassword state");
_Static_assert(offsetof(EP42_DATA_GET_CHARACTERS, CharacterSlotFlags) == 32, "EP42 slot permissions");

static inline Void Ep42FillCharacterList(EP42_DATA_GET_CHARACTERS *response,
                                        const GAME_DATA_ACCOUNT *account,
                                        const GAME_DATA_CHARACTER_INDEX *characters) {
    response->CharacterSlotFlags = account->CharacterSlotFlags;
    response->IsSubpasswordSet = account->CharacterPassword[0] != '\0';
    response->Unknown2 = 1; /* Separate flag at +19; not the subpassword state at +6. */
    response->CharacterSlotID = account->CharacterSlotID;
    response->CharacterSlotOrder = account->CharacterSlotOrder;
    for (Int32 index = 0; index < MAX_CHARACTER_COUNT; ++index) {
        const GAME_DATA_CHARACTER_INDEX *source = &characters[index];
        if (source->ID < 1) continue;
        EP42_CHARACTER_INDEX *target = &response->Characters[index];
        target->ID = source->ID * MAX_CHARACTER_COUNT + index;
        target->CreationDate = source->CreationDate;
        target->Style = SwapUInt32(source->Style);
        target->Level = source->Level;
        target->OverlordLevel = source->OverlordLevel;
        target->SkillRank = source->SkillRank;
        target->NationMask = source->NationMask;
        memcpy(target->Name, source->Name, MAX_CHARACTER_NAME_LENGTH);
        target->HonorPoint = source->HonorPoint;
        target->Alz = source->Alz;
        target->MapID = source->MapID;
        target->PositionX = source->PositionX;
        target->PositionY = source->PositionY;
        for (UInt32 item = 0; item < source->EquipmentCount && item < RUNTIME_CHARACTER_MAX_EQUIPMENT_COUNT; ++item) {
            if (source->Equipment[item].SlotIndex >= 51) continue;
            target->Equipment[target->EquipmentCount++] = source->Equipment[item];
            static const UInt16 fallbackSlots[] = {31, 27, 26, 25, 38, 36, 39};
            for (UInt32 fallback = 0; fallback < 7; ++fallback) {
                if (source->Equipment[item].SlotIndex == fallbackSlots[fallback])
                    target->FallbackItemIDs[fallback] = (UInt32)source->Equipment[item].Item.ID;
            }
        }
        for (UInt32 item = 0; item < RUNTIME_CHARACTER_MAX_EQUIPMENT_COUNT; ++item) {
            if (!source->EquipmentAppearance[item].ItemID || source->EquipmentAppearance[item].SlotIndex >= 51) continue;
            target->EquipmentAppearance[target->AppearanceCount++] = source->EquipmentAppearance[item];
        }
    }
}

#ifdef CABAL_DATABASE_POSTGRESQL
#include "DatabaseConnection.h"
#include <libpq-fe.h>
#include <stdlib.h>

static inline Void Ep42LoadWardrobeCostumes(EP42_DATA_GET_CHARACTERS *response, UInt32 accountID) {
    if (!response || accountID == 0) return;
    PGconn *db = ServerOptionsConnectDatabase("cabal-wardrobe-charlist");
    if (!db || PQstatus(db) != CONNECTION_OK) {
        if (db) PQfinish(db);
        return;
    }

    char accountStr[16];
    snprintf(accountStr, sizeof(accountStr), "%u", accountID);
    const char *params[1] = { accountStr };

    PGresult *rows = PQexecParams(db,
        "SELECT s.character_id, p.item_ids "
        "FROM wardrobe_selected_preset s "
        "JOIN wardrobe_preset p ON p.character_id = s.character_id AND p.preset_index = s.preset_index "
        "JOIN characters c ON c.id = s.character_id "
        "WHERE c.account_id = $1::int",
        1, NULL, params, NULL, NULL, 0);

    if (rows && PQresultStatus(rows) == PGRES_TUPLES_OK) {
        int count = PQntuples(rows);
        static const UInt16 fallbackSlots[] = {31, 27, 26, 25, 38, 36, 39};

        for (int i = 0; i < count; i++) {
            if (PQgetisnull(rows, i, 0) || PQgetisnull(rows, i, 1)) continue;
            UInt32 charID = (UInt32)strtoul(PQgetvalue(rows, i, 0), NULL, 10);
            if (charID == 0) continue;

            EP42_CHARACTER_INDEX *target = NULL;
            for (Int32 idx = 0; idx < MAX_CHARACTER_COUNT; idx++) {
                if (response->Characters[idx].ID / MAX_CHARACTER_COUNT == charID) {
                    target = &response->Characters[idx];
                    break;
                }
            }
            if (!target) continue;

            const char *p = PQgetvalue(rows, i, 1);
            if (*p++ != '{') continue;

            for (int j = 0; j < 7; j++) {
                char field[24];
                size_t n = 0;
                while (*p >= '0' && *p <= '9' && n < sizeof(field) - 1) field[n++] = *p++;
                field[n] = 0;
                UInt64 itemID = strtoull(field, NULL, 10);
                if (*p != (j == 6 ? '}' : ',')) break;
                p++;

                if (itemID > 0) {
                    target->FallbackItemIDs[j] = (UInt32)itemID;

                    Bool found = false;
                    for (UInt32 a = 0; a < target->AppearanceCount; a++) {
                        if (target->EquipmentAppearance[a].SlotIndex == fallbackSlots[j]) {
                            target->EquipmentAppearance[a].ItemID = (UInt32)itemID;
                            found = true;
                            break;
                        }
                    }
                    if (!found && target->AppearanceCount < 51) {
                        target->EquipmentAppearance[target->AppearanceCount].SlotIndex = fallbackSlots[j];
                        target->EquipmentAppearance[target->AppearanceCount].ItemID = (UInt32)itemID;
                        target->EquipmentAppearance[target->AppearanceCount].Duration = 0;
                        target->AppearanceCount++;
                    }
                }
            }
        }
    }
    if (rows) PQclear(rows);
    PQfinish(db);
}
#endif
