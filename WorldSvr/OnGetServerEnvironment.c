#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "NationWar.h"
#include "EnvironmentDefaults.h"

CLIENT_PROCEDURE_BINDING(GET_SERVER_ENVIRONMENT) {
	// Only public configuration: on a channel switch EP35 asks for it right after CONNECT, before
	// the session of the previous channel is transferred.
	if (!(Client->Flags & CLIENT_FLAGS_CONNECTED)) goto error;

	S2C_DATA_GET_SERVER_ENVIRONMENT* Response = PacketInit(S2C_DATA_GET_SERVER_ENVIRONMENT);
	Response->Command = S2C_GET_SERVER_ENVIRONMENT;
	Response->MaxLevel = Server->Config->Environment.MaxLevel;
	Response->DummyEnabled = Server->Config->Environment.DummyEnabled;
	Response->CashshopEnabled = Server->Config->Environment.CashshopEnabled;
	Response->NetCafePointEnabled = 0;
	Response->MinChatLevel = Server->Config->Environment.MinChatLevel;
	Response->MinShoutLevel = Server->Config->Environment.MinShoutLevel;
	Response->MinShoutSkillRank = Server->Config->Environment.MinShoutSkillRank;
	Response->MaxInventoryCurrency = Server->Config->Environment.MaxInventoryCurrency;
	Response->MaxWarehouseCurrency = Server->Config->Environment.MaxWarehouseCurrency;
	Response->MaxAuctionCurrency = Server->Config->Environment.MaxAuctionCurrency;
	Response->AuctionEnabled = Server->Config->Environment.AuctionEnabled ? 1 : 0;
	Response->MaxDP = 10000;
	Response->MaxHonorPoint = Server->Config->Environment.MaxHonorPoint;
	Response->MinHonorPoint = Server->Config->Environment.MinHonorPoint;
	/* Niveis minimos, flags e multiplicador que o receptor do cliente le e o oficial preenche (captura 20261220-125020) */
	ServerFillEnvironmentOfficialDefaults(Response);
	/* Valores do oficial (captura 20261121-115808), ver ClientProtocolDefinition.h */
	Response->Unknown411 = 1;
	Response->ItemPriceDiscount = 6000;
	/* Missao de Guerra: par {chave, canal do lobby, canal da batalha} em +96..+152 (vazio com [NationWar] desligado) */
	NationWarFillEnvironment(Server, &Response->WarServerKey, &Response->WarChannelPairCount, Response->WarChannelPairs);
	return SocketSend(Socket, Connection, Response);

error:
	return SocketDisconnect(Socket, Connection);
}
