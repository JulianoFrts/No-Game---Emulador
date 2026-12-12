#pragma once
#include "Mercenary.h"

/* Intimidade (Bonding) EP42: new_assistant.enc Familiarity/Familiarity_Reward; cliente 0x1405413xx carrega {familiarity, exp_max,
 * reward_index} e mostra EXP/exp_max do grau atual com a recompensa desse grau (0x140541BD4, 0x1406E9xxx). Mr. Wormy: 10 s invocado
 * = 1 EXP no grupo do mercenario; 5 graus; o efeito vale mesmo sem invocacao. A EXP zera ao subir de grau; grau 5 (exp_max 0) para. */
#define RUNTIME_MERCENARY_FAMILIARITY_TICK_MS 10000
#define RUNTIME_MERCENARY_FAMILIARITY_MAX_GRADE 5

/* Conta os ticks inteiros de 10 s desde Active->FamiliarityLastAt (ou da invocacao mais antiga) ate Now. Cada grupo ganha 1 EXP por tick
 * em que tinha pelo menos um mercenario invocado neste mundo do inicio ao fim do tick (invocacoes do mesmo grupo contam uma vez).
 * Puro: escreve Change->State/Change->Active. Falso se Now voltar no tempo ou o estado for invalido. */
Bool RTMercenaryPrepareFamiliarity(RTRuntimeDataContextRef Data,const struct _RTMercenaryInfo* State,
    const struct _RTMercenaryActiveInfo* Active,RTWorldRef World,Timestamp Now,struct _RTMercenaryChange* Change,Bool* Changed);
/* Soma a recompensa do grau atual de cada grupo (Familiarity_Reward pelo reward_index), com ou sem invocacao */
Void RTMercenaryApplyFamiliarityAttributes(RTRuntimeDataContextRef Data,const struct _RTMercenaryInfo* State,Int32* Values);
