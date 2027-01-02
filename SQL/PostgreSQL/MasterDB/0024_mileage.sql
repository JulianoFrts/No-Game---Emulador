-- Account-wide, per-local-day eligible time. All input comes from trusted server
-- code, not the client. No safe-zone or online-state inference happens here.
CREATE TABLE IF NOT EXISTS mileage_account_clock (
    account_id integer PRIMARY KEY,
    last_observed_at timestamptz NOT NULL
);
CREATE TABLE IF NOT EXISTS mileage_daily_progress (
    account_id integer NOT NULL,
    local_day date NOT NULL,
    progress_ms bigint NOT NULL DEFAULT 0 CHECK (progress_ms >= 0),
    earned bigint NOT NULL DEFAULT 0 CHECK (earned >= 0),
    PRIMARY KEY (account_id, local_day)
);
CREATE TABLE IF NOT EXISTS mileage_session_checkpoint (
    account_id integer NOT NULL,
    session_id uuid NOT NULL,
    eligible_total_ms bigint NOT NULL CHECK (eligible_total_ms >= 0),
    PRIMARY KEY (account_id, session_id)
);

-- p_total is the monotonic lifetime total of eligible milliseconds for a
-- globally unique server-issued session UUID. Persist/retry the same total after
-- uncertain delivery; never reset a UUID. The caller must partition eligible
-- time at Sao Paulo midnight and checkpoint each portion on its own local day.
-- Checkpoints for an account must be delivered in timestamp order. At the cap,
-- the total is still checkpointed but its elapsed time is discarded. Partial
-- progress is per local day and does not roll over. Returns a JSON object with
-- credited, progress_ms, earned_today, balance, local_day and retry.
-- A retry returns credited=0 and the current state; it does not repeat a credit.
-- Config changes affect subsequent checkpoints; callers must checkpoint before
-- changing settings. Function calls must be committed before acknowledging them.
CREATE OR REPLACE FUNCTION mileage_checkpoint(
    p_account integer, p_session uuid, p_total bigint, p_observed_at timestamptz,
    p_interval_ms bigint, p_award bigint, p_daily_cap bigint
) RETURNS jsonb LANGUAGE plpgsql AS $$
DECLARE
    v_prior bigint; v_last timestamptz; v_day date; v_progress bigint;
    v_earned bigint; v_balance numeric; v_delta bigint; v_credit bigint := 0;
    v_total numeric; v_awards numeric; v_retry boolean := false;
BEGIN
    IF p_account IS NULL OR p_account <= 0 OR p_session IS NULL OR
       p_total IS NULL OR p_total < 0 OR p_observed_at IS NULL OR NOT isfinite(p_observed_at) OR
       p_interval_ms IS NULL OR p_interval_ms <= 0 OR p_award IS NULL OR p_award <= 0 OR
       p_daily_cap IS NULL OR p_daily_cap <= 0 THEN
        RAISE EXCEPTION 'Invalid mileage checkpoint';
    END IF;
    -- All mileage operations for the account are serialized, including first use.
    PERFORM pg_advisory_xact_lock(1296649287, p_account);
    SELECT eligible_total_ms INTO v_prior FROM mileage_session_checkpoint
        WHERE account_id=p_account AND session_id=p_session;
    IF FOUND THEN
        IF p_total < v_prior THEN RAISE EXCEPTION 'Mileage checkpoint regression'; END IF;
        v_retry := p_total = v_prior;
    ELSE
        v_prior := 0;
    END IF;
    SELECT last_observed_at INTO v_last FROM mileage_account_clock WHERE account_id=p_account;
    IF v_last IS NOT NULL AND p_observed_at < v_last AND NOT v_retry THEN
        RAISE EXCEPTION 'Mileage checkpoint timestamp regression';
    END IF;
    -- Retries use current account day instead of reopening an old day.
    IF v_retry AND v_last IS NOT NULL THEN p_observed_at := v_last; END IF;
    v_day := (p_observed_at AT TIME ZONE 'America/Sao_Paulo')::date;
    INSERT INTO mileage_daily_progress(account_id,local_day) VALUES(p_account,v_day)
        ON CONFLICT DO NOTHING;
    SELECT progress_ms,earned INTO v_progress,v_earned FROM mileage_daily_progress
        WHERE account_id=p_account AND local_day=v_day;
    INSERT INTO editor_account_wallet(account_id,mileage) VALUES(p_account,0) ON CONFLICT DO NOTHING;
    SELECT mileage INTO v_balance FROM editor_account_wallet WHERE account_id=p_account FOR UPDATE;
    IF NOT v_retry THEN
        v_delta := p_total - v_prior;
        IF v_earned < p_daily_cap THEN
            v_total := v_progress::numeric + v_delta::numeric;
            v_awards := floor(v_total / p_interval_ms);
            v_credit := least(v_awards * p_award::numeric, (p_daily_cap - v_earned)::numeric)::bigint;
            IF v_credit > 0 AND v_balance + v_credit > 18446744073709551615::numeric THEN
                RAISE EXCEPTION 'Mileage wallet overflow';
            END IF;
            v_earned := v_earned + v_credit;
            IF v_earned >= p_daily_cap THEN v_progress := 0;
            ELSE v_progress := mod(v_total, p_interval_ms)::bigint; END IF;
            UPDATE editor_account_wallet SET mileage=mileage+v_credit WHERE account_id=p_account;
            v_balance := v_balance + v_credit;
            UPDATE mileage_daily_progress SET progress_ms=v_progress,earned=v_earned
                WHERE account_id=p_account AND local_day=v_day;
        END IF;
        INSERT INTO mileage_session_checkpoint(account_id,session_id,eligible_total_ms)
            VALUES(p_account,p_session,p_total)
            ON CONFLICT(account_id,session_id) DO UPDATE SET eligible_total_ms=EXCLUDED.eligible_total_ms;
        INSERT INTO mileage_account_clock(account_id,last_observed_at) VALUES(p_account,p_observed_at)
            ON CONFLICT(account_id) DO UPDATE SET last_observed_at=EXCLUDED.last_observed_at;
    END IF;
    RETURN jsonb_build_object('credited',v_credit,'progress_ms',v_progress,'earned_today',v_earned,
                              'balance',v_balance,'local_day',v_day,'retry',v_retry);
END;
$$;
GRANT SELECT,INSERT,UPDATE ON mileage_account_clock,mileage_daily_progress,mileage_session_checkpoint TO cabal;
REVOKE ALL ON FUNCTION mileage_checkpoint(integer,uuid,bigint,timestamptz,bigint,bigint,bigint) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION mileage_checkpoint(integer,uuid,bigint,timestamptz,bigint,bigint,bigint) TO cabal;
