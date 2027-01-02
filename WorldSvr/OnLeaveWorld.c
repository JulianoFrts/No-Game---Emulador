#include "IPCProtocol.h"
#include "ClientProcedures.h"
#include "Server.h"
#include "CharacterPresence.h"
#include "Notification.h"

/* Marca a troca de canal; o aviso ao MasterSvr sai em ServerCompleteWorldLeave, com o salvamento confirmado. Avisar antes deixava
   uma segunda conexao, ja aberta no outro canal, carregar do banco o inventario ainda sem as ultimas mudancas. */
static Void ServerQueueCharacterTransfer(ClientContextRef Client, UInt8 WorldID) {
    Client->ChannelTransferQueued = true;
    Client->ChannelTransferWorldID = WorldID;
}

static Void ServerBeginWorldLeave(ServerContextRef Server, SocketRef Socket, ClientContextRef Client,
                                  SocketConnectionRef Connection, RTRuntimeRef Runtime,
                                  RTCharacterRef Character, UInt16 Command) {
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Account %d leaving world with character %d (command %d)", Client->Account.AccountID, Client->CharacterDatabaseID, Command);

    // Keep the queued runtime entity until the Master confirms all dirty blocks.
    ServerPartyMemberOffline(Server, Client);
    CharacterPresenceLeave(Server, Client);
    ServerSaveCharacterOnExit(Server, Client);
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    RTWorldDespawnCharacter(Runtime, World, Client->CharacterEntity);
    memset(&Client->CharacterEntity, 0, sizeof(Client->CharacterEntity));
    Client->PartyLootPendingCount = 0;
    Client->ReturnToSelectionPending = true;
    Client->ReturnToSelectionCommand = Command;
}

static Void ServerSendReturnToCharacterSelection(ServerContextRef Server, SocketRef Socket,
                                                 ClientContextRef Client, SocketConnectionRef Connection) {
    // Client receiver 0x14068a6a4 only switches the scene, the header is enough.
    S2C_DATA_RETURN_TO_CHARACTER_SELECTION* Response = PacketInit(S2C_DATA_RETURN_TO_CHARACTER_SELECTION);
    Response->Command = S2C_RETURN_TO_CHARACTER_SELECTION;
    SocketSend(Socket, Connection, Response);

    // The selection scene does not request C2S 133 again, push the character list like at login.
    C2S_DATA_GET_CHARACTERS Request = { 0 };
    Request.Signature.Length = sizeof(Request);
    Request.Command = C2S_GET_CHARACTERS;
    PROC_GET_CHARACTERS(Server, Socket, Client, Connection, Server ? Server->Runtime : NULL, NULL, &Request);
}

/* Volta forcada para a selecao de personagem (reset do Merito, 15/11): o cliente so redesenha a arvore do Merito no login. Salva como
   no "Selecionar personagem" e, com o save confirmado, ServerCompleteWorldLeave manda o 143 (motivo 2) e o 141 com a lista. */
Void ServerForceReturnToCharacterSelection(ServerContextRef Server, SocketRef Socket, ClientContextRef Client,
                                           SocketConnectionRef Connection, RTRuntimeRef Runtime, RTCharacterRef Character) {
    if (!Client || !Character || Client->ReturnToSelectionPending) return;
    Client->LeaveWorldReason = 2;
    Client->ReturnToSelectionFollowUp = true;
    ServerBeginWorldLeave(Server, Socket, Client, Connection, Runtime, Character, S2C_RETURN_TO_CHARACTER_SELECTION);
    ServerCompleteWorldLeave(Server, Socket, Client, Connection);
}

/* Recarga no mesmo canal (reset do Merito): troca de canal para o proprio canal. O cliente EP42 (0x1408c3750, Result 1) reconecta no
   canal guardado na escolha de canal (o atual, se nao trocou depois) e reenvia o INITIALIZE, que redesenha a arvore do Merito
   (0x1404fcee0), com tela de carregamento e sem passar pela selecao de personagem. */
Void ServerForceChannelReload(ServerContextRef Server, SocketRef Socket, ClientContextRef Client,
                              SocketConnectionRef Connection, RTRuntimeRef Runtime, RTCharacterRef Character) {
    if (!Client || !Character || Client->ReturnToSelectionPending) return;
    ServerQueueCharacterTransfer(Client, (UInt8)Server->Config->WorldSvr.WorldID);
    ServerBeginWorldLeave(Server, Socket, Client, Connection, Runtime, Character, S2C_CHANGE_CHANNEL);
    ServerCompleteWorldLeave(Server, Socket, Client, Connection);
}

Void ServerForceGMChannelSwitch(ServerContextRef Server, SocketRef Socket, ClientContextRef Client,
                                SocketConnectionRef Connection, RTRuntimeRef Runtime, RTCharacterRef Character,
                                UInt8 TargetChannelWorldID, const Char* HostIP, UInt16 Port) {
    if (!Client || !Character || Client->ReturnToSelectionPending) return;
    Client->ForcedChannelWorldID = TargetChannelWorldID;
    memset(Client->ForcedChannelHost, 0, sizeof(Client->ForcedChannelHost));
    if (HostIP) strncpy(Client->ForcedChannelHost, HostIP, MAX_HOSTNAME_LENGTH);
    Client->ForcedChannelPort = Port;
    ServerQueueCharacterTransfer(Client, TargetChannelWorldID);
    ServerBeginWorldLeave(Server, Socket, Client, Connection, Runtime, Character, S2C_NFY_CHANGE_CHANNEL_FORCE);
    ServerCompleteWorldLeave(Server, Socket, Client, Connection);
}

// Select Server: the client sends reason 4 and the official 143 answers carry reasons 2, 4 and 8 (captures 20261028-143808),
// so the answer echoes the reason the client sent. Reason 2 keeps opening the character selection.
// Features.LeaveWorldEchoReason=0 restores the old always-2 answer.
static Bool ServerLeaveWorldEchoReasonEnabled(Void) {
    CString Enabled = (ServerOptionsGet()->LeaveWorldEchoReason ? "1" : "0");
    return !Enabled || strcmp(Enabled, "0") != 0;
}

// Select Server (reason 4): the client reconnects to the Auth as soon as it gets the 143 answer, so the Auth must
// know about it before that (the first attempt, sent with the 141 echo, arrived 20 ms after the CHECKVERSION).
static Void ServerNotifyReturningToServerSelection(ServerContextRef Server, ClientContextRef Client, SocketConnectionRef Connection) {
    if (!Server || !Server->MasterSocket || !Connection) return;
    IPC_DATA_WORLD_NFYRETURNING* Returning = PacketInit(IPC_DATA_WORLD_NFYRETURNING);
    Returning->Command = IPC_WORLD_NFYRETURNING;
    Returning->AccountID = Client->Account.AccountID;
    strncpy(Returning->SessionIP, Connection->AddressIP, MAX_ADDRESSIP_LENGTH);
    SocketSendAll(Server->MasterSocket, Returning);
    Client->SessionHandoffPending = true;
}

CLIENT_PROCEDURE_BINDING(LEAVE_WORLD) {
    if (Packet->Signature.Length != sizeof(*Packet) ||
        !(Client->Flags & CLIENT_FLAGS_VERIFIED) || Client->Account.AccountID < 1) {
        return SocketDisconnect(Socket, Connection);
    }

    // Select Character (985 -> 143) and Select Server (143 alone) differ only here
    LogMessageFormat(
        LOG_LEVEL_CONNECTION,
        "Account %d LEAVE_WORLD reason=%u index=%u world=%u logout=%u",
        Client->Account.AccountID,
        Packet->Reason,
        Packet->UnknownIndex,
        Packet->WorldIndex,
        Packet->Logout
    );

    if (Client->ReturnToSelectionPending) return;
    Client->LeaveWorldReason = Packet->Reason;
    /* Depois da troca de canal o personagem ja e do outro canal: liberar a conta daqui permitiria um segundo login com ele dentro */
    /* Com personagem no mundo o aviso ao Auth sai em ServerCompleteWorldLeave: salvamento confirmado e ainda antes do 143 */
    if (Packet->Reason == 4 && !Client->ChannelTransferNotified) {
        if (Character) {
            Client->ReturningQueued = true;
        } else {
            ServerNotifyReturningToServerSelection(Server, Client, Connection);
            Client->ReturningNotified = true;
        }
    }

    // EP42 official flow 20261101-195803: 2141 -> 143 reason 8 -> 141 marker 1.
    // Preserve the old EP35 reason 0 path; EP42 must retain the channel-switch reason.
    if (!Character && (Client->ReturnToSelectionCommand == S2C_CHANGE_CHANNEL ||
                       Client->ReturnToSelectionCommand == S2C_NFY_CHANGE_CHANNEL_FORCE)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Account %d reconnecting to the picked channel", Client->Account.AccountID);
        S2C_DATA_LEAVE_WORLD* Response = PacketInit(S2C_DATA_LEAVE_WORLD);
        Response->Command = S2C_LEAVE_WORLD;
        Response->Result = 0;
        Response->Reason = Client->ClientVersion == 681 ? Packet->Reason : 0;
        return SocketSend(Socket, Connection, Response);
    }

    if (!Character) return SocketDisconnect(Socket, Connection);

    ServerBeginWorldLeave(Server, Socket, Client, Connection, Runtime, Character, S2C_LEAVE_WORLD);
}

// EP35 sends 141 after the 143 answer (985 -> 143 -> 141), or alone after 2559.
CLIENT_PROCEDURE_BINDING(RETURN_TO_CHARACTER_SELECTION) {
    if (Packet->Signature.Length != sizeof(*Packet) ||
        !(Client->Flags & CLIENT_FLAGS_VERIFIED) || Client->Account.AccountID < 1) {
        return SocketDisconnect(Socket, Connection);
    }

    if (Client->ReturnToSelectionPending) {
        if (Client->ReturnToSelectionCommand != S2C_CHANGE_CHANNEL &&
            Client->ReturnToSelectionCommand != S2C_NFY_CHANGE_CHANNEL_FORCE &&
            !Client->ChannelTransferNotified) {
            Client->ReturnToSelectionCommand = S2C_RETURN_TO_CHARACTER_SELECTION;
            Client->ReturnToSelectionFollowUp = true;
        }
        return;
    }

    // The character already left the world with 143
    if (!Character) {
        // Official channel handoff: echo 01 01 00, then FIN. Opening selection or
        // pushing 133 here changes the scene while the client is reconnecting.
        if (Client->ChannelTransferNotified ||
            Client->ReturnToSelectionCommand == S2C_CHANGE_CHANNEL ||
            Client->ReturnToSelectionCommand == S2C_NFY_CHANGE_CHANNEL_FORCE) {
            LogMessageFormat(LOG_LEVEL_CONNECTION, "Account %d completing channel handoff", Client->Account.AccountID);
            S2C_DATA_RETURN_TO_CHARACTER_SELECTION* Handoff = PacketInit(S2C_DATA_RETURN_TO_CHARACTER_SELECTION);
            Handoff->Command = S2C_RETURN_TO_CHARACTER_SELECTION;
            UInt8* Payload = (UInt8*)Handoff + sizeof(*Handoff);
            Payload[0] = 1; Payload[1] = 1; Payload[2] = 0;
            Handoff->Signature.Length += 3;
            SocketSend(Socket, Connection, Handoff);
            return SocketDisconnect(Socket, Connection);
        }
        // Select Server: after 143 (reason 4) the EP42 client goes to the login scene and sends this 141 with 0x80 at
        // byte 17 (client sender 0x14090aef0, marker set by the 143 receiver 0x140909a3c). The official server echoes
        // the marker in a 9 byte 141 (01 80 01) and does not open the character selection.
        if (Packet->Unknown1[7] == 0x80) {
            LogMessageFormat(LOG_LEVEL_CONNECTION, "Account %d selected another server", Client->Account.AccountID);
            // Previous Screen (character selection): the 141 arrives without a 143 before it, so the Auth is told here
            if (!Client->ReturningNotified) ServerNotifyReturningToServerSelection(Server, Client, Connection);
            Client->ReturningNotified = false;
            S2C_DATA_RETURN_TO_CHARACTER_SELECTION* ServerSelect = PacketInit(S2C_DATA_RETURN_TO_CHARACTER_SELECTION);
            ServerSelect->Command = S2C_RETURN_TO_CHARACTER_SELECTION;
            UInt8* Payload = (UInt8*)ServerSelect + sizeof(*ServerSelect);
            Payload[0] = 0x01; Payload[1] = Packet->Unknown1[7]; Payload[2] = Packet->Unknown1[6];
            ServerSelect->Signature.Length += 3;
            SocketSend(Socket, Connection, ServerSelect);
            // The official server closes the world connection (FIN ~140 ms after the last packet, capture
            // 20261030-122305); the client waits for that before it continues the login. The write buffer is flushed first.
            return SocketDisconnect(Socket, Connection);
        }
        return ServerSendReturnToCharacterSelection(Server, Socket, Client, Connection);
    }

    ServerBeginWorldLeave(Server, Socket, Client, Connection, Runtime, Character, S2C_RETURN_TO_CHARACTER_SELECTION);
}

// Select Channel: the client reconnects to the picked channel, which loads the character from the
// database, so the answer waits until the Master confirmed the final save like 143 does.
CLIENT_PROCEDURE_BINDING(CHANGE_CHANNEL) {
    if (Packet->Signature.Length != sizeof(*Packet) ||
        !(Client->Flags & CLIENT_FLAGS_VERIFIED) || Client->Account.AccountID < 1) {
        return SocketDisconnect(Socket, Connection);
    }

    if (Client->ReturnToSelectionPending) return;
    if (!Character) return SocketDisconnect(Socket, Connection);

    /* Sem canal escolhido (255): o lobby final da Missao de Guerra pede a volta ao canal de origem sem ter a lista de canais. Aceitar fazia
       o cliente reconectar num canal que nao existe e cair. Result diferente de 1 so encerra o pedido (0x1408c3750). */
    if (Packet->WorldID == UINT8_MAX) {
        /* Ele repete o pedido a cada quadro ate receber o prazo ou a lista: antes da resposta, e uma linha de log por minuto basta */
        if (Server->OnNationWarNoChannelPicked) Server->OnNationWarNoChannelPicked(Server, Client);
        static Timestamp NextLog = 0;
        if (GetMonotonicMilliseconds() >= NextLog) {
            NextLog = GetMonotonicMilliseconds() + 60000;
            LogMessageFormat(LOG_LEVEL_CONNECTION, "CHANGE_CHANNEL refused: account=%d has no channel picked", Client->Account.AccountID);
        }
        S2C_DATA_CHANGE_CHANNEL* Response = PacketInit(S2C_DATA_CHANGE_CHANNEL);
        Response->Command = S2C_CHANGE_CHANNEL;
        Response->Result = 0;
        return SocketSend(Socket, Connection, Response);
    }

    // The picked channel loads the character without the AuthSvr verification: announced once the save is confirmed
    ServerQueueCharacterTransfer(Client, Packet->WorldID);
    ServerBeginWorldLeave(Server, Socket, Client, Connection, Runtime, Character, S2C_CHANGE_CHANNEL);
}

Void ServerCompleteWorldLeave(ServerContextRef Server, SocketRef Socket,
                             ClientContextRef Client, SocketConnectionRef Connection) {
    if (!Client->ReturnToSelectionPending ||
        ServerGetSavingCharacter(Server, Client->CharacterDatabaseID)) return;

    // Before the answer to the client and before the character id is cleared
    if (Client->ChannelTransferQueued) {
        Client->ChannelTransferQueued = false;
        ServerNotifyCharacterTransfer(Server, Client, Client->ChannelTransferWorldID);
    }
    if (Client->ReturningQueued) {
        Client->ReturningQueued = false;
        ServerNotifyReturningToServerSelection(Server, Client, Connection);
        Client->ReturningNotified = true;
    }

    Client->ReturnToSelectionPending = false;
    Client->CharacterDatabaseID = 0;
    Client->CharacterIndex = 0;
    Client->Flags &= ~CLIENT_FLAGS_CHARACTER_INDEX_LOADED;

    if (Client->ReturnToSelectionCommand == S2C_NFY_CHANGE_CHANNEL_FORCE) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Account %d saved, forced GM channel switch to %u",
            Client->Account.AccountID, (UInt32)Client->ForcedChannelWorldID);
        S2C_DATA_NFY_CHANGE_CHANNEL_FORCE* Response = PacketInit(S2C_DATA_NFY_CHANGE_CHANNEL_FORCE);
        Response->Command = S2C_NFY_CHANGE_CHANNEL_FORCE;
        Response->WorldID = Client->ForcedChannelWorldID;
        Response->Result = 1;
        strncpy(Response->HostIP, Client->ForcedChannelHost, MAX_HOSTNAME_LENGTH);
        Response->HostIP[MAX_HOSTNAME_LENGTH] = '\0';
        Response->Port = Client->ForcedChannelPort;
        SocketSend(Socket, Connection, Response);
        return;
    }

    if (Client->ReturnToSelectionCommand == S2C_CHANGE_CHANNEL) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Account %d saved, changing channel", Client->Account.AccountID);
        // EP42 receiver 0x1408c3750 starts the switch only for Result 1.
        S2C_DATA_CHANGE_CHANNEL* Response = PacketInit(S2C_DATA_CHANGE_CHANNEL);
        Response->Command = S2C_CHANGE_CHANNEL;
        Response->Result = 1;
        SocketSend(Socket, Connection, Response);
        return;
    }

    LogMessageFormat(LOG_LEVEL_CONNECTION, "Account %d returned to character selection", Client->Account.AccountID);

    // 143 is answered first when 141 arrived while its save was pending
    if (Client->ReturnToSelectionCommand == S2C_LEAVE_WORLD || Client->ReturnToSelectionFollowUp) {
        // Client receiver 0x14068a4e8 reads result/reason bytes at offsets 6/7. Reason 2 switches to
        // the character selection scene, any other reason reconnects to the stored server address.
        S2C_DATA_LEAVE_WORLD* Response = PacketInit(S2C_DATA_LEAVE_WORLD);
        Response->Command = S2C_LEAVE_WORLD;
        Response->Result = 0;
        Response->Reason = (ServerLeaveWorldEchoReasonEnabled() && Client->LeaveWorldReason != 0 && Client->LeaveWorldReason != 2) ? Client->LeaveWorldReason : 2;
        SocketSend(Socket, Connection, Response);

    }

    if (Client->ReturnToSelectionCommand == S2C_RETURN_TO_CHARACTER_SELECTION) {
        ServerSendReturnToCharacterSelection(Server, Socket, Client, Connection);
    }

    Client->ReturnToSelectionFollowUp = false;
}
