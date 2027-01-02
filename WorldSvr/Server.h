#pragma once

#include "Base.h"
#include "Context.h"

EXTERN_C_BEGIN

Void ServerUnloadRuntimeArchives(RuntimeDataRef Data);

Void ServerRun(
    ServerContextRef Server,
    CString ConfigFilePath
);

Void ServerShutdown(
    ServerContextRef Server
);

Void ServerSyncDB(
    ServerContextRef Server,
    Bool Force
);

Void ServerSaveCharacterOnExit(
    ServerContextRef Server,
    ClientContextRef Client
);

/* Avisa o Master/Auth que a conta saiu */
Void ServerSendLogout(ServerContextRef Server, Int32 AccountID, CString SessionKey);

/* Deixa o aviso de saida para quando o salvamento do personagem for confirmado; false = nao ha salvamento pendente dele */
Bool ServerLogoutAfterSave(ServerContextRef Server, ClientContextRef Client);

Void ServerNotifyCharacterTransfer(
    ServerContextRef Server,
    ClientContextRef Client,
    UInt8 WorldID
);

// Leva o cliente de volta a selecao de personagem depois de salvar (usado pelo reset do Merito)
Void ServerForceReturnToCharacterSelection(ServerContextRef Server, SocketRef Socket, ClientContextRef Client,
                                           SocketConnectionRef Connection, RTRuntimeRef Runtime, RTCharacterRef Character);

// Recarrega o personagem no mesmo canal (troca de canal para o proprio canal) depois de salvar (reset do Merito)
Void ServerForceChannelReload(ServerContextRef Server, SocketRef Socket, ClientContextRef Client,
                              SocketConnectionRef Connection, RTRuntimeRef Runtime, RTCharacterRef Character);

// Troca de canal forcada para /tp entre canais (envia S2C 681 com o canal/host/porta alvo).
Void ServerForceGMChannelSwitch(ServerContextRef Server, SocketRef Socket, ClientContextRef Client,
                                SocketConnectionRef Connection, RTRuntimeRef Runtime, RTCharacterRef Character,
                                UInt8 TargetChannelWorldID, const Char* HostIP, UInt16 Port);

/* Lista de canais (S2C 2112), a mesma resposta do pedido do cliente (OnGetChannelList.c) */
Void ServerSendChannelList(ServerContextRef Server, SocketRef Socket, SocketConnectionRef Connection);

Void ServerCompleteWorldLeave(
    ServerContextRef Server,
    SocketRef Socket,
    ClientContextRef Client,
    SocketConnectionRef Connection
);

RTCharacterRef ServerGetSavingCharacter(
    ServerContextRef Server,
    Int32 CharacterID
);

Void ServerRuntimeOnEvent(
    RTRuntimeRef Runtime,
    RTEventRef Event,
    Void* UserData
);

ClientContextRef ServerGetClientByAuthKey(
    ServerContextRef Server,
    UInt32 AuthKey,
    UInt16 EntityID
);

ClientContextRef ServerGetClientByEntity(
    ServerContextRef Server,
    RTEntity Entity
);

UInt32 NewbieSupportWriteInitialize(
    Int32 CharacterID,
    UInt8* Frame,
    UInt32 Length,
    UInt32 Capacity
);

Bool ServerSendSystemMail(
    Int32 Kind,
    const Char* SenderName,
    const Char* Recipient,
    const Char* Title,
    const Char* Body,
    UInt64 Alz,
    const struct _RTItemSlot* Items,
    Int32 ItemCount
);

EXTERN_C_END
