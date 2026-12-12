/* Testes que ligam WorldSvr/MercenaryService.c sem banco: a intimidade fica sem gravar (retorno -1 = incerto, tenta no proximo tick) */
#include "WorldSvr/Context.h"
#include "WorldSvr/MercenaryState.h"

Bool MercenaryStateLoad(RTRuntimeRef Runtime,Int32 AccountID,Int32 CharacterID,struct _RTMercenaryInfo* State) {
    (void)Runtime;(void)AccountID;(void)CharacterID;(void)State;return false;
}
Void ServerPartyPublishUpdate(ServerContextRef Server,ClientContextRef Client) { (void)Server;(void)Client; }
Void ServerSendMercenaryStatus(ServerContextRef Server,ClientContextRef Client) { (void)Server;(void)Client; }
Int32 MercenaryStateCommitFamiliarity(Int32 AccountID,Int32 CharacterID,const struct _RTMercenaryInfo* Before,struct _RTMercenaryInfo* After) {
    (void)AccountID;(void)CharacterID;(void)Before;(void)After;return -1;
}
