#pragma once

#include "CoreLib/Base.h"
#include "RuntimeLib/Base.h"

EXTERN_C_BEGIN

/* TestBot behavior ([TestBot] in WorldSvr.ini). Enabled=0 keeps bypass/restock/one-hit disabled. */
Bool TestBotIsAccount(Int32 AccountID);

/* Enables dungeon telemetry only for explicitly listed accounts; independent of TestBot.Enabled. */
Bool TestBotIsTelemetryAccount(Int32 AccountID);

/* Damage dealt to a mob: the whole MobHP for a test bot when OneHitKill=1, otherwise Damage. */
Int32 TestBotMobDamage(Bool IsTestBotGM, Int32 MobHP, Int32 Damage);

/* Ensures the bot's inventory has all unique dungeon entry items from quest_dungeon_list.
   Items are placed starting from the first empty slot in Page 1 (slot 0 onwards). */
Void TestBotRestockInventory(RTRuntimeRef Runtime, struct _RTCharacterInventoryInfo* Inventory, Int32 SlotLimit);

EXTERN_C_END
