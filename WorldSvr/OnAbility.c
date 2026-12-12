#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "AbilityState.h"
#include <openssl/rand.h>

/* Habilidade da Alma (Essencia, Combinado, Karma): RuntimeLib/Ability.c. Cada mudanca e gravada na hora em character_soul_ability. */

/* Karma (aba 3): o cliente so libera com nivel >= MaxLevel do S2C 464 (sub_14064223C; msg 1283 "Runa de Karma sera desbloqueado
   apos o nivel de personagem {0}" com o mesmo valor, dword_141560318) */
static Bool KarmaLocked(ServerContextRef Server, RTCharacterRef Character, UInt32 Type) {
	return Type == RUNTIME_SOUL_ABILITY_KARMA &&
		Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < (Int32)Server->Config->Environment.MaxLevel;
}

static UInt16 MaterialCount(UInt32 Length, UInt32 Header) {
    if (Length <= Header) return 0;
    return (UInt16)MIN((Length - Header) / 2, RUNTIME_SOUL_ABILITY_MAX_MATERIALS);
}

CLIENT_PROCEDURE_BINDING(ADD_PASSIVE_ABILITY) {
	if (!Client || !Character || Packet->Signature.Length < sizeof(*Packet)) goto error;

	S2C_DATA_ADD_PASSIVE_ABILITY* Response = PacketInit(S2C_DATA_ADD_PASSIVE_ABILITY);
	Response->Command = S2C_ADD_PASSIVE_ABILITY;
	Int32 AbilityID = 0, AP = 0;
	const char* Reason = "";
	UInt16 Materials = MaterialCount(Packet->Signature.Length, sizeof(*Packet));
	if (KarmaLocked(Server, Character, Packet->Type)) Reason = "karma_level";
	else if (RTCharacterSoulAbilityLearn(Runtime, Character, (Int32)Packet->Type, Packet->InventorySlotIndex, Materials, Packet->MaterialSlots,
		&AbilityID, &AP, &Reason)) {
		AbilityStateSave(Client->CharacterDatabaseID, &Character->SoulAbilityInfo);
		Response->Result = 1;
		LogMessageFormat(LOG_LEVEL_CONNECTION, "SOUL ABILITY learn: character=%d type=%u ability=%d ap=%d remaining_ap=%u",
			Client->CharacterDatabaseID, Packet->Type, AbilityID, AP, (UInt32)Character->Info.Ability.Point);
	} else {
		LogMessageFormat(LOG_LEVEL_ERROR, "SOUL ABILITY learn refused: character=%d type=%u slot=%u materials=%u reason=%s ap=%u",
			Client->CharacterDatabaseID, Packet->Type, (UInt32)Packet->InventorySlotIndex, (UInt32)Materials, Reason, (UInt32)Character->Info.Ability.Point);
	}
	return SocketSend(Socket, Connection, Response);

error:
	return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(UPGRADE_PASSIVE_ABILITY) {
	if (!Client || !Character || Packet->Signature.Length < sizeof(*Packet)) goto error;

	S2C_DATA_UPGRADE_PASSIVE_ABILITY* Response = PacketInit(S2C_DATA_UPGRADE_PASSIVE_ABILITY);
	Response->Command = S2C_UPGRADE_PASSIVE_ABILITY;
	Int32 AP = 0;
	const char* Reason = "";
	UInt16 Materials = MaterialCount(Packet->Signature.Length, sizeof(*Packet));
	if (KarmaLocked(Server, Character, Packet->Type)) Reason = "karma_level";
	else if (RTCharacterSoulAbilityUpgrade(Runtime, Character, (Int32)Packet->Type, Packet->AbilityID, Materials, Packet->MaterialSlots, &AP, &Reason)) {
		AbilityStateSave(Client->CharacterDatabaseID, &Character->SoulAbilityInfo);
		Response->Result = 1;
		LogMessageFormat(LOG_LEVEL_CONNECTION, "SOUL ABILITY upgrade: character=%d type=%u ability=%u ap=%d remaining_ap=%u",
			Client->CharacterDatabaseID, Packet->Type, Packet->AbilityID, AP, (UInt32)Character->Info.Ability.Point);
	} else {
		LogMessageFormat(LOG_LEVEL_ERROR, "SOUL ABILITY upgrade refused: character=%d type=%u ability=%u materials=%u reason=%s ap=%u",
			Client->CharacterDatabaseID, Packet->Type, Packet->AbilityID, (UInt32)Materials, Reason, (UInt32)Character->Info.Ability.Point);
	}
	return SocketSend(Socket, Connection, Response);

error:
	return SocketDisconnect(Socket, Connection);
}

static Bool CraftDraw(Void* Context, UInt32 Bound, UInt32* Ticket) {
	(void)Context;
	if (!Bound) return false;
	UInt32 Word, Threshold = (UInt32)(0u - Bound) % Bound;
	do { if (RAND_bytes((unsigned char*)&Word, sizeof(Word)) != 1) return false; } while (Word < Threshold);
	*Ticket = Word % Bound;
	return true;
}

/* Criar Runa Suprema (1063): grava o inventario logo (materiais, Alz e o item criado) */
CLIENT_PROCEDURE_BINDING(CRAFT_BLENDED_ABILITY) {
	if (!Client || !Character || Packet->Signature.Length < sizeof(*Packet)) goto error;

	S2C_DATA_CRAFT_BLENDED_ABILITY* Response = PacketInit(S2C_DATA_CRAFT_BLENDED_ABILITY);
	Response->Command = S2C_CRAFT_BLENDED_ABILITY;
	UInt32 ResultItem = 0;
	const char* Reason = "";
	UInt16 Materials = MaterialCount(Packet->Signature.Length, sizeof(*Packet));
	if (RTCharacterSoulAbilityCraft(Runtime, Character, (Int32)Packet->RecipeID, Packet->ResultSlotIndex, Materials, Packet->MaterialSlots,
		CraftDraw, NULL, &ResultItem, &Reason)) {
		Response->ResultItemID = ResultItem;
		LogMessageFormat(LOG_LEVEL_CONNECTION, "BLENDED craft: character=%d recipe=%u result=%u alz=%llu",
			Client->CharacterDatabaseID, (UInt32)Packet->RecipeID, ResultItem,
			(unsigned long long)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ]);
	} else {
		LogMessageFormat(LOG_LEVEL_ERROR, "BLENDED craft refused: character=%d recipe=%u slot=%u materials=%u reason=%s",
			Client->CharacterDatabaseID, (UInt32)Packet->RecipeID, (UInt32)Packet->ResultSlotIndex, (UInt32)Materials, Reason);
	}
	return SocketSend(Socket, Connection, Response);

error:
	return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(REMOVE_PASSIVE_ABILITY) {
	if (!Client || !Character || Packet->Signature.Length < sizeof(*Packet)) goto error;

	S2C_DATA_REMOVE_PASSIVE_ABILITY* Response = PacketInit(S2C_DATA_REMOVE_PASSIVE_ABILITY);
	Response->Command = S2C_REMOVE_PASSIVE_ABILITY;
	if (RTCharacterSoulAbilityRemove(Runtime, Character, (Int32)Packet->Type, Packet->AbilityID)) {
		AbilityStateSave(Client->CharacterDatabaseID, &Character->SoulAbilityInfo);
		Response->Result = 1;
	}
	LogMessageFormat(Response->Result ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR, "SOUL ABILITY remove: character=%d type=%u ability=%u result=%u",
		Client->CharacterDatabaseID, Packet->Type, Packet->AbilityID, Response->Result);
	return SocketSend(Socket, Connection, Response);

error:
	return SocketDisconnect(Socket, Connection);
}
