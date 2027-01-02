BEGIN;

-- Despacho de pets (EP42), parte 4: buffs (WorldSvr/DispatchState.c).
ALTER TABLE public.character_dispatch
    -- 8 numeros: fim (epoch, s) e renovacao automatica do buff de conveniencia; os mesmos do buff de atributos; item dos 4 slots de pocao
    ADD COLUMN IF NOT EXISTS buffs BIGINT[] NOT NULL DEFAULT '{0,0,0,0,0,0,0,0}'
        CHECK (cardinality(buffs) = 8 AND 0 <= ALL (buffs));

-- A mesma gravacao da 0085 com os buffs, tudo na mesma transacao.
CREATE OR REPLACE FUNCTION public.dispatch_commit(
    p_account integer, p_character integer, p_revision bigint,
    p_before bytea, p_after bytea,
    p_grade integer, p_exp bigint, p_crystals integer[],
    p_refresh_count integer, p_refresh_day bigint,
    p_missions bigint[], p_rests bigint[],
    p_lab_levels bigint[], p_researches bigint[], p_support_pets bigint[],
    p_buffs bigint[]
) RETURNS bigint LANGUAGE plpgsql AS $$
DECLARE next_revision bigint;
BEGIN
    next_revision := public.dispatch_commit(p_account, p_character, p_revision, p_before, p_after, p_grade, p_exp, p_crystals,
        p_refresh_count, p_refresh_day, p_missions, p_rests, p_lab_levels, p_researches, p_support_pets);
    IF next_revision > 0 THEN
        UPDATE public.character_dispatch SET buffs = p_buffs WHERE character_id = p_character;
    END IF;
    RETURN next_revision;
END;
$$;

GRANT EXECUTE ON FUNCTION public.dispatch_commit(integer, integer, bigint, bytea, bytea, integer, bigint,
    integer[], integer, bigint, bigint[], bigint[], bigint[], bigint[], bigint[], bigint[]) TO cabal;

COMMIT;
