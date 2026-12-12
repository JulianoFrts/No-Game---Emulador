#pragma once

#include "Base.h"

EXTERN_C_BEGIN

// Benefit names follow the EP42 service record. Type is the native service category.
struct _RTBlessingBeadProfile {
    UInt32 Type;
    UInt32 XP;
    UInt32 SkillXP;
    UInt32 DropRate;
    UInt32 AlzBombRate;
    UInt32 WarXP;
    UInt32 PetXP;
    UInt32 AXP;
    UInt32 TPointUp;
    UInt32 AlzDropRate;
    UInt32 BoxDropRate;
    UInt32 ForceWingXP;
    UInt32 Inventory1;
    UInt32 Inventory2;
    UInt32 Inventory3;
    UInt32 Inventory4;
    UInt32 Inventory5;
    UInt32 Inventory6;
    UInt32 ExtendPetSlot;
    UInt32 Warehouse;
    UInt32 SkillXPTDummy;
    UInt32 GPSWarpMask;
    UInt32 UnlimitedWarp;
    UInt32 AuctionHouseItemBonusSlots;
    UInt32 AuctionHouseItemBonusQuantity;
    UInt32 AuctionHouseItemBonusPeriod;
    UInt32 AuctionHouseFeeExemption;
    UInt32 AbleToBuyPremiumItemFromShop;
    UInt32 RemoteShop;
    UInt32 AbleToEnterPremiumDungeon;
    UInt32 PremiumDungeonReward;
    UInt32 RemoteWarehouse;
    UInt32 CraftMasteryUp;
    UInt32 RequestAmityUp;
    UInt32 RequestAmitySlots;
    UInt32 DungeonPlayTimeIncreased;
};

const struct _RTBlessingBeadProfile* RTBlessingBeadProfileGet(UInt16 BeadID, UInt32 ItemID);
Bool RTBlessingBeadItemIsUnused(UInt32 ItemID);

EXTERN_C_END
