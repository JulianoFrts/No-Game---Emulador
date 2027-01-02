#include "Character.h"
#include "Drop.h"
#include "Mob.h"
#include "OptionPool.h"
#include "Runtime.h"
#include "World.h"

Bool RTDungeonHasDropPoolForMob(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobRef Mob
) {
    if (!Runtime || !World || !Mob || World->DungeonID <= 0) return false;
    RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    if (!DungeonData) return false;

    for (Int32 Index = 0; Index < DungeonData->DropItemCount; Index++) {
        struct _RTDungeonDropItem* DropItem = &DungeonData->DropItems[Index];
        if (DropItem->MobSpeciesID == 0 || DropItem->MobSpeciesID == Mob->Spawn.MobSpeciesID) return true;
    }

    return false;
}

static Bool RTCalculateDungeonDropInternal(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobRef Mob,
    UInt32 BonusPercent,
    Bool Guaranteed,
    RTDropResultRef Result
) {
    if (!Runtime || !World || !Mob || !Result || World->DungeonID <= 0) return false;
    RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    if (!DungeonData || DungeonData->DropItemCount <= 0) return false;

    Int64 DropRateValue = Random(&World->Seed);
    Int64 DropRateOffset = 0;
    Int32 MobLevel = Mob->Data->Level;
    if (Guaranteed || BonusPercent > 0) {
        UInt64 EligibleWeight = 0;
        for (Int32 Index = 0; Index < DungeonData->DropItemCount; Index++) {
            const struct _RTDungeonDropItem* Drop = &DungeonData->DropItems[Index];
            Bool Matches = Drop->MobSpeciesID == Mob->Spawn.MobSpeciesID ||
                (!Guaranteed && Drop->MobSpeciesID == 0 && MobLevel >= Drop->MinMobLevel && MobLevel <= Drop->MaxMobLevel);
            if (Matches && Drop->Item.DropRate > 0) EligibleWeight += (UInt64)Drop->Item.DropRate;
        }
        if (Guaranteed) {
            if (!EligibleWeight) return false;
            // Choose within the species pool even if its configured rates sum to less than 100%.
            DropRateValue = 1 + (Int64)((Float64)DropRateValue * EligibleWeight / ((Float64)INT32_MAX + 1));
        } else {
            // Increase the chance to receive a drop while preserving relative item weights.
            UInt64 BaseRange = MIN(EligibleWeight + 1, (UInt64)INT32_MAX + 1);
            UInt64 BonusRange = MIN(BaseRange * (100 + (UInt64)BonusPercent) / 100, (UInt64)INT32_MAX + 1);
            if ((UInt64)DropRateValue >= BonusRange) return false;
            DropRateValue = (Int32)((UInt64)DropRateValue * BaseRange / BonusRange);
        }
    }
    Bool IsTropaBoss = World->DungeonID == 245 && Mob->Spawn.MobSpeciesID == 681;
    if (IsTropaBoss) {
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "Dungeon boss drop roll: dungeon=%d world=%d mob=%d species=%d roll=%d",
            World->DungeonID, World->WorldIndex, Mob->ID.EntityIndex, Mob->Spawn.MobSpeciesID, (Int32)DropRateValue);
    }

    // Match Breaklee's order: species pool first, then level-filtered dungeon common pool.
    for (Int32 Pool = 0; Pool < (Guaranteed ? 1 : 2); Pool++) {
        for (Int32 Index = 0; Index < DungeonData->DropItemCount; Index++) {
            struct _RTDungeonDropItem* DungeonDrop = &DungeonData->DropItems[Index];
            Bool IsCommon = DungeonDrop->MobSpeciesID == 0;
            if ((Pool == 0 && (IsCommon || DungeonDrop->MobSpeciesID != Mob->Spawn.MobSpeciesID)) ||
                (Pool == 1 && !IsCommon)) continue;
            if (Pool == 1 && (MobLevel < DungeonDrop->MinMobLevel || MobLevel > DungeonDrop->MaxMobLevel)) continue;

            Int64 Threshold = DropRateOffset + DungeonDrop->Item.DropRate;
            if ((Int64)DropRateValue <= Threshold) {
                Result->ItemID = DungeonDrop->Item.ItemID;
                Result->ItemOptions = DungeonDrop->Item.ItemOptions;
                if (DungeonDrop->MaxItemOptions > 0) {
                    Result->ItemOptions = RandomRange(&World->Seed, (Int32)Result->ItemOptions, DungeonDrop->MaxItemOptions);
                }
                Result->Duration.DurationIndex = DungeonDrop->Item.DurationIndex;
                Result->DropCount = DungeonDrop->MinDropCount > 0
                    ? RandomRange(&World->Seed, DungeonDrop->MinDropCount, MAX(DungeonDrop->MinDropCount, DungeonDrop->MaxDropCount))
                    : 1;
                if (IsTropaBoss) {
                    LogMessageFormat(LOG_LEVEL_CONNECTION,
                        "Dungeon boss drop selected: dungeon=%d world=%d species=%d item=%u chance_percent=%.2f",
                        World->DungeonID, World->WorldIndex, Mob->Spawn.MobSpeciesID, Result->ItemID.ID,
                        (Float64)DungeonDrop->Item.DropRate * 100.0 / (Float64)INT32_MAX);
                }
                RTOptionPoolManagerCalculateOptions(
                    Runtime,
                    Runtime->OptionPoolManager,
                    DungeonDrop->Item.OptionPoolIndex,
                    &Result->ItemID,
                    &Result->ItemOptions,
                    &World->Seed);
                return true;
            }
            DropRateOffset = Threshold;
        }
    }

    if (IsTropaBoss) {
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "Dungeon boss drop roll: dungeon=%d world=%d species=%d result=no_drop chance_percent=%.2f",
            World->DungeonID, World->WorldIndex, Mob->Spawn.MobSpeciesID,
            (Float64)DropRateOffset * 100.0 / (Float64)INT32_MAX);
    }
    return false;
}

Bool RTCalculateDungeonDrop(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob, UInt32 BonusPercent, RTDropResultRef Result) {
    return RTCalculateDungeonDropInternal(Runtime, World, Mob, BonusPercent, false, Result);
}

Bool RTCalculateGuaranteedDungeonDrop(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob, RTDropResultRef Result) {
    return RTCalculateDungeonDropInternal(Runtime, World, Mob, 0, true, Result);
}

RTDropItemRef kDropItemList[RUNTIME_MEMORY_MAX_WORLD_DROP_ITEM_COUNT + RUNTIME_MEMORY_MAX_MOB_DROP_ITEM_COUNT + RUNTIME_MEMORY_MAX_QUEST_DROP_ITEM_COUNT];

/* Chance oficial (EP36 World_MobsDrop + World_CommDrop) de o mob dropar algum item, em milionesimos: soma das chances do proprio
   mob e das comuns do mapa para o nivel dele. Mob comum do mapa 8 ~2%, chefes 100% (15/11). */
Int64 RTCalculateItemDropChance(RTWorldRef World, RTMobRef Mob) {
    Int64 Chance = 0;
    for (Int32 Index = 0; Index < World->DropTable.MobItemCount; Index++) {
        if (World->DropTable.MobItems[Index].MobSpeciesID == Mob->Spawn.MobSpeciesID) Chance += World->DropTable.MobItems[Index].Item.AbsoluteRate;
    }
    for (Int32 Index = 0; Index < World->DropTable.WorldItemCount; Index++) {
        RTWorldDropItemRef DropItem = &World->DropTable.WorldItems[Index];
        if (DropItem->MinMobLevel <= Mob->Data->Level && Mob->Data->Level <= DropItem->MaxMobLevel) Chance += DropItem->Item.AbsoluteRate;
    }
    return Chance > 1000000 ? 1000000 : Chance;
}

Bool RTCalculateDrop(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobRef Mob,
    RTCharacterRef Character,
    RTDropResultRef Result
) {
    Int32 DropItemCount = 0;
    Int32 DropRateLimit = 0;

    // Check if this mob species has specific configured drops (boss/custom mob drop pool)
    for (Int32 Index = 0; Index < World->DropTable.MobItemCount; Index++) {
        RTMobDropItemRef DropItem = &World->DropTable.MobItems[Index];

        if (DropItem->MobSpeciesID == Mob->Spawn.MobSpeciesID) {
            kDropItemList[DropItemCount] = &DropItem->Item;
            DropItemCount += 1;
            DropRateLimit += DropItem->Item.DropRate;
        }
    }

    // If mob has no custom drops, use the world general level-based drops
    if (DropItemCount == 0) {
        for (Int32 Index = 0; Index < World->DropTable.WorldItemCount; Index++) {
            RTWorldDropItemRef DropItem = &World->DropTable.WorldItems[Index];

            if (DropItem->MinMobLevel <= Mob->Data->Level && Mob->Data->Level <= DropItem->MaxMobLevel) {
                kDropItemList[DropItemCount] = &DropItem->Item;
                DropItemCount += 1;
                DropRateLimit += DropItem->Item.DropRate;
            }
        }
    }

    if (DropItemCount == 0 || DropRateLimit <= 0) return false;

    Int32 DropRate = RandomRange(&World->Seed, 0, DropRateLimit);
    Int32 DropRateOffset = 0;

    for (Int32 Index = 0; Index < DropItemCount; Index++) {
        RTDropItemRef DropItem = kDropItemList[Index];

        if (DropRate <= DropItem->DropRate + DropRateOffset) {
            Result->ItemID = DropItem->ItemID;
            Result->ItemOptions = DropItem->ItemOptions;
            Result->Duration.DurationIndex = DropItem->DurationIndex;
            if (DropItem->OptionPoolIndex > 0) {
                RTOptionPoolManagerCalculateOptions(
                    Runtime,
                    Runtime->OptionPoolManager,
                    DropItem->OptionPoolIndex,
                    &Result->ItemID,
                    &Result->ItemOptions,
                    &World->Seed);
            }
            return true;
        }

        DropRateOffset += DropItem->DropRate;
    }

    return false;
}

/* Dungeon party quests (Quest party=1, e.g. 1129 "Encontrando a Chama" in 4096) live in World->PartyQuests, not in
   the character quest slots. Finds the active party quest item mission for this item and how many the instance's
   characters hold. */
Bool RTWorldPartyQuestItemProgress(RTRuntimeRef Runtime, RTWorldRef World, RTItem Item, UInt64 ItemOptions,
    UInt16* QuestID, Int32* Held, Int32* Goal) {
    if (!World) return false;
    UInt32 BaseItemID = (Item.ID & RUNTIME_ITEM_MASK_INDEX) & 0x7FFF;
    UInt64 QuestOptionIndex = RTQuestItemGetOptions(ItemOptions);
    for (Int32 Slot = 0; Slot < World->PartyQuestCount; Slot++) {
        if (!World->PartyQuests[Slot].Active) continue;
        RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, World->PartyQuests[Slot].QuestIndex);
        if (!Quest) continue;
        for (Int32 MissionIndex = 0; MissionIndex < Quest->MissionItemCount && MissionIndex < RUNTIME_MAX_QUEST_COUNTER_COUNT; MissionIndex++) {
            RTQuestMissionDataRef Mission = &Quest->MissionItems[MissionIndex];
            if ((((UInt32)Mission->Value[0]) & 0x7FFF) != BaseItemID) continue;
            if (Mission->Value[1] != 0 && Mission->Value[1] != (Int32)ItemOptions && Mission->Value[1] != (Int32)QuestOptionIndex) continue;
            Int64 Count = 0;
            for (Int32 CharIdx = 0; CharIdx < World->CharacterCount; CharIdx++) {
                RTCharacterRef Member = RTRuntimeGetCharacter(Runtime, World->Characters[CharIdx]);
                if (!Member) continue;
                for (Int32 InvIdx = 0; InvIdx < Member->InventoryInfo.Count; InvIdx++) {
                    RTItemSlotRef InvSlot = &Member->InventoryInfo.Slots[InvIdx];
                    if (((InvSlot->Item.ID & RUNTIME_ITEM_MASK_INDEX) & 0x7FFF) != BaseItemID) continue;
                    Count += MAX(1, (Int64)RTQuestItemGetCount(InvSlot->ItemOptions));
                }
            }
            for (Int32 ItemSlot = 0; ItemSlot < RUNTIME_DUNGEON_MAX_PARTY_QUEST_ITEMS; ItemSlot++) {
                if (!World->PartyQuestItems[ItemSlot].Used) continue;
                if (((World->PartyQuestItems[ItemSlot].Item.ID & RUNTIME_ITEM_MASK_INDEX) & 0x7FFF) != BaseItemID) continue;
                Count += MAX(1, (Int64)RTQuestItemGetCount(World->PartyQuestItems[ItemSlot].ItemOptions));
            }
            if (QuestID) *QuestID = (UInt16)Quest->ID;
            if (Held) *Held = (Int32)MIN(Count, (Int64)INT32_MAX);
            if (Goal) *Goal = Mission->Value[2];
            return true;
        }
    }
    return false;
}

static Bool RTWorldPartyQuestNeedsItem(RTRuntimeRef Runtime, RTWorldRef World, RTItem Item, UInt64 ItemOptions) {
    Int32 Held = 0, Goal = 0;
    return RTWorldPartyQuestItemProgress(Runtime, World, Item, ItemOptions, NULL, &Held, &Goal) && Held < Goal;
}

Bool RTCalculateQuestDrop(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTMobRef Mob,
    RTCharacterRef Character,
    RTDropResultRef Result
) {
    Int32 DropItemCount = 0;
    Int32 DropRateLimit = 0;

    for (Int32 Index = 0; Index < World->DropTable.QuestItemCount; Index++) {
        RTQuestDropItemRef DropItem = &World->DropTable.QuestItems[Index];
        if (DropItem->MobSpeciesID != Mob->Spawn.MobSpeciesID) continue;

        Bool Needed = RTCharacterHasQuestItemCounter(Runtime, Character, DropItem->Item.ItemID, DropItem->Item.ItemOptions) ||
            RTWorldPartyQuestNeedsItem(Runtime, World, DropItem->Item.ItemID, DropItem->Item.ItemOptions);
        if (!Needed && Character->PartyID) {
            for (Int32 CharIdx = 0; CharIdx < World->CharacterCount; CharIdx++) {
                RTCharacterRef MemberChar = RTRuntimeGetCharacter(Runtime, World->Characters[CharIdx]);
                if (MemberChar && MemberChar->PartyID == Character->PartyID &&
                    RTCharacterHasQuestItemCounter(Runtime, MemberChar, DropItem->Item.ItemID, DropItem->Item.ItemOptions)) {
                    Needed = true;
                    break;
                }
            }
        }

        if (Needed) {
            kDropItemList[DropItemCount] = &DropItem->Item;
            DropItemCount += 1;
            DropRateLimit += DropItem->Item.DropRate;
        }
    }

    if (DropItemCount == 0 || DropRateLimit == 0) return false;

    // Chance de cair algum item de quest ([Loot] QuestDropPercent); o DropRate da tabela so escolhe qual, quando ha mais de um
    Int32 QuestDropPercent = (Int32)ServerOptionsGet()->QuestDropPercent;
    if (QuestDropPercent < 100 && RandomRange(&World->Seed, 0, 99) >= QuestDropPercent) return false;

    Int32 DropRate = RandomRange(&World->Seed, 0, DropRateLimit);
    Int32 DropRateOffset = 0;

    for (Int32 Index = 0; Index < DropItemCount; Index++) {
        RTDropItemRef DropItem = kDropItemList[Index];

        if (DropRate <= DropItem->DropRate + DropRateOffset) {
            Result->ItemID = DropItem->ItemID;
            Result->ItemOptions = RTQuestItemOptions(DropItem->ItemOptions, 1);
            Result->Duration.DurationIndex = DropItem->DurationIndex;

            // TODO: Calculate OptionPoolData
            return true;
        }

        DropRateOffset += DropItem->DropRate;
    }

    return false;
}
