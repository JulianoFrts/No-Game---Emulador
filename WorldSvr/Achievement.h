#pragma once

#include "Base.h"
#include "Context.h"

EXTERN_C_BEGIN

/* Conquistas e titulos do EP42. As regras (quem, acao, alvo, situacao, recompensa) vem do achievement.enc do cliente; o estado fica em
 * character_achievements e character_title_slots (migracao 0102).
 * Grupos diferentes de uma conquista sao alternativas; os passos do mesmo grupo sao todos exigidos.
 * Bonus: todo titulo ganho do tipo 0 vale sempre; os dos tipos 1 a 3 valem no espaco deles (cliente 0x140519B30). O espaco 0 so exibe. */

/* action_id do achievement.enc que o servidor sabe contar */
enum {
    ACHIEVEMENT_ACTION_KILL = 1,
    ACHIEVEMENT_ACTION_REACH = 8,
    ACHIEVEMENT_ACTION_QUEST = 13,
    ACHIEVEMENT_ACTION_DUNGEON_ENTER = 14,
    ACHIEVEMENT_ACTION_DUNGEON_COMPLETE = 15,
    ACHIEVEMENT_ACTION_OBTAIN = 16,
    ACHIEVEMENT_ACTION_EQUIP = 17,
    ACHIEVEMENT_ACTION_COLLECT = 19,
    ACHIEVEMENT_ACTION_USE_ITEM = 20,
    ACHIEVEMENT_ACTION_UPGRADE = 21,
    ACHIEVEMENT_ACTION_UPGRADE_FAIL = 22,
    ACHIEVEMENT_ACTION_ALZ = 25,
    ACHIEVEMENT_ACTION_SPEND_ALZ = 26,
    ACHIEVEMENT_ACTION_ACHIEVE = 33,
    ACHIEVEMENT_ACTION_UPGRADE_TRY = 38,
    ACHIEVEMENT_ACTION_EXTRACT = 45,
};

/* type do alvo */
enum {
    ACHIEVEMENT_TARGET_MOB = 2,
    ACHIEVEMENT_TARGET_CHARACTER = 4,
    ACHIEVEMENT_TARGET_QUEST = 10,
    ACHIEVEMENT_TARGET_DUNGEON = 11,
    ACHIEVEMENT_TARGET_ITEM = 12,
    ACHIEVEMENT_TARGET_MATERIAL = 13,
    ACHIEVEMENT_TARGET_TRADE = 14,
    ACHIEVEMENT_TARGET_ALZ = 15,
    ACHIEVEMENT_TARGET_ACHIEVEMENT = 18,
};

typedef struct _AchievementEvent {
    Int32 Action;
    Int32 TargetType;
    Int32 SubType;
    Int64 Value;
    Int32 Amount;
    Int32 ElapsedSeconds; /* conclusao de calabouco; -1 = nao se aplica */
} AchievementEvent;

/* So mexe na memoria (pode ser chamado com um pacote em montagem): os avisos e a gravacao saem do AchievementUpdate */
static inline Void AchievementCount(ServerContextRef Server, ClientContextRef Client, Int32 Action, Int32 TargetType, Int32 SubType,
    Int64 Value, Int32 Amount) {
    if (!Server || !Client || !Server->OnAchievement) return;
    AchievementEvent Event = { Action, TargetType, SubType, Value, Amount, -1 };
    Server->OnAchievement(Server, Client, &Event);
}

Void AchievementLoadData(ServerContextRef Server);
Void AchievementOnEvent(ServerContextRef Server, ClientContextRef Client, const AchievementEvent* Event);
Void AchievementUpdate(ServerContextRef Server);
Void AchievementOnCharacterLeave(ClientContextRef Client);

/* Login: carrega o estado, acrescenta os registros no pacote em montagem (conquistas e depois titulos) e, no quadro EP42, grava as
 * pontuacoes (+6366), os titulos equipados (+6422) e os contadores (+6430 e +6434) */
Bool AchievementLoad(ClientContextRef Client, Int32 CharacterID, UInt16 Slots[RUNTIME_CHARACTER_TITLE_SLOT_COUNT]);
Void AchievementAppendInitialize(ClientContextRef Client, UInt32* AchievementRecords, UInt32* TitleRecords);
Void AchievementWriteInitialize(ClientContextRef Client, const UInt16 Slots[RUNTIME_CHARACTER_TITLE_SLOT_COUNT], UInt8* Frame,
    UInt32 AchievementRecords, UInt32 TitleRecords);
/* Refaz Character->TitleForces; quem chama recalcula os atributos */
Void AchievementApplyForces(ClientContextRef Client, RTCharacterRef Character);

EXTERN_C_END
