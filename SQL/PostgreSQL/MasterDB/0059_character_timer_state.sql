-- Buffs, Aura/Modo de Batalha e resfriamentos de skill guardados na saida do canal (logout, troca de canal, selecao de
-- personagem) e devolvidos no login seguinte (WorldSvr/CharacterTimers.c, capturas oficiais 20261121-194604 e 20261121-201804).
-- data = formato v1 do CharacterTimersEncode: restantes em ms, que nao correm deslogado. A linha e apagada ao ser lida.
CREATE TABLE IF NOT EXISTS character_timer_state (
    character_id integer PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    data bytea NOT NULL CHECK (octet_length(data) BETWEEN 9 AND 8192),
    updated_at timestamptz NOT NULL DEFAULT now()
);
GRANT SELECT, INSERT, UPDATE, DELETE ON character_timer_state TO cabal;
