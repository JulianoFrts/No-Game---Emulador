#pragma once

#include "Context.h"

/* Link Estelar automatico. O jogador escolhe ate 3 options, o link minimo (Desejo..Vacuo) e quanto gastar com !estelar e clica em
 * Impressao; o servidor repete o sorteio naquele slot ate cair uma das options no link minimo ou melhor, ou ate o limite. Cada
 * tentativa usa o sorteio e a gravacao da Impressao normal; o cliente recebe uma unica resposta 2936, no fim. */
Void StellarAutoRegister(ServerContextRef Server);
Void StellarAutoUpdate(ServerContextRef Server);

/* Sorteio sem vies em [0, Bound) (OnStellar.c) */
Bool StellarRandomDraw(Void* Context, UInt32 Bound, UInt32* Ticket);
