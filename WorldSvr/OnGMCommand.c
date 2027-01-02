#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "GMCommands.h"
#include "Server.h"

/* Comandos de GM do proprio cliente, digitados no chat com "/_" (C2S 490). O "/_warp x y" nao passa por aqui: e um C2S 244 (OnWarp.c).
 * Todo pedido tem resposta, mesmo recusado: sem ela o cliente nao aceita outro comando. */

enum {
    GM_COMMAND_INVISIBLE = 1,        /* /_invisible: UInt8 modo (0 desligado, 1 ligado, 4 "transparencia") */
    GM_COMMAND_KICKOUT = 2,          /* /_kickout: Int32 indice do jogador selecionado ou do numero digitado */
    GM_COMMAND_BLOCK = 3,            /* /_block, /_tblock, /_muteblock, /_hackblock: Int32 indice, UInt8 tipo, Int32 segundos */
    GM_COMMAND_JUMPTO = 11,          /* /_jumpto: Int32 indice */
    GM_COMMAND_START_BOSS_WAR = 17,  /* /_startatwar, /_turnskipatwar e /_stopatwar: "Arcane Trace Boss War" no texto do cliente */
    GM_COMMAND_SKIP_BOSS_WAR = 18,
    GM_COMMAND_STOP_BOSS_WAR = 19,
};

enum {
    GM_BLOCK_RELEASE = 1, /* /_block 1 0 (mensagens 280/281, desbloquear) */
    GM_BLOCK_ACCOUNT = 2, /* /_block 2 <dias> e /_tblock <horas> (mensagens 278/279, bloquear) */
    GM_BLOCK_CHAT = 5,    /* /_muteblock <nome> */
    GM_BLOCK_HACK = 6,    /* /_hackblock <nome> */
};

enum {
    GM_RESULT_OK = 0,
    GM_RESULT_FAILED = 1,
};

_Static_assert(sizeof(C2S_DATA_GM_COMMAND) == 11, "C2S 490 size");
_Static_assert(sizeof(S2C_DATA_GM_COMMAND) == 8, "S2C 490 size");
_Static_assert(sizeof(S2C_DATA_GM_BLOCK) == 11, "S2C 492 size");

static ClientContextRef FindPlayerByIndex(ServerContextRef Server, Int32 CharacterIndex) {
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index += 1) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Player = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Player || !Player->CharacterEntity.Serial || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;
        if (Player->CharacterIndex == (UInt32)CharacterIndex) return Player;
    }
    return NULL;
}

static Int32 ApplyBlock(ServerContextRef Server, ClientContextRef Client, ClientContextRef Target, UInt8 BlockType, Int32 Seconds) {
    if (!Target || Target == Client) {
        GMSendErrorNotice(Server, Client, "Selecione outro jogador deste canal.");
        return GM_RESULT_FAILED;
    }
    switch (BlockType) {
    case GM_BLOCK_CHAT:
        if (Seconds <= 0) return GM_RESULT_FAILED;
        Target->ChatMutedUntil = GetMonotonicMilliseconds() + (Timestamp)Seconds * 1000;
        GMSendNotice(Server, Target, "Um GM bloqueou o seu chat.");
        GMSendNotice(Server, Client, "Chat do jogador bloqueado ate ele sair do canal.");
        return GM_RESULT_OK;

    case GM_BLOCK_RELEASE:
        Target->ChatMutedUntil = 0;
        GMSendNotice(Server, Target, "O seu chat foi liberado.");
        return GM_RESULT_OK;

    case GM_BLOCK_ACCOUNT:
    case GM_BLOCK_HACK:
        GMSendErrorNotice(Server, Client, "Bloqueio de conta ainda nao existe neste servidor. Use /_kickout ou /_muteblock.");
        return GM_RESULT_FAILED;

    default:
        GMSendErrorNotice(Server, Client, "Tipo de bloqueio desconhecido.");
        return GM_RESULT_FAILED;
    }
}

CLIENT_PROCEDURE_BINDING(GM_COMMAND) {
    if (!Character || Packet->Signature.Length < sizeof(*Packet)) return;

    /* A nacao vem do banco ao entrar no jogo; o cliente alterado nao ganha nada mandando o pacote */
    if (!RTCharacterIsGM(Character)) {
        LogMessageFormat(LOG_LEVEL_WARNING, "GM command refused, not a GM: account=%d character=%d (%s) type=%u",
            Client->Account.AccountID, Client->CharacterDatabaseID, Client->CharacterName, (UInt32)Packet->Type);
        return;
    }

    UInt8 Type = Packet->Type;
    UInt16 Length = Packet->Signature.Length - (UInt16)sizeof(*Packet);
    Int32 TargetIndex = 0;
    if (Length >= sizeof(TargetIndex)) memcpy(&TargetIndex, Packet->Payload, sizeof(TargetIndex));

    if (Type == GM_COMMAND_BLOCK) {
        UInt8 BlockType = 0;
        Int32 Seconds = 0;
        Int32 Result = GM_RESULT_FAILED;
        if (Length == 9) {
            BlockType = Packet->Payload[4];
            memcpy(&Seconds, &Packet->Payload[5], sizeof(Seconds));
            Result = ApplyBlock(Server, Client, FindPlayerByIndex(Server, TargetIndex), BlockType, Seconds);
        }
        LogMessageFormat(LOG_LEVEL_CONNECTION, "GM command block: account=%d character=%d target_index=%d block=%u seconds=%d result=%d",
            Client->Account.AccountID, Client->CharacterDatabaseID, TargetIndex, (UInt32)BlockType, Seconds, Result);
        S2C_DATA_GM_BLOCK* Response = PacketInit(S2C_DATA_GM_BLOCK);
        Response->Command = S2C_GM_BLOCK;
        Response->CharacterIndex = (UInt32)TargetIndex;
        Response->Result = (UInt8)Result;
        SocketSend(Socket, Connection, Response);
        return;
    }

    Int32 Result = GM_RESULT_FAILED;
    ClientContextRef Kicked = NULL;
    ClientContextRef Destination = NULL;
    switch (Type) {
    case GM_COMMAND_INVISIBLE:
        if (Length != 1) break;
        GMSetInvisible(Server, Client, Runtime, Character, Packet->Payload[0] != 0);
        Result = GM_RESULT_OK;
        break;

    case GM_COMMAND_KICKOUT:
        if (Length != sizeof(TargetIndex)) break;
        Kicked = FindPlayerByIndex(Server, TargetIndex);
        if (Kicked == Client) Kicked = NULL;
        if (Kicked) Result = GM_RESULT_OK;
        break;

    case GM_COMMAND_JUMPTO:
        if (Length != sizeof(TargetIndex)) break;
        Destination = FindPlayerByIndex(Server, TargetIndex);
        if (Destination == Client) Destination = NULL;
        if (Destination) Result = GM_RESULT_OK;
        break;

    case GM_COMMAND_START_BOSS_WAR:
    case GM_COMMAND_SKIP_BOSS_WAR:
    case GM_COMMAND_STOP_BOSS_WAR:
        GMSendErrorNotice(Server, Client, "Este comando e da guerra de chefes do Vestigio Arcano, que nao existe neste servidor. Tierra Gloriosa: !war start");
        break;

    default:
        GMSendErrorNotice(Server, Client, "Este comando do cliente ainda nao existe no servidor.");
        break;
    }

    LogMessageFormat(LOG_LEVEL_CONNECTION, "GM command: account=%d character=%d (%s) type=%u length=%u target_index=%d result=%d",
        Client->Account.AccountID, Client->CharacterDatabaseID, Client->CharacterName, (UInt32)Type, (UInt32)Length, TargetIndex, Result);

    S2C_DATA_GM_COMMAND* Response = PacketInit(S2C_DATA_GM_COMMAND);
    Response->Command = S2C_GM_COMMAND;
    Response->Result = (UInt8)Result;
    Response->Value = 0;
    SocketSend(Socket, Connection, Response);

    /* Depois da resposta: o teleporte pode trocar o GM de canal e PacketInit reaproveita o mesmo buffer */
    if (Kicked) SocketDisconnect(Server->ClientSocket, Kicked->Connection);
    if (Destination) {
        GMTeleportToPlayer(Server, Socket, Client, Connection, Runtime, Character, Destination->CharacterName);
    }
}
