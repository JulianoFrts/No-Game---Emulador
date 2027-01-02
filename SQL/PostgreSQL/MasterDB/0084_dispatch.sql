BEGIN;

-- Despacho de pets (EP42), partes 1 e 2: grau, cristais, missoes e descanso por personagem (WorldSvr/DispatchState.c).
-- Horas em epoch (s). refresh_day = dia de Sao Paulo (dias desde 1970) em que refresh_count vale.
CREATE TABLE IF NOT EXISTS public.character_dispatch (
    character_id INTEGER PRIMARY KEY REFERENCES public.characters(id) ON DELETE CASCADE,
    revision BIGINT NOT NULL CHECK (revision > 0),
    grade INTEGER NOT NULL CHECK (grade BETWEEN 1 AND 20),
    -- EXP dentro do grau atual
    exp BIGINT NOT NULL CHECK (exp >= 0),
    crystals INTEGER[] NOT NULL CHECK (cardinality(crystals) = 6 AND 0 <= ALL (crystals)),
    refresh_count INTEGER NOT NULL CHECK (refresh_count BETWEEN 0 AND 255),
    refresh_day BIGINT NOT NULL CHECK (refresh_day >= 0),
    -- 23 numeros por missao: mapa, slot, grau, tipo, tempo, mascara das condicoes, 5 x (v1, v2), 5 pets, fim, fim do descanso.
    -- fim 0 = missao nao enviada
    missions BIGINT[] NOT NULL CHECK (cardinality(missions) % 23 = 0 AND cardinality(missions) <= 1610 AND 0 <= ALL (missions)),
    -- 2 numeros por pet descansando: pet, fim do descanso
    rests BIGINT[] NOT NULL CHECK (cardinality(rests) % 2 = 0 AND cardinality(rests) <= 320 AND 0 <= ALL (rests)),
    updated_at BIGINT NOT NULL DEFAULT floor(extract(epoch FROM statement_timestamp()))::bigint
);

-- Grava o despacho e, se p_before/p_after vierem, o inventario na mesma transacao.
-- Devolve a nova revisao, ou -1 quando a conta, o inventario ou a revisao nao batem (nada e gravado).
CREATE OR REPLACE FUNCTION public.dispatch_commit(
    p_account integer, p_character integer, p_revision bigint,
    p_before bytea, p_after bytea,
    p_grade integer, p_exp bigint, p_crystals integer[],
    p_refresh_count integer, p_refresh_day bigint,
    p_missions bigint[], p_rests bigint[]
) RETURNS bigint LANGUAGE plpgsql AS $$
DECLARE stored bytea; previous bigint; next_revision bigint;
BEGIN
    IF p_account IS NULL OR p_character IS NULL OR p_revision IS NULL OR p_revision < 0 OR
       p_revision = 9223372036854775807 OR (p_before IS NULL) <> (p_after IS NULL) OR
       octet_length(p_before) < 4 OR octet_length(p_after) <> octet_length(p_before)
    THEN RETURN -1; END IF;

    SELECT inventory_data INTO stored FROM public.characters
     WHERE id = p_character AND account_id = p_account FOR UPDATE;
    IF NOT FOUND OR (p_before IS NOT NULL AND stored IS DISTINCT FROM p_before) THEN RETURN -1; END IF;

    SELECT revision INTO previous FROM public.character_dispatch WHERE character_id = p_character;
    previous := COALESCE(previous, 0);
    IF previous <> p_revision THEN RETURN -1; END IF;

    next_revision := previous + 1;
    INSERT INTO public.character_dispatch(character_id, revision, grade, exp, crystals,
        refresh_count, refresh_day, missions, rests)
    VALUES (p_character, next_revision, p_grade, p_exp, p_crystals,
        p_refresh_count, p_refresh_day, p_missions, p_rests)
    ON CONFLICT (character_id) DO UPDATE SET
        revision = EXCLUDED.revision,
        grade = EXCLUDED.grade,
        exp = EXCLUDED.exp,
        crystals = EXCLUDED.crystals,
        refresh_count = EXCLUDED.refresh_count,
        refresh_day = EXCLUDED.refresh_day,
        missions = EXCLUDED.missions,
        rests = EXCLUDED.rests,
        updated_at = floor(extract(epoch FROM statement_timestamp()))::bigint;

    IF p_after IS NOT NULL THEN
        UPDATE public.characters SET inventory_data = p_after WHERE id = p_character;
    END IF;
    RETURN next_revision;
END;
$$;

GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE public.character_dispatch TO cabal;
GRANT EXECUTE ON FUNCTION public.dispatch_commit(integer, integer, bigint, bytea, bytea, integer, bigint,
    integer[], integer, bigint, bigint[], bigint[]) TO cabal;

COMMIT;
