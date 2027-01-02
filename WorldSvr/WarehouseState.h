#pragma once

#include "Base.h"
#include "RuntimeLib/Character.h"

EXTERN_C_BEGIN

// Marks the warehouse of the account as open now (table editor_warehouse_open); the web editor will not write it for 30 seconds
Void WarehouseTouch(Int32 AccountID);

// Reads accounts.warehouse_data again so edits made in the web editor while the warehouse was closed reach the player when it is opened
Bool WarehouseReload(Int32 AccountID, struct _RTCharacterWarehouseInfo* Warehouse);

// The warehouse changed in this connection: from now on the copy in memory is the newest one. The character is saved right away too, so
// an item moved between the warehouse and the inventory is never in only one of the two saves for long
struct _ClientContext;
Void WarehouseMarkChanged(RTRuntimeRef Runtime, struct _ClientContext* Client);

// OnGetCashBalance.c: adds eCoins to the wallet of the account (gift card) and returns the new balance
Bool WalletAddECoin(Int32 AccountID, UInt64 Amount, UInt32* Balance);

// OnGetCashBalance.c: Arcane Gems of the account (editor_account_balances.force_gems), read at login and increased when a gem package is used
Bool WalletReadGems(Int32 AccountID, UInt64* Gems);
Bool WalletAddGems(Int32 AccountID, UInt64 Amount, UInt64* Balance);
Bool WalletSpendGems(Int32 AccountID, UInt64 Amount, UInt64* Balance);

// WarehouseState.c: saved stats, level, style and visible equipment of a character (to dress the GM bot like it)
Bool CharacterTemplateLoad(Int32 CharacterID, struct _RTCharacterInfo* Info, struct _RTCharacterEquipmentInfo* Equipment);

// OnMail.c: adds an item bought in the cash shop to the cash inventory of the character
Bool CashAddItem(Int32 CharacterID, UInt64 Item, UInt64 Options, Int32 DurationIndex, Int32 Days);

EXTERN_C_END