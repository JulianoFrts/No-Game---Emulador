#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "ForceGemPrices.h"

/* Tabela de precos dos servicos pagos com Gems (pool, indice, preco). Antes ia vazia e o cliente fechava ao abrir o reset do Merito
   (15/11); agora vai a tabela do S2C 2571 oficial (WorldSvr/ForceGemPrices.h). */
CLIENT_PROCEDURE_BINDING(GET_UNKNOWN_2571) {
	// On a channel switch EP35 asks for it before the session is transferred
	if (!(Client->Flags & CLIENT_FLAGS_CONNECTED)) goto error;

	S2C_DATA_GET_UNKNOWN_2571* Response = PacketInit(S2C_DATA_GET_UNKNOWN_2571);
	Response->Command = S2C_GET_UNKNOWN_2571;
	Response->Count = 0;
	for (Int32 Index = 0; Index < (Int32)(sizeof(kForceGemPrices) / sizeof(kForceGemPrices[0])); Index++) {
		S2C_DATA_UNKNOWN_2571_INDEX* Row = PacketAppendStruct(S2C_DATA_UNKNOWN_2571_INDEX);
		Row->Unknown[0] = (UInt32)kForceGemPrices[Index].Pool;
		Row->Unknown[1] = (UInt32)kForceGemPrices[Index].Index;
		Row->Unknown[2] = (UInt32)kForceGemPrices[Index].Price;
		Response->Count += 1;
	}
	return SocketSend(Socket, Connection, Response);

error:
	return SocketDisconnect(Socket, Connection);
}
