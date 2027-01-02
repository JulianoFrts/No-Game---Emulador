BEGIN;

-- Refil do Tempo de Calabouco (EP42, WorldSvr/DailyDungeon.c). O tempo e do grupo de calaboucos e vale so no dia da compra.
CREATE TABLE IF NOT EXISTS public.character_dungeon_time_charges (
    character_id INTEGER NOT NULL REFERENCES public.characters(id) ON DELETE CASCADE,
    dungeon_group INTEGER NOT NULL CHECK (dungeon_group > 0),
    play_date DATE NOT NULL,
    seconds INTEGER NOT NULL CHECK (seconds > 0),
    PRIMARY KEY (character_id, dungeon_group, play_date)
);

-- Soma o tempo e, com p_gems > 0, cobra as Gems na mesma transacao.
-- Retorno: saldo de Gems (0 quando nao cobra Gems); -1 = Gems insuficientes, e nada muda.
CREATE OR REPLACE FUNCTION public.dungeon_time_charge(
    p_account integer, p_character integer, p_group integer, p_seconds integer, p_gems bigint
) RETURNS numeric LANGUAGE plpgsql AS $$
DECLARE
    balance numeric := 0;
BEGIN
    IF p_account IS NULL OR p_account <= 0 OR p_character IS NULL OR p_character <= 0 OR p_group IS NULL OR p_group <= 0 OR
       p_seconds IS NULL OR p_seconds <= 0 OR p_gems IS NULL OR p_gems < 0 THEN
        RAISE EXCEPTION 'Invalid dungeon time charge';
    END IF;

    IF p_gems > 0 THEN
        UPDATE public.editor_account_balances SET force_gems = force_gems - p_gems
            WHERE account_id = p_account AND force_gems >= p_gems RETURNING force_gems INTO balance;
        IF NOT FOUND THEN RETURN -1; END IF;
    END IF;

    INSERT INTO public.character_dungeon_time_charges AS charges (character_id, dungeon_group, play_date, seconds)
        VALUES (p_character, p_group, (clock_timestamp() AT TIME ZONE 'America/Sao_Paulo')::date, p_seconds)
        ON CONFLICT (character_id, dungeon_group, play_date) DO UPDATE SET seconds = charges.seconds + EXCLUDED.seconds;
    RETURN balance;
END;
$$;

GRANT SELECT, INSERT, UPDATE ON public.character_dungeon_time_charges TO cabal;
GRANT EXECUTE ON FUNCTION public.dungeon_time_charge(integer, integer, integer, integer, bigint) TO cabal;

COMMIT;
