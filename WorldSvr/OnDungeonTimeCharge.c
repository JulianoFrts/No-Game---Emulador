#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Server.h"
#include "DailyDungeon.h"

_Static_assert(sizeof(C2S_DATA_DUNGEON_TIME_CHARGE) == 15, "C2S 2779");
_Static_assert(sizeof(S2C_DATA_DUNGEON_TIME_CHARGE) == 7, "S2C 2779");

/* Refil do Tempo de Calabouco em Alz. Com Gems e o servico 18 (GemServices.c). */
CLIENT_PROCEDURE_BINDING(DUNGEON_TIME_CHARGE) {
    if (!Client || !Character || Client->Account.AccountID < 1 || Packet->Signature.Length < sizeof(*Packet)) return;

    DungeonTimeOffer Offer;
    UInt64 Balance = 0;
    Bool NoGems = false;
    CString Reason = "offer";
    Int32 Committed = 0;
    UInt64* Alz = &Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    const Int32 Check = DungeonTimeChargeCheck(Runtime, Character, Client->CharacterDatabaseID, Packet->DungeonID, Packet->ChargeIndex, &Offer);
    if (Check == DUNGEON_CHARGE_MAXIMUM) {
        Reason = "maximum";
    } else if (Check == DUNGEON_CHARGE_OK && *Alz < Offer.PriceAlz) {
        Reason = "alz";
    } else if (Check == DUNGEON_CHARGE_OK) {
        Reason = "database";
        Committed = DungeonTimeCharge(Client->Account.AccountID, Client->CharacterDatabaseID, &Offer, 0, &Balance, &NoGems);
    }
    if (Committed > 0) {
        Reason = "bought";
        *Alz -= Offer.PriceAlz;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
    }
    LogMessageFormat(Committed > 0 ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR,
        "DUNGEON_TIME charge: character=%d dungeon=%u index=%u group=%d seconds=%d alz=%llu result=%s",
        Client->CharacterDatabaseID, Packet->DungeonID, (UInt32)Packet->ChargeIndex, Offer.Group, Offer.Seconds,
        (unsigned long long)Offer.PriceAlz, Reason);

    S2C_DATA_DUNGEON_TIME_CHARGE* Response = PacketInit(S2C_DATA_DUNGEON_TIME_CHARGE);
    Response->Command = S2C_DUNGEON_TIME_CHARGE;
    Response->Result = Committed > 0;
    SocketSend(Socket, Connection, Response);
}
