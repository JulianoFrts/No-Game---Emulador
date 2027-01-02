BEGIN;

-- EventPass ("Passe de Batalha", EventPass EP42): estado por personagem e por temporada (WorldSvr/EventPass.c).
-- season_key = Times[0] original da temporada no blob S2C 2999 (ServerData/eventpass/s2c-2999.bin), ou seja, a data de
-- inicio oficial no arquivo: o AutoShift desloca as datas so em memoria no envio/validacao e nao muda a chave do banco.
CREATE TABLE IF NOT EXISTS public.event_pass_state (
    character_id INTEGER NOT NULL REFERENCES public.characters(id) ON DELETE CASCADE,
    event_pass_id INTEGER NOT NULL CHECK (event_pass_id BETWEEN 0 AND 255),
    season_key BIGINT NOT NULL CHECK (season_key > 0),
    level INTEGER NOT NULL DEFAULT 0 CHECK (level BETWEEN 0 AND 65535),
    point INTEGER NOT NULL DEFAULT 0 CHECK (point BETWEEN 0 AND 65535),
    purchased_point INTEGER NOT NULL DEFAULT 0 CHECK (purchased_point BETWEEN 0 AND 65535),
    premium BOOLEAN NOT NULL DEFAULT FALSE,
    updated_at BIGINT NOT NULL DEFAULT floor(extract(epoch FROM statement_timestamp()))::bigint,
    PRIMARY KEY (character_id, event_pass_id, season_key)
);

-- Progresso das missoes por personagem/temporada; so guarda progresso > 0 (WorldSvr/EventPass.c).
CREATE TABLE IF NOT EXISTS public.event_pass_mission (
    character_id INTEGER NOT NULL REFERENCES public.characters(id) ON DELETE CASCADE,
    event_pass_id INTEGER NOT NULL CHECK (event_pass_id BETWEEN 0 AND 255),
    season_key BIGINT NOT NULL CHECK (season_key > 0),
    mission_group INTEGER NOT NULL CHECK (mission_group > 0),
    mission_index INTEGER NOT NULL CHECK (mission_index > 0),
    progress BIGINT NOT NULL DEFAULT 0 CHECK (progress BETWEEN 0 AND 4294967295),
    updated_at BIGINT NOT NULL DEFAULT floor(extract(epoch FROM statement_timestamp()))::bigint,
    PRIMARY KEY (character_id, event_pass_id, season_key, mission_group, mission_index)
);

-- Resgates ja entregues (nivel/faixa). A linha e reservada antes de entregar o item no inventario e removida se a entrega
-- falhar; o S2C 2998 devolve Result = 1 (GENERIC) quando a chave ja existe.
CREATE TABLE IF NOT EXISTS public.event_pass_claim (
    character_id INTEGER NOT NULL REFERENCES public.characters(id) ON DELETE CASCADE,
    event_pass_id INTEGER NOT NULL CHECK (event_pass_id BETWEEN 0 AND 255),
    season_key BIGINT NOT NULL CHECK (season_key > 0),
    grade INTEGER NOT NULL CHECK (grade BETWEEN 1 AND 65535),
    track INTEGER NOT NULL CHECK (track BETWEEN 0 AND 1),
    claimed_at BIGINT NOT NULL DEFAULT floor(extract(epoch FROM statement_timestamp()))::bigint,
    PRIMARY KEY (character_id, event_pass_id, season_key, grade, track)
);

-- Efeito especial ativo (S2C 3003 Kind != 0: season+96/+100 e player+4680 no cliente); uma linha por tipo de efeito.
CREATE TABLE IF NOT EXISTS public.event_pass_effect (
    character_id INTEGER NOT NULL REFERENCES public.characters(id) ON DELETE CASCADE,
    event_pass_id INTEGER NOT NULL CHECK (event_pass_id BETWEEN 0 AND 255),
    season_key BIGINT NOT NULL CHECK (season_key > 0),
    kind INTEGER NOT NULL CHECK (kind BETWEEN 0 AND 255),
    effect_id INTEGER NOT NULL DEFAULT 0,
    effect_arg INTEGER NOT NULL DEFAULT 0,
    updated_at BIGINT NOT NULL DEFAULT floor(extract(epoch FROM statement_timestamp()))::bigint,
    PRIMARY KEY (character_id, event_pass_id, season_key, kind)
);

GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE public.event_pass_state TO cabal;
GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE public.event_pass_mission TO cabal;
GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE public.event_pass_claim TO cabal;
GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE public.event_pass_effect TO cabal;

COMMIT;
