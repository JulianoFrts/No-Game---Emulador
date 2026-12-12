-- Configuracao de Combo do Modo Batalha 3 por personagem (C2S 3155, EP42): payload de 21 bytes como o cliente envia
-- {u32 tecnica, u8 repeticao automatica, 3 x {4 bytes A/B, u8 ligado}, u8 especialidade}.
CREATE TABLE IF NOT EXISTS character_bm3_combo (
    character_id integer PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    config bytea NOT NULL CHECK (octet_length(config) = 21),
    updated_at timestamptz NOT NULL DEFAULT now()
);
GRANT SELECT, INSERT, UPDATE, DELETE ON character_bm3_combo TO cabal;
