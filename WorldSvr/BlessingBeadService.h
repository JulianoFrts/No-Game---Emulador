#pragma once
#include "Context.h"

Bool BlessingBeadServiceQueue(ClientContextRef Client, RTCharacterRef Character, UInt16 SlotIndex);
Void BlessingBeadServiceProcess(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character);
Bool BlessingBeadServiceLoad(ClientContextRef Client, RTCharacterRef Character);
/* Compra com Gems (Customizacao da Perola): ativa a perola do item por Seconds, sem item no inventario, e avisa o cliente (S2C 425) */
Bool BlessingBeadServiceBuy(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, UInt32 ItemID, Int64 Seconds, Int32 Percent);
/* Corpo do S2C 2644 (Customizacao da Perola), montado de ServerData/bead_customizing.xml. Retorna o tamanho ou 0. */
Int32 BlessingBeadCustomizingData(const UInt8** Data);
/* Preco em Gems, igual a conta do cliente; -1 se nao vende */
Int32 BlessingBeadCustomizingPrice(Int32 Row, Int32 DurationID, Int32 Percent);
/* Faixa do seletor de percentual da linha; false se a linha nao tem percentual */
Bool BlessingBeadCustomizingPercentRange(Int32 Row, Int32* Minimum, Int32* Maximum);
UInt32 BlessingBeadServiceWriteInitialize(ServerContextRef Server, RTCharacterRef Character, UInt8 *Frame,
    UInt32 Length, UInt32 Capacity, UInt32 Offset);
