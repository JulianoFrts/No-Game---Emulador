#include "ClientProcedures.h"
#include "DatabaseConnection.h"
#include "WardrobeProtocol.h"
#include <stdio.h>
#include <string.h>

/* Client 681 sender 0x14028b8e8: mode u8, count u32 and count
 * (item u32, flag u8) entries. Result is read at +6 by 0x14028a4c4.
 * This is a read-only preflight, not a purchase or a grant. */
CLIENT_PROCEDURE_BINDING(COSTUME_WAREHOUSE_SHOPPING) {
    S2C_DATA_COSTUME_WAREHOUSE_SHOPPING* Response=PacketInit(S2C_DATA_COSTUME_WAREHOUSE_SHOPPING);
    Response->Command=S2C_COSTUME_WAREHOUSE_SHOPPING; Response->Result=0;
    if (!Client || !Character || !Packet || Client->ClientVersion!=681 || Client->Account.AccountID<=0) goto done;
    const UInt8 *B=(const UInt8*)Packet;
    UInt32 Length=Packet->Signature.Length;
    if (Length<15 || B[10]>1) goto done;
    UInt32 Count; memcpy(&Count,B+11,4);
    if (Count>WARDROBE_CART_CAPACITY || Length!=15+5*Count) goto done;
    UInt32 IDs[WARDROBE_CART_CAPACITY];
    for (UInt32 I=0; I<Count; I++) {
        memcpy(&IDs[I],B+15+5*I,4);
        /* Delete-selected 0x14029aa4c copies an unassigned stack byte into
           this field. It is currency only when adding (mode 1). */
        if (!IDs[I] || (B[10]==1 && B[19+5*I]>1)) goto done;
        for (UInt32 J=0; J<I; J++) if (IDs[J]==IDs[I]) goto done;
    }
    /* Mode 0 removes client-side cart entries (receiver 0x14028a581 calls
       0x14028dc48, also used after checkout). Removing cannot debit or grant;
       it must remain possible for unavailable or already-owned entries. */
    if (!Count || B[10]==0) { Response->Result=1; goto done; }
#ifdef CABAL_DATABASE_POSTGRESQL
    char Account[16],Items[128],GenderTarget[4]; size_t Pos=0;
    snprintf(Account,sizeof Account,"%d",Client->Account.AccountID);
    snprintf(GenderTarget,sizeof GenderTarget,"%d",Character->Info.Style.Gender == 0 ? 1 : 2);
    Items[Pos++]='{';
    for (UInt32 I=0;I<Count;I++) {
        int N=snprintf(Items+Pos,sizeof(Items)-Pos,"%s%u",I?",":"",IDs[I]);
        if (N<0 || (size_t)N>=sizeof(Items)-Pos) goto done;
        Pos+=(size_t)N;
    }
    if (Pos+2>sizeof Items) goto done;
    Items[Pos++]='}'; Items[Pos]=0;
    static PGconn *DB;
    if (DB && PQstatus(DB)!=CONNECTION_OK) { PQfinish(DB); DB=NULL; }
    if (!DB) DB=ServerOptionsConnectDatabase("cabal-wardrobe-shopping");
    if (!DB || PQstatus(DB)!=CONNECTION_OK) goto done;
    const char *Params[]={Account,Items,GenderTarget};
    PGresult *Rows=PQexecParams(DB,
        "SELECT (NOT EXISTS (SELECT 1 FROM unnest($2::bigint[]) AS i(id) "
        "LEFT JOIN wardrobe_catalog c ON c.item_id=i.id AND c.active AND (c.gender = 0 OR c.gender = $3::smallint) "
        "WHERE c.item_id IS NULL OR EXISTS (SELECT 1 FROM wardrobe_owned o "
        "WHERE o.account_id=$1::int AND o.item_id=i.id)))::int",
        3,NULL,Params,NULL,NULL,0);
    if (Rows) {
        if (PQresultStatus(Rows)==PGRES_TUPLES_OK && PQntuples(Rows)==1 && PQnfields(Rows)==1 &&
            !PQgetisnull(Rows,0,0) && !strcmp(PQgetvalue(Rows,0,0),"1")) Response->Result=1;
        PQclear(Rows);
    }
#endif
 done:
    SocketSend(Socket,Connection,Response);
}
