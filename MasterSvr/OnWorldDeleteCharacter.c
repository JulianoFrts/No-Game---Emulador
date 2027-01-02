#include "Server.h"
#include "IPCProcs.h"
#include "MasterDB.h"
#include "Notification.h"

IPC_PROCEDURE_BINDING(OnWorldDeleteCharacter, IPC_WORLD_REQDELETECHARACTER, IPC_DATA_WORLD_REQDELETECHARACTER) {
	IPC_DATA_WORLD_ACKDELETECHARACTER* Response = PacketInit(IPC_DATA_WORLD_ACKDELETECHARACTER);
	Response->Command = IPC_WORLD_ACKDELETECHARACTER;
	Response->ConnectionID = Packet->ConnectionID;
	Response->SlotIndex = Packet->SlotIndex;
	Response->Result = MasterDBDeleteCharacter(Server->Database, Packet->AccountID, Packet->CharacterID);
	return SocketSend(Socket, Connection, Response);
}
