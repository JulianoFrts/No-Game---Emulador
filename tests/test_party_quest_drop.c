#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <string.h>

/* 4096 quest 1129 (party): Reddant (985) drops item 34237 (1469 | 0x8000, options 1129) while the instance holds fewer
   than 5; the quest is in World->PartyQuests, not in the character quest slots. */
int main(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(NULL, NULL);
    RTQuestDataRef Quest = &Runtime->QuestData[Runtime->QuestDataCount++];
    Quest->ID = 1129;
    Quest->Index = 1129;
    Quest->Party = 1;
    Quest->MissionItemCount = 1;
    Quest->MissionItems[0].Value[0] = 1469;
    Quest->MissionItems[0].Value[1] = 1129;
    Quest->MissionItems[0].Value[2] = 5;

    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->Type = RUNTIME_WORLD_TYPE_QUEST_DUNGEON;
    World->DungeonID = 4096;
    World->Seed = 7;
    World->DropTable.QuestItemCount = 1;
    World->DropTable.QuestItems[0].MobSpeciesID = 985;
    World->DropTable.QuestItems[0].Item.ItemID.ID = 34237;
    World->DropTable.QuestItems[0].Item.ItemOptions = 1129;
    World->DropTable.QuestItems[0].Item.DropRate = 1000;

    struct _RTCharacter Character;
    memset(&Character, 0, sizeof(Character));
    struct _RTMob Reddant;
    memset(&Reddant, 0, sizeof(Reddant));
    Reddant.Spawn.MobSpeciesID = 985;

    struct _RTDropResult Result = { 0 };
    assert(!RTCalculateQuestDrop(Runtime, World, &Reddant, &Character, &Result)); /* no party quest open yet */

    World->PartyQuestCount = 1;
    World->PartyQuests[0].QuestIndex = 1129;
    World->PartyQuests[0].Active = true;
    assert(RTCalculateQuestDrop(Runtime, World, &Reddant, &Character, &Result));
    assert((Result.ItemID.ID & 0x7FFF) == 1469);

    /* Shared party quest item slots (C2S 374) count toward the goal: 5 held stops the drop. */
    World->PartyQuestItems[0].Used = true;
    World->PartyQuestItems[0].Item.ID = 34237;
    World->PartyQuestItems[0].ItemOptions = 5;
    assert(!RTCalculateQuestDrop(Runtime, World, &Reddant, &Character, &Result));

    /* Regression: a party kill quest whose objective is already full recursed forever (SIGSEGV world2/world4). */
    RTQuestDataRef KillQuest = &Runtime->QuestData[Runtime->QuestDataCount++];
    KillQuest->ID = 1128;
    KillQuest->Index = 1128;
    KillQuest->Party = 1;
    KillQuest->MissionMobCount = 1;
    KillQuest->MissionMobs[0].Value[0] = 985;
    KillQuest->MissionMobs[0].Value[1] = 1;
    UInt16 QuestIndex = 0;
    Bool Completed = false;
    assert(RTWorldIncrementPartyQuestMobCounter(Runtime, World, 985, &QuestIndex, &Completed));
    assert(QuestIndex == 1128 && Completed);
    assert(!RTWorldIncrementPartyQuestMobCounter(Runtime, World, 985, &QuestIndex, &Completed));

    /* In an open map another player's quest can only contribute to drops for the same party. */
    World->PartyQuests[0].Active = false;
    World->Type = RUNTIME_WORLD_TYPE_GLOBAL;
    RTCharacterRef Member = RTRuntimeCreateCharacter(Runtime);
    assert(Member);
    Member->QuestSlotInfo.Count = 1;
    Member->QuestSlotInfo.QuestSlot[0].QuestIndex = 1129;
    World->Characters[World->CharacterCount++] = Member->ID;
    assert(!RTCalculateQuestDrop(Runtime, World, &Reddant, &Character, &Result));
    Character.PartyID = Member->PartyID = 9;
    assert(RTCalculateQuestDrop(Runtime, World, &Reddant, &Character, &Result));
    return 0;
}
