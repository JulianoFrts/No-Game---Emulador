#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "IPCCommands.h"
#include "IPCProtocol.h"

/* Recusas de movimento ficavam em WARNING, que o modo "errors-connections" dos canais nao mostra: a dessincronia que gera
   "Miss" nos mobs nao aparecia no log. Agora em CONNECTION, no maximo uma por segundo. */
static Bool MovementLogAllowed(Void) {
	static Timestamp Last = 0;
	Timestamp Now = GetMonotonicMilliseconds();
	if (Now - Last < 1000) return false;
	Last = Now; return true;
}

// Stops and turns can arrive after the server has already ended the walk.
#define MOVEMENT_UPDATE_REFUSED() \
	do { \
		if (!Character->Movement.IsMoving && !Character->Movement.IsDeadReckoning) return; \
		if (MovementLogAllowed()) LogMessageFormat( \
			LOG_LEVEL_CONNECTION, \
			"%s update ignored: begin=(%d,%d) current=(%d,%d) end=(%d,%d) moving=%d world=%d", \
			__func__, \
			(Int32)Character->Movement.PositionBegin.X, \
			(Int32)Character->Movement.PositionBegin.Y, \
			(Int32)Character->Movement.PositionCurrent.X, \
			(Int32)Character->Movement.PositionCurrent.Y, \
			(Int32)Character->Movement.PositionEnd.X, \
			(Int32)Character->Movement.PositionEnd.Y, \
			(Int32)Character->Movement.IsMoving, \
			Character->Info.Position.WorldID \
		); \
		return; \
	} while (0)

static Bool IsStationaryMove(RTCharacterRef Character, Int32 X, Int32 Y,
    Int32 CurrentX, Int32 CurrentY, Int32 EndX, Int32 EndY) {
    return X == CurrentX && Y == CurrentY && X == EndX && Y == EndY &&
        X == Character->Movement.PositionCurrent.X && Y == Character->Movement.PositionCurrent.Y;
}

CLIENT_PROCEDURE_BINDING(MOVEMENT_BEGIN) {
	if (!Character) goto error;
	if (Packet->WorldID != Character->Info.Position.WorldID ||
		IsStationaryMove(Character, Packet->PositionBegin.X, Packet->PositionBegin.Y,
			Packet->PositionCurrent.X, Packet->PositionCurrent.Y, Packet->PositionEnd.X, Packet->PositionEnd.Y)) {
		LogMessageFormat(LOG_LEVEL_CONNECTION,
			"MOVEMENT_BEGIN ignored: account=%d character=%d world=%u requested_world=%u reason=%s",
			Client->Account.AccountID, Client->CharacterDatabaseID, (UInt32)Character->Info.Position.WorldID,
			(UInt32)Packet->WorldID, Packet->WorldID != Character->Info.Position.WorldID ? "stale_world" : "stationary");
		return;
	}
	
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);

	Bool Success = RTCharacterMovementBegin(
		Runtime,
		Character,
		Packet->WorldID,
		Packet->PositionBegin.X,
		Packet->PositionBegin.Y,
		Packet->PositionCurrent.X,
		Packet->PositionCurrent.Y,
		Packet->PositionEnd.X,
		Packet->PositionEnd.Y
	);
	/* Posicao do servidor presa (atualizacao recusada antes): ressincroniza pelo inicio pedido e tenta de novo */
	if (!Success && RTCharacterResyncPosition(Runtime, Character, Packet->PositionBegin.X, Packet->PositionBegin.Y)) {
		Success = RTCharacterMovementBegin(Runtime, Character, Packet->WorldID, Packet->PositionBegin.X, Packet->PositionBegin.Y,
			Packet->PositionCurrent.X, Packet->PositionCurrent.Y, Packet->PositionEnd.X, Packet->PositionEnd.Y);
	}
	if (!Success) {
		LogMessageFormat(LOG_LEVEL_CONNECTION,
			"MOVEMENT_BEGIN rejected softly: account=%d character=%d connection=%d request_world=%u request_begin=(%d,%d) request_current=(%d,%d) request_end=(%d,%d) server_world=%d server_current=(%d,%d) moving=%d action=correct_position",
			Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID, (UInt32)Packet->WorldID,
			(Int32)Packet->PositionBegin.X, (Int32)Packet->PositionBegin.Y,
			(Int32)Packet->PositionCurrent.X, (Int32)Packet->PositionCurrent.Y,
			(Int32)Packet->PositionEnd.X, (Int32)Packet->PositionEnd.Y,
			Character->Info.Position.WorldID, (Int32)Character->Movement.PositionCurrent.X,
			(Int32)Character->Movement.PositionCurrent.Y, (Int32)Character->Movement.IsMoving);
		S2C_DATA_MOVEMENT_END* Correction = PacketInit(S2C_DATA_MOVEMENT_END);
		Correction->Command = S2C_MOVEMENT_END;
		Correction->CharacterIndex = Client->CharacterIndex;
		Correction->Position.X = Character->Movement.PositionCurrent.X;
		Correction->Position.Y = Character->Movement.PositionCurrent.Y;
		return SocketSend(Socket, Connection, Correction);
	}

	S2C_DATA_MOVEMENT_BEGIN* Notification = PacketInit(S2C_DATA_MOVEMENT_BEGIN);
	Notification->Command = S2C_MOVEMENT_BEGIN;
	Notification->CharacterIndex = Client->CharacterIndex;
	Notification->TickCount = Character->Movement.TickCount;
	Notification->PositionBegin.X = Packet->PositionBegin.X;
	Notification->PositionBegin.Y = Packet->PositionBegin.Y;
	Notification->PositionEnd.X = Packet->PositionEnd.X;
	Notification->PositionEnd.Y = Packet->PositionEnd.Y;

	return BroadcastVisibleToWorld(
		Server,
		World,
		Client->CharacterEntity,
		Character,
		Character->Movement.PositionCurrent.X,
		Character->Movement.PositionCurrent.Y,
		Notification
	);

error:
	return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(MOVEMENT_END) {
	if (!Character) goto error;

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);

	Bool Success = RTCharacterMovementEnd(
		Runtime,
		Character,
		Packet->Position.X,
		Packet->Position.Y
	);
	if (!Success) MOVEMENT_UPDATE_REFUSED();

	S2C_DATA_MOVEMENT_END* Notification = PacketInit(S2C_DATA_MOVEMENT_END);
	Notification->Command = S2C_MOVEMENT_END;
	Notification->CharacterIndex = Client->CharacterIndex;
	Notification->Position.X = Packet->Position.X;
	Notification->Position.Y = Packet->Position.Y;

	LogMessageFormat(
		LOG_LEVEL_INFO,
		"(%d, %d)",
		Character->Movement.PositionCurrent.X,
		Character->Movement.PositionCurrent.Y
	);

	return BroadcastVisibleToWorld(
		Server,
		World,
		Client->CharacterEntity,
		Character,
		Character->Movement.PositionCurrent.X,
		Character->Movement.PositionCurrent.Y,
		Notification
	);

error:
	return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(MOVEMENT_CHANGE) {
	if (!Character) goto error;

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);

	/* O cliente EP42 manda WorldID 0 no C2S 192 (no 190 vem o mapa). Comparar com o mapa recusava toda mudanca de direcao pelo
	   mouse: o servidor parava o personagem e quem estava em volta nao recebia o S2C 212 (30/12: 1068 recebidos, 0 enviados). */
	const Int32 WorldID = Packet->WorldID ? (Int32)Packet->WorldID : (Int32)Character->Info.Position.WorldID;

	Bool Success = RTCharacterMovementChange(
		Runtime,
		Character,
		WorldID,
		Packet->PositionBegin.X,
		Packet->PositionBegin.Y,
		Packet->PositionCurrent.X,
		Packet->PositionCurrent.Y,
		Packet->PositionEnd.X,
		Packet->PositionEnd.Y
	);
	/* Mudanca recusada (ex.: moto mais rapida que a estimativa): ressincroniza pelo inicio e recomeca o trecho */
	if (!Success && WorldID == (Int32)Character->Info.Position.WorldID &&
		RTCharacterResyncPosition(Runtime, Character, Packet->PositionBegin.X, Packet->PositionBegin.Y)) {
		Success = RTCharacterMovementBegin(Runtime, Character, WorldID, Packet->PositionBegin.X, Packet->PositionBegin.Y,
			Packet->PositionCurrent.X, Packet->PositionCurrent.Y, Packet->PositionEnd.X, Packet->PositionEnd.Y);
	}
	if (!Success) MOVEMENT_UPDATE_REFUSED();

	S2C_DATA_MOVEMENT_CHANGE* Notification = PacketInit(S2C_DATA_MOVEMENT_CHANGE);
	Notification->Command = S2C_MOVEMENT_CHANGE;
	Notification->CharacterIndex = Client->CharacterIndex;
	Notification->TickCount = Character->Movement.TickCount;
	Notification->PositionBegin.X = Packet->PositionBegin.X;
	Notification->PositionBegin.Y = Packet->PositionBegin.Y;
	Notification->PositionEnd.X = Packet->PositionEnd.X;
	Notification->PositionEnd.Y = Packet->PositionEnd.Y;

	return BroadcastVisibleToWorld(
		Server,
		World,
		Client->CharacterEntity,
		Character,
		Character->Movement.PositionCurrent.X,
		Character->Movement.PositionCurrent.Y,
		Notification
	);

error:
	return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(MOVEMENT_WAYPOINTS) {
	if (!Character) goto error;

	if (!Character->Movement.IsMoving && !Character->Movement.IsDeadReckoning) return;

	Bool Success = RTCharacterMovementChangeWaypoints(
		Runtime,
		Character,
		Packet->PositionCurrent.X,
		Packet->PositionCurrent.Y,
		Packet->PositionNext.X,
		Packet->PositionNext.Y
	);
	if (!Success && MovementLogAllowed()) {
		LogMessageFormat(LOG_LEVEL_CONNECTION, "MOVEMENT_WAYPOINTS refused: current=(%d,%d) next=(%d,%d) server=(%d,%d) moving=%d dead_reckoning=%d",
			(Int32)Packet->PositionCurrent.X, (Int32)Packet->PositionCurrent.Y, (Int32)Packet->PositionNext.X, (Int32)Packet->PositionNext.Y,
			(Int32)Character->Movement.PositionCurrent.X, (Int32)Character->Movement.PositionCurrent.Y,
			(Int32)Character->Movement.IsMoving, (Int32)Character->Movement.IsDeadReckoning);
	}
	return;

error:
	return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(MOVEMENT_TILE_POSITION) {
	if (!Character) goto error;

	if (!Character->Movement.IsMoving && !Character->Movement.IsDeadReckoning) return;

	Bool Success = RTCharacterMovementChangePosition(
		Runtime,
		Character,
		Packet->PositionNext.X,
		Packet->PositionNext.Y
	);
	if (!Success && MovementLogAllowed()) {
		LogMessageFormat(LOG_LEVEL_CONNECTION, "MOVEMENT_TILE_POSITION refused: tile=(%d,%d) server=(%d,%d) moving=%d dead_reckoning=%d",
			(Int32)Packet->PositionNext.X, (Int32)Packet->PositionNext.Y,
			(Int32)Character->Movement.PositionCurrent.X, (Int32)Character->Movement.PositionCurrent.Y,
			(Int32)Character->Movement.IsMoving, (Int32)Character->Movement.IsDeadReckoning);
	}
	return;

error:
	return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(CHANGE_DIRECTION) {
	if (!Character) goto error;

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);

	S2C_DATA_CHANGE_DIRECTION* Notification = PacketInit(S2C_DATA_CHANGE_DIRECTION);
	Notification->Command = S2C_CHANGE_DIRECTION;
	Notification->CharacterIndex = Client->CharacterIndex;
	Notification->Direction = Packet->Direction;

	return BroadcastVisibleToWorld(
		Server,
		World,
		Client->CharacterEntity,
		Character,
		Character->Movement.PositionCurrent.X,
		Character->Movement.PositionCurrent.Y,
		Notification
	);

error:
	return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(KEY_MOVEMENT_BEGIN) {
	if (!Character) goto error;
	if (IsStationaryMove(Character, Packet->PositionStartX, Packet->PositionStartY,
		Packet->PositionCurrentX, Packet->PositionCurrentY, Packet->PositionEndX, Packet->PositionEndY)) return;

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);

	Bool Success = RTCharacterMovementBegin(
		Runtime,
		Character,
		Character->Info.Position.WorldID,
		(Int32)Packet->PositionStartX,
		(Int32)Packet->PositionStartY,
		(Int32)Packet->PositionCurrentX,
		(Int32)Packet->PositionCurrentY,
		(Int32)Packet->PositionEndX,
		(Int32)Packet->PositionEndY
	);
	if (!Success) {
		LogMessageFormat(LOG_LEVEL_WARNING,
			"KEY_MOVEMENT_BEGIN rejected softly: account=%d character=%d connection=%d request_start=(%.2f,%.2f) request_current=(%.2f,%.2f) request_end=(%.2f,%.2f) server_world=%d server_current=(%d,%d) moving=%d action=correct_position",
			Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID,
			Packet->PositionStartX, Packet->PositionStartY, Packet->PositionCurrentX, Packet->PositionCurrentY,
			Packet->PositionEndX, Packet->PositionEndY, Character->Info.Position.WorldID,
			(Int32)Character->Movement.PositionCurrent.X, (Int32)Character->Movement.PositionCurrent.Y,
			(Int32)Character->Movement.IsMoving);
		S2C_DATA_KEY_MOVEMENT_END* Correction = PacketInit(S2C_DATA_KEY_MOVEMENT_END);
		Correction->Command = S2C_KEY_MOVEMENT_END;
		Correction->CharacterIndex = Client->CharacterIndex;
		Correction->PositionCurrentX = (Float32)Character->Movement.PositionCurrent.X;
		Correction->PositionCurrentY = (Float32)Character->Movement.PositionCurrent.Y;
		return SocketSend(Socket, Connection, Correction);
	}

	S2C_DATA_KEY_MOVEMENT_BEGIN* Notification = PacketInit(S2C_DATA_KEY_MOVEMENT_BEGIN);
	Notification->Command = S2C_KEY_MOVEMENT_BEGIN;
	Notification->CharacterIndex = Client->CharacterIndex;
	Notification->TickCount = Character->Movement.TickCount;
	Notification->PositionStartX = Packet->PositionStartX;
	Notification->PositionStartY = Packet->PositionStartY;
	Notification->PositionEndX = Packet->PositionEndX;
	Notification->PositionEndY = Packet->PositionEndY;
	Notification->Direction = Packet->Direction;

	return BroadcastVisibleToWorld(
		Server,
		World,
		Client->CharacterEntity,
		Character,
		Character->Movement.PositionCurrent.X,
		Character->Movement.PositionCurrent.Y,
		Notification
	);

error:
	return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(KEY_MOVEMENT_END) {
	if (!Character) goto error;

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);

	Bool Success = RTCharacterMovementEnd(
		Runtime,
		Character,
		(Int32)Packet->PositionCurrentX,
		(Int32)Packet->PositionCurrentY
	);
	if (!Success) MOVEMENT_UPDATE_REFUSED();

	S2C_DATA_KEY_MOVEMENT_END* Notification = PacketInit(S2C_DATA_KEY_MOVEMENT_END);
	Notification->Command = S2C_KEY_MOVEMENT_END;
	Notification->CharacterIndex = Client->CharacterIndex;
	Notification->PositionCurrentX = Packet->PositionCurrentX;
	Notification->PositionCurrentY = Packet->PositionCurrentY;

	LogMessageFormat(
		LOG_LEVEL_INFO,
		"(%d, %d)",
		Character->Movement.PositionCurrent.X,
		Character->Movement.PositionCurrent.Y
	);

	return BroadcastVisibleToWorld(
		Server,
		World,
		Client->CharacterEntity,
		Character,
		Character->Movement.PositionCurrent.X,
		Character->Movement.PositionCurrent.Y,
		Notification
	);

error:
	return SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(KEY_MOVEMENT_CHANGE) {
	if (!Character) goto error;

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);

	Bool Success = RTCharacterMovementChange(
		Runtime,
		Character,
		Character->Info.Position.WorldID,
		(Int32)Packet->PositionStartX,
		(Int32)Packet->PositionStartY,
		(Int32)Packet->PositionCurrentX,
		(Int32)Packet->PositionCurrentY,
		(Int32)Packet->PositionEndX,
		(Int32)Packet->PositionEndY
	);
	if (!Success) MOVEMENT_UPDATE_REFUSED();

	S2C_DATA_KEY_MOVEMENT_CHANGE* Notification = PacketInit(S2C_DATA_KEY_MOVEMENT_CHANGE);
	Notification->Command = S2C_KEY_MOVEMENT_CHANGE;
	Notification->CharacterIndex = Client->CharacterIndex;
	Notification->TickCount = Character->Movement.TickCount;
	Notification->PositionStartX = Packet->PositionStartX;
	Notification->PositionStartY = Packet->PositionStartY;
	Notification->PositionEndX = Packet->PositionEndX;
	Notification->PositionEndY = Packet->PositionEndY;
	Notification->Direction = Packet->Direction;

	return BroadcastVisibleToWorld(
		Server,
		World,
		Client->CharacterEntity,
		Character,
		Character->Movement.PositionCurrent.X,
		Character->Movement.PositionCurrent.Y,
		Notification
	);

error:
	return SocketDisconnect(Socket, Connection);
}
