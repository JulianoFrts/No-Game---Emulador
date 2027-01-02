#pragma once

#include "Context.h"

/* Se houver mais de uma sessão autenticada para o personagem durante a troca
 * de canal, a sessão autenticada mais recentemente é a fonte do estado/canal. */
static inline ClientContextRef GuildFindCurrentOnlineClient(
    ServerContextRef Server,
    Int32 CharacterID,
    SocketConnectionRef* OutConnection
) {
    if (OutConnection) *OutConnection = NULL;
    if (!Server || !Server->ClientSocket || CharacterID <= 0) return NULL;

    ClientContextRef Current = NULL;
    SocketConnectionRef CurrentConnection = NULL;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
            &Server->ClientSocket->Connections, Index);
        if (!Connection || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;

        ClientContextRef Candidate = (ClientContextRef)Connection->Userdata;
        if (!Candidate || !(Candidate->Flags & CLIENT_FLAGS_AUTHENTICATED) ||
            Candidate->CharacterID != CharacterID) continue;

        if (!Current || Candidate->AuthenticatedAt > Current->AuthenticatedAt ||
            (Candidate->AuthenticatedAt == Current->AuthenticatedAt && Connection->ID > CurrentConnection->ID)) {
            Current = Candidate;
            CurrentConnection = Connection;
        }
    }

    if (OutConnection) *OutConnection = CurrentConnection;
    return Current;
}
