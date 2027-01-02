#pragma once

#include "Base.h"
#include "Server.h"

/* Grava a partida concluida, uma vez por instancia, com os jogadores que estao nela. Solo = so um jogador participou. */
Void DungeonRankingOnComplete(ServerContextRef Server, ClientContextRef Client, RTWorldRef World, Int32 ElapsedSeconds);
