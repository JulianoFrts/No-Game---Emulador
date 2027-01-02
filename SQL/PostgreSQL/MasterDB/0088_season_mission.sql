-- Missao de Temporada (S2C 3120-3126): estado por personagem e temporada.
-- As missoes, os alvos e os premios ficam em ServerData/season_mission.xml; aqui so o que muda por personagem.
BEGIN;

-- claimed: um bit por premio da temporada (0-3 gratis, 4-7 premium)
CREATE TABLE IF NOT EXISTS public.season_mission_state (
    character_id INTEGER NOT NULL REFERENCES public.characters(id) ON DELETE CASCADE,
    season_id INTEGER NOT NULL CHECK (season_id > 0),
    premium BOOLEAN NOT NULL DEFAULT FALSE,
    claimed SMALLINT NOT NULL DEFAULT 0 CHECK (claimed BETWEEN 0 AND 255),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    PRIMARY KEY (character_id, season_id)
);

-- claimed: um bit por premio da missao (0 gratis, 1-2 premium)
CREATE TABLE IF NOT EXISTS public.season_mission_progress (
    character_id INTEGER NOT NULL REFERENCES public.characters(id) ON DELETE CASCADE,
    season_id INTEGER NOT NULL CHECK (season_id > 0),
    mission_id INTEGER NOT NULL CHECK (mission_id > 0),
    value INTEGER NOT NULL DEFAULT 0 CHECK (value >= 0),
    claimed SMALLINT NOT NULL DEFAULT 0 CHECK (claimed BETWEEN 0 AND 7),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    PRIMARY KEY (character_id, season_id, mission_id)
);

GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE public.season_mission_state TO cabal;
GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE public.season_mission_progress TO cabal;

COMMIT;
