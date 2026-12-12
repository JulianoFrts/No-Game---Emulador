#include "WorldSvr/ComboMode.h"
#include "WorldSvr/BattleMode.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

/* Tecnica Combo (skill 419, grupo 40, skill.enc: sp="450", mp="0,100"). Captura oficial 20261107-160100: ao ligar vem
 * S2C 273 (Result 0 + MP), S2C 275 com 0x80 e 287 tipo 7 com o SP; ~5 s depois do ultimo golpe o 275 com 0x00 encerra. */
static unsigned notifies, mpChanges;
static Int32 lastType = -1;
Void __wrap_RTCharacterNotifyData(RTRuntimeRef r, RTCharacterRef c, Int32 t) { (void)r; (void)c; notifies++; lastType = t; }
Void __wrap_RTCharacterAddMP(RTRuntimeRef r, RTCharacterRef c, Int32 mp, Bool potion) {
    (void)r; (void)potion; mpChanges++; c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] += mp;
}

int main(void) {
    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    RTCharacterRef c = calloc(1, sizeof(*c));
    c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_MAX] = 35000;
    c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 5907;
    c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = 1596;

    /* 1. Sem SP ou MP suficiente: recusa sem gastar nada */
    c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 449;
    assert(ComboModeStart(runtime, c, 450, 10, 1000) == COMBO_MODE_NO_RESOURCE && !ComboModeActive(c) && notifies == 0);
    c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 5907;
    c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = 9;
    assert(ComboModeStart(runtime, c, 450, 10, 1000) == COMBO_MODE_NO_RESOURCE && mpChanges == 0);
    c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = 1596;

    /* 2. Ligar: cobra 450 SP (287 tipo 7, 5907 -> 5457 como na captura) e 10 MP; estilo 0x80 */
    assert(ComboModeStart(runtime, c, 450, 10, 1000) == COMBO_MODE_OK && ComboModeActive(c));
    assert(c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] == 5457 && lastType == RUNTIME_CHARACTER_DATA_TYPE_SP_COMBO);
    assert(c->Info.Resource.DiffSP == 5457 && c->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] == 1586 && mpChanges == 1);
    assert(CharacterExtendedStyle(c) == COMBO_MODE_EXTENDED_STYLE);

    /* 3. Ja ligado: recusa */
    assert(ComboModeStart(runtime, c, 450, 10, 1500) == COMBO_MODE_ALREADY_ACTIVE);

    /* 3b. Pedido do cliente (C2S 274): com o Combo ligado, o mesmo pedido encerra (errar o tempo ou cancelar; logs de 07/11 e
       oficial 16:03:24 = 273 + 275 com 0x00), sem cobrar de novo */
    Int64 sp = c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT];
    assert(ComboModeRequest(runtime, c, 450, 10, 1600) == COMBO_MODE_ENDED && !ComboModeActive(c));
    assert(c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] == sp);
    assert(ComboModeRequest(runtime, c, 450, 10, 1700) == COMBO_MODE_OK && ComboModeActive(c));
    assert(c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] == sp - 450);

    /* 4. Cada golpe renova; encerra 5 s depois do ultimo */
    ComboModeHit(c, 3000);
    assert(!ComboModeExpired(c, 3000 + COMBO_MODE_IDLE_TIMEOUT_MS) && ComboModeExpired(c, 3001 + COMBO_MODE_IDLE_TIMEOUT_MS));
    assert(ComboModeEnd(c) == true && !ComboModeActive(c) && ComboModeEnd(c) == false);
    assert(CharacterExtendedStyle(c) == 0);
    ComboModeHit(c, 9000);
    assert(!ComboModeActive(c)); /* golpe fora do Combo nao liga */

    printf("PASS combo mode\n");
    return 0;
}
