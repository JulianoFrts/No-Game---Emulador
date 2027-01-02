BEGIN;

-- Despacho de pets (EP42), parte 3: laboratorio (WorldSvr/DispatchState.c).
ALTER TABLE public.character_dispatch
    -- 3 numeros por pesquisa com nivel: categoria, slot, nivel
    ADD COLUMN IF NOT EXISTS lab_levels BIGINT[] NOT NULL DEFAULT '{}'
        CHECK (cardinality(lab_levels) % 3 = 0 AND cardinality(lab_levels) <= 351 AND 0 <= ALL (lab_levels)),
    -- 4 numeros por pesquisa em andamento: categoria, slot, pontos x 60, hora (epoch, s) ate onde os pontos contam
    ADD COLUMN IF NOT EXISTS researches BIGINT[] NOT NULL DEFAULT '{}'
        CHECK (cardinality(researches) % 4 = 0 AND cardinality(researches) <= 16 AND 0 <= ALL (researches)),
    -- 2 numeros por pet de apoio: categoria, pet
    ADD COLUMN IF NOT EXISTS support_pets BIGINT[] NOT NULL DEFAULT '{}'
        CHECK (cardinality(support_pets) % 2 = 0 AND cardinality(support_pets) <= 36 AND 0 <= ALL (support_pets));

-- A mesma gravacao da 0084 (conta, inventario e revisao conferidos la) com o laboratorio, tudo na mesma transacao.
CREATE OR REPLACE FUNCTION public.dispatch_commit(
    p_account integer, p_character integer, p_revision bigint,
    p_before bytea, p_after bytea,
    p_grade integer, p_exp bigint, p_crystals integer[],
    p_refresh_count integer, p_refresh_day bigint,
    p_missions bigint[], p_rests bigint[],
    p_lab_levels bigint[], p_researches bigint[], p_support_pets bigint[]
) RETURNS bigint LANGUAGE plpgsql AS $$
DECLARE next_revision bigint;
BEGIN
    next_revision := public.dispatch_commit(p_account, p_character, p_revision, p_before, p_after, p_grade, p_exp, p_crystals,
        p_refresh_count, p_refresh_day, p_missions, p_rests);
    IF next_revision > 0 THEN
        UPDATE public.character_dispatch
           SET lab_levels = p_lab_levels, researches = p_researches, support_pets = p_support_pets
         WHERE character_id = p_character;
    END IF;
    RETURN next_revision;
END;
$$;

GRANT EXECUTE ON FUNCTION public.dispatch_commit(integer, integer, bigint, bytea, bytea, integer, bigint,
    integer[], integer, bigint, bigint[], bigint[], bigint[], bigint[], bigint[]) TO cabal;

COMMIT;
