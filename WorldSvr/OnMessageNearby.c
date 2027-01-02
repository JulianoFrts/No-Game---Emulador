#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "GMCommands.h"

#define MESSAGE_NEARBY_MAX_MESSAGE_LENGTH 1000
#define MESSAGE_NEARBY_MAX_PER_SECOND 8

CLIENT_PROCEDURE_BINDING(MESSAGE_NEARBY) {
	if (!Character) goto error;
	if (Packet->Signature.Length < sizeof(*Packet) ||
		Packet->Signature.Length != sizeof(*Packet) + Packet->PayloadLength) goto error;
	if (Packet->PayloadLength < sizeof(UInt16)) goto error;

	// Flood: the extra messages of the same second are dropped, commands included
	if (!GMRateAllow(&Client->ChatRateStart, &Client->ChatRateCount, MESSAGE_NEARBY_MAX_PER_SECOND)) return;

	UInt16 MessageLength = 0;
	memcpy(&MessageLength, &Packet->Payload[0], sizeof(UInt16));
	if (MessageLength >= MESSAGE_NEARBY_MAX_MESSAGE_LENGTH ||
		sizeof(UInt16) + MessageLength > Packet->PayloadLength) goto error;

	const Char* Text = (const Char*)&Packet->Payload[sizeof(UInt16)];
	UInt16 TextLength = MessageLength;
	if (TextLength >= 3 && (UInt8)Text[0] == 0xFE && (UInt8)Text[1] == 0xFE) {
		Text += 3;
		TextLength -= 3;
	}
	if (Server && Server->OnGMHandleChatCommand && TextLength > 0 && Text[0] == '!') {
		if (Server->OnGMHandleChatCommand(Server, Socket, Client, Connection, Runtime, Character, Text, TextLength)) {
			return;
		}
	}

	if (GMChatIsMuted(Client)) return;

	RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);

	S2C_DATA_MESSAGE_NEARBY* Notification = PacketInit(S2C_DATA_MESSAGE_NEARBY);
	Notification->Command = S2C_MESSAGE_NEARBY;
	Notification->CharacterIndex = Client->CharacterIndex;
	Notification->SenderNation = RTCharacterIsGM(Character) ? Character->Nation : 0;
	Notification->PayloadLength = Packet->PayloadLength;
	PacketAppendMemoryCopy(&Packet->Payload[0], Packet->PayloadLength);

	// The sender is included: receiver 0x14063387c shows the own message from this echo
	RTEntity Everyone = { 0 };
	return BroadcastVisibleToWorld(
		Server,
		World,
		Everyone,
		Character,
		Character->Movement.PositionCurrent.X,
		Character->Movement.PositionCurrent.Y,
		Notification
	);

error:
	return SocketDisconnect(Socket, Connection);
}
