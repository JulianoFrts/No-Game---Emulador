#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Pausar Calabouco (captura oficial 20261121-194604): 0 = pausou, 1 = falha, 2 = menos de 1 min desde a retomada; a retomada
   empurra prazo, acoes e temporizadores dos mobs pelo tempo pausado; sair do calabouco pausado retoma. */
static Void Ignore(RTRuntimeRef Runtime, RTEventRef Event, Void* UserData) { (void)Runtime; (void)Event; (void)UserData; }

int main(void) {
    RTRuntimeRef Runtime = RTRuntimeCreate(Ignore, NULL);
    RTWorldRef World = &Runtime->Dungeons[Runtime->DungeonInstanceCount++];
    World->DungeonID = 4348;
    Timestamp Now = 1000000;

    assert(RTDungeonPause(Runtime, World, Now) == RUNTIME_DUNGEON_PAUSE_FAILED); /* nao iniciado */
    World->Active = true;
    World->DungeonStartedAt = Now;
    World->DungeonDeadline = Now + 1200000;
    World->CharacterCount = 2;
    assert(RTDungeonPause(Runtime, World, Now) == RUNTIME_DUNGEON_PAUSE_FAILED); /* grupo */

    RTCharacterRef Runner = RTRuntimeCreateCharacter(Runtime);
    assert(Runner);
    World->Characters[0] = Runner->ID;
    World->CharacterCount = 1;
    Runner->MercenaryActive.FamiliarityLastAt = Now + 1000;
    Runner->MercenaryActive.SummonReadyAt = Now + 60000;
    Runner->MercenaryActive.Count = 1;
    Runner->MercenaryActive.Slots[0] = (struct _RTMercenaryActiveSlot){
        .ID = 7, .Grade = 1, .Level = 1, .SummonedAt = Now, .ExpiresAt = Now + 600000,
        .NextAttackAt = Now + 2000, .NextThinkAt = Now + 200, .MovementReady = true,
        .Movement.TickCount = 500,
        .Effects = { [0] = { .BuffID = 10, .ExpiresAt = Now + 15000, .NextPulseAt = Now + 3000 } }
    };
    Runner->MercenaryReceived.Effects[0] = (struct _RTMercenaryReceivedEffect){
        .OwnerIndex = 99, .MercenaryID = 8, .BuffID = 11, .ExpiresAt = Now + 25000
    };

    struct _RTDungeonPendingAction Actions[1] = { { .DueAt = Now + 5000 } };
    World->DungeonActions = Actions;
    World->DungeonActionCount = 1;
    struct _RTMob Mob;
    memset(&Mob, 0, sizeof(Mob));
    Mob.SpawnTimestamp = Now + 3000;
    Mob.ControlEffectUntil[1] = Now + 700;
    Mob.Movement.TickCount = 500;
    World->MobTable.Mobs = &Mob;
    World->MobTable.Count = 1;

    assert(RTDungeonPause(Runtime, World, Now + 10000) == RUNTIME_DUNGEON_PAUSE_OK);
    assert(World->DungeonPaused);
    assert(RTDungeonPause(Runtime, World, Now + 11000) == RUNTIME_DUNGEON_PAUSE_FAILED); /* ja pausado */
    assert(RTDungeonResume(Runtime, World, Now + 19000));
    assert(!World->DungeonPaused && !RTDungeonResume(Runtime, World, Now + 19000));
    assert(World->DungeonDeadline == Now + 1209000);
    assert(World->DungeonStartedAt == Now + 9000);
    assert(Actions[0].DueAt == Now + 14000);
    assert(Mob.SpawnTimestamp == Now + 12000 && Mob.ControlEffectUntil[1] == Now + 9700 && Mob.ControlEffectUntil[0] == 0);
    assert(Mob.Movement.TickCount == 9500);
    assert(Runner->MercenaryActive.FamiliarityLastAt == Now + 10000);
    assert(Runner->MercenaryActive.SummonReadyAt == Now + 69000);
    assert(Runner->MercenaryActive.Slots[0].SummonedAt == Now + 9000);
    assert(Runner->MercenaryActive.Slots[0].ExpiresAt == Now + 609000);
    assert(Runner->MercenaryActive.Slots[0].NextAttackAt == Now + 11000);
    assert(Runner->MercenaryActive.Slots[0].NextThinkAt == Now + 9200);
    assert(Runner->MercenaryActive.Slots[0].Movement.TickCount == 9500);
    assert(Runner->MercenaryActive.Slots[0].Effects[0].ExpiresAt == Now + 24000);
    assert(Runner->MercenaryActive.Slots[0].Effects[0].NextPulseAt == Now + 12000);
    assert(Runner->MercenaryReceived.Effects[0].ExpiresAt == Now + 34000);

    /* oficial: tentativas 6 s a 32 s depois da retomada = 2; 77 s depois = 0 */
    assert(RTDungeonPause(Runtime, World, Now + 25000) == RUNTIME_DUNGEON_PAUSE_COOLDOWN);
    assert(RTDungeonPause(Runtime, World, Now + 78999) == RUNTIME_DUNGEON_PAUSE_COOLDOWN);
    assert(RTDungeonPause(Runtime, World, Now + 79000) == RUNTIME_DUNGEON_PAUSE_OK);
    assert(RTDungeonResume(Runtime, World, Now + 79000));
    assert(World->DungeonDeadline == Now + 1209000); /* pausa de 0 ms nao muda nada */

    World->DungeonResumedAt = 0;
    World->DungeonDeadline = Now + 100;
    assert(RTDungeonPause(Runtime, World, Now + 100) == RUNTIME_DUNGEON_PAUSE_FAILED); /* tempo esgotado */
    World->DungeonDeadline = UINT64_MAX;
    assert(RTDungeonPause(Runtime, World, Now + 200) == RUNTIME_DUNGEON_PAUSE_OK);
    assert(RTDungeonResume(Runtime, World, Now + 900) && World->DungeonDeadline == UINT64_MAX); /* sem prazo fica sem prazo */

    World->Characters[0] = kEntityNull;
    World->MobTable.Mobs = NULL;
    World->MobTable.Count = 0;
    World->DungeonActions = NULL;
    World->DungeonActionCount = 0;

    /* Instancia guardada: 10 min (ou o fim da missao) para o dono; outro personagem nao acha; vencida e vazia, fecha */
    Timestamp Real = GetMonotonicMilliseconds();
    World->DungeonDeadline = Real + 1704878;
    World->CharacterCount = 2;
    assert(!RTDungeonHold(World, 7, 30, 40, Real)); /* grupo */
    World->CharacterCount = 1;
    assert(!RTDungeonHold(World, 0, 30, 40, Real));
    assert(RTDungeonHold(World, 7, 30, 40, Real));
    /* Sair sozinho pausa (regra do usuario, 22/11): o tempo da missao nao corre, so o prazo da guarda */
    assert(World->DungeonPaused && World->DungeonPausedAt == Real && World->HoldX == 30 && World->HoldY == 40);
    assert(RTDungeonHoldDeadline(World) == Real + RUNTIME_DUNGEON_HOLD_MS);
    World->CharacterCount = 0;
    struct _RTCharacter* Owner = calloc(1, sizeof(*Owner));
    struct _RTCharacter* Other = calloc(1, sizeof(*Other));
    Owner->DungeonHoldKey = 7;
    Other->DungeonHoldKey = 8;
    assert(RTRuntimeFindHeldDungeon(Runtime, Owner, 4348, Real) == World);
    assert(!RTRuntimeFindHeldDungeon(Runtime, Owner, 4349, Real));
    assert(!RTRuntimeFindHeldDungeon(Runtime, Other, 4348, Real));
    assert(!RTRuntimeFindHeldDungeon(Runtime, Owner, 4348, Real + RUNTIME_DUNGEON_HOLD_MS));
    assert(!RTDungeonExpireHold(Runtime, World, Real + 1000) && World->HoldKey == 7);
    Timestamp DeadlineBefore = World->DungeonDeadline;
    RTDungeonTakeHeld(Runtime, World, Owner);
    assert(World->HoldKey == 0 && !World->DungeonPaused && World->DungeonResumedAt == 0);
    assert(World->DungeonDeadline >= DeadlineBefore); /* o tempo fora foi somado ao prazo */
    assert(!RTRuntimeFindHeldDungeon(Runtime, Owner, 4348, Real));
    World->CharacterCount = 1;
    assert(RTDungeonHold(World, 7, 30, 40, Real));
    World->CharacterCount = 0;
    assert(!RTDungeonExpireHold(Runtime, World, Real + RUNTIME_DUNGEON_HOLD_MS - 1));
    assert(RTDungeonExpireHold(Runtime, World, Real + RUNTIME_DUNGEON_HOLD_MS) && World->Closed && World->HoldKey == 0);
    free(Owner);
    free(Other);
    printf("dungeon pause ok\n");
    return 0;
}
