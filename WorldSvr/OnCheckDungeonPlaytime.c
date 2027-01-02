#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "DailyDungeon.h"

CLIENT_PROCEDURE_BINDING(CHECK_DUNGEON_PLAYTIME) {
    if (!Character || Packet->Signature.Length < sizeof(*Packet)) goto error;
    Int32 Completed = DungeonDailyCompleted(Client->CharacterDatabaseID, Packet->DungeonID);
    Int32 Remaining = DungeonDailyRemainingPlaytime(Runtime, Character, Client->CharacterDatabaseID, Packet->DungeonID);
    S2C_DATA_CHECK_DUNGEON_PLAYTIME* Response = PacketInit(S2C_DATA_CHECK_DUNGEON_PLAYTIME);
    Response->Command = S2C_CHECK_DUNGEON_PLAYTIME;
    Response->DungeonID = Packet->DungeonID;
    Response->MaxInstanceCount = 10;
    Response->Unknown1[0] = Completed >= 0 && Completed < DUNGEON_DAILY_LIMIT && Remaining != 0;
    if (Remaining >= 0) Response->RemainingPlayTimeInSeconds = (UInt16)MIN(Remaining, UINT16_MAX);
    if (Client->ClientVersion == 681) {
        PacketAppendMemory(82 - sizeof(*Response));
        UInt8* Wire = (UInt8*)Response;
        /* No EP42 o tempo e Int32 em +32 (0x14089BF88): com o refil pode passar de 65535 */
        if (Remaining >= 0) memcpy(Wire + 32, &Remaining, sizeof(Remaining));
        Wire[0x40] = DUNGEON_DAILY_LIMIT;
        Wire[0x41] = (UInt8)(Completed >= 0 ? MIN(Completed, DUNGEON_DAILY_LIMIT) : DUNGEON_DAILY_LIMIT);
    } else {
        if (Remaining == DUNGEON_PLAYTIME_UNLIMITED) Response->RemainingPlayTimeInSeconds = 21600;
        Response->MaxEntryCount = DUNGEON_DAILY_LIMIT;
    }
    return SocketSend(Socket, Connection, Response);

error:
    return SocketDisconnect(Socket, Connection);
}
