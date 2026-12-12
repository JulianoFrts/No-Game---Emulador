-- Run only in a disposable database with the wallet fixture and 0024 loaded.
BEGIN;
DO $$
DECLARE r jsonb; failed boolean; bal numeric;
    s constant uuid := '00000000-0000-0000-0000-000000000001';
    s2 constant uuid := '00000000-0000-0000-0000-000000000002';
BEGIN
    INSERT INTO editor_account_wallet(account_id,mileage) VALUES (2100000010,0);
    r := mileage_checkpoint(2100000010,s,900000,'2026-11-03 12:00:00-03',1800000,50,50);
    IF (r->>'progress_ms')::bigint <> 900000 OR (r->>'credited')::bigint <> 0 THEN RAISE EXCEPTION 'partial'; END IF;
    r := mileage_checkpoint(2100000010,s,900000,'2026-11-03 12:00:00-03',1800000,50,50);
    IF (r->>'credited')::bigint <> 0 OR (r->>'progress_ms')::bigint <> 900000 THEN RAISE EXCEPTION 'retry'; END IF;
    r := mileage_checkpoint(2100000010,s2,900000,'2026-11-03 12:01:00-03',1800000,50,50);
    IF (r->>'credited')::bigint <> 50 OR (r->>'earned_today')::bigint <> 50 OR (r->>'balance')::numeric <> 50 THEN RAISE EXCEPTION 'account credit'; END IF;
    r := mileage_checkpoint(2100000010,s,2700000,'2026-11-03 12:02:00-03',1800000,50,50);
    IF (r->>'credited')::bigint <> 0 OR (r->>'progress_ms')::bigint <> 0 THEN RAISE EXCEPTION 'cap'; END IF;
    failed := false;
    BEGIN PERFORM mileage_checkpoint(2100000010,s,2699999,'2026-11-03 12:03:00-03',1800000,50,50); EXCEPTION WHEN OTHERS THEN failed := true; END;
    IF NOT failed THEN RAISE EXCEPTION 'regression accepted'; END IF;
    failed := false;
    BEGIN PERFORM mileage_checkpoint(2100000010,s2,1000000,'2026-11-03 12:00:00-03',1800000,50,50); EXCEPTION WHEN OTHERS THEN failed := true; END;
    IF NOT failed THEN RAISE EXCEPTION 'old timestamp accepted'; END IF;
    -- Local midnight is 03:00 UTC. No capped time is carried over.
    r := mileage_checkpoint(2100000010,s,3600000,'2026-11-04 03:00:00+00',1800000,50,50);
    IF (r->>'progress_ms')::bigint <> 900000 OR (r->>'earned_today')::bigint <> 0 THEN RAISE EXCEPTION 'new day'; END IF;
    r := mileage_checkpoint(2100000010,s,4500000,'2026-11-04 03:01:00+00',1800000,50,50);
    IF (r->>'credited')::bigint <> 50 OR (r->>'balance')::numeric <> 100 THEN RAISE EXCEPTION 'second day'; END IF;
    -- Wallet overflow must roll back both the progress and the session checkpoint.
    UPDATE editor_account_wallet SET mileage=18446744073709551615 WHERE account_id=2100000010;
    failed := false;
    BEGIN PERFORM mileage_checkpoint(2100000010,s,6300000,'2026-11-05 12:00:00-03',1800000,50,50); EXCEPTION WHEN OTHERS THEN failed := true; END;
    IF NOT failed THEN RAISE EXCEPTION 'overflow accepted'; END IF;
    SELECT mileage INTO bal FROM editor_account_wallet WHERE account_id=2100000010;
    IF bal <> 18446744073709551615 OR (SELECT eligible_total_ms FROM mileage_session_checkpoint WHERE account_id=2100000010 AND session_id=s) <> 4500000 THEN RAISE EXCEPTION 'atomic rollback'; END IF;
END $$;
ROLLBACK;
