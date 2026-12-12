#include "GuildProgression.h"
#include "DatabaseConnection.h"
#include "RuntimeLib/Runtime.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
#endif

enum { GUILD_SOLIDARITY_POTION = 2846 };

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* GuildProgressionDatabase;

static PGconn* GuildProgressionGetDatabase(const Char* Application) {
    if (GuildProgressionDatabase && PQstatus(GuildProgressionDatabase) != CONNECTION_OK) {
        PQfinish(GuildProgressionDatabase);
        GuildProgressionDatabase = NULL;
    }
    if (!GuildProgressionDatabase) GuildProgressionDatabase = ServerOptionsConnectDatabase(Application);
    return GuildProgressionDatabase && PQstatus(GuildProgressionDatabase) == CONNECTION_OK
        ? GuildProgressionDatabase : NULL;
}
#endif

Bool GuildIsProgressionItem(RTItemDataRef Item) {
    return Item->ItemType == RUNTIME_ITEM_TYPE_GUILD_LEVEL_UP ||
        (Item->ItemType == RUNTIME_ITEM_TYPE_IMMEDIATE_REWARD &&
         Item->Options[0] == RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_GUILDEXP &&
         Item->ItemID == GUILD_SOLIDARITY_POTION);
}

GuildProgressionResult GuildUseProgressionItem(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 AccountID,
    Int32 CharacterID,
    RTItemSlotRef Slot,
    RTItemDataRef Item
) {
#ifdef CABAL_DATABASE_POSTGRESQL
    if (AccountID <= 0 || CharacterID <= 0 || !GuildIsProgressionItem(Item) ||
        !RTCharacterIsAlive(Runtime, Character) ||
        RTItemDurationIsExpired(Slot->ItemDuration, GetTimestamp()) ||
        Item->MaxStackSize > 1 || Slot->SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) {
        return GUILD_PROGRESSION_REFUSED;
    }

    if ((Character->SyncMask | Character->SyncState.PendingMask) & RUNTIME_CHARACTER_SYNC_INVENTORY) {
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
        return GUILD_PROGRESSION_REFUSED;
    }

    UInt64 Points = Item->ItemID == GUILD_SOLIDARITY_POTION ? Slot->ItemOptions : 0;
    if (Points > INT64_MAX) return GUILD_PROGRESSION_REFUSED;

    struct _RTCharacterInventoryInfo Updated = Character->InventoryInfo;
    if (!RTInventoryClearSlot(Runtime, &Updated, Slot->SlotIndex)) return GUILD_PROGRESSION_REFUSED;

    PGconn* Database = GuildProgressionGetDatabase("cabal-guild-progression");
    if (!Database) return GUILD_PROGRESSION_REFUSED;

    Char Account[16], Actor[16], ItemID[16], PointValue[32];
    snprintf(Account, sizeof(Account), "%d", AccountID);
    snprintf(Actor, sizeof(Actor), "%d", CharacterID);
    snprintf(ItemID, sizeof(ItemID), "%d", Item->ItemID);
    snprintf(PointValue, sizeof(PointValue), "%llu", (unsigned long long)Points);
    const Char* Args[] = { Account, Actor, ItemID, PointValue,
        (const Char*)&Character->InventoryInfo, (const Char*)&Updated };
    const Int32 Lengths[] = { 0, 0, 0, 0, sizeof(Updated), sizeof(Updated) };
    const Int32 Formats[] = { 0, 0, 0, 0, 1, 1 };
    PGresult* Rows = PQexecParams(Database,
        "SELECT guild_use_progression_item($1::int,$2::int,$3::int,$4::bigint,$5::bytea,$6::bytea)",
        6, NULL, Args, Lengths, Formats, 0);

    GuildProgressionResult Result = GUILD_PROGRESSION_RELOAD;
    if (Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1) {
        const Char* Value = PQgetvalue(Rows, 0, 0);
        if (strcmp(Value, "1") == 0) {
            Character->InventoryInfo = Updated;
            Result = GUILD_PROGRESSION_APPLIED;
        } else if (strcmp(Value, "0") == 0) {
            Result = GUILD_PROGRESSION_REFUSED;
        }
    } else if (Rows && PQstatus(Database) == CONNECTION_OK && PQresultErrorField(Rows, PG_DIAG_SQLSTATE)) {
        Result = GUILD_PROGRESSION_REFUSED;
        LogMessage(LOG_LEVEL_ERROR, "Guild progression transaction failed");
    }
    PQclear(Rows);
    return Result;
#else
    return GUILD_PROGRESSION_REFUSED;
#endif
}

UInt32 GuildCreditMonsterAPContribution(Int32 CharacterID, UInt32 APCount) {
#ifdef CABAL_DATABASE_POSTGRESQL
    if (CharacterID <= 0 || APCount == 0) return 0;
    Int32 MaxPerGain = (Int32)ServerOptionsGet()->GuildMaxPointsPerAPGain;
    if (MaxPerGain > 0 && APCount > (UInt32)MaxPerGain) APCount = (UInt32)MaxPerGain;

    PGconn* Database = GuildProgressionGetDatabase("cabal-guild-ap-contribution");
    if (!Database) return 0;

    Char Character[16], Points[16];
    snprintf(Character, sizeof(Character), "%d", CharacterID);
    snprintf(Points, sizeof(Points), "%u", APCount);
    const Char* Parameters[] = { Character, Points };
    PGresult* Rows = PQexecParams(Database,
        "SELECT guild_credit_monster_ap($1::int,$2::bigint)",
        2, NULL, Parameters, NULL, NULL, 0);

    UInt32 Credited = 0;
    if (Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK && PQntuples(Rows) == 1) {
        unsigned long long Value = strtoull(PQgetvalue(Rows, 0, 0), NULL, 10);
        Credited = (UInt32)MIN(Value, (unsigned long long)UINT32_MAX);
    } else {
        LogMessageFormat(LOG_LEVEL_ERROR,
            "Guild AP contribution failed for character %d", CharacterID);
        if (PQstatus(Database) != CONNECTION_OK) {
            PQfinish(GuildProgressionDatabase);
            GuildProgressionDatabase = NULL;
        }
    }
    if (Rows) PQclear(Rows);
    return Credited;
#else
    (void)CharacterID;
    (void)APCount;
    return 0;
#endif
}
