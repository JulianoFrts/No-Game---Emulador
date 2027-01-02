#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"

CLIENT_PROCEDURE_BINDING(CHANGE_CHARACTER_SKILL_LEVEL) {
	if (!Character) goto error;

	Bool Success = RTCharacterChangeSkillLevel(
		Runtime,
		Character,
		Packet->SkillIndex,
		Packet->SlotIndex,
		Packet->CurrentSkillLevel,
		Packet->TargetSkillLevel
	);
	if (!Success) {
		/* Recusa nao derruba o jogador: a resposta nao tem campo de erro, entao fica so o registro */
		LogMessageFormat(LOG_LEVEL_ERROR,
			"SKILL level change refused: character=%d skill=%d slot=%d from=%d to=%d rank=%d level=%d points=%d",
			Client->CharacterDatabaseID, (Int32)Packet->SkillIndex, (Int32)Packet->SlotIndex, (Int32)Packet->CurrentSkillLevel,
			(Int32)Packet->TargetSkillLevel, (Int32)Character->Info.Skill.Rank, (Int32)Character->Info.Skill.Level,
			(Int32)Character->Info.Skill.Point);
		return;
	}

	S2C_DATA_CHANGE_CHARACTER_SKILL_LEVEL* Response = PacketInit(S2C_DATA_CHANGE_CHARACTER_SKILL_LEVEL);
    Response->Command = S2C_CHANGE_CHARACTER_SKILL_LEVEL;
	return SocketSend(Socket, Connection, Response);

error:
	return SocketDisconnect(Socket, Connection);
}
