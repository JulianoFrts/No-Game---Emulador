#pragma once

#include "Base.h"
#include "RuntimeLib/Runtime.h"

EXTERN_C_BEGIN

/* Tecnica Combo: skill 419, grupo 40 (skill.enc: sp="450", mp="0,100"). O cliente (0x14097E860) manda o C2S 274 com o slot.
 * Captura oficial 20261107-160100: o servidor responde S2C 273 (Result 0 + MP), avisa todos com o S2C 275 (indice + estilo
 * 0x80) e manda o 287 tipo 7 com o SP depois do custo. O Combo acaba ~5 s depois do ultimo golpe (16:02:26 -> 16:02:31) com o
 * 275 em 0x00. Receptor do 273 (0x1408EA4CC): Result 1/2 mostra uma mensagem e desliga o bit 0x80. */
#define COMBO_MODE_SKILL_GROUP 40
#define COMBO_MODE_EXTENDED_STYLE 0x80
#define COMBO_MODE_IDLE_TIMEOUT_MS 5000

enum {
    COMBO_MODE_OK = 0,
    COMBO_MODE_NO_RESOURCE = 1,
    COMBO_MODE_ALREADY_ACTIVE = 2,
    COMBO_MODE_ENDED = 3,
};

static inline Bool ComboModeActive(RTCharacterRef Character) {
    return Character && Character->ComboLastActionTimestamp != 0;
}

/* Liga o Combo cobrando SP (287 tipo 7) e MP. */
Int32 ComboModeStart(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SPCost, Int32 MPCost, Timestamp Now);

/* Pedido do cliente (C2S 274): desligado liga (cobrando); ligado encerra (errar o tempo ou cancelar: o cliente manda o mesmo
 * pedido, logs de 07/11; o oficial responde 273 + 275 com 0x00). Retorna COMBO_MODE_OK, COMBO_MODE_ENDED ou NO_RESOURCE. */
Int32 ComboModeRequest(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SPCost, Int32 MPCost, Timestamp Now);

/* Golpe durante o Combo: renova o prazo de inatividade */
Void ComboModeHit(RTCharacterRef Character, Timestamp Now);

/* Passou o prazo sem golpe */
Bool ComboModeExpired(RTCharacterRef Character, Timestamp Now);

/* Desliga; false se nao estava ligado */
Bool ComboModeEnd(RTCharacterRef Character);

EXTERN_C_END
