#pragma once

#include "Base.h"
#include "Context.h"

/* Juramentos (itens tipo 90, 91 e 129), usados em um membro do grupo que aceita o pedido. Duram 60 minutos ou o indice de duracao do
 * item. Sacrificio: o EXP de monstro vai para o outro. Protecao: quem usou recebe o dano do outro. Alma: o AXP vai para o outro.
 *
 * Pedido entre jogadores do cliente EP42 (0x1409D9488): 2092 pede -> 2093 no alvo -> 2096 aceita / 2098 recusa -> 2097/2099 em quem
 * pediu -> 2094 usa o item -> 2095 no alvo. 2100 cancela (2101 no alvo), 2102 tempo esgotado, 2103 fecha a janela, 2108 fim do efeito.
 * Quem usou e quem recebe guardam o vinculo; so vale enquanto os dois apontam um para o outro. */
enum {
    PARTY_OATH_SACRIFICE = 3,
    PARTY_OATH_PROTECTION = 4,
    PARTY_OATH_SOUL = 5,
};

/* Quem recebe o EXP (Sacrificio) ou AXP (Alma) de Client agora; NULL quando fica com ele. Exige o mesmo mapa e o outro vivo */
ClientContextRef PartyOathReceiver(ServerContextRef Server, ClientContextRef Client, Int32 Kind);

/* Para o log: por que PartyOathReceiver devolve NULL ("ok" quando vale) */
CString PartyOathReceiverState(ServerContextRef Server, ClientContextRef Client, Int32 Kind);

/* Runtime->OnDamageGuard: quem recebe o dano no lugar de Character (Protecao), ou NULL */
RTCharacterRef PartyOathDamageGuard(RTRuntimeRef Runtime, RTCharacterRef Character);

/* Soma o EXP do Sacrificio em quem recebe e avisa com o S2C 2113 */
Void PartyOathGiveExp(ServerContextRef Server, ClientContextRef Receiver, RTCharacterRef Character, UInt64 Exp);

/* S2C 2524: AP e AXP de quem ganhou sem atacar */
Void PartyOathSendAbilityExp(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character);

/* Um membro saiu ou foi expulso do grupo: encerra o que Client tinha com ele. Queda e relog nao encerram (PartyOathUpdate devolve) */
Void PartyOathMemberLeft(ServerContextRef Server, ClientContextRef Client, UInt32 MemberIndex);

/* Tempo do pedido, fim do efeito, volta de quem caiu e grupo desfeito */
Void PartyOathUpdate(ServerContextRef Server);
