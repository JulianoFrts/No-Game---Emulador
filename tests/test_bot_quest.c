#include "Tools/DungeonBot/BotQuest.h"
#include <assert.h>
#include <string.h>

static const char* kPlan =
    "{\"type\":\"dungeon_plan\",\"dungeon\":4096,\"inst\":0,\"world\":45,\"owner\":99,"
    "\"triggers\":[{\"trigger\":12,\"group\":3},{\"trigger\":13,\"group\":4,\"kind\":3,\"npc\":7}],"
    "\"npcs\":[{\"id\":7,\"x\":50,\"y\":70},{\"id\":8,\"x\":60,\"y\":80}],"
    "\"quests\":[{\"id\":1128,\"party\":1,\"begin_npc\":-1,\"npc_set\":0,\"npcs\":[],\"mobs\":[{\"species\":1366,\"count\":5}],\"items\":[]},"
    "{\"id\":2001,\"party\":0,\"begin_npc\":7,\"npc_set\":55,\"npcs\":[{\"world\":45,\"npc\":7,\"order\":0,\"action\":0},"
    "{\"world\":45,\"npc\":8,\"order\":1,\"action\":2}],\"mobs\":[],\"items\":[{\"item\":3150,\"option\":0,\"count\":4}]},"
    "{\"id\":2002,\"party\":0,\"begin_npc\":7,\"npc_set\":56,\"npcs\":[{\"world\":45,\"npc\":7,\"order\":0,\"action\":0}],\"mobs\":[],\"items\":[]}],"
    "\"free_slots\":[10,11],\"free_quest_slots\":[3,4],\"active_quests\":[],\"done_quests\":[2002]}";

static void TestStepsFollowNpcTriggersPartyAndPersonalQuests(void) {
    static BotQuest Quest;
    assert(BotQuestLoad(&Quest, kPlan));
    assert(Quest.QuestCount == 3 && Quest.NpcCount == 2);
    assert(BotQuestWantsItem(&Quest, 3150) && BotQuestWantsItem(&Quest, 3150 | (5u << 13)) && !BotQuestWantsItem(&Quest, 3151));
    assert(BotQuestTakeInventorySlot(&Quest) == 10 && BotQuestTakeInventorySlot(&Quest) == 11 && BotQuestTakeInventorySlot(&Quest) < 0);

    BotQuestStep Step;
    /* Party quest 1128 is opened at the NPC of trigger 13 (the only NPC trigger of the dungeon). */
    assert(BotQuestNext(&Quest, &Step));
    assert(Step.Type == BOT_QUEST_PARTY_OPEN && Step.QuestID == 1128 && Step.NpcID == 7 && Step.HasPosition && Step.X == 50);
    BotQuestOnEventLine(&Quest, "{\"type\":\"party_quest_open\",\"quest\":1128}");
    BotQuestOnEventLine(&Quest, "{\"type\":\"trigger_fired\",\"trigger\":13,\"group\":4}");

    /* Personal quest 2001 starts at NPC 7 in the first free quest slot; 2002 is already done. */
    assert(BotQuestNext(&Quest, &Step));
    assert(Step.Type == BOT_QUEST_BEGIN && Step.QuestID == 2001 && Step.QuestSlot == 3 && Step.NpcID == 7);
    BotQuestOnBeginResult(&Quest, 2001, true);

    assert(BotQuestNext(&Quest, &Step));
    assert(Step.Type == BOT_QUEST_NPC_ACTION && Step.QuestID == 2001 && Step.NpcID == 8 && Step.NpcSetID == 55 &&
        Step.ActionIndex == 1 && Step.QuestSlot == 3 && Step.X == 60);
    BotQuestOnNpcActionResult(&Quest, 2001, true);

    /* The party quest is not finished until its mobs are killed. */
    assert(BotQuestNext(&Quest, &Step));
    assert(Step.Type == BOT_QUEST_CLEAR && Step.QuestID == 2001 && Step.QuestSlot == 3);
    BotQuestOnClearResult(&Quest, 2001, false);
    assert(!BotQuestNext(&Quest, &Step) || Step.Type != BOT_QUEST_PARTY_ACTION);

    BotQuestOnEventLine(&Quest, "{\"type\":\"party_quest_progress\",\"quest\":1128,\"species\":1366,\"count\":5,\"max\":5,\"completed\":1}");
    BotQuestResetRetries(&Quest);
    Bool SawAction = false, SawClose = false;
    for (Int32 Guard = 0; Guard < 10 && BotQuestNext(&Quest, &Step); Guard++) {
        if (Step.Type == BOT_QUEST_PARTY_ACTION) {
            assert(Step.QuestID == 1128 && Step.NpcID == 7);
            SawAction = true;
            BotQuestOnPartyResult(&Quest, 1128, Step.Type, true);
        } else if (Step.Type == BOT_QUEST_PARTY_CLOSE) {
            assert(SawAction);
            SawClose = true;
            BotQuestOnPartyResult(&Quest, 1128, Step.Type, true);
        } else if (Step.Type == BOT_QUEST_CLEAR) {
            BotQuestOnClearResult(&Quest, 2001, true);
        }
    }
    assert(SawAction && SawClose);
    assert(!BotQuestNext(&Quest, &Step));
    assert(BotQuestStatus(&Quest, 2002) == BOT_QUEST_STATUS_ALREADY_DONE);
    assert(BotQuestStatus(&Quest, 2001) == BOT_QUEST_STATUS_CLEARED);
    assert(BotQuestStatus(&Quest, 1128) == BOT_QUEST_STATUS_CLEARED);
}

static void TestRetriesAreBounded(void) {
    static BotQuest Quest;
    assert(BotQuestLoad(&Quest, kPlan));
    BotQuestStep Step;
    Int32 Opens = 0;
    for (Int32 Guard = 0; Guard < 20 && BotQuestNext(&Quest, &Step); Guard++) {
        if (Step.Type == BOT_QUEST_PARTY_OPEN) {
            Opens++;
            BotQuestOnPartyResult(&Quest, Step.QuestID, Step.Type, false);
        } else if (Step.Type == BOT_QUEST_BEGIN) {
            BotQuestOnBeginResult(&Quest, Step.QuestID, false);
        }
    }
    assert(Opens == BOT_QUEST_MAX_TRIES);
    assert(BotQuestStatus(&Quest, 1128) == BOT_QUEST_STATUS_FAILED);
    assert(BotQuestStatus(&Quest, 2001) == BOT_QUEST_STATUS_FAILED);
}

static void TestPersonalQuestWithBeginNpcOutsideIsReported(void) {
    static BotQuest Quest;
    assert(BotQuestLoad(&Quest,
        "{\"type\":\"dungeon_plan\",\"npcs\":[],\"triggers\":[],\"quests\":[{\"id\":3001,\"party\":0,\"begin_npc\":40,"
        "\"npc_set\":1,\"npcs\":[{\"world\":2,\"npc\":40,\"order\":0,\"action\":0}],\"mobs\":[],\"items\":[]}],"
        "\"free_slots\":[],\"free_quest_slots\":[0],\"active_quests\":[],\"done_quests\":[]}"));
    BotQuestStep Step;
    assert(!BotQuestNext(&Quest, &Step));
    assert(BotQuestStatus(&Quest, 3001) == BOT_QUEST_STATUS_BEGIN_OUTSIDE);
}

static void TestTriggerWithoutQuestAndFindNpc(void) {
    static BotQuest Quest;
    assert(BotQuestLoad(&Quest,
        "{\"type\":\"dungeon_plan\",\"npcs\":[{\"id\":7,\"x\":42,\"y\":60}],"
        "\"triggers\":[{\"trigger\":13,\"group\":4,\"kind\":3,\"npc\":7}],"
        "\"quests\":[],\"free_slots\":[],\"free_quest_slots\":[],\"active_quests\":[],\"done_quests\":[]}"));
    const BotQuestNpc* Npc = BotQuestFindNpc(&Quest, 7);
    assert(Npc && Npc->X == 42 && Npc->Y == 60);
    assert(BotQuestFindNpc(&Quest, 999) == NULL);

    BotQuestStep Step;
    assert(BotQuestNext(&Quest, &Step));
    assert(Step.Type == BOT_QUEST_NPC_TRIGGER && Step.QuestID == 0 && Step.NpcID == 7);
    BotQuestOnTriggerTried(&Quest, Step.NpcID);
    assert(!BotQuestNext(&Quest, &Step));

    BotQuestResetRetries(&Quest);
    assert(!BotQuestNext(&Quest, &Step));
}

int main(void) {
    TestStepsFollowNpcTriggersPartyAndPersonalQuests();
    TestRetriesAreBounded();
    TestPersonalQuestWithBeginNpcOutsideIsReported();
    TestTriggerWithoutQuestAndFindNpc();
    return 0;
}
