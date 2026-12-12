#include "BotRun.h"
#include "BotAuth.h"
#include "BotQuest.h"
#include "WorldSvr/ClientProtocol.h"
#include "RuntimeLib/BattleSystem.h"
#include <stdlib.h>
#include <string.h>

#define BOT_RUN_REPLY_MS 10000
#define BOT_RUN_PLAN_WAIT_MS 10000
#define BOT_RUN_TICK_MS 100
#define BOT_RUN_ATTACK_RANGE 1
#define BOT_RUN_SEGMENT_TILES 6
#define BOT_RUN_MS_PER_TILE 250
#define BOT_RUN_END_RETRY_MS 5000
#define BOT_RUN_PATH_LIMIT 2048
#define BOT_WARP_NPC_DUNGEON_ENTRY_ITEM 206
#define BOT_WARP_DUNGEON_ENTRY_ITEM_OFFSET 17

#define BOT_C2S(Variable, Type, CommandValue)                     \
    Type Variable;                                                \
    memset(&Variable, 0, sizeof(Variable));                       \
    Variable.Signature.Magic = 0xB7E2;                            \
    Variable.Signature.Length = (UInt16)sizeof(Variable);         \
    Variable.Command = (CommandValue)

typedef struct {
    Int32 Npc, Order, X, Y;
    Bool Tried;
    Bool Moved;
} BotPortal;

typedef struct {
    const BotIO* IO;
    BotRunOptions* Options;
    BotRunResult* Result;
    BotWorld World;
    BotGrid Grid;
    Bool HasGrid;
    Bool Ended;
    Bool Disconnected;
    Bool CheckCompletion;
    UInt64 LastProgress;
    BotQuest Quest;
    BotPoint Spots[512];      /* plan mob positions still to visit */
    Int32 SpotMobs[512];
    Bool Visited[512];
    Int32 SpotCount;
    BotPortal Portals[32];
    Int32 PortalCount;
} BotRunState;

static Void BotRunVisitSpot(Void* Context, const char* Object, Int32 Length) {
    BotRunState* State = Context;
    if (State->SpotCount >= 512) return;
    Char Copy[512];
    snprintf(Copy, sizeof(Copy), "%.*s", Length < 511 ? Length : 511, Object);
    State->Spots[State->SpotCount] = (BotPoint){ (Int16)BotJsonInt(Copy, "x", 0), (Int16)BotJsonInt(Copy, "y", 0) };
    State->SpotMobs[State->SpotCount] = (Int32)BotJsonInt(Copy, "idx", -1);
    State->Visited[State->SpotCount] = false;
    State->SpotCount++;
}

/* Every {...} of the plan "mobs" array. */
static Void BotRunLoadSpots(BotRunState* State) {
    State->SpotCount = 0;
    const char* Cursor = BotJsonFind(State->Result->Plan, "mobs");
    if (!Cursor || *Cursor != '[') return;
    for (Cursor++; *Cursor && *Cursor != ']'; Cursor++) {
        if (*Cursor != '{') continue;
        const char* End = strchr(Cursor, '}');
        if (!End) return;
        BotRunVisitSpot(State, Cursor, (Int32)(End - Cursor + 1));
        Cursor = End;
    }
}

static Void BotRunLoadPortals(BotRunState* State) {
    State->PortalCount = 0;
    const char* Cursor = BotJsonFind(State->Result->Plan, "portals");
    if (!Cursor || *Cursor != '[') return;
    for (Cursor++; *Cursor && *Cursor != ']' && State->PortalCount < 32; Cursor++) {
        if (*Cursor != '{') continue;
        const char* End = strchr(Cursor, '}');
        if (!End) return;
        Char Object[192];
        snprintf(Object, sizeof(Object), "%.*s", (Int32)(End - Cursor + 1), Cursor);
        Int32 Npc = BotJsonInt(Object, "npc", -1), Order = BotJsonInt(Object, "order", -1);
        Int32 X = BotJsonInt(Object, "x", -1), Y = BotJsonInt(Object, "y", -1);
        if (Npc >= 0 && Npc <= UINT8_MAX && Order >= 0 && X >= 0 && Y >= 0) {
            State->Portals[State->PortalCount++] = (BotPortal){ .Npc = Npc, .Order = Order, .X = X, .Y = Y };
        }
        Cursor = End;
    }
}

/* Walks towards the nearest plan position not seen yet, so scripted waves get the chance to start.
   False when every reachable position was visited. */
static Bool BotRunWalkToward(BotRunState* State, Int32 TargetX, Int32 TargetY);
static Bool BotRunExplore(BotRunState* State) {
    for (;;) {
        Int32 Best = -1, BestDistance = INT32_MAX;
        for (Int32 Index = 0; Index < State->SpotCount; Index++) {
            if (State->Visited[Index]) continue;
            if (BotPathWithinRange(State->World.X, State->World.Y, State->Spots[Index].X, State->Spots[Index].Y, 3)) {
                State->Visited[Index] = true;
                continue;
            }
            Int32 Distance = abs(State->Spots[Index].X - State->World.X) + abs(State->Spots[Index].Y - State->World.Y);
            if (Distance < BestDistance) {
                Best = Index;
                BestDistance = Distance;
            }
        }
        if (Best < 0) return false;
        if (BotRunWalkToward(State, State->Spots[Best].X, State->Spots[Best].Y)) return true;
        State->Visited[Best] = true;
    }
}

CString BotRunReasonName(BotRunReason Reason) {
    switch (Reason) {
    case BOT_RUN_COMPLETED: return "concluida";
    case BOT_RUN_STALLED: return "travou";
    case BOT_RUN_DISCONNECTED: return "desconectado";
    case BOT_RUN_ENTRY_REFUSED: return "entrada_recusada";
    case BOT_RUN_NO_ENTRY: return "entrada_inexistente";
    case BOT_RUN_NO_PLAN: return "sem_plano";
    case BOT_RUN_COMPLETED_NO_COMBAT: return "concluida_sem_combate";
    case BOT_RUN_NO_GRID: return "tiles_ausentes";
    }
    return "desconhecido";
}

Bool BotRunResultHasEvent(const BotRunResult* Result, CString Type) {
    Char Pattern[64];
    snprintf(Pattern, sizeof(Pattern), "\"type\":\"%s\"", Type);
    for (Int32 Index = 0; Index < Result->EventCount; Index++) {
        if (strstr(Result->Events[Index], Pattern)) return true;
    }
    return false;
}

Void BotRunResultFree(BotRunResult* Result) {
    for (Int32 Index = 0; Index < Result->EventCount; Index++) free(Result->Events[Index]);
    free(Result->Events);
    free(Result->Plan);
    memset(Result, 0, sizeof(*Result));
}

static Void BotRunRecord(BotRunResult* Result, CString Line) {
    if (Result->EventCount == Result->EventCapacity) {
        Int32 Capacity = Result->EventCapacity ? Result->EventCapacity * 2 : 64;
        Char** Grown = realloc(Result->Events, sizeof(Char*) * (size_t)Capacity);
        if (!Grown) return;
        Result->Events = Grown;
        Result->EventCapacity = Capacity;
    }
    Result->Events[Result->EventCount++] = strdup(Line);
}

static Void BotRunReloadGrid(BotRunState* State) {
    if (!State->Result->Plan) return;
    const char* Tiles = BotJsonFind(State->Result->Plan, "tiles");
    if (!Tiles || *Tiles != '"') return;
    Char Relative[256];
    const char* End = strchr(Tiles + 1, '"');
    if (!End) return;
    snprintf(Relative, sizeof(Relative), "%.*s", (int)(End - Tiles - 1), Tiles + 1);
    BotGrid Grid;
    if (!State->IO->LoadGrid(State->IO->Context, Relative, &Grid)) return;
    if (State->HasGrid) BotGridFree(&State->Grid);
    State->Grid = Grid;
    State->HasGrid = true;
}

static Void BotRunHandleEvent(BotRunState* State, BotEvent* Event) {
    State->LastProgress = State->IO->Now(State->IO->Context);
    if (!strcmp(Event->Type, "dungeon_plan")) {
        free(State->Result->Plan);
        State->Result->Plan = strdup(Event->Line);
        BotRunReloadGrid(State);
        BotQuestLoad(&State->Quest, State->Result->Plan);
        BotRunLoadSpots(State);
        BotRunLoadPortals(State);
        return;
    }
    BotRunRecord(State->Result, Event->Line);
    BotQuestOnEventLine(&State->Quest, Event->Line);
    if (!strcmp(Event->Type, "quest_item_loot")) State->Result->QuestItemsLooted++;
    if (!strncmp(Event->Type, "gate_", 5) || !strcmp(Event->Type, "room_change")) BotRunReloadGrid(State);
    Bool Killed = !strcmp(Event->Type, "mob_kill");
    if (Killed || !strncmp(Event->Type, "gate_", 5)) {
        for (Int32 Index = 0; Index < State->PortalCount; Index++) {
            if (!State->Portals[Index].Moved) State->Portals[Index].Tried = false;
        }
    }
    if (Killed || !strcmp(Event->Type, "mob_spawn")) {
        Int32 Mob = (Int32)BotJsonInt(Event->Line, "mob", -1);
        for (Int32 Index = 0; Index < State->SpotCount; Index++) {
            if (State->SpotMobs[Index] == Mob) State->Visited[Index] = Killed;
        }
        if (Killed) {
            State->Result->MobsKilled++;
            // A mission kill may complete the dungeon while other mobs are still alive.
            const char* Parts = State->Result->Plan ? BotJsonFind(State->Result->Plan, "parts") : NULL;
            Int32 Species = (Int32)BotJsonInt(Event->Line, "species", 0);
            if (Parts && Species > 0) {
                Char Objective[48];
                snprintf(Objective, sizeof(Objective), "\"species\":%d,\"count\":", Species);
                const char* Match = strstr(Parts, Objective);
                const char* End = BotJsonFind(State->Result->Plan, "npcs");
                if (Match && (!End || Match < End)) State->CheckCompletion = true;
            }
            for (Int32 Index = 0; Index < State->World.MobCount; Index++) {
                if (State->World.Mobs[Index].EntityIndex == Mob) State->World.Mobs[Index].Alive = false;
            }
        }
    }
    if (!strcmp(Event->Type, "dungeon_end")) State->Ended = true;
}

static Void BotRunHandlePacket(BotRunState* State, UInt8* Packet, Int32 Length) {
    BotWorldApplyPacket(&State->World, Packet, Length);
    UInt16 Command = BotPacketCommand(Packet);
    if (Command == S2C_MOVEMENT_END && Length >= (Int32)sizeof(S2C_DATA_MOVEMENT_END)) {
        const S2C_DATA_MOVEMENT_END* Corrected = (const S2C_DATA_MOVEMENT_END*)Packet;
        State->World.X = Corrected->Position.X;
        State->World.Y = Corrected->Position.Y;
    }
    /* Broadcast after every QUEST_DUNGEON_END request, success or refusal (WorldSvr/OnDungeon.c);
       Result distinguishes them. The authoritative "really ended" signal is still the dungeon_end
       EventLog line (set in BotRunHandleEvent), only emitted by the server on real completion. */
    if (Command == S2C_NFY_QUEST_DUNGEON_END && Length >= (Int32)sizeof(S2C_DATA_NFY_QUEST_DUNGEON_END)) {
        const S2C_DATA_NFY_QUEST_DUNGEON_END* Notify = (const S2C_DATA_NFY_QUEST_DUNGEON_END*)Packet;
        if (Notify->Result) State->Ended = true;
    }
}

/* Drains events, then waits up to TimeoutMs for one packet (or the wanted command when Command != 0). */
static UInt8* BotRunPump(BotRunState* State, UInt16 Command, Int32 TimeoutMs) {
    UInt64 Deadline = State->IO->Now(State->IO->Context) + (UInt64)TimeoutMs;
    for (;;) {
        BotEvent Event;
        while (State->IO->PollEvent(State->IO->Context, &Event)) BotRunHandleEvent(State, &Event);

        UInt8* Packet = NULL;
        Int32 Length = State->IO->Poll(State->IO->Context, BOT_RUN_TICK_MS, &Packet);
        if (Length < 0) {
            State->Disconnected = true;
            return NULL;
        }
        if (Length > 0) {
            BotRunHandlePacket(State, Packet, Length);
            if (Command && BotPacketCommand(Packet) == Command) return Packet;
            if (!Command) return Packet;
        }
        if (State->IO->Now(State->IO->Context) >= Deadline) return NULL;
    }
}

static Bool BotRunSendWarp(BotRunState* State, Int32 NpcID, Int32 WarpIndex, Int32 DungeonID, Int32 SlotIndex) {
    BOT_C2S(Warp, C2S_DATA_WARP, C2S_WARP);
    Warp.NpcID = (UInt8)NpcID;
    Warp.SlotIndex = (UInt16)(SlotIndex >= 0 ? SlotIndex : 0);
    Warp.WarpIndex = WarpIndex;
    if (DungeonID) memcpy((UInt8*)&Warp + BOT_WARP_DUNGEON_ENTRY_ITEM_OFFSET, &DungeonID, sizeof(DungeonID));
    if (!State->IO->Send(State->IO->Context, &Warp)) return false;
    S2C_DATA_WARP* Reply = (S2C_DATA_WARP*)BotRunPump(State, S2C_WARP, BOT_RUN_REPLY_MS);
    if (!Reply) return false;
    State->World.X = Reply->Position.X;
    State->World.Y = Reply->Position.Y;
    return true;
}

/* Walks the first straight run (up to BOT_RUN_SEGMENT_TILES) of the A* path towards the target. */
static Bool BotRunWalkTowardRange(BotRunState* State, Int32 TargetX, Int32 TargetY, Int32 Range);
static Bool BotRunWalkToward(BotRunState* State, Int32 TargetX, Int32 TargetY) {
    return BotRunWalkTowardRange(State, TargetX, TargetY, BOT_RUN_ATTACK_RANGE);
}
static Bool BotRunWalkTowardRange(BotRunState* State, Int32 TargetX, Int32 TargetY, Int32 Range) {
    static BotPoint Path[BOT_RUN_PATH_LIMIT];
    Int32 Count = BotPathFind(&State->Grid, State->World.X, State->World.Y, TargetX, TargetY,
        Range, Path, BOT_RUN_PATH_LIMIT);
    if (Count <= 0) return false;

    Int32 StepX = Path[0].X - State->World.X, StepY = Path[0].Y - State->World.Y, Last = 0;
    while (Last + 1 < Count && Last + 1 < BOT_RUN_SEGMENT_TILES &&
           Path[Last + 1].X - Path[Last].X == StepX && Path[Last + 1].Y - Path[Last].Y == StepY) Last++;

    BOT_C2S(Begin, C2S_DATA_MOVEMENT_BEGIN, C2S_MOVEMENT_BEGIN);
    Begin.PositionBegin.X = (UInt16)State->World.X;
    Begin.PositionBegin.Y = (UInt16)State->World.Y;
    Begin.PositionCurrent = Begin.PositionBegin;
    Begin.PositionEnd.X = (UInt16)Path[Last].X;
    Begin.PositionEnd.Y = (UInt16)Path[Last].Y;
    Begin.WorldID = (UInt16)State->World.MapID;
    if (!State->IO->Send(State->IO->Context, &Begin)) return false;
    State->IO->Sleep(State->IO->Context, (Last + 1) * BOT_RUN_MS_PER_TILE);

    BOT_C2S(End, C2S_DATA_MOVEMENT_END, C2S_MOVEMENT_END);
    End.Position = Begin.PositionEnd;
    if (!State->IO->Send(State->IO->Context, &End)) return false;
    State->World.X = Path[Last].X;
    State->World.Y = Path[Last].Y;
    State->LastProgress = State->IO->Now(State->IO->Context);
    return true;
}

static Bool BotRunTryPortal(BotRunState* State) {
    for (Int32 Index = 0; Index < State->PortalCount; Index++) {
        BotPortal* Portal = &State->Portals[Index];
        if (Portal->Tried) continue;
        if (!BotPathWithinRange(State->World.X, State->World.Y, Portal->X, Portal->Y, BOT_RUN_ATTACK_RANGE)) {
            if (BotRunWalkToward(State, Portal->X, Portal->Y)) return true;
            const BotQuestNpc* Pair = Portal->Npc > 1 ? BotQuestFindNpc(&State->Quest, Portal->Npc - 1) : NULL;
            if (!Pair || (Pair->X <= 0 && Pair->Y <= 0)) continue;
            if (!BotPathWithinRange(State->World.X, State->World.Y, Pair->X, Pair->Y, BOT_RUN_ATTACK_RANGE)) {
                if (BotRunWalkToward(State, Pair->X, Pair->Y)) return true;
                continue;
            }
        }

        Int32 OldX = State->World.X, OldY = State->World.Y;
        Portal->Tried = true;
        Bool Moved = BotRunSendWarp(State, Portal->Npc, Portal->Order, 0, 0) &&
            (State->World.X != OldX || State->World.Y != OldY);
        Portal->Moved = Moved;
        Char Event[120];
        snprintf(Event, sizeof(Event), "{\"type\":\"bot_portal\",\"npc\":%d,\"moved\":%d}", Portal->Npc, Moved);
        BotRunRecord(State->Result, Event);
        if (Moved) {
            State->LastProgress = State->IO->Now(State->IO->Context);
            return true;
        }
    }
    return false;
}

static Bool BotRunAttack(BotRunState* State, BotMob* Mob) {
    BOT_C2S(Attack, C2S_DATA_ATTACK_TO_MOB, C2S_ATTACK_TO_MOB);
    Attack.Entity.Serial = Mob->Serial;
    Attack.EntityIDType = 2;
    if (!State->IO->Send(State->IO->Context, &Attack)) return false;
    State->Result->Attacks++;
    if (BotWorldNoteAttack(Mob)) {
        Char Event[160];
        snprintf(Event, sizeof(Event), "{\"type\":\"bot_target_ignored\",\"mob\":%u,\"species\":%d,\"attacks\":%d}",
            (UInt32)Mob->EntityIndex, Mob->Species, Mob->Attacks);
        BotRunRecord(State->Result, Event);
        return true;
    }
    UInt8* Answer = BotRunPump(State, S2C_ATTACK_TO_MOB, 2000);
    const S2C_DATA_ATTACK_TO_MOB* Hit = (const S2C_DATA_ATTACK_TO_MOB*)Answer;
    /* MISS sem dano = golpe recusado (imune de missao, alcance): nao conta como progresso e larga o alvo apos 3 seguidos,
       exceto quando o alvo saiu do alcance enquanto o bot atacava. */
    Bool Refused = Hit && Hit->Entity.Serial == Mob->Serial && Hit->AttackType == RUNTIME_ATTACK_TYPE_MISS && Hit->MobAppliedDamage == 0;
    Int32 Reach = Mob->Reach > 0 ? Mob->Reach : BOT_RUN_ATTACK_RANGE;
    Bool Penalize = Refused && BotPathWithinRange(State->World.X, State->World.Y, Mob->X, Mob->Y, Reach);
    if (!Refused) State->LastProgress = State->IO->Now(State->IO->Context);
    if (Hit && Hit->Entity.Serial == Mob->Serial && (!Refused || Penalize) &&
        BotWorldNoteAttackResult(Mob, Penalize) && Penalize) {
        Char Event[160];
        snprintf(Event, sizeof(Event), "{\"type\":\"bot_target_ignored\",\"mob\":%u,\"species\":%d,\"attacks\":%d,\"reason\":\"recusado\"}",
            (UInt32)Mob->EntityIndex, Mob->Species, Mob->Attacks);
        BotRunRecord(State->Result, Event);
    }
    return true;
}

/* Header of a C2S packet built in a raw buffer (variable length tails). */
static Void BotRunRawHeader(UInt8* Buffer, UInt16 Command, Int32 Length) {
    UInt16 Magic = 0xB7E2, Size = (UInt16)Length;
    memcpy(Buffer, &Magic, 2);
    memcpy(Buffer + 2, &Size, 2);
    memcpy(Buffer + 8, &Command, 2);
}

/* Closest quest item on the ground, or NULL. */
static BotItem* BotRunQuestItem(BotRunState* State) {
    BotItem* Best = NULL;
    Int32 BestDistance = INT32_MAX;
    for (Int32 Index = 0; Index < State->World.ItemCount; Index++) {
        BotItem* Item = &State->World.Items[Index];
        if (!BotQuestWantsItem(&State->Quest, Item->ItemID)) continue;
        Int32 Distance = abs(Item->X - State->World.X) + abs(Item->Y - State->World.Y);
        if (Distance < BestDistance) {
            Best = Item;
            BestDistance = Distance;
        }
    }
    return Best;
}

static Void BotRunLoot(BotRunState* State, BotItem* Item) {
    Int32 Slot = BotQuestTakeInventorySlot(&State->Quest);
    UInt32 Serial = Item->Serial;
    if (Slot < 0) {
        BotRunRecord(State->Result, "{\"type\":\"bot_loot_failed\",\"reason\":\"sem_slot_livre\"}");
        Item->ItemID = 0;
        return;
    }
    BOT_C2S(Loot, C2S_DATA_LOOT_INVENTORY_ITEM, C2S_LOOT_INVENTORY_ITEM);
    Loot.Entity.Serial = Item->Serial;
    Loot.UniqueKey = Item->UniqueKey;
    Loot.ItemID = Item->ItemID;
    Loot.InventorySlotIndex = (UInt16)Slot;
    if (!State->IO->Send(State->IO->Context, &Loot)) return;
    S2C_DATA_LOOT_INVENTORY_ITEM* Reply = (S2C_DATA_LOOT_INVENTORY_ITEM*)BotRunPump(State, S2C_LOOT_INVENTORY_ITEM, 2000);
    State->LastProgress = State->IO->Now(State->IO->Context);
    Bool Success = Reply && (Reply->Result == S2C_DATA_LOOT_RESULT_SUCCESS || Reply->Result == 0);
    if (!Success) {
        Char Line[160];
        snprintf(Line, sizeof(Line), "{\"type\":\"bot_loot_failed\",\"item\":%u,\"result\":%d}",
            (UInt32)Loot.ItemID, Reply ? Reply->Result : -1);
        BotRunRecord(State->Result, Line);
    }
    for (Int32 Index = 0; Index < State->World.ItemCount; Index++) {
        if (State->World.Items[Index].Serial == Serial) State->World.Items[Index].ItemID = 0;
    }
}

/* Sends the packet of one NPC/quest step and feeds its answer back to BotQuest. */
static Void BotRunQuestStep(BotRunState* State, const BotQuestStep* Step) {
    UInt8 Buffer[64] = { 0 };
    Int32 Length = 0;
    UInt16 Reply = 0;
    if (Step->Type == BOT_QUEST_NPC_TRIGGER && Step->QuestID == 0) {
        BotQuestOnTriggerTried(&State->Quest, Step->NpcID);
        Char Line[200];
        snprintf(Line, sizeof(Line),
            "{\"type\":\"bot_npc\",\"step\":\"npc_trigger\",\"quest\":0,\"npc\":%d,\"ok\":0,\"reason\":\"sem_quest_para_abrir\"}",
            Step->NpcID);
        BotRunRecord(State->Result, Line);
        return;
    }
    switch (Step->Type) {
    case BOT_QUEST_PARTY_OPEN:
    case BOT_QUEST_NPC_TRIGGER: {
        C2S_DATA_PARTY_QUEST_OPEN* Open = (C2S_DATA_PARTY_QUEST_OPEN*)Buffer;
        Length = sizeof(*Open);
        BotRunRawHeader(Buffer, C2S_PARTY_QUEST_OPEN, Length);
        Open->QuestIndex = (UInt16)Step->QuestID;
        Open->SlotIndex = (UInt16)Step->NpcID;
        Reply = S2C_PARTY_QUEST_OPEN;
        break;
    }
    case BOT_QUEST_PARTY_ACTION: {
        C2S_DATA_PARTY_QUEST_ACTION* Action = (C2S_DATA_PARTY_QUEST_ACTION*)Buffer;
        Length = sizeof(*Action);
        BotRunRawHeader(Buffer, C2S_PARTY_QUEST_ACTION, Length);
        Action->QuestIndex = (UInt16)Step->QuestID;
        Action->NpcSetIndex = Step->NpcID;
        Reply = S2C_PARTY_QUEST_ACTION;
        break;
    }
    case BOT_QUEST_PARTY_CLOSE: {
        C2S_DATA_PARTY_QUEST_CLOSE* Close = (C2S_DATA_PARTY_QUEST_CLOSE*)Buffer;
        Length = sizeof(*Close);
        BotRunRawHeader(Buffer, C2S_PARTY_QUEST_CLOSE, Length);
        Close->QuestIndex = (UInt16)Step->QuestID;
        Reply = S2C_PARTY_QUEST_CLOSE;
        break;
    }
    case BOT_QUEST_BEGIN: {
        C2S_DATA_QUEST_BEGIN* Begin = (C2S_DATA_QUEST_BEGIN*)Buffer;
        Length = sizeof(*Begin);
        BotRunRawHeader(Buffer, C2S_QUEST_BEGIN, Length);
        Begin->QuestID = (UInt16)Step->QuestID;
        Begin->SlotID = (UInt8)Step->QuestSlot;
        Reply = S2C_QUEST_BEGIN;
        break;
    }
    case BOT_QUEST_NPC_ACTION: {
        C2S_DATA_QUEST_ACTION* Action = (C2S_DATA_QUEST_ACTION*)Buffer;
        Length = (Int32)(sizeof(*Action) + sizeof(C2S_DATA_QUEST_ACTION_INDEX));
        BotRunRawHeader(Buffer, C2S_QUEST_ACTION, Length);
        Action->QuestID = (UInt16)Step->QuestID;
        Action->NpcSetID = (UInt32)Step->NpcSetID;
        Action->SlotIndex = (UInt8)Step->QuestSlot;
        Action->ActionCount = 1;
        Action->Actions[0].ActionIndex = (UInt32)Step->ActionIndex;
        Action->Actions[0].SlotIndex = 0xFFFF;
        Reply = S2C_QUEST_ACTION;
        break;
    }
    case BOT_QUEST_CLEAR: {
        C2S_DATA_QUEST_CLEAR* Clear = (C2S_DATA_QUEST_CLEAR*)Buffer;
        Length = sizeof(*Clear);
        BotRunRawHeader(Buffer, C2S_QUEST_CLEAR, Length);
        Clear->QuestID = (UInt16)Step->QuestID;
        Clear->SlotID = (UInt16)Step->QuestSlot;
        Clear->InventorySlotIndex = (UInt16)(Step->InventorySlot >= 0 ? Step->InventorySlot : 0);
        Reply = S2C_QUEST_CLEAR;
        break;
    }
    }
    if (!Length || !State->IO->Send(State->IO->Context, Buffer)) return;
    State->Result->NpcTalks++;
    UInt8* Answer = BotRunPump(State, Reply, 3000);

    Bool Success = false;
    if (Answer && (Step->Type == BOT_QUEST_PARTY_OPEN || Step->Type == BOT_QUEST_NPC_TRIGGER)) Success = ((S2C_DATA_PARTY_QUEST_OPEN*)Answer)->Result == 0;
    if (Answer && Step->Type == BOT_QUEST_PARTY_ACTION) Success = ((S2C_DATA_PARTY_QUEST_ACTION*)Answer)->Result == 0;
    if (Answer && Step->Type == BOT_QUEST_PARTY_CLOSE) Success = ((S2C_DATA_PARTY_QUEST_CLOSE*)Answer)->Result == 0;
    if (Answer && Step->Type == BOT_QUEST_BEGIN) Success = ((S2C_DATA_QUEST_BEGIN*)Answer)->Result == 1;
    if (Answer && Step->Type == BOT_QUEST_NPC_ACTION) Success = true;
    if (Answer && Step->Type == BOT_QUEST_CLEAR) Success = ((S2C_DATA_QUEST_CLEAR*)Answer)->Result != 0;
    if (Success) State->LastProgress = State->IO->Now(State->IO->Context);

    if (Step->Type == BOT_QUEST_PARTY_OPEN || Step->Type == BOT_QUEST_PARTY_ACTION || Step->Type == BOT_QUEST_PARTY_CLOSE) {
        BotQuestOnPartyResult(&State->Quest, Step->QuestID, Step->Type, Success);
    } else if (Step->Type == BOT_QUEST_BEGIN) {
        BotQuestOnBeginResult(&State->Quest, Step->QuestID, Success);
    } else if (Step->Type == BOT_QUEST_NPC_ACTION) {
        BotQuestOnNpcActionResult(&State->Quest, Step->QuestID, Success);
    } else if (Step->Type == BOT_QUEST_CLEAR) {
        BotQuestOnClearResult(&State->Quest, Step->QuestID, Success);
    }

    static const char* kNames[] = { "", "party_open", "party_action", "party_close", "quest_begin", "quest_action", "quest_clear", "npc_trigger" };
    Char Line[200];
    snprintf(Line, sizeof(Line), "{\"type\":\"bot_npc\",\"step\":\"%s\",\"quest\":%d,\"npc\":%d,\"ok\":%d}",
        kNames[Step->Type], Step->QuestID, Step->NpcID, Success ? 1 : 0);
    BotRunRecord(State->Result, Line);
}

static Void BotRunSummarizeQuests(BotRunState* State) {
    Char* Out = State->Result->QuestSummary;
    Int32 Size = sizeof(State->Result->QuestSummary), Used = 0;
    Out[0] = '\0';
    for (Int32 Index = 0; Index < State->Quest.QuestCount && Used < Size - 1; Index++) {
        BotQuestEntry* Entry = &State->Quest.Quests[Index];
        Used += snprintf(Out + Used, (size_t)(Size - Used), "%s%d=%s", Used ? " " : "", Entry->ID, BotQuestStatusName(Entry->Status));
    }
}

static Void BotRunRequestEnd(BotRunState* State) {
    BOT_C2S(End, C2S_DATA_QUEST_DUNGEON_END, C2S_QUEST_DUNGEON_END);
    if (!State->IO->Send(State->IO->Context, &End)) return;
    BotRunPump(State, S2C_QUEST_DUNGEON_END, 2000);
}

static Void BotRunStop(BotRunState* State, BotRunReason Reason, CString Detail) {
    State->Result->Reason = State->Disconnected ? BOT_RUN_DISCONNECTED : Reason;
    snprintf(State->Result->Detail, sizeof(State->Result->Detail), "%s pos=(%d,%d) mobs_vivos=%d",
        Detail, State->World.X, State->World.Y, BotWorldAliveMobCount(&State->World));
}

Void BotRunDungeon(const BotIO* IO, BotRunOptions* Options, const BotEntry* Entry, BotRunResult* Result) {
    memset(Result, 0, sizeof(*Result));
    if (!Entry) {
        Result->Reason = BOT_RUN_NO_ENTRY;
        snprintf(Result->Detail, sizeof(Result->Detail), "nenhum warp de entrada nos dados do servidor");
        return;
    }

    static BotRunState State;
    memset(&State, 0, sizeof(State));
    State.IO = IO;
    State.Options = Options;
    State.Result = Result;
    BotWorldReset(&State.World, Options->MapID, Options->X, Options->Y);
    UInt64 Started = IO->Now(IO->Context);
    State.LastProgress = Started;

    if (!BotRunSendWarp(&State, BOT_WARP_NPC_DUNGEON_ENTRY_ITEM, 0, Entry->DungeonID, Options->EntryItemSlot)) {
        BotRunStop(&State, BOT_RUN_ENTRY_REFUSED, "warp_entrada");
        goto done;
    }
    State.World.MapID = Entry->EntryWorld;
    if (!BotRunSendWarp(&State, Entry->NpcID, Entry->Order, 0, Options->EntryItemSlot)) {
        BotRunStop(&State, BOT_RUN_ENTRY_REFUSED, "warp_portal");
        goto done;
    }

    BOT_C2S(Start, C2S_DATA_QUEST_DUNGEON_START, C2S_QUEST_DUNGEON_START);
    if (!IO->Send(IO->Context, &Start) || !BotRunPump(&State, S2C_QUEST_DUNGEON_START, BOT_RUN_REPLY_MS)) {
        BotRunStop(&State, BOT_RUN_ENTRY_REFUSED, "quest_dungeon_start");
        goto done;
    }
    BOT_C2S(Spawn, C2S_DATA_QUEST_DUNGEON_SPAWN, C2S_QUEST_DUNGEON_SPAWN);
    Spawn.IsActive = 1;
    if (!IO->Send(IO->Context, &Spawn) || !BotRunPump(&State, S2C_QUEST_DUNGEON_SPAWN, BOT_RUN_REPLY_MS)) {
        BotRunStop(&State, BOT_RUN_ENTRY_REFUSED, "quest_dungeon_spawn");
        goto done;
    }

    UInt64 PlanDeadline = IO->Now(IO->Context) + BOT_RUN_PLAN_WAIT_MS;
    while ((!Result->Plan || !State.HasGrid) && !State.Disconnected && IO->Now(IO->Context) < PlanDeadline) {
        BotRunPump(&State, 0, BOT_RUN_TICK_MS);
        if (Result->Plan && !State.HasGrid) {
            BotRunReloadGrid(&State);
        }
    }
    if (!Result->Plan) {
        BotRunStop(&State, BOT_RUN_NO_PLAN, "sem dungeon_plan no EventLog");
        goto done;
    }
    if (!State.HasGrid) {
        BotRunStop(&State, BOT_RUN_NO_GRID, "tile ausente ou invalido no EventLog");
        goto done;
    }
    State.World.MapID = (Int32)BotJsonInt(Result->Plan, "world", State.World.MapID);

    UInt64 LastEndRequest = 0;
    while (!State.Ended) {
        BotRunPump(&State, 0, BOT_RUN_TICK_MS);
        if (State.Disconnected) {
            BotRunStop(&State, BOT_RUN_DISCONNECTED, "conexao_perdida");
            goto done;
        }
        if (State.Ended) break;

        UInt64 Now = IO->Now(IO->Context);
        if (State.CheckCompletion && Now - LastEndRequest >= BOT_RUN_END_RETRY_MS) {
            State.CheckCompletion = false;
            LastEndRequest = Now;
            BotRunRequestEnd(&State);
            continue;
        }
        BotItem* QuestItem = BotRunQuestItem(&State);
        BotMob* Target = QuestItem ? NULL : BotWorldNearestAliveMob(&State.World, &State.Grid);
        BotQuestStep Step;
        if (QuestItem) {
            if (BotPathWithinRange(State.World.X, State.World.Y, QuestItem->X, QuestItem->Y, BOT_RUN_ATTACK_RANGE)) {
                BotRunLoot(&State, QuestItem);
            } else if (!BotRunWalkToward(&State, QuestItem->X, QuestItem->Y)) {
                QuestItem->ItemID = 0;
                BotRunRecord(Result, "{\"type\":\"bot_loot_failed\",\"reason\":\"item_inalcancavel\"}");
            }
        } else if (Target) {
            Int32 Reach = Target->Reach > 0 ? Target->Reach : BOT_RUN_ATTACK_RANGE;
            if (BotPathWithinRange(State.World.X, State.World.Y, Target->X, Target->Y, Reach)) {
                BotRunAttack(&State, Target);
            } else {
                BotRunWalkTowardRange(&State, Target->X, Target->Y, Reach);
            }
        } else if (BotQuestNext(&State.Quest, &Step)) {
            if (Step.HasPosition && !BotPathWithinRange(State.World.X, State.World.Y, Step.X, Step.Y, 2)) {
                for (Int32 Walk = 0; Walk < 64 && !BotPathWithinRange(State.World.X, State.World.Y, Step.X, Step.Y, 2); Walk++) {
                    if (!BotRunWalkToward(&State, Step.X, Step.Y)) break;
                    BotRunPump(&State, 0, BOT_RUN_TICK_MS);
                    if (State.Disconnected) break;
                }
            }
            BotRunQuestStep(&State, &Step);
        } else if (BotRunTryPortal(&State) || BotRunExplore(&State)) {
            /* Entered a reachable portal or walked towards an unvisited part. */
        } else if (Now - LastEndRequest >= BOT_RUN_END_RETRY_MS) {
            LastEndRequest = Now;
            BotQuestResetRetries(&State.Quest);
            BotRunRequestEnd(&State);
        }

        if (IO->Now(IO->Context) - State.LastProgress > (UInt64)Options->StallMs) {
            BotRunStop(&State, BOT_RUN_STALLED, Target ? "alvo_sem_progresso" : "sem_alvo_alcancavel");
            goto done;
        }
    }
    BotRunStop(&State, (Result->Attacks || Result->MobsKilled || Result->QuestItemsLooted)
        ? BOT_RUN_COMPLETED : BOT_RUN_COMPLETED_NO_COMBAT, "dungeon_end");

done:
    BotRunSummarizeQuests(&State);
    Options->MapID = State.World.MapID;
    Options->X = State.World.X;
    Options->Y = State.World.Y;
    Result->ElapsedMs = IO->Now(IO->Context) - Started;
    if (State.HasGrid) BotGridFree(&State.Grid);
}
