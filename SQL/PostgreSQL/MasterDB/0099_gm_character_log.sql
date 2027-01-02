BEGIN;

-- Registro do que um GM muda no personagem: nivel, Alz, Gems e pontos (WorldSvr/GMCharacter.c). Gravado antes da mudanca.
CREATE TABLE IF NOT EXISTS public.gm_character_log (
    id BIGSERIAL PRIMARY KEY,
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    gm_account_id INTEGER NOT NULL,
    gm_character_id INTEGER NOT NULL,
    target_account_id INTEGER NOT NULL,
    target_character_id INTEGER NOT NULL,
    field TEXT NOT NULL,
    value_before NUMERIC(20, 0) NOT NULL,
    value_after NUMERIC(20, 0) NOT NULL
);

CREATE INDEX IF NOT EXISTS gm_character_log_target_idx ON public.gm_character_log (target_character_id, id);

-- So inserir e ler: o servidor nao apaga nem altera o registro
GRANT SELECT, INSERT ON public.gm_character_log TO cabal;
GRANT USAGE, SELECT ON SEQUENCE public.gm_character_log_id_seq TO cabal;

COMMIT;
