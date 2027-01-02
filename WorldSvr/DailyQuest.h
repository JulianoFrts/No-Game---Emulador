#pragma once

#include "Base.h"
#include "Context.h"

/* Quests diarias (tipos 9 a 12 do quest.enc). O cliente EP42 (0x140A69DA4) libera a quest enquanto as entregas do dia forem menores que
 * o dailycount e nao a marca como concluida: na entrega so soma 1 (0x140A59E88). No login ele recebe as entregas do dia (S2C 142,
 * contador +0x18D3 e registros logo depois dos mercenarios) e o S2C 2072 zera a lista na virada do dia. */

/* Le as entregas do dia; chamar no login antes de DailyQuestAppendInitialize */
Bool DailyQuestLoad(ClientContextRef Client, Int32 CharacterID);

/* Tira a marca de concluida que versoes antigas do servidor gravavam nas diarias (com ela o cliente nao oferece mais a quest) */
Void DailyQuestClearFlags(RTRuntimeRef Runtime, struct _RTCharacterQuestFlagInfo* Flags);

/* Acrescenta os registros (quest | entregas << 12) ao pacote em montagem e devolve quantos foram */
UInt32 DailyQuestAppendInitialize(ClientContextRef Client);

/* true quando nao e diaria, ou quando ainda pode ser feita hoje e nao esta em andamento */
Bool DailyQuestCanBegin(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character, Int32 QuestID);

/* Quest entregue: conta e grava quando for diaria */
Void DailyQuestOnClear(ClientContextRef Client, RTQuestDataRef Quest);

/* Virada do dia (10:00 de Brasilia) para quem esta no mundo */
Void DailyQuestUpdate(ServerContextRef Server);
