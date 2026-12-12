#include "stellar_fixture.h"
#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/StellarState.h"
#include "WorldSvr/StellarProtocol.h"
#include <assert.h>
#include <stdio.h>

static unsigned sends,disconnects,commits,recalculations;
static Int32 commit_result=1;
static UInt8 response[26];
Void SocketSend(SocketRef socket,SocketConnectionRef connection,Void* packet) {
    assert(((PacketRef)packet)->Length==26);memcpy(response,packet,26);sends++;
}
Void SocketDisconnect(SocketRef socket,SocketConnectionRef connection) { disconnects++; }
Bool __wrap_RTCharacterIsAlive(RTRuntimeRef runtime,RTCharacterRef character) { return true; }
Void __wrap_RTCharacterInitializeAttributes(RTRuntimeRef runtime,RTCharacterRef character) { recalculations++; }
int __wrap_RAND_bytes(unsigned char* bytes,int count) { memset(bytes,0xff,count);return 1; }
Int32 StellarStateCommit(Int32 account,Int32 character,const struct _RTStellarLinkInfo* before,
    RTCharacterInventoryInfoRef inventory,struct _RTStellarLinkChange* change) {
    assert(account==10 && character==20 && inventory->Slots[0].ItemOptions==10);
    commits++;if (commit_result==1) change->State.Revision=before->Revision+1;return commit_result;
}

int main(void) {
    RTRuntimeRef rt=StellarTestRuntime();
    RTCharacterRef ch=calloc(1,sizeof(*ch));
    struct _ClientContext client={0};client.ClientVersion=681;client.Flags=CLIENT_FLAGS_VERIFIED;
    client.Account.AccountID=10;client.CharacterDatabaseID=20;
    ch->StellarLinkInfo.Loaded=true;
    RTCharacterQuestFlagSet(ch,3662);
    ch->InventoryInfo.Count=1;ch->InventoryInfo.Slots[0].Item.ID=33557332;
    ch->InventoryInfo.Slots[0].SlotIndex=230;ch->InventoryInfo.Slots[0].ItemOptions=10;
    UInt8 packet[]={0xe2,0xb7,23,0,0,0,0,0,0x78,0x0b,1,1,0,4,0,0,0,1,0,0,0,230,0};

    RTCharacterQuestFlagClear(ch,3662);
    PROC_STELLAR_LINK_IMPRINT(NULL,NULL,&client,NULL,rt,ch,(Void*)packet);
    assert(sends==1 && !commits && StellarRead32(response+22)==RUNTIME_STELLAR_QUEST_REQUIRED);
    RTCharacterQuestFlagSet(ch,3662);
    /* Dispatching a valid imprint frame through the transform handler is not
     * a transform request, and cannot debit inventory. */
    PROC_STELLAR_LINK_TRANSFORM(NULL,NULL,&client,NULL,rt,ch,(Void*)packet);
    assert(sends==2 && !commits && StellarRead32(response+22)==RUNTIME_STELLAR_INVALID_REQUEST);
    sends=0;

    /* An in-flight or unsaved inventory cannot be charged by a second writer. */
    ch->SyncState.PendingMask=RUNTIME_CHARACTER_SYNC_INVENTORY;
    PROC_STELLAR_LINK_IMPRINT(NULL,NULL,&client,NULL,rt,ch,(Void*)packet);
    assert(sends==1 && !commits && StellarRead32(response+22)==RUNTIME_STELLAR_TRY_AGAIN && ch->InventoryInfo.Slots[0].ItemOptions==10);
    ch->SyncState.PendingMask=0;ch->SyncMask|=RUNTIME_CHARACTER_SYNC_INVENTORY;
    PROC_STELLAR_LINK_IMPRINT(NULL,NULL,&client,NULL,rt,ch,(Void*)packet);
    assert(!commits && !disconnects);
    ch->SyncMask&=~RUNTIME_CHARACTER_SYNC_INVENTORY;

    PROC_STELLAR_LINK_IMPRINT(NULL,NULL,&client,NULL,rt,ch,(Void*)packet);
    assert(commits==1 && sends==3 && !disconnects && recalculations==1);
    assert(StellarRead32(response+22)==0 && ch->InventoryInfo.Slots[0].ItemOptions==6);
    assert(ch->StellarLinkInfo.Count==1 && ch->StellarLinkInfo.Revision==1);
    assert(!(ch->SyncMask&RUNTIME_CHARACTER_SYNC_INVENTORY));

    /* An ambiguous SQL result never sends success or marks the old inventory
     * dirty, so disconnect cannot save it over a possibly committed result. */
    ch->InventoryInfo.Slots[0].ItemOptions=10;commit_result=-1;
    PROC_STELLAR_LINK_IMPRINT(NULL,NULL,&client,NULL,rt,ch,(Void*)packet);
    assert(commits==2 && sends==3 && disconnects==1 && !ch->StellarLinkInfo.Loaded);
    assert(ch->InventoryInfo.Slots[0].ItemOptions==10 && !(ch->SyncMask&RUNTIME_CHARACTER_SYNC_INVENTORY));
    free(ch);RTRuntimeDataContextDestroy(rt->Context);free(rt);
    puts("stellar handler: OK");return 0;
}
