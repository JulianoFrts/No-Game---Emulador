#include "Enumerations.h"
#include "ClientProtocol.h"
#include "Notification.h"
#include "AuthDB.h"
#include "BurnEvent.h"

/* S2C 2012: Evento Queima da [BurnEvent] do AuthSvr.ini (Shared/BurnEvent.h). Sem evento ligado vai com 0 registros, como o
   oficial fora do fim de semana. */
static S2C_DATA_UNKNOWN2012* BuildBurnEventNotification(ServerContextRef Server) {
    S2C_DATA_UNKNOWN2012* Packet = PacketInit(S2C_DATA_UNKNOWN2012);
    Packet->Command = S2C_UNKNOWN2012;
    Packet->Count = 0;
    struct _ConfigBurnEvent* Event = &Server->Config->BurnEvent;
    UInt64 Now = (UInt64)time(NULL);
    UInt64 Start = 0, End = 0;
    Int32 Active = 0;
    BurnEventGetSchedule(Event->Enabled, Event->RecurringWeekend, Event->Start, Event->End,
        Event->UtcOffsetMinutes, Now, &Start, &End, &Active);
    if (!Event->Enabled || !Start || !End || End < Start) return Packet;
    BurnEventRecord Record = { 0 };
    Record.Channel = 0;
    Record.Start = Start;
    Record.End = End;
    Record.Bonus[BURN_EVENT_BONUS_EXP] = Event->Exp;
    Record.Bonus[BURN_EVENT_BONUS_FORCEWING_EXP] = Event->ForceWingExp;
    Record.Bonus[BURN_EVENT_BONUS_SKILL_EXP] = Event->SkillExp;
    Record.Bonus[BURN_EVENT_BONUS_AXP] = Event->Axp;
    Record.Bonus[BURN_EVENT_BONUS_WEXP] = Event->Wexp;
    Record.Bonus[BURN_EVENT_BONUS_DROP] = Event->Drop;
    Record.Bonus[BURN_EVENT_BONUS_BOX_DROP] = Event->BoxDrop;
    memcpy(Packet->Data, &Record, sizeof(Record));
    Packet->Count = 1;
    return Packet;
}

/* Depois da lista de canais o oficial manda 124, 2010 e 2012 (captura 20261121-115808) */
static Void SendWorldListExtras(ServerContextRef Server, SocketConnectionRef Connection, S2C_DATA_UNKNOWN124* Message) {
    SocketSend(Server->ClientSocket, Connection, Message);
    S2C_DATA_UNKNOWN2010* Unknown2010 = PacketInit(S2C_DATA_UNKNOWN2010);
    Unknown2010->Command = S2C_UNKNOWN2010;
    SocketSend(Server->ClientSocket, Connection, Unknown2010);
    SocketSend(Server->ClientSocket, Connection, BuildBurnEventNotification(Server));
}

S2C_DATA_SERVERLIST* BuildWorldListNotification(
    ServerContextRef Server
) {
    S2C_DATA_SERVERLIST* Notification = PacketInit(S2C_DATA_SERVERLIST);
    Notification->Command = S2C_SERVERLIST;
    Notification->ServerCount = 0;

    for (Int32 Index = 0; Index < Server->MasterSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
            &Server->MasterSocket->Connections,
            Index
        );
        MasterContextRef Master = (MasterContextRef)Connection->Userdata;

        S2C_DATA_SERVER* Server = PacketAppendStruct(S2C_DATA_SERVER);
        Server->ServerID = Master->ServerID;
        Server->WorldCount = 0;

        for (Int32 WorldIndex = 0; WorldIndex < Master->Worlds.Count; WorldIndex++) {
            MasterContextWorldRef MasterWorld = (MasterContextWorldRef)ArrayGetElementAtIndex(
                &Master->Worlds,
                WorldIndex
            );

            S2C_DATA_WORLD* World = PacketAppendStruct(S2C_DATA_WORLD);
            World->ServerID = Server->ServerID;
            World->WorldID = MasterWorld->WorldID;
            World->PlayerCount = MasterWorld->PlayerCount;
            World->MaxPlayerCount = MasterWorld->MaxPlayerCount;
            memcpy(World->WorldHost, MasterWorld->WorldHost, sizeof(MasterWorld->WorldHost));
            World->WorldPort = MasterWorld->WorldPort;
            World->WorldType = MasterWorld->WorldType;
            World->MinLevel = MasterWorld->MinLevel;
            World->LevelRange = MasterWorld->LevelRange;
            World->WarMapID = MasterWorld->WarMapID;

            Server->WorldCount += 1;
        }

        Server->WorldCount += 1;
        S2C_DATA_WORLD* ZeroWorld = PacketAppendStruct(S2C_DATA_WORLD);

        Notification->ServerCount += 1;
    }

    return Notification;
}

S2C_DATA_UNKNOWN124* BuildMessageUnknown124(
    ServerContextRef Server
) {
    S2C_DATA_UNKNOWN124* Response = PacketInit(S2C_DATA_UNKNOWN124);
    Response->Command = S2C_UNKNOWN124;
    Response->Unknown1 = 0;
    Response->Unknown2[0] = 100;
    Response->Unknown2[1] = 200;
    Response->Unknown2[2] = 300;
    Response->Unknown2[3] = 400;
    Response->Unknown3 = 1;
    Response->Unknown4[0] = 500;
    Response->Unknown4[1] = 600;
    Response->Unknown4[2] = 700;
    Response->Unknown4[3] = 800;
    return Response;
}

Void BroadcastWorldList(
    ServerContextRef Server
) {
    S2C_DATA_SERVERLIST* Notification = BuildWorldListNotification(Server);

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
            &Server->ClientSocket->Connections,
            Index
        );
        ClientContextRef Client = (ClientContextRef)Connection->Userdata;
        
        Bool Authorized = (
            (Client->Flags & CLIENT_FLAGS_AUTHENTICATED) &&
            !(Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)
        );
        if (Authorized) {
            SocketSend(Server->ClientSocket, Connection, Notification);
        }
    }

    S2C_DATA_UNKNOWN124* Response = BuildMessageUnknown124(Server);

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
            &Server->ClientSocket->Connections,
            Index
        );
        ClientContextRef Client = (ClientContextRef)Connection->Userdata;

        Bool Authorized = (
            (Client->Flags & CLIENT_FLAGS_AUTHENTICATED) &&
            !(Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)
            );
        if (Authorized) {
            SendWorldListExtras(Server, Connection, BuildMessageUnknown124(Server));
        }
    }
    (void)Response;
}

Void BroadcastWorldListToConnection(
    ServerContextRef Server,
    SocketConnectionRef Connection
) {
    ClientContextRef Client = (ClientContextRef)Connection->Userdata;
    Bool Authorized = (
        (Client->Flags & CLIENT_FLAGS_AUTHENTICATED) &&
        !(Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)
    );
    if (Authorized) {
        S2C_DATA_SERVERLIST* Notification = BuildWorldListNotification(Server);
        SocketSend(Server->ClientSocket, Connection, Notification);

        /* Antes mandava a lista duas vezes e nunca o 124/2010/2012 */
        SendWorldListExtras(Server, Connection, BuildMessageUnknown124(Server));
    }
}
// A client that left a world with Select Server reconnects to the Auth and only sends CONNECT, CHECKVERSION, 5383 and
// 2011. The official server pushes 2009, 121, 124, 2010 and 2012 right after the CHECKVERSION answer
// (captures 20261030-125800 / 122305), without credentials.
Void AuthSendReturningSession(
    ServerContextRef Server,
    SocketConnectionRef Connection
) {
    ClientContextRef Client = (ClientContextRef)Connection->Userdata;

    S2C_DATA_AUTHTIMER* Timer = PacketInit(S2C_DATA_AUTHTIMER);
    Timer->Command = S2C_AUTHTIMER;
    Timer->Timeout = (UInt32)Server->Config->Auth.AutoDisconnectDelay;
    SocketSend(Server->ClientSocket, Connection, Timer);
    Client->Flags |= CLIENT_FLAGS_CHECK_DISCONNECT_TIMER;
    Client->DisconnectTimestamp = Server->Timestamp + Server->Config->Auth.AutoDisconnectDelay;

    S2C_DATA_SERVERLIST* List = BuildWorldListNotification(Server);
    SocketSend(Server->ClientSocket, Connection, List);

    S2C_DATA_UNKNOWN124* Message = BuildMessageUnknown124(Server);
    Message->Unknown2[2] = 0;
    Message->Unknown4[2] = 0;
    SendWorldListExtras(Server, Connection, Message);
}

// Marks a connection that has not logged in as the already authenticated account and pushes the login state.
Void AuthResumeSession(
    ServerContextRef Server,
    SocketConnectionRef Connection,
    Int32 AccountID
) {
    ClientContextRef Client = (ClientContextRef)Connection->Userdata;
    AUTHDB_DATA_SESSION Session = { 0 };
    if (!AuthDBSelectSession(Server->Database, AccountID, &Session) || !Session.Online || !Session.SessionKey[0]) {
        LogMessageFormat(LOG_LEVEL_WARNING, "Could not resume account %d: no active auth session", AccountID);
        SocketDisconnect(Server->ClientSocket, Connection);
        return;
    }
    Client->AccountID = AccountID;
    memcpy(Client->SessionKey, Session.SessionKey, MAX_SESSIONKEY_LENGTH);
    Client->SessionKey[MAX_SESSIONKEY_LENGTH] = '\0';
    Client->SessionClaimPendingWorldVerification = true;
    Client->LoginStatus = LOGIN_STATUS_SUCCESS;
    Client->AccountStatus = ACCOUNT_STATUS_NORMAL;
    Client->Flags |= CLIENT_FLAGS_AUTHORIZED | CLIENT_FLAGS_AUTHENTICATED;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Account %d resumed its session from %s", AccountID, Connection->AddressIP);
    AuthSendReturningSession(Server, Connection);
}
