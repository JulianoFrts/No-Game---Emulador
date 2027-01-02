#include "SessionEviction.h"
#include "IPCProtocol.h"
Bool AuthRequestSessionEviction(ServerContextRef Server, ClientContextRef Client, SocketConnectionRef LoginConnection,
    Bool CredentialsAccepted, const AUTHDB_DATA_SESSION* OldSession) {
    static UInt64 NextRequest;
    if(!CredentialsAccepted || !Server || !Client || !LoginConnection || !OldSession || !OldSession->Online ||
       Client->AccountID<1 || OldSession->AccountID!=Client->AccountID || !OldSession->SessionKey[0] ||
       !memchr(OldSession->SessionKey,0,sizeof(OldSession->SessionKey)) || !Server->MasterSocket || !Server->ClientSocket) return false;
    Bool Ready=false;
    for(Int32 I=0;I<Server->MasterSocket->Connections.Count;I++) {
        SocketConnectionRef C=ArrayGetElementAtIndex(&Server->MasterSocket->Connections,I); MasterContextRef M=C?C->Userdata:NULL;
        if(M && M->ServerID>0 && !(C->Flags&SOCKET_CONNECTION_FLAGS_DISCONNECTED)) Ready=true;
    }
    if(!Ready) return false;
    IPC_DATA_AUTH_EVICT_SESSION* P=PacketInit(IPC_DATA_AUTH_EVICT_SESSION); P->Command=IPC_AUTH_EVICT_SESSION;
    P->RequestID=GetMonotonicMilliseconds()*65536+(++NextRequest&65535); P->AccountID=Client->AccountID;
    memcpy(P->SessionKey,OldSession->SessionKey,sizeof(P->SessionKey)); SocketSendAll(Server->MasterSocket,P);
    for(Int32 I=0;I<Server->ClientSocket->Connections.Count;I++) {
        SocketConnectionRef C=ArrayGetElementAtIndex(&Server->ClientSocket->Connections,I); ClientContextRef Old=C?C->Userdata:NULL;
        if(C==LoginConnection || !Old || Old->AccountID!=Client->AccountID || strncmp(Old->SessionKey,OldSession->SessionKey,sizeof(Old->SessionKey))) continue;
        Old->SessionClaimPendingWorldVerification=false;
        SocketDisconnect(Server->ClientSocket,C);
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION,"Correct-password login requested old-session disconnect: account=%d; retry after cleanup",Client->AccountID);
    return true;
}
