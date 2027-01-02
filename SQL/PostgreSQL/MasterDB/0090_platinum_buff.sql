BEGIN;

-- Buff Platinum (EP42): grau pago por conta (WorldSvr/PlatinumBuff.c). O grau 1 (Normal) vem com o Premium e nao e gravado.
CREATE TABLE IF NOT EXISTS public.account_platinum_buff (
    account_id INTEGER PRIMARY KEY,
    grade INTEGER NOT NULL CHECK (grade BETWEEN 2 AND 6),
    expired_at BIGINT NOT NULL CHECK (expired_at > 0), -- epoch, s
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now()
);

-- Cobra as Gems e grava o grau na mesma transacao.
-- p_current_*: o que o servidor tinha em memoria (0 e 0 = sem grau pago).
-- Retorno: saldo novo; -1 = Gems insuficientes; -2 = o grau no banco e outro. Nos dois casos nada muda.
CREATE OR REPLACE FUNCTION public.platinum_buff_buy(
    p_account integer, p_current_grade integer, p_current_expired bigint,
    p_grade integer, p_expired bigint, p_price bigint
) RETURNS numeric LANGUAGE plpgsql AS $$
DECLARE
    stored public.account_platinum_buff%ROWTYPE;
    balance numeric;
    at_time bigint := floor(extract(epoch FROM clock_timestamp()))::bigint;
BEGIN
    IF p_account IS NULL OR p_account <= 0 OR p_price IS NULL OR p_price <= 0 OR
       p_grade IS NULL OR p_grade NOT BETWEEN 2 AND 6 OR p_expired IS NULL OR p_expired <= at_time THEN
        RAISE EXCEPTION 'Invalid Platinum buff purchase';
    END IF;

    -- A linha do saldo serializa as compras da conta
    SELECT force_gems INTO balance FROM public.editor_account_balances WHERE account_id = p_account FOR UPDATE;
    IF NOT FOUND THEN RETURN -1; END IF;

    SELECT * INTO stored FROM public.account_platinum_buff WHERE account_id = p_account AND expired_at > at_time FOR UPDATE;
    IF COALESCE(stored.grade, 0) <> p_current_grade OR COALESCE(stored.expired_at, 0) <> p_current_expired THEN
        RETURN -2;
    END IF;
    IF balance < p_price THEN RETURN -1; END IF;

    UPDATE public.editor_account_balances SET force_gems = force_gems - p_price
        WHERE account_id = p_account RETURNING force_gems INTO balance;
    INSERT INTO public.account_platinum_buff (account_id, grade, expired_at) VALUES (p_account, p_grade, p_expired)
        ON CONFLICT (account_id) DO UPDATE SET grade = EXCLUDED.grade, expired_at = EXCLUDED.expired_at, updated_at = now();
    RETURN balance;
END;
$$;

GRANT SELECT, INSERT, UPDATE ON public.account_platinum_buff TO cabal;
GRANT EXECUTE ON FUNCTION public.platinum_buff_buy(integer, integer, bigint, integer, bigint, bigint) TO cabal;

COMMIT;
