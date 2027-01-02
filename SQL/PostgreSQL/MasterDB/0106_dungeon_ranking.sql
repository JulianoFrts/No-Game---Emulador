BEGIN;

-- Ranking de tempo de cada calabouco (WorldSvr/DungeonRanking.c): uma linha por partida concluida e uma por jogador dela.
-- As conclusoes antigas (dungeon_daily_completions) nao dizem se foram solo ou em grupo, entao nao entram.
CREATE TABLE IF NOT EXISTS public.dungeon_ranking_runs (
    id BIGSERIAL PRIMARY KEY,
    dungeon_id INTEGER NOT NULL CHECK (dungeon_id > 0),
    party BOOLEAN NOT NULL,
    elapsed_seconds INTEGER NOT NULL CHECK (elapsed_seconds > 0),
    leader_id INTEGER NOT NULL REFERENCES public.characters(id) ON DELETE CASCADE,
    finished_at TIMESTAMPTZ NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS dungeon_ranking_runs_time ON public.dungeon_ranking_runs (dungeon_id, party, elapsed_seconds);

-- Nivel e estilo de luta do jogador naquela partida
CREATE TABLE IF NOT EXISTS public.dungeon_ranking_members (
    run_id BIGINT NOT NULL REFERENCES public.dungeon_ranking_runs(id) ON DELETE CASCADE,
    character_id INTEGER NOT NULL REFERENCES public.characters(id) ON DELETE CASCADE,
    level SMALLINT NOT NULL,
    battle_style SMALLINT NOT NULL,
    PRIMARY KEY (run_id, character_id)
);

GRANT SELECT, INSERT ON public.dungeon_ranking_runs, public.dungeon_ranking_members TO cabal;
GRANT USAGE, SELECT ON SEQUENCE public.dungeon_ranking_runs_id_seq TO cabal;

COMMIT;
