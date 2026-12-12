#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"

// Social actions seen in the official capture (30/10/2026) and in our client log. Other actions are logged and only animated.
static Bool IsSPAction(UInt16 Action) {
    return Action == 10011 || Action == 10016 || Action == 10276 || Action == 10064;
}

CLIENT_PROCEDURE_BINDING(SKILL_TO_ACTION) {
    if (!Character) goto error;
    if (!RTCharacterIsAlive(Runtime, Character)) return;

    UInt32 TargetIndex = 0;
    UInt16 ActionIndex = 0;
    memcpy(&TargetIndex, Packet->Data, sizeof(TargetIndex));
    memcpy(&ActionIndex, Packet->Data + 4, sizeof(ActionIndex));

    Bool GivesSP = IsSPAction(ActionIndex);
    if (!GivesSP) {
        LogMessageFormat(LOG_LEVEL_ERROR, "SKILL_TO_ACTION unknown action=%u (no SP gain) character=%d", (UInt32)ActionIndex, Character->CharacterIndex);
    }
    else if (Character->IsSocialActionActive) {
        RTCharacterStopSocialAction(Character); // the same command again ends it
    }
    else {
        RTCharacterStartSocialAction(Runtime, Character, GetMonotonicMilliseconds());
    }

    S2C_DATA_SKILL_TO_ACTION* Notification = PacketInit(S2C_DATA_SKILL_TO_ACTION);
    Notification->Command = S2C_SKILL_TO_ACTION;
    Notification->CharacterIndex = (UInt32)Character->CharacterIndex;
    Notification->TargetIndex = TargetIndex;
    Notification->ActionIndex = ActionIndex;
    Notification->X = Packet->Data[6];
    Notification->Y = Packet->Data[7];
    return BroadcastVisibleToWorld(
        Server,
        RTRuntimeGetWorldByCharacter(Runtime, Character),
        kEntityNull,
        Character,
        Character->Movement.PositionCurrent.X,
        Character->Movement.PositionCurrent.Y,
        Notification
    );

error:
    return SocketDisconnect(Socket, Connection);
}
