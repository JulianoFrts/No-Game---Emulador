-- Provisional policy: extend only one active service of the same type. Reject
-- another active type or multiple legacy active rows until coexistence rules
-- are established. Activation time is the database server's epoch in seconds.
-- The item consumption transaction must call this function in the same DB
-- transaction; this function alone does not consume an item.
CREATE TABLE IF NOT EXISTS premium_activation_receipt (
    account_id integer NOT NULL,
    request_id uuid NOT NULL,
    service_type bigint NOT NULL,
    duration_seconds bigint NOT NULL,
    result jsonb NOT NULL,
    PRIMARY KEY (account_id, request_id)
);

CREATE OR REPLACE FUNCTION premium_activate(
    p_account integer, p_service_type bigint, p_duration_seconds bigint, p_request uuid
) RETURNS jsonb LANGUAGE plpgsql AS $$
DECLARE
    v_receipt premium_activation_receipt%ROWTYPE;
    v_service services%ROWTYPE;
    v_now bigint; v_base bigint; v_expired bigint; v_count integer; v_result jsonb;
BEGIN
    IF p_account IS NULL OR p_account <= 0 OR p_service_type IS NULL OR
       p_service_type NOT BETWEEN 1 AND 4294967295 OR p_duration_seconds IS NULL OR
       p_duration_seconds NOT BETWEEN 180 AND 31536000 OR p_request IS NULL THEN
        RAISE EXCEPTION 'Invalid premium activation';
    END IF;
    -- Serializes compliant activation callers per account, including first use.
    PERFORM pg_advisory_xact_lock(1347568973, p_account);
    SELECT * INTO v_receipt FROM premium_activation_receipt
        WHERE account_id=p_account AND request_id=p_request;
    IF FOUND THEN
        IF v_receipt.service_type <> p_service_type OR v_receipt.duration_seconds <> p_duration_seconds THEN
            RAISE EXCEPTION 'Premium activation request reused';
        END IF;
        RETURN v_receipt.result;
    END IF;
    v_now := unix_timestamp(clock_timestamp());
    -- Use the same inclusive expiration boundary as the existing GetService.
    -- Lock every active row before checking for legacy ambiguity.
    PERFORM id FROM services WHERE account_id=p_account AND started_at<=v_now AND expired_at>=v_now
        ORDER BY id FOR UPDATE;
    SELECT count(*) INTO v_count FROM services
        WHERE account_id=p_account AND started_at<=v_now AND expired_at>=v_now;
    IF v_count > 1 THEN RAISE EXCEPTION 'Ambiguous active premium services'; END IF;
    IF v_count = 1 THEN
        SELECT * INTO STRICT v_service FROM services
            WHERE account_id=p_account AND started_at<=v_now AND expired_at>=v_now FOR UPDATE;
        IF v_service.service_type <> p_service_type THEN
            RAISE EXCEPTION 'A different premium service is active';
        END IF;
        v_base := greatest(v_now,v_service.expired_at);
        IF v_base > 9223372036854775807::bigint - p_duration_seconds THEN
            RAISE EXCEPTION 'Premium expiration overflow';
        END IF;
        v_expired := v_base + p_duration_seconds;
        UPDATE services SET expired_at=v_expired,updated_at=v_now WHERE id=v_service.id
            RETURNING * INTO v_service;
    ELSE
        IF v_now > 9223372036854775807::bigint - p_duration_seconds THEN
            RAISE EXCEPTION 'Premium expiration overflow';
        END IF;
        v_expired := v_now + p_duration_seconds;
        INSERT INTO services(account_id,service_type,started_at,expired_at)
            VALUES(p_account,p_service_type,v_now,v_expired) RETURNING * INTO v_service;
    END IF;
    v_result := jsonb_build_object('id',v_service.id,'account_id',p_account,'service_type',p_service_type,
                                   'started_at',v_service.started_at,'expired_at',v_service.expired_at);
    INSERT INTO premium_activation_receipt(account_id,request_id,service_type,duration_seconds,result)
        VALUES(p_account,p_request,p_service_type,p_duration_seconds,v_result);
    RETURN v_result;
END;
$$;
GRANT SELECT,INSERT,UPDATE ON services TO cabal;
GRANT USAGE,SELECT ON SEQUENCE services_id_seq TO cabal;
GRANT SELECT,INSERT ON premium_activation_receipt TO cabal;
REVOKE ALL ON FUNCTION premium_activate(integer,bigint,bigint,uuid) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION premium_activate(integer,bigint,bigint,uuid) TO cabal;
