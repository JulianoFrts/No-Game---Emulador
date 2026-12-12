#include "ClientProcedures.h"
#include "DatabaseConnection.h"
#include "WardrobeProtocol.h"
#include <stdlib.h>

CLIENT_PROCEDURE_BINDING(COSTUME_WAREHOUSE_LIST) {
    if (!Character || !Client || !Packet || Packet->Signature.Length!=sizeof(*Packet)) return;
#ifdef CABAL_DATABASE_POSTGRESQL
    static PGconn* DB;
    if (DB && PQstatus(DB)!=CONNECTION_OK) { PQfinish(DB); DB=NULL; }
    if (!DB) DB=ServerOptionsConnectDatabase("cabal-wardrobe");
    if (!DB || PQstatus(DB)!=CONNECTION_OK) return;
    char Account[16]; snprintf(Account,sizeof(Account),"%d",Client->Account.AccountID);
    char GenderTarget[4]; snprintf(GenderTarget,sizeof(GenderTarget),"%d",Character->Info.Style.Gender == 0 ? 1 : 2);
    const char* Params[]={Account, GenderTarget};
    /* A single statement gives the catalog and balance one consistent snapshot.
       Filter by character gender: unisex (0) or character's gender (1 for male, 2 for female). */
    PGresult* Rows=PQexecParams(DB,
        "SELECT c.item_id,c.diamonds_price,c.mileage_price,w.mileage FROM "
        "(SELECT COALESCE((SELECT mileage FROM editor_account_wallet WHERE account_id=$1::int),0) AS mileage) w "
        "LEFT JOIN wardrobe_catalog c ON c.active AND (c.gender = 0 OR c.gender = $2::smallint) "
        "ORDER BY c.item_id LIMIT 4095",
        2,NULL,Params,NULL,NULL,0);
    if (!Rows || PQresultStatus(Rows)!=PGRES_TUPLES_OK) {
        LogMessage(LOG_LEVEL_ERROR,"Wardrobe catalog query failed"); PQclear(Rows); return;
    }
    int Count=PQntuples(Rows);
    if (Count==1 && PQgetisnull(Rows,0,0)) Count=0;
    if (Count>4094) { PQclear(Rows); return; }
    WardrobePrice* Prices=calloc(Count ? (size_t)Count : 1,sizeof(*Prices));
    unsigned char* Data=malloc(18+16*(size_t)Count);
    if (!Prices || !Data) { free(Prices); free(Data); PQclear(Rows); return; }
    for (int I=0; I<Count; I++) {
        Prices[I].ItemID=(uint32_t)strtoull(PQgetvalue(Rows,I,0),NULL,10);
        Prices[I].Diamonds=(uint32_t)strtoull(PQgetvalue(Rows,I,1),NULL,10);
        Prices[I].Mileage=(uint32_t)strtoull(PQgetvalue(Rows,I,2),NULL,10);
    }
    unsigned long long Balance=strtoull(PQgetvalue(Rows,0,3),NULL,10);
    uint32_t Mileage=Balance>2147483647ULL ? 2147483647U : (uint32_t)Balance;
    size_t Length=WardrobeBuildList(Data,18+16*(size_t)Count,Mileage,Prices,(size_t)Count);
    if (Length) SocketSend(Socket,Connection,Data);
    free(Data); free(Prices); PQclear(Rows);
#endif
}
