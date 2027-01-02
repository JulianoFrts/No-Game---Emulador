#pragma once

#include "Base.h"
#include "ClientProtocol.h"

EXTERN_C_BEGIN

/* Campos do S2C 464 (GET_SERVER_ENVIRONMENT) que o oficial preenche e o receptor do cliente (0x1408B3178) le: niveis minimos de recursos,
 * flags e o multiplicador de +395. Preenche so os blocos Unknown4, Unknown4c, Unknown4b e Unknown5; nao mexe nos campos nomeados.
 * Valores da captura oficial 20261220-125020 (canal comum, duas copias identicas de 416 bytes). */
Void ServerFillEnvironmentOfficialDefaults(S2C_DATA_GET_SERVER_ENVIRONMENT* Packet);

EXTERN_C_END
