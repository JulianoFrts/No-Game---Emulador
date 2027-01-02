BEGIN;

-- Recompensa da Nacao (WorldSvr/NationReward.c): vencedora da Missao de Guerra de domingo. Vale a linha mais nova ainda dentro do prazo;
-- winner_nation 0 = premio retirado.
CREATE TABLE IF NOT EXISTS public.nation_war_reward (
    id SERIAL PRIMARY KEY,
    winner_nation SMALLINT NOT NULL CHECK (winner_nation BETWEEN 0 AND 2),
    war_map_id INTEGER NOT NULL CHECK (war_map_id BETWEEN 1 AND 255),
    started_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    ends_at TIMESTAMPTZ NOT NULL,
    CHECK (ends_at > started_at)
);

GRANT SELECT, INSERT ON public.nation_war_reward TO cabal;
GRANT USAGE, SELECT ON SEQUENCE public.nation_war_reward_id_seq TO cabal;

COMMIT;
