#pragma once

#include "Base.h"

EXTERN_C_BEGIN

/* Resfriamento das skills (inclusive Aura e Modo de Batalha) do lado do servidor, para guardar no logout e devolver no login.
 * Captura oficial 20261121-201804: o INITIALIZE (S2C 142) traz u16 contador em +8516 e registros {u16 skill, u32 ms restantes}
 * (leitor 0x140370508); o valor e o restante na saida e nao corre deslogado; a pausa do calabouco congela. */
#define RUNTIME_SKILL_COOLDOWN_MAX_COUNT 64

struct _RTSkillCooldown {
    Int32 SkillID;
    Timestamp ReadyAt;
};

struct _RTSkillCooldownList {
    Int32 Count;
    struct _RTSkillCooldown Entries[RUNTIME_SKILL_COOLDOWN_MAX_COUNT];
};
typedef struct _RTSkillCooldownList* RTSkillCooldownListRef;

/* Inicia ou renova; lista cheia troca a entrada que acaba primeiro */
Void RTSkillCooldownSet(RTSkillCooldownListRef List, Int32 SkillID, Timestamp Now, Timestamp DurationMs);
Timestamp RTSkillCooldownRemaining(RTSkillCooldownListRef List, Int32 SkillID, Timestamp Now);
Void RTSkillCooldownExpire(RTSkillCooldownListRef List, Timestamp Now);
Void RTSkillCooldownShift(RTSkillCooldownListRef List, Timestamp Delta);

EXTERN_C_END
