BEGIN;

-- Altar Interior (EP42): objetos, materiais registrados, orbes e condicao por personagem (WorldSvr/AltarState.c).
-- As horas sao epoch em segundos do ultimo desconto aplicado: o desconto continua correndo com o jogador fora do jogo.
CREATE TABLE IF NOT EXISTS public.character_altar (
    character_id INTEGER PRIMARY KEY REFERENCES public.characters(id) ON DELETE CASCADE,
    revision BIGINT NOT NULL CHECK (revision > 0),
    condition_points INTEGER NOT NULL DEFAULT 0 CHECK (condition_points >= 0),
    condition_time BIGINT NOT NULL DEFAULT 0 CHECK (condition_time >= 0),
    -- objetos 1 a 5
    object_levels INTEGER[] NOT NULL
        CHECK (cardinality(object_levels) = 5 AND 1 <= ALL (object_levels) AND 3 >= ALL (object_levels)),
    -- 5 materiais por objeto, na ordem do Altar.xml
    object_materials INTEGER[] NOT NULL
        CHECK (cardinality(object_materials) = 25 AND 0 <= ALL (object_materials)),
    -- orbes dos objetos 1 a 4
    orb_points INTEGER[] NOT NULL CHECK (cardinality(orb_points) = 4 AND 0 <= ALL (orb_points)),
    orb_times BIGINT[] NOT NULL CHECK (cardinality(orb_times) = 4 AND 0 <= ALL (orb_times)),
    updated_at BIGINT NOT NULL DEFAULT floor(extract(epoch FROM statement_timestamp()))::bigint
);

-- Grava o Altar e o inventario juntos: ou os dois mudam, ou nenhum. p_before/p_after nulos = a acao nao gasta item.
-- Devolve a nova revisao, ou -1 quando a conta, o inventario ou a revisao nao batem (nada e gravado).
CREATE OR REPLACE FUNCTION public.altar_commit(
    p_account integer, p_character integer, p_revision bigint,
    p_before bytea, p_after bytea,
    p_condition_points integer, p_condition_time bigint,
    p_levels integer[], p_materials integer[],
    p_orb_points integer[], p_orb_times bigint[]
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

    SELECT revision INTO previous FROM public.character_altar WHERE character_id = p_character;
    previous := COALESCE(previous, 0);
    IF previous <> p_revision THEN RETURN -1; END IF;

    next_revision := previous + 1;
    INSERT INTO public.character_altar(character_id, revision, condition_points, condition_time,
        object_levels, object_materials, orb_points, orb_times)
    VALUES (p_character, next_revision, p_condition_points, p_condition_time,
        p_levels, p_materials, p_orb_points, p_orb_times)
    ON CONFLICT (character_id) DO UPDATE SET
        revision = EXCLUDED.revision,
        condition_points = EXCLUDED.condition_points,
        condition_time = EXCLUDED.condition_time,
        object_levels = EXCLUDED.object_levels,
        object_materials = EXCLUDED.object_materials,
        orb_points = EXCLUDED.orb_points,
        orb_times = EXCLUDED.orb_times,
        updated_at = floor(extract(epoch FROM statement_timestamp()))::bigint;

    IF p_after IS NOT NULL THEN
        UPDATE public.characters SET inventory_data = p_after WHERE id = p_character;
    END IF;
    RETURN next_revision;
END;
$$;

GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE public.character_altar TO cabal;
GRANT EXECUTE ON FUNCTION public.altar_commit(integer, integer, bigint, bytea, bytea, integer, bigint,
    integer[], integer[], integer[], bigint[]) TO cabal;

COMMIT;
