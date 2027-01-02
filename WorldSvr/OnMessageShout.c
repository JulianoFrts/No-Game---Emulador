#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "Announcements.h"
#include "GMCommands.h"

#define MESSAGE_SHOUT_MAX_MESSAGE_LENGTH 1000

CLIENT_PROCEDURE_BINDING(MESSAGE_SHOUT) {
	if (!Character) goto error;
	if (Packet->Signature.Length < sizeof(*Packet) ||
		Packet->Signature.Length != sizeof(*Packet) + Packet->PayloadLength) goto error;
	if (Packet->PayloadLength < sizeof(UInt16)) goto error;

	UInt16 MessageLength = 0;
	memcpy(&MessageLength, &Packet->Payload[0], sizeof(UInt16));
	if (MessageLength >= MESSAGE_SHOUT_MAX_MESSAGE_LENGTH ||
		sizeof(UInt16) + MessageLength > Packet->PayloadLength) goto error;

	// Diagnostic, off by default (Logging.Shout=1): the bytes of the client's shout request
	CString LogShout = (ServerOptionsGet()->LogShout ? "1" : "0");
	if (LogShout && strcmp(LogShout, "1") == 0) {
		Char Hex[160 * 3 + 1] = { 0 };
		Int32 Dump = MIN((Int32)Packet->Signature.Length, 160);
		for (Int32 Index = 0; Index < Dump; Index += 1) snprintf(Hex + Index * 3, 4, "%02x ", ((UInt8*)Packet)[Index]);
		LogMessageFormat(LOG_LEVEL_ERROR, "SHOUT request %d bytes: %s", (Int32)Packet->Signature.Length, Hex);
	}

	if (GMChatIsMuted(Client)) {
		S2C_DATA_MESSAGE_SHOUT* Refused = PacketInit(S2C_DATA_MESSAGE_SHOUT);
		Refused->Command = S2C_MESSAGE_SHOUT;
		Refused->InventorySlotIndex = Packet->InventorySlotIndex;
		Refused->Success = 0;
		SocketSend(Socket, Connection, Refused);
		return;
	}

	Bool Accepted = true;
	Bool ItemShout = Packet->InventorySlotIndex >= 0;
	if (ItemShout) {
		Accepted = Packet->InventorySlotIndex < RUNTIME_INVENTORY_TOTAL_SIZE &&
			AnnouncementSendMegaphone(Server, Client, Runtime, Character, (UInt16)Packet->InventorySlotIndex,
				Packet->Payload, Packet->PayloadLength, true) == 0;
	}
	Bool IsGM = RTCharacterIsGM(Character);
	Bool RoleShout = !ItemShout && !IsGM && AnnouncementTryRoleShout(
		Server, Client, Character, Packet->Payload, Packet->PayloadLength, true, 0);

	S2C_DATA_MESSAGE_SHOUT* Response = PacketInit(S2C_DATA_MESSAGE_SHOUT);
	Response->Command = S2C_MESSAGE_SHOUT;
	Response->InventorySlotIndex = Packet->InventorySlotIndex;
	Response->Success = Accepted;
	SocketSend(Socket, Connection, Response);
	if (ItemShout || RoleShout) return;

	UInt8 NameLength = (UInt8)strnlen(Client->CharacterName, MAX_CHARACTER_NAME_LENGTH);
	S2C_DATA_NFY_MESSAGE_SHOUT* Notification = PacketInit(S2C_DATA_NFY_MESSAGE_SHOUT);
	Notification->Command = S2C_NFY_MESSAGE_SHOUT;
	Notification->CharacterIndex = Client->CharacterIndex;
	Notification->SenderNation = IsGM ? Character->Nation : 0;
	Notification->NameLength = NameLength;
	Notification->PayloadLength = Packet->PayloadLength;
	PacketAppendMemoryCopy(Client->CharacterName, NameLength);
	PacketAppendMemoryCopy(&Packet->Payload[0], Packet->PayloadLength);

	if (LogShout && strcmp(LogShout, "1") == 0) {
		Char Hex[160 * 3 + 1] = { 0 };
		Int32 Dump = MIN((Int32)Notification->Signature.Length, 160);
		for (Int32 Index = 0; Index < Dump; Index += 1) snprintf(Hex + Index * 3, 4, "%02x ", ((UInt8*)Notification)[Index]);
		LogMessageFormat(LOG_LEVEL_ERROR, "SHOUT notification %d bytes: %s", (Int32)Notification->Signature.Length, Hex);
	}

	// A shout reaches every character of this channel, the sender included
	BroadcastToServer(Server, Notification);
	if (IsGM) AnnouncementQueueGMShout(Server, Client, Character, Packet->Payload, Packet->PayloadLength);
	return;

error:
	return SocketDisconnect(Socket, Connection);
}
