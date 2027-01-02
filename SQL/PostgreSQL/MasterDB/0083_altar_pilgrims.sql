BEGIN;

-- Altar Interior (EP42), parte 3: peregrinos 1 a 10 (WorldSvr/AltarState.c).
-- rank 0 = nao tem o peregrino. main_pilgrim 0 = nenhum escolhido.
ALTER TABLE public.character_altar
    ADD COLUMN IF NOT EXISTS main_pilgrim INTEGER NOT NULL DEFAULT 0
        CHECK (main_pilgrim BETWEEN 0 AND 10),
    ADD COLUMN IF NOT EXISTS pilgrim_ranks INTEGER[] NOT NULL DEFAULT '{0,0,0,0,0,0,0,0,0,0}'
        CHECK (cardinality(pilgrim_ranks) = 10 AND 0 <= ALL (pilgrim_ranks) AND 10 >= ALL (pilgrim_ranks)),
    -- EXP dentro do rank atual
    ADD COLUMN IF NOT EXISTS pilgrim_exp INTEGER[] NOT NULL DEFAULT '{0,0,0,0,0,0,0,0,0,0}'
        CHECK (cardinality(pilgrim_exp) = 10 AND 0 <= ALL (pilgrim_exp)),
    -- consultas (quiz) guardadas por invocacao repetida
    ADD COLUMN IF NOT EXISTS pilgrim_talks INTEGER[] NOT NULL DEFAULT '{0,0,0,0,0,0,0,0,0,0}'
        CHECK (cardinality(pilgrim_talks) = 10 AND 0 <= ALL (pilgrim_talks) AND 65535 >= ALL (pilgrim_talks));

-- Igual ao altar_commit da 0082, mais os peregrinos, tudo na mesma transacao. Mesmo retorno: nova revisao ou -1.
CREATE OR REPLACE FUNCTION public.altar_commit(
    p_account integer, p_character integer, p_revision bigint,
    p_before bytea, p_after bytea,
    p_condition_points integer, p_condition_time bigint,
    p_levels integer[], p_materials integer[],
    p_orb_points integer[], p_orb_times bigint[],
    p_main_pilgrim integer, p_pilgrim_ranks integer[], p_pilgrim_exp integer[], p_pilgrim_talks integer[]
) RETURNS bigint LANGUAGE plpgsql AS $$
DECLARE next_revision bigint;
BEGIN
    next_revision := public.altar_commit(p_account, p_character, p_revision, p_before, p_after,
        p_condition_points, p_condition_time, p_levels, p_materials, p_orb_points, p_orb_times);
    IF next_revision > 0 THEN
        UPDATE public.character_altar SET
            main_pilgrim = p_main_pilgrim,
            pilgrim_ranks = p_pilgrim_ranks,
            pilgrim_exp = p_pilgrim_exp,
            pilgrim_talks = p_pilgrim_talks
         WHERE character_id = p_character;
    END IF;
    RETURN next_revision;
END;
$$;

GRANT EXECUTE ON FUNCTION public.altar_commit(integer, integer, bigint, bytea, bytea, integer, bigint,
    integer[], integer[], integer[], bigint[], integer, integer[], integer[], integer[]) TO cabal;

COMMIT;
