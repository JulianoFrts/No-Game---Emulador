-- Existing 0004_create_services.sql contract only. Run in a disposable database
-- with 0001_create_functions.sql and 0004_create_services.sql applied.
-- This deliberately documents the current lack of extension and duration bounds;
-- it is NOT a test of a future activation API or a rule for stacking benefits.
BEGIN;
DO $$
DECLARE t bigint := unix_timestamp(); n integer; a bigint; b bigint;
BEGIN
    -- Equivalent to MasterDB INSERT, with deterministic durations in seconds.
    INSERT INTO services(account_id,service_type,started_at,expired_at)
        VALUES (2100000101,1001,t,t+180), (2100000102,1001,t,t+31536000);
    SELECT count(*) INTO n FROM services
        WHERE started_at <= t AND expired_at >= t AND account_id=2100000101;
    IF n <> 1 THEN RAISE EXCEPTION '3 minute activation unavailable'; END IF;
    SELECT expired_at-started_at INTO a FROM services WHERE account_id=2100000101;
    SELECT expired_at-started_at INTO b FROM services WHERE account_id=2100000102;
    IF a <> 180 OR b <> 31536000 THEN RAISE EXCEPTION 'duration units'; END IF;
    -- Same predicate as GetService: account scope; end time is inclusive.
    IF (SELECT count(*) FROM services WHERE account_id=2100000101 AND started_at<=t AND expired_at>=t+180) <> 1 OR
       (SELECT count(*) FROM services WHERE account_id=2100000101 AND started_at<=t AND expired_at>=t+181) <> 0 OR
       (SELECT count(*) FROM services WHERE account_id=2100000103 AND started_at<=t AND expired_at>=t) <> 0 THEN
        RAISE EXCEPTION 'expiry boundary or account isolation';
    END IF;
    -- A second AddService produces a second overlapping row; it does not extend
    -- the first. GetService has no ordering and can return either active row.
    INSERT INTO services(account_id,service_type,started_at,expired_at)
        VALUES (2100000101,1001,t,t+180);
    SELECT count(*),max(expired_at) INTO n,a FROM services
        WHERE account_id=2100000101 AND started_at<=t AND expired_at>=t;
    IF n <> 2 OR a <> t+180 THEN RAISE EXCEPTION 'existing insert semantics changed'; END IF;
    -- Current schema accepts durations outside requested bounds: no activation
    -- validation exists here. These values are not an endorsement of that API.
    INSERT INTO services(account_id,service_type,started_at,expired_at)
        VALUES (2100000104,1001,t,t+179), (2100000105,1001,t,t+31536001);
    IF (SELECT count(*) FROM services WHERE account_id IN (2100000104,2100000105)) <> 2 THEN
        RAISE EXCEPTION 'existing duration bounds changed';
    END IF;
END $$;
ROLLBACK;
-- Pending after agreement on the new API: assert exact activation, extension
-- policy, expiry boundary, concurrent use/idempotency and 180..31536000 bounds.
