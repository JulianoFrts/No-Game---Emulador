BEGIN;

-- Bingo CABALIDAYS (evento 1967): estado por personagem e por periodo semanal (WorldSvr/EventBingo.c).
-- completed_cells / claimed_cells: mascaras de 25 bits (bit = casa); claimed_lines: mascara das 13 linhas (bit 0 = cartela cheia).
CREATE TABLE IF NOT EXISTS public.event_bingo_state (
    character_id INTEGER NOT NULL REFERENCES public.characters(id) ON DELETE CASCADE,
    event_id INTEGER NOT NULL,
    period_no INTEGER NOT NULL CHECK (period_no BETWEEN 1 AND 64),
    completed_cells INTEGER NOT NULL DEFAULT 0 CHECK (completed_cells BETWEEN 0 AND 33554431),
    claimed_cells INTEGER NOT NULL DEFAULT 0 CHECK (claimed_cells BETWEEN 0 AND 33554431),
    claimed_lines INTEGER NOT NULL DEFAULT 0 CHECK (claimed_lines BETWEEN 0 AND 8191),
    progress BIGINT[] NOT NULL DEFAULT array_fill(0::bigint, ARRAY[25]),
    updated_at BIGINT NOT NULL DEFAULT floor(extract(epoch FROM statement_timestamp()))::bigint,
    PRIMARY KEY (character_id, event_id, period_no)
);

GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE public.event_bingo_state TO cabal;

COMMIT;
