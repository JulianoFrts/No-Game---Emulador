#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Server.h"
#include "NationWar.h"
#include <stddef.h>
#include <string.h>

_Static_assert(sizeof(C2S_DATA_REQ_WAR_CHANNEL_ENTRY) == 19, "C2S 681 size");
_Static_assert(offsetof(S2C_DATA_NFY_CHANGE_CHANNEL_FORCE, HostIP) == 8, "S2C 681 host");
_Static_assert(offsetof(S2C_DATA_NFY_CHANGE_CHANNEL_FORCE, Port) == 73, "S2C 681 port");
_Static_assert(offsetof(S2C_DATA_NFY_CHANGE_CHANNEL_FORCE, Unknown2) == 76, "S2C 681 war data");
_Static_assert(offsetof(S2C_DATA_NFY_CHANGE_CHANNEL_FORCE, RetryDelay) == 84, "S2C 681 retry delay");

/* Missao de Guerra: pedido de entrada no canal de guerra (C2S 681). O cliente manda logo que recebe a lista de personagens num canal
 * de guerra e so segue com Result 1, conectando no endereco da resposta (receptor 0x1408bfcf8). Etapa 1: libera sempre, com o
 * endereco do canal pedido. Faltam as regras do oficial (taxa de entrada = Result 20, nivel = Result 17, lotacao). */
CLIENT_PROCEDURE_BINDING(REQ_WAR_CHANNEL_ENTRY) {
    if (!(Client->Flags & CLIENT_FLAGS_VERIFIED) || Client->Account.AccountID < 1) goto error;

    /* Selecao de personagem do proprio canal de guerra ("Comecar" com +10 = 0 ou este canal e +11 = indice do personagem). O cliente
       so segue com Result 1 e entao abre uma conexao nova que manda o INITIALIZE como troca de canal: sem a transferencia registrada no
       Master ele voltava para a lista em loop, e sem resposta mostrava erro. Registra a transferencia para este canal e libera. */
    if (!Character && (Packet->WorldID == 0 || Packet->WorldID == Server->Config->WorldSvr.WorldID)) {
        Int32 CharacterIndex = (Int32)Packet->Unknown1;
        Int32 Slot = CharacterIndex % MAX_CHARACTER_COUNT;
        Int32 CharacterID = CharacterIndex / MAX_CHARACTER_COUNT;
        Bool Owned = CharacterIndex > 0 && Slot >= 0 && Slot < MAX_CHARACTER_COUNT && CharacterID > 0 &&
            (Client->Flags & CLIENT_FLAGS_CHARACTER_INDEX_LOADED) && Client->Characters[Slot].ID == CharacterID;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR channel entry at character selection: account=%d raw=(%u,%u,%u) owned=%d",
            Client->Account.AccountID, (UInt32)Packet->WorldID, Packet->Unknown1, Packet->Unknown2, (Int32)Owned);
        if (!Owned || !Connection) return;
        Client->CharacterDatabaseID = CharacterID;
        /* Como na troca de canal: o LEAVE_WORLD (motivo 8) e o 141 que o cliente manda em seguida sao respondidos como handoff */
        Client->ReturnToSelectionCommand = S2C_NFY_CHANGE_CHANNEL_FORCE;
        ServerNotifyCharacterTransfer(Server, Client, (UInt8)Server->Config->WorldSvr.WorldID);
        S2C_DATA_NFY_CHANGE_CHANNEL_FORCE* Accept = PacketInit(S2C_DATA_NFY_CHANGE_CHANNEL_FORCE);
        Accept->Command = S2C_NFY_CHANGE_CHANNEL_FORCE;
        Accept->WorldID = (UInt8)Server->Config->WorldSvr.WorldID;
        Accept->Result = 1;
        strncpy(Accept->HostIP, Server->Config->WorldSvr.Host, MAX_HOSTNAME_LENGTH);
        Accept->HostIP[MAX_HOSTNAME_LENGTH] = '\0';
        Accept->Port = Server->Config->WorldSvr.Port;
        Accept->RetryDelay = 1000;
        return SocketSend(Socket, Connection, Accept);
    }

    UInt32 WorldID = Packet->WorldID;
    const Char* Host = NULL;
    UInt16 Port = 0;
    Bool Known = WorldID == Server->Config->WorldSvr.WorldID;
    for (Int32 Index = 0; Index < Server->WorldListCount && !Known; Index++) Known = Server->WorldList[Index].WorldID == WorldID;
    /* O pedido chega no proprio canal de guerra escolhido na lista; se o canal do pacote nao for reconhecido, usa este */
    if (!Known) WorldID = Server->Config->WorldSvr.WorldID;
    if (WorldID == Server->Config->WorldSvr.WorldID) {
        Host = Server->Config->WorldSvr.Host;
        Port = Server->Config->WorldSvr.Port;
    } else {
        for (Int32 Index = 0; Index < Server->WorldListCount; Index++) {
            if (Server->WorldList[Index].WorldID != WorldID) continue;
            Host = Server->WorldList[Index].WorldHost;
            Port = Server->WorldList[Index].WorldPort;
            break;
        }
    }

    /* Dentro do jogo, indo para outro canal: o mesmo caminho do /tp de GM entre canais. Avisa o Master da transferencia (sem isso o
       canal de destino recebe a entrada com account=-1), salva e tira o personagem do mundo; com o save confirmado, OnLeaveWorld manda
       o S2C 681 com o endereco (Result 1) e o cliente reconecta no canal de guerra. */
    /* Etapa 2: confere nivel, nacao e taxa antes de transferir; o cliente mostra a mensagem do Result (17 nivel, 20 taxa) */
    if (Character && Host && Port && WorldID != Server->Config->WorldSvr.WorldID) {
        Int64 Fee = 0;
        Int32 Check = NationWarCheckEntry(Server, (Int32)WorldID, Client->CharacterDatabaseID,
            Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level, Character->Nation,
            Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ], &Fee);
        if (Check != NATION_WAR_ENTRY_OK) {
            S2C_DATA_NFY_CHANGE_CHANNEL_FORCE* Refused = PacketInit(S2C_DATA_NFY_CHANGE_CHANNEL_FORCE);
            Refused->Command = S2C_NFY_CHANGE_CHANNEL_FORCE;
            Refused->WorldID = (UInt8)WorldID;
            Refused->Result = (UInt8)Check;
            Refused->Unknown2 = (UInt64)Fee; /* Result 20: o cliente mostra este valor na msg 350 */
            Refused->RetryDelay = 1000;
            LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR channel entry refused: account=%d world=%u result=%d fee=%lld",
                Client->Account.AccountID, WorldID, Check, (long long)Fee);
            return SocketSend(Socket, Connection, Refused);
        }
    }
    if (Character && Host && Port && WorldID != Server->Config->WorldSvr.WorldID) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR channel entry: account=%d raw=(%u,%u,%u) world=%u transfer port=%u",
            Client->Account.AccountID, (UInt32)Packet->WorldID, Packet->Unknown1, Packet->Unknown2, WorldID, (UInt32)Port);
        ServerForceGMChannelSwitch(Server, Socket, Client, Connection, Runtime, Character, (UInt8)WorldID, Host, Port);
        return;
    }

    S2C_DATA_NFY_CHANGE_CHANNEL_FORCE* Response = PacketInit(S2C_DATA_NFY_CHANGE_CHANNEL_FORCE);
    Response->Command = S2C_NFY_CHANGE_CHANNEL_FORCE;
    Response->WorldID = (UInt8)WorldID;
    Response->RetryDelay = 1000;
    if (Host && Port) {
        Response->Result = 1;
        strncpy(Response->HostIP, Host, MAX_HOSTNAME_LENGTH);
        Response->HostIP[MAX_HOSTNAME_LENGTH] = '\0';
        Response->Port = Port;
    } else {
        /* Canal fora da lista (guerra encerrada): msg 1155 */
        Response->Result = 12;
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR channel entry: account=%d raw=(%u,%u,%u) world=%u result=%u port=%u",
        Client->Account.AccountID, (UInt32)Packet->WorldID, Packet->Unknown1, Packet->Unknown2, WorldID,
        (UInt32)Response->Result, (UInt32)Port);
    return SocketSend(Socket, Connection, Response);

error:
    SocketDisconnect(Socket, Connection);
}

/* Missao de Guerra: inicio da guerra para quem esta no lobby. O cliente EP42 nao aceita warp de mapa empurrado pelo servidor
   (S2C 244 sem pedido dele e ignorado) e a recarga por CHANGE_CHANNEL depende do canal guardado na escolha de canal, que quem
   entrou pela transferencia da guerra nao tem. Entao usa a troca forcada de canal (S2C 681 com endereco, a mesma do /tp de GM)
   para o proprio canal: o cliente reconecta e o INITIALIZE (fase de guerra) poe no mapa da guerra, na base da nacao. */
Bool NationWarWarpClient(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 WorldID, Int32 X, Int32 Y) {
    (void)WorldID; (void)X; (void)Y;
    if (!Server || !Server->Runtime || !Client || !Client->Connection || !Character || Client->ReturnToSelectionPending) return false;
    ServerForceGMChannelSwitch(Server, Server->ClientSocket, Client, Client->Connection, Server->Runtime, Character,
        (UInt8)Server->Config->WorldSvr.WorldID, Server->Config->WorldSvr.Host, Server->Config->WorldSvr.Port);
    return true;
}
