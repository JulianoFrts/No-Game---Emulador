#include "WorldSvr/AbilityState.h"
#include "RuntimeLib/Ability.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Runas: extensor de slot (tipo 148), teto 60/30/48, payload antigo de 1062 bytes e Suprema ativa */
int main(void) {
    _Static_assert(sizeof(struct _RTCharacterSoulAbilityInfo) == 6 + 60 * 8 + 30 * 12 + 48 * 6, "payload atual");
    struct _RTCharacterSoulAbilityInfo info = {0};
    assert(AbilityExtendSlots(&info, RUNTIME_SOUL_ABILITY_ESSENCE) == 0 && info.EssenceExtraSlots == 1);
    info.EssenceExtraSlots = 44;
    assert(AbilityExtendSlots(&info, RUNTIME_SOUL_ABILITY_ESSENCE) == ABILITY_SLOT_EXTEND_LIMIT && info.EssenceExtraSlots == 44);
    info.BlendedExtraSlots = 26;
    assert(AbilityExtendSlots(&info, RUNTIME_SOUL_ABILITY_BLENDED) == 0 && info.BlendedExtraSlots == 27);
    assert(AbilityExtendSlots(&info, RUNTIME_SOUL_ABILITY_BLENDED) == ABILITY_SLOT_EXTEND_LIMIT);
    assert(AbilityExtendSlots(&info, RUNTIME_SOUL_ABILITY_KARMA) == 0 && info.KarmaExtraSlots == 1);
    assert(AbilityExtendSlots(&info, 9) == 1);

    /* Payload antigo: cabecalho 6 B, 48 x 8 Essencia, 32 x 12 Suprema, 48 x 6 Karma */
    UInt8 legacy[RUNTIME_SOUL_ABILITY_LEGACY_PAYLOAD] = {0};
    legacy[0] = 2; legacy[1] = 3; legacy[2] = 2; legacy[3] = 1; legacy[4] = 1; legacy[5] = 0;
    UInt32 essence = 1680, blendedA = 1788, blendedB = 1791, karma = 33558078; UInt16 level = 7;
    memcpy(legacy + 6, &essence, 4); memcpy(legacy + 10, &level, 2);
    memcpy(legacy + 6 + 384, &blendedA, 4); memcpy(legacy + 6 + 384 + 12, &blendedB, 4);
    memcpy(legacy + 6 + 384 + 384, &karma, 4); memcpy(legacy + 6 + 384 + 384 + 4, &level, 2);
    assert(AbilityStateDecodeLegacy(legacy, sizeof legacy, &info));
    assert(info.EssenceCount == 2 && info.EssenceExtraSlots == 3 && info.Essence[0].AbilityID == 1680 && info.Essence[0].Level == 7);
    assert(info.BlendedCount == 2 && info.Blended[0].AbilityID == 1788 && info.Blended[1].AbilityID == 1791);
    assert(info.Blended[0].Active == 1 && info.Blended[1].Active == 0); /* a antiga nunca marcava: a primeira vira a ativa */
    assert(info.KarmaCount == 1 && info.Karma[0].AbilityID == 33558078 && info.Karma[0].Level == 7);
    assert(!AbilityStateDecodeLegacy(legacy, sizeof legacy - 1, &info));
    puts("soul ability slots: extender limits, legacy payload and active blended: OK");
    return 0;
}
