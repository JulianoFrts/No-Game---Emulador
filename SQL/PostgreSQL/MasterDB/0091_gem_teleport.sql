BEGIN;

-- Teletransporte Ilimitado comprado com Gems (EP42, WorldSvr/GemServices.c): prazo por personagem.
CREATE TABLE IF NOT EXISTS public.character_gem_teleport (
    character_id INTEGER PRIMARY KEY,
    expired_at BIGINT NOT NULL CHECK (expired_at > 0), -- epoch, s
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now()
);

-- Cobra as Gems e grava o prazo na mesma transacao.
-- Retorno: saldo novo; -1 = Gems insuficientes; -2 = ainda ativo. Nos dois casos nada muda.
CREATE OR REPLACE FUNCTION public.gem_teleport_buy(
    p_account integer, p_character integer, p_expired bigint, p_price bigint
) RETURNS numeric LANGUAGE plpgsql AS $$
DECLARE
    balance numeric;
    at_time bigint := floor(extract(epoch FROM clock_timestamp()))::bigint;
BEGIN
    IF p_account IS NULL OR p_account <= 0 OR p_character IS NULL OR p_character <= 0 OR
       p_price IS NULL OR p_price <= 0 OR p_expired IS NULL OR p_expired <= at_time THEN
        RAISE EXCEPTION 'Invalid Gem teleport purchase';
    END IF;

    -- A linha do saldo serializa as compras da conta
    SELECT force_gems INTO balance FROM public.editor_account_balances WHERE account_id = p_account FOR UPDATE;
    IF NOT FOUND THEN RETURN -1; END IF;
    IF EXISTS (SELECT 1 FROM public.character_gem_teleport WHERE character_id = p_character AND expired_at > at_time) THEN RETURN -2; END IF;
    IF balance < p_price THEN RETURN -1; END IF;

    UPDATE public.editor_account_balances SET force_gems = force_gems - p_price
        WHERE account_id = p_account RETURNING force_gems INTO balance;
    INSERT INTO public.character_gem_teleport (character_id, expired_at) VALUES (p_character, p_expired)
        ON CONFLICT (character_id) DO UPDATE SET expired_at = EXCLUDED.expired_at, updated_at = now();
    RETURN balance;
END;
$$;

GRANT SELECT, INSERT, UPDATE ON public.character_gem_teleport TO cabal;
GRANT EXECUTE ON FUNCTION public.gem_teleport_buy(integer, integer, bigint, bigint) TO cabal;

COMMIT;
