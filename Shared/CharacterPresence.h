#pragma once

/* O personagem esta no jogo e veio deste endereco? $1 = personagem, $2 = IP da conexao. Uma linha = sim.
 * O minuto depois da saida e para a troca de canal: o cliente abre o chat novo antes de entrar no canal novo. */
#define CHARACTER_PRESENCE_CHECK_SQL \
    "SELECT 1 FROM character_presence WHERE character_id = $1::int AND session_ip = $2::text " \
    "AND (left_at IS NULL OR left_at > now() - interval '60 seconds')"
