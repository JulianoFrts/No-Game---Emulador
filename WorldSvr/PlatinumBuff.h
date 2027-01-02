#pragma once
#include "Context.h"

/* Buff Platinum (EP42): bonus do Premium em 6 graus. O Normal (1) vem com o Premium ativo; os outros sao pagos com Gems por dia e
 * terminam no maximo junto com o Premium. Tabela em ServerData/platinum_buff.xml, grau pago em account_platinum_buff (0090). */
#define PLATINUM_BUFF_SERVICE 16 /* Action do C2S 2569 (emissor 0x1408B7308) */
#define PLATINUM_BUFF_GRADE_NORMAL 1
#define PLATINUM_BUFF_GRADE_MAX 6

Void PlatinumBuffLoadData(ServerContextRef Server);

/* Login: le o grau pago e escolhe a tecnica do buff. Depois do PremiumServiceLoad e antes do calculo dos atributos. */
Bool PlatinumBuffLoad(ClientContextRef Client, RTCharacterRef Character);
/* Login: tabela de graus e grau atual, depois do S2C 324 */
Void PlatinumBuffSendLogin(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character);
/* O Premium foi ativado ou estendido */
Void PlatinumBuffPremiumChanged(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character);
/* A cada ciclo: fim do grau pago e do Premium */
Void PlatinumBuffUpdate(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character);
/* Data = o que vem depois do Action */
Void PlatinumBuffBuy(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const UInt8* Data, Int32 Length);
