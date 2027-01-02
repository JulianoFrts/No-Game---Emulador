BEGIN;

-- Despacho de pets (EP42), parte 5: loja de troca (WorldSvr/DispatchState.c).
ALTER TABLE public.character_dispatch
    -- 3 numeros por oferta com limite ja comprada: id em dispatch_shop.xml, hora (epoch, s) em que a contagem zera (0 = nunca), quantidade
    ADD COLUMN IF NOT EXISTS shop BIGINT[] NOT NULL DEFAULT '{}'
        CHECK (cardinality(shop) % 3 = 0 AND cardinality(shop) <= 384 AND 0 <= ALL (shop));

-- A mesma gravacao da 0086 com as compras, tudo na mesma transacao.
CREATE OR REPLACE FUNCTION public.dispatch_commit(
    p_account integer, p_character integer, p_revision bigint,
    p_before bytea, p_after bytea,
    p_grade integer, p_exp bigint, p_crystals integer[],
    p_refresh_count integer, p_refresh_day bigint,
    p_missions bigint[], p_rests bigint[],
    p_lab_levels bigint[], p_researches bigint[], p_support_pets bigint[],
    p_buffs bigint[], p_shop bigint[]
) RETURNS bigint LANGUAGE plpgsql AS $$
DECLARE next_revision bigint;
BEGIN
    next_revision := public.dispatch_commit(p_account, p_character, p_revision, p_before, p_after, p_grade, p_exp, p_crystals,
        p_refresh_count, p_refresh_day, p_missions, p_rests, p_lab_levels, p_researches, p_support_pets, p_buffs);
    IF next_revision > 0 THEN
        UPDATE public.character_dispatch SET shop = p_shop WHERE character_id = p_character;
    END IF;
    RETURN next_revision;
END;
$$;

GRANT EXECUTE ON FUNCTION public.dispatch_commit(integer, integer, bigint, bytea, bytea, integer, bigint,
    integer[], integer, bigint, bigint[], bigint[], bigint[], bigint[], bigint[], bigint[], bigint[]) TO cabal;

COMMIT;
