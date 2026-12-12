#pragma once

#include "Base.h"
#include "Context.h"

EXTERN_C_BEGIN

/* Caixa de Presente (Especial): estado por personagem em character_special_box / character_special_box_points */

// Carrega (ou cria) o estado; a contagem de aberturas volta a 0 a cada dia (horario de Brasilia)
Bool SpecialBoxLoad(ClientContextRef Client);
// Tempo online acumulado da caixa, limitado ao total
Int64 SpecialBoxElapsed(ClientContextRef Client, Int32 Box);
Void SpecialBoxSetElapsed(ClientContextRef Client, Int32 Box, Int64 Elapsed);
// Nova rodada da caixa: tempo sorteado, cronometro zerado, premio limpo
Void SpecialBoxRestart(ClientContextRef Client, Int32 Box);
Bool SpecialBoxSave(ClientContextRef Client, Int32 Box);
Bool SpecialBoxSavePoints(ClientContextRef Client);
// Saida do personagem: guarda o tempo online de todas as caixas
Void SpecialBoxSaveAll(ClientContextRef Client);
// INITIALIZE EP42: pontos em +0x2259, quantidade em +0x225b e 5 registros de 22 bytes no fim da area variavel
UInt32 SpecialBoxWriteInitialize(ClientContextRef Client, UInt8 *Frame, UInt32 Length, UInt32 Capacity);
// S2C 2801: tabela de Gems das 5 caixas (o oficial manda no login)
Void SpecialBoxSendPrices(SocketRef Socket, SocketConnectionRef Connection);
// C2S 2569 tipo 23 (OnOverlord.c): abre a caixa agora pagando Gems; responde S2C 2569 (OnOpenGiftBox.c)
Void SpecialBoxCompleteWithGems(SocketRef Socket, SocketConnectionRef Connection, ClientContextRef Client, RTCharacterRef Character, Int32 Box);

EXTERN_C_END
