#pragma once

#include <RuntimeLib/Ability.h>

/* Runa Suprema em combate (RTCharacterRollBlendedAbility): rola uma vez por pacote de ataque com a semente do mundo, cura na hora
   (forca 63) e devolve quantas ativaram; o chamador soma as forcas no atacante/alvo com RTBlendedActivationApply. O aviso no cliente
   (EP7 applyAbilityKind[3] no pacote de ataque) fica para quando houver captura oficial do EP42: o pacote nao muda aqui. */
static Int32 BlendedCombatRoll(Void* Context, Int32 Bound) {
    return RandomRange((Int32*)Context, 0, Bound - 1);
}

static inline Int32 BlendedCombatActivate(RTRuntimeRef Runtime, RTWorldRef World, RTCharacterRef Character, Int32 TargetType,
    struct _RTBlendedActivation* Out) {
    if (!World || !Character || !Character->SoulAbilityInfo.BlendedCount) { memset(Out, 0, sizeof(*Out)); return 0; }
    Int32 Count = RTCharacterRollBlendedAbility(Runtime, Character, TargetType, BlendedCombatRoll, &World->Seed, Out);
    if (!Count) return 0;
    if (Out->Heal > 0) RTCharacterAddHP(Runtime, Character, Out->Heal, false);
    LogMessageFormat(LOG_LEVEL_INFO, "BLENDED active: character=%d target=%d kinds=%u,%u,%u forces=%d heal=%d",
        (Int32)Character->CharacterIndex, TargetType, Out->Kinds[0], Out->Kinds[1], Out->Kinds[2], Out->ForceCount, Out->Heal);
    return Count;
}
