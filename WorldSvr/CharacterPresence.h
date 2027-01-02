#pragma once

#include "Base.h"
#include "Context.h"

EXTERN_C_BEGIN

/* Ao ligar o canal: quem ficou marcado como dentro dele em uma queda do servidor ja saiu */
Void CharacterPresenceReset(ServerContextRef Server);
/* Antes do INITIALIZE: o cliente abre o chat logo depois dele */
Void CharacterPresenceEnter(ServerContextRef Server, ClientContextRef Client, SocketConnectionRef Connection);
Void CharacterPresenceLeave(ServerContextRef Server, ClientContextRef Client);

EXTERN_C_END
