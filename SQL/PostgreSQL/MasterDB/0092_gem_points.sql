BEGIN;

-- Pontos de Teletransporte registrados com Gems (EP42, WorldSvr/GemServices.c). point_key = x | y << 8 | mapa << 16, como no cliente.
CREATE TABLE IF NOT EXISTS public.character_gem_points (
    character_id INTEGER NOT NULL,
    point_key INTEGER NOT NULL CHECK (point_key > 0),
    expired_at BIGINT NOT NULL CHECK (expired_at > 0), -- epoch, s
    client_end BIGINT NOT NULL,                        -- o mesmo fim no formato de validade dos itens, que o cliente mostra
    PRIMARY KEY (character_id, point_key)
);

-- Cobra as Gems e grava o ponto na mesma transacao.
-- Retorno: saldo novo; -1 = Gems insuficientes; -2 = ponto ja registrado; -3 = maximo de pontos. Nas recusas nada e cobrado.
CREATE OR REPLACE FUNCTION public.gem_point_buy(
    p_account integer, p_character integer, p_key integer, p_expired bigint, p_client_end bigint, p_price bigint, p_max integer
) RETURNS numeric LANGUAGE plpgsql AS $$
DECLARE
    balance numeric;
    at_time bigint := floor(extract(epoch FROM clock_timestamp()))::bigint;
BEGIN
    IF p_account IS NULL OR p_account <= 0 OR p_character IS NULL OR p_character <= 0 OR p_key IS NULL OR p_key <= 0 OR
       p_price IS NULL OR p_price <= 0 OR p_max IS NULL OR p_max <= 0 OR p_client_end IS NULL OR
       p_expired IS NULL OR p_expired <= at_time THEN
        RAISE EXCEPTION 'Invalid Gem point purchase';
    END IF;

    -- A linha do saldo serializa as compras da conta
    SELECT force_gems INTO balance FROM public.editor_account_balances WHERE account_id = p_account FOR UPDATE;
    IF NOT FOUND THEN RETURN -1; END IF;
    DELETE FROM public.character_gem_points WHERE character_id = p_character AND expired_at <= at_time;
    IF EXISTS (SELECT 1 FROM public.character_gem_points WHERE character_id = p_character AND point_key = p_key) THEN RETURN -2; END IF;
    IF (SELECT count(*) FROM public.character_gem_points WHERE character_id = p_character) >= p_max THEN RETURN -3; END IF;
    IF balance < p_price THEN RETURN -1; END IF;

    UPDATE public.editor_account_balances SET force_gems = force_gems - p_price
        WHERE account_id = p_account RETURNING force_gems INTO balance;
    INSERT INTO public.character_gem_points (character_id, point_key, expired_at, client_end)
        VALUES (p_character, p_key, p_expired, p_client_end);
    RETURN balance;
END;
$$;

GRANT SELECT, INSERT, UPDATE, DELETE ON public.character_gem_points TO cabal;
GRANT EXECUTE ON FUNCTION public.gem_point_buy(integer, integer, integer, bigint, bigint, bigint, integer) TO cabal;

COMMIT;
