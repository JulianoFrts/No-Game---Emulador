-- Run in a disposable database after 0001, 0004 and 0025; changes roll back.
BEGIN;
DO $$
DECLARE t bigint := unix_timestamp(); a jsonb; b jsonb; failed boolean; n integer;
    r1 constant uuid := '00000000-0000-0000-0001-000000000001';
    r2 constant uuid := '00000000-0000-0000-0001-000000000002';
BEGIN
    a := premium_activate(2100000201,1,180,r1);
    IF (a->>'started_at')::bigint < t OR (a->>'started_at')::bigint > unix_timestamp(clock_timestamp()) OR (a->>'expired_at')::bigint <> (a->>'started_at')::bigint+180 THEN RAISE EXCEPTION 'activation'; END IF;
    t := (a->>'started_at')::bigint;
    b := premium_activate(2100000201,1,180,r1);
    IF a <> b THEN RAISE EXCEPTION 'retry differs'; END IF;
    failed:=false; BEGIN PERFORM premium_activate(2100000201,1,181,r1); EXCEPTION WHEN OTHERS THEN failed:=true; END;
    IF NOT failed THEN RAISE EXCEPTION 'request reuse accepted'; END IF;
    b := premium_activate(2100000201,1,180,r2);
    IF (b->>'started_at')::bigint <> t OR (b->>'expired_at')::bigint <> t+360 OR (a->>'id') <> (b->>'id') THEN RAISE EXCEPTION 'extension'; END IF;
    failed:=false; BEGIN PERFORM premium_activate(2100000201,2,180,'00000000-0000-0000-0001-000000000003'); EXCEPTION WHEN OTHERS THEN failed:=true; END;
    IF NOT failed THEN RAISE EXCEPTION 'different active type'; END IF;
    b := premium_activate(2100000202,2,31536000,r1);
    IF (b->>'expired_at')::bigint <> (b->>'started_at')::bigint+31536000 THEN RAISE EXCEPTION 'account scope or max duration'; END IF;
    -- Expired service is not extended; a new identity begins now.
    INSERT INTO services(account_id,service_type,started_at,expired_at) VALUES (2100000203,1,t-500,t-1);
    b := premium_activate(2100000203,1,180,r1);
    IF (b->>'started_at')::bigint < t OR (b->>'expired_at')::bigint <> (b->>'started_at')::bigint+180 THEN RAISE EXCEPTION 'expired restart'; END IF;
    INSERT INTO services(account_id,service_type,started_at,expired_at) VALUES (2100000204,1,t,t+10),(2100000204,2,t,t+20);
    failed:=false; BEGIN PERFORM premium_activate(2100000204,1,180,r1); EXCEPTION WHEN OTHERS THEN failed:=true; END;
    IF NOT failed THEN RAISE EXCEPTION 'ambiguous legacy accepted'; END IF;
    INSERT INTO services(account_id,service_type,started_at,expired_at) VALUES (2100000205,1,t,9223372036854775807);
    failed:=false; BEGIN PERFORM premium_activate(2100000205,1,180,r1); EXCEPTION WHEN OTHERS THEN failed:=true; END;
    IF NOT failed THEN RAISE EXCEPTION 'overflow accepted'; END IF;
    failed:=false; BEGIN PERFORM premium_activate(2100000206,1,179,r1); EXCEPTION WHEN OTHERS THEN failed:=true; END;
    IF NOT failed THEN RAISE EXCEPTION 'short duration'; END IF;
    failed:=false; BEGIN PERFORM premium_activate(2100000206,1,31536001,r1); EXCEPTION WHEN OTHERS THEN failed:=true; END;
    IF NOT failed THEN RAISE EXCEPTION 'long duration'; END IF;
    failed:=false; BEGIN PERFORM premium_activate(0,1,180,r1); EXCEPTION WHEN OTHERS THEN failed:=true; END;
    IF NOT failed THEN RAISE EXCEPTION 'invalid account'; END IF;
    failed:=false; BEGIN PERFORM premium_activate(2100000206,0,180,r1); EXCEPTION WHEN OTHERS THEN failed:=true; END;
    IF NOT failed THEN RAISE EXCEPTION 'invalid type'; END IF;
    failed:=false; BEGIN PERFORM premium_activate(2100000206,4294967296,180,r1); EXCEPTION WHEN OTHERS THEN failed:=true; END;
    IF NOT failed THEN RAISE EXCEPTION 'invalid type max'; END IF;
    SELECT count(*) INTO n FROM premium_activation_receipt WHERE account_id IN (2100000204,2100000205,2100000206);
    IF n<>0 THEN RAISE EXCEPTION 'failed activation left receipt'; END IF;
END $$;
ROLLBACK;
