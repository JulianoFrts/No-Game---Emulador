#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Painel de ondas (Arena do Caos Eterno 4276): o despawn do mob da proxima etapa muda o painel (S2C 2542), um marcador perdido
   nao trava a sequencia, o Fragmento do Caos coletado soma no contador (S2C 2552) e o fim da dungeon esconde o painel. */
static Int32 TimerTypes[16], TimerIntervals[16], TimerEvents;
static Int32 ItemCounts[16], ItemEvents;

static Void Capture(RTRuntimeRef Runtime, RTEventRef Event, Void* UserData) {
    (void)Runtime; (void)UserData;
    if (Event->Type == RUNTIME_EVENT_DUNGEON_TIMER && TimerEvents < 16) {
        TimerTypes[TimerEvents] = Event->Data.DungeonTimer.Type;
        TimerIntervals[TimerEvents++] = Event->Data.DungeonTimer.Interval;
    }
    if (Event->Type == RUNTIME_EVENT_DUNGEON_TIMER_ITEM && ItemEvents < 16) {
        assert(Event->Data.DungeonTimerItem.ItemID == 33554732);
        ItemCounts[ItemEvents++] = Event->Data.DungeonTimerItem.Count;
    }
}

static RTMobRef Mob(Int32 Index) {
    static struct _RTMob Mobs[8];
    static Int32 Count;
    RTMobRef Value = &Mobs[Count++];
    memset(Value, 0, sizeof(*Value));
    Value->ID.EntityIndex = (UInt16)Index;
    return Value;
}

static void TestOneTimeBonus(RTRuntimeRef Runtime) {
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 4336;
    Data->TimeControlCount = 2;
    Data->TimeControls = calloc(2, sizeof(*Data->TimeControls));
    assert(Data->TimeControls);
    Data->TimeControls[0] = (struct _RTDungeonTimeControl){
        .MobIndex = 46, .Event = RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN, .TimeValue = 510000, .Once = true,
    };
    Data->TimeControls[1] = (struct _RTDungeonTimeControl){
        .MobIndex = 128, .Event = RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN, .TimeValue = 420000,
    };

    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->DungeonID = 4336;
    World->Active = true;
    Timestamp Start = GetMonotonicMilliseconds();
    World->DungeonDeadline = Start + 600000;
    RTMobRef First = Mob(46);
    RTMobRef Second = Mob(128);
    assert(!RTDungeonApplyTimeControl(Runtime, World, First, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_SPAWN));
    assert(RTDungeonApplyTimeControl(Runtime, World, First, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN));
    assert(World->DungeonDeadline == Start + 1110000);
    assert(!RTDungeonApplyTimeControl(Runtime, World, First, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN));
    assert(World->DungeonDeadline == Start + 1110000);
    assert(RTDungeonApplyTimeControl(Runtime, World, Second, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN));
    assert(RTDungeonApplyTimeControl(Runtime, World, Second, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN));
    assert(World->DungeonDeadline == Start + 1950000);
    World->Closed = true;
    assert(!RTDungeonApplyTimeControl(Runtime, World, Second, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN));
}

int main(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(Capture, NULL);
    RTDungeonDataRef Data = &Runtime->DungeonData[Runtime->DungeonDataCount++];
    Data->DungeonID = 4276;
    Data->TimerItemID = 33554732;
    struct _RTDungeonTimer Steps[] = {
        { 1, 0, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN, 30000 },
        { 2, 1, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN, 90000 },
        { 1, 2, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN, 30000 },
        { 3, 134, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN, 0 },
    };
    memcpy(Data->Timers, Steps, sizeof(Steps));
    Data->TimerCount = 4;

    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->DungeonID = 4276;
    World->Active = true;
    RTDungeonTimerStart(Runtime, World);
    assert(ItemEvents == 1 && ItemCounts[0] == 0);

    RTMobRef M0 = Mob(0), M1 = Mob(1), M134 = Mob(134);
    RTDungeonTimerOnMobEvent(Runtime, World, M1, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_SPAWN);      /* evento errado: nada */
    assert(TimerEvents == 0);
    RTDungeonTimerOnMobEvent(Runtime, World, M0, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN);
    assert(TimerEvents == 1 && TimerTypes[0] == 1 && TimerIntervals[0] == 30000);
    RTDungeonTimerOnMobEvent(Runtime, World, M0, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN);    /* etapa ja passou */
    assert(TimerEvents == 1);
    RTDungeonTimerOnMobEvent(Runtime, World, M134, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN);  /* pula marcadores perdidos */
    assert(TimerEvents == 2 && TimerTypes[1] == 3 && World->TimerIndex == 3);
    RTDungeonTimerOnMobEvent(Runtime, World, M1, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN);    /* nao volta atras */
    assert(TimerEvents == 2);

    assert(RTDungeonTimerAddItem(Runtime, World, 33554732, 1));
    assert(RTDungeonTimerAddItem(Runtime, World, 33554732 | 0x80000, 2));                       /* vinculado conta igual */
    assert(!RTDungeonTimerAddItem(Runtime, World, 33554733, 1));                                /* Nucleo do Caos nao conta */
    assert(ItemEvents == 3 && ItemCounts[1] == 1 && ItemCounts[2] == 3);

    RTDungeonTimerStop(Runtime, World);
    assert(TimerEvents == 3 && TimerTypes[2] == RUNTIME_DUNGEON_TIMER_TYPE_HIDE);

    /* Event 0 (4389): o spawn do marcador ja muda o painel e o despawn dele nao repete a etapa */
    Data->Timers[0].Event = 0;
    Data->Timers[1].Event = 0;
    RTDungeonTimerStart(Runtime, World);
    RTDungeonTimerOnMobEvent(Runtime, World, M0, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_SPAWN);
    assert(TimerEvents == 4 && TimerTypes[3] == 1);
    RTDungeonTimerOnMobEvent(Runtime, World, M0, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN);
    assert(TimerEvents == 4);
    RTDungeonTimerOnMobEvent(Runtime, World, M1, RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN);
    assert(TimerEvents == 5 && TimerTypes[4] == 2 && TimerIntervals[4] == 90000);

    TestOneTimeBonus(Runtime);
    RTRuntimeDestroy(Runtime);
    printf("PASS dungeon timer\n");
    return 0;
}
